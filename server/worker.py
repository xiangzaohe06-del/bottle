"""One durable queue consumer; no command line or server path comes from API clients."""
import json
import os
from pathlib import Path
import queue
import shutil
import signal
import subprocess
import threading
import time
import yaml
from sqlalchemy import select, update
from .db import (Job, JobEvent, Model, Asset, Metric, Frame, Detection, QuantizationReport, now)
from .storage import persist_file, safe_path

REPO = Path(__file__).resolve().parents[1]
TERMINAL = {'completed','failed','stopped','interrupted'}


class InstanceLock:
    def __init__(self, path):
        self.file = open(path, 'a+b')
        self.file.seek(0); self.file.write(b'0'); self.file.flush(); self.file.seek(0)
        try:
            if os.name == 'nt':
                import msvcrt
                msvcrt.locking(self.file.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(self.file.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            self.file.close()
            raise RuntimeError('Server data is already in use; run exactly one API/worker instance')

    def close(self):
        self.file.close()


class Worker:
    def __init__(self, settings, db):
        self.settings, self.db = settings, db
        self.shutdown = threading.Event()
        self.thread = None
        self.process = None
        self.lock = None

    def start(self):
        self.lock = InstanceLock(self.settings.data / 'server.lock')
        with self.db.session() as s:
            s.execute(update(Job).where(Job.status == 'running').values(
                status='interrupted',finished=now(),error='Server restarted during job execution'))
        if self.settings.worker_enabled:
            self.thread = threading.Thread(target=self.loop, name='bottle-worker', daemon=True)
            self.thread.start()

    def close(self):
        self.shutdown.set()
        if self.thread:
            self.thread.join(15)
            if self.thread.is_alive() and self.process:
                self.kill(self.process);self.thread.join(10)
            if self.thread.is_alive():
                raise RuntimeError('Worker did not stop; retaining the server data lock')
        if self.lock:
            self.lock.close()

    @staticmethod
    def kill(process):
        if process.poll() is not None:
            return
        if os.name == 'nt':
            subprocess.run(['taskkill','/PID',str(process.pid),'/T','/F'],
                           stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=10)
        else:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        if process.poll() is None:
            process.kill()

    def clean(self, value):
        if isinstance(value, dict):
            return {k:self.clean(v) for k,v in value.items()}
        if isinstance(value, list):
            return [self.clean(v) for v in value]
        if isinstance(value, str):
            for root in (self.settings.data,REPO,Path(self.settings.python).parent):
                value = value.replace(str(root),'<server>').replace(root.as_posix(),'<server>')
        return value

    def loop(self):
        while not self.shutdown.is_set():
            with self.db.session() as s:
                job = s.scalar(select(Job).where(Job.status == 'queued').order_by(Job.id).limit(1))
                identifier = job.id if job else None
                if job:
                    claimed=s.execute(update(Job).where(Job.id==job.id,Job.status=='queued').values(status='running',started=now()))
                    if claimed.rowcount!=1:identifier=None
            if identifier:
                try:
                    self.execute(identifier)
                except Exception as error:
                    with self.db.session() as s:
                        job=s.get(Job,identifier);job.status='failed';job.finished=now()
                        job.error='Worker failed: '+type(error).__name__
                        s.add(JobEvent(job_id=identifier,kind='error',payload={'event':'error','message':job.error}))
            else:
                self.shutdown.wait(.15)

    def materialize(self, job):
        folder=self.settings.data/'jobs'/str(job.id)
        folder.mkdir(parents=True,exist_ok=False)
        snapshot=job.snapshot
        with self.db.session() as s:
            for item in snapshot['images']:
                asset=s.get(Asset,item['asset_id']);source=safe_path(self.settings,asset.path)
                image=folder/'data/images'/item['split']/(str(item['image_id'])+source.suffix)
                label=folder/'data/labels'/item['split']/(str(item['image_id'])+'.txt')
                image.parent.mkdir(parents=True,exist_ok=True);label.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(source,image)
                rows=[]
                for x,y,w,h in item['boxes']:
                    rows.append(f"0 {(x+w/2)/item['width']:.10f} {(y+h/2)/item['height']:.10f} {w/item['width']:.10f} {h/item['height']:.10f}")
                label.write_text('\n'.join(rows)+ ('\n' if rows else ''),encoding='utf-8')
            for item in snapshot['sources']:
                asset=s.get(Asset,item['asset_id']);source=safe_path(self.settings,asset.path)
                target=folder/'source'/(str(item['image_id'])+source.suffix)
                target.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(source,target)
            model=s.get(Model,job.model_id);asset=s.get(Asset,model.asset_id)
            weights=safe_path(self.settings,asset.path)
        data=folder/'data/data.yaml'
        if snapshot['images']:
            data.write_text(yaml.safe_dump({'path':str(folder/'data'),'train':'images/train',
                                           'val':'images/val','names':{0:'bottle'}}),encoding='utf-8')
        p=job.parameters
        command=[self.settings.python,'-u']
        if job.kind=='training':
            command += ['-m','backend.train_worker','--data',str(data),'--model',str(weights),
                        '--epochs',str(p['epochs']),'--batch',str(p['batch']),'--imgsz',str(p['imgsz']),
                        '--device',p['device'],'--project',str(folder),'--name','output','--preset',p['preset']]
        else:
            command += ['-m','backend.quantize_worker' if job.kind=='quantization' else 'backend.infer_worker',
                        '--weights',str(weights),'--source',str(folder/'source'),'--output',str(folder/'output'),
                        '--imgsz',str(p['imgsz']),'--conf',str(p['confidence']),'--iou',str(p['iou']),
                        '--max-frames',str(p['max_frames'])]
            if job.kind=='quantization':
                command += ['--data',str(data),'--samples',str(p['samples'])]
            else:
                command += ['--device',p['device']]
                if job.kind=='int8_inference':
                    command.append('--require-int8')
        return folder, command

    def register_model(self, s, job, path, name, quantized=False):
        if not path:
            return None
        path=Path(path).resolve();folder=self.settings.data/'jobs'/str(job.id)
        if not path.is_relative_to(folder) or not path.is_file() or path.suffix not in {'.pt','.onnx'}:
            raise ValueError('Invalid worker artifact')
        existing=s.scalar(select(Model).where(Model.job_id==job.id,Model.name==name))
        if existing:
            return existing
        asset=persist_file(self.settings,s,path,path.suffix,'application/octet-stream',job.owner_id)
        model=Model(name=name,asset_id=asset.id,format=path.suffix[1:],int8=quantized,
                    parent_id=job.model_id,job_id=job.id,uploader_id=job.owner_id)
        s.add(model);s.flush();return model

    def record(self, identifier, event):
        kind=event.get('event','unknown');public=self.clean(event)
        with self.db.session() as s:
            job=s.get(Job,identifier)
            if kind=='dataset_snapshot':
                public={'event':kind,'dataset_id':job.dataset_id,'snapshot_sha256':job.snapshot['sha256']}
            elif kind=='frame':
                path=Path(event['image']).resolve()
                if not path.is_relative_to(self.settings.data/'jobs'/str(identifier)):
                    raise ValueError('Worker result outside job folder')
                asset=persist_file(self.settings,s,path,path.suffix,'image/jpeg',job.owner_id)
                frame=Frame(job_id=identifier,stage=event.get('stage','inference'),
                    frame_index=event['index'],file_id=asset.id,width=event['width'],height=event['height'],
                    inference_ms=event.get('inference_ms',0),end_to_end_ms=event.get('end_to_end_ms',0))
                s.add(frame);s.flush()
                for d in event['detections']:
                    s.add(Detection(frame_id=frame.id,label=d['label'],confidence=d['confidence'],xyxy=d['xyxy']))
                public={k:v for k,v in public.items() if k not in {'source','image'}}
                public.update(file_id=asset.id,image_url=f'/api/files/{asset.id}',frame_id=frame.id)
            elif kind in {'train_batch','train_epoch'}:
                batch=event.get('batch',0);epoch=event['epoch']
                metric=s.scalar(select(Metric).where(Metric.job_id==identifier,Metric.stage==kind,
                                                       Metric.epoch==epoch,Metric.batch==batch))
                if metric is None:
                    metric=Metric(job_id=identifier,stage=kind,epoch=epoch,batch=batch);s.add(metric)
                metric.values=event.get('losses',event.get('metrics',{}))
            elif kind=='artifact' and event.get('kind')=='int8_model':
                fp=self.register_model(s,job,event.get('fp32'),'model.fp32.onnx')
                model=self.register_model(s,job,event.get('path'),'model.int8.onnx',True)
                public={'event':'artifact','kind':'int8_model','model_id':model.id,'file_id':model.asset_id,
                        'fp32_model_id':fp.id if fp else None}
            elif kind=='quantization_report':
                public.pop('fp32',None);public.pop('int8',None)
                public['calibration_images']=[{'sha256':v['sha256'],'image_id':int(Path(v['path']).stem)} for v in event['calibration_images']]
                s.add(QuantizationReport(job_id=identifier,report=public))
            elif kind=='done':
                public={k:v for k,v in public.items() if k not in {'best','last','int8_model','output','results','report','image'}}
                if event.get('image'):
                    path=Path(event['image']).resolve()
                    if not path.is_relative_to(self.settings.data/'jobs'/str(identifier)):
                        raise ValueError('Training plot outside job directory')
                    plot=persist_file(self.settings,s,path,path.suffix,'image/png',job.owner_id)
                    public['plot_file_id']=plot.id
                if event.get('best'):
                    model=self.register_model(s,job,event['best'],'best.pt')
                    self.register_model(s,job,event.get('last'),'last.pt')
                    public['model_id']=model.id
                if event.get('int8_model'):
                    public['model_id']=self.register_model(s,job,event['int8_model'],'model.int8.onnx',True).id
                job.summary=public
            elif kind=='error':
                job.error=str(public.get('message','Worker error'))[:4000]
            elif kind=='training_config':
                job.parameters={**job.parameters,'effective':public.get('parameters',{})}
            s.add(JobEvent(job_id=identifier,kind=kind,payload=public))
        return kind

    def execute(self, identifier, override=None):
        with self.db.session() as s:
            job=s.get(Job,identifier)
        folder,command=self.materialize(job)
        if override is not None: # Test harness only, never accepted by the HTTP API.
            command=override
        env=os.environ.copy();env.update(PYTHONUTF8='1',PYTHONUNBUFFERED='1',YOLO_CONFIG_DIR=str(self.settings.data/'ultralytics'))
        Path(env['YOLO_CONFIG_DIR']).mkdir(parents=True,exist_ok=True)
        for key in list(env):
            if (key.startswith('BOTTLE_') or key in {'QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH'} or
                    any(word in key.upper() for word in ('PASSWORD','SECRET','TOKEN','API_KEY','DATABASE_URL','CREDENTIAL'))):
                env.pop(key,None)
        options={'creationflags':subprocess.CREATE_NO_WINDOW | subprocess.CREATE_NEW_PROCESS_GROUP} if os.name=='nt' else {'start_new_session':True}
        process=subprocess.Popen(command,cwd=REPO,env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace',**options)
        self.process=process;lines=queue.Queue(maxsize=1000)
        def reader():
            try:
                while True:
                    line=process.stdout.readline(1_048_577)
                    if not line:break
                    lines.put(line)
            finally:lines.put(None)
        thread=threading.Thread(target=reader,daemon=True);thread.start()
        done=False;error=False;stop_time=None;stdout_done=False
        try:
            with (folder/'console.log').open('w',encoding='utf-8') as log:
                while not stdout_done or process.poll() is None:
                    with self.db.session() as s:
                        requested=s.get(Job,identifier).stop_requested
                    if (requested or self.shutdown.is_set()) and stop_time is None:
                        stop_time=time.monotonic()
                        try:process.stdin.write('{"command":"stop"}\n');process.stdin.flush()
                        except (OSError,ValueError):pass
                    if stop_time is not None and time.monotonic()-stop_time>3:
                        self.kill(process)
                    try:line=lines.get(timeout=.1)
                    except queue.Empty:continue
                    if line is None:stdout_done=True;continue
                    log.write(line);log.flush()
                    if len(line)>1_048_576:
                        raise ValueError('Oversized worker event')
                    marker='@@BOTTLE_EVENT@@'
                    if line.startswith(marker):
                        event=json.loads(line[len(marker):])
                        if event.get('protocol')!=1:raise ValueError('Invalid worker protocol')
                        kind=self.record(identifier,event)
                        done=done or kind=='done';error=error or kind=='error'
                    elif line.strip():
                        self.record(identifier,{'event':'log','message':line.strip()[:4000]})
            code=process.wait(timeout=10)
            with self.db.session() as s:
                current=s.get(Job,identifier)
                current.status=('interrupted' if self.shutdown.is_set() else 'stopped' if current.stop_requested else
                                'completed' if code==0 and done and not error else 'failed')
                current.exit_code=code;current.finished=now()
                if current.status=='failed' and not current.error:current.error='Worker exited without a successful completion event'
        finally:
            if process.poll() is None:self.kill(process)
            process.stdin.close();process.stdout.close();self.process=None
