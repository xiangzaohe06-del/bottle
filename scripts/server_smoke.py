"""Real loopback HTTP/WS and ML acceptance. No credentials printed."""
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import time
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import httpx
from PIL import Image
from server.config import Settings
from server.db import Database
from server.security import create_user
from server.client import RemoteClient
from backend.labels import label_path, read_labels


def main():
    root=Path(__file__).resolve().parents[1]
    if not (root/'models/yolo11n.pt').exists():raise SystemExit('Download yolo11n.pt first')
    data=root/'server_storage'/('acceptance_'+time.strftime('%Y%m%d_%H%M%S'))
    settings=Settings(data)
    db=Database(settings.database_url);secret=secrets.token_urlsafe(24)
    create_user(db,'acceptance',secret,'admin');db.engine.dispose()
    with socket.socket() as sock:sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
    env=os.environ.copy();env.update(BOTTLE_SERVER_DATA=str(data),BOTTLE_DATABASE_URL=settings.database_url,
                                   PYTHONUTF8='1',BOTTLE_WORKER_PYTHON=sys.executable)
    report={'transport':'real loopback HTTP and authenticated WebSocket','database':'SQLite','jobs':[]}
    with (data/'server.log').open('w',encoding='utf-8') as log:
        process=subprocess.Popen([sys.executable,'-m','uvicorn','server.app:create_app','--factory',
                                  '--host','127.0.0.1','--port',str(port),'--workers','1'],cwd=root,env=env,
                                 stdout=log,stderr=subprocess.STDOUT)
        client=RemoteClient(f'http://127.0.0.1:{port}')
        try:
            for _ in range(100):
                if process.poll() is not None:raise RuntimeError('Server exited on startup')
                try:
                    if httpx.get(client.base+'/health').status_code==200:break
                except httpx.HTTPError:pass
                time.sleep(.1)
            else:raise RuntimeError('Server readiness timeout')
            client.login('acceptance',secret)
            dataset=client.request('POST','/api/datasets',json={'name':'COCO128 bottle acceptance'})['id']
            for split in ['train','val']:
                for path in sorted((root/'datasets/bottle/images'/split).iterdir()):
                    if path.suffix.lower() not in {'.jpg','.png','.jpeg','.bmp'}:continue
                    image=client.upload_image(dataset,path,split)
                    with Image.open(path) as im:boxes=read_labels(label_path(path),*im.size)
                    client.request('POST',f"/api/images/{image['id']}/claim")
                    client.request('PUT',f"/api/images/{image['id']}/annotation",json={'expected_revision':0,
                        'shapes':[{'label':'bottle','shape_type':'rectangle','points':[[x,y],[x+w,y+h]]} for x,y,w,h in boxes]})
            model=client.upload_model(root/'models/yolo11n.pt')['id']
            def run(kind,model_id):
                job=client.request('POST','/api/jobs',json={'kind':kind,'model_id':model_id,
                    'dataset_id':dataset,'epochs':1,'batch':2,'imgsz':160,'samples':5})
                event_counts={};cursor=0
                stream=client.events(job['id']);first=next(stream);cursor=first.get('id',0);stream.close()
                for event in client.events(job['id'],cursor):
                    event_counts[event['event']]=event_counts.get(event['event'],0)+1
                result=client.request('GET',f"/api/jobs/{job['id']}")
                if result['status']!='completed':raise RuntimeError(f"{kind} failed: {result['error']}")
                frames=client.request('GET',f"/api/jobs/{job['id']}/frames")
                if frames:
                    dest=data/'download_check.jpg';client.download(frames[0]['file_id'],dest)
                    with Image.open(dest) as image:image.verify()
                record={'kind':kind,'id':job['id'],'status':result['status'],'events':event_counts,'frames':len(frames),
                        'detections':sum(len(f['detections']) for f in frames),'summary':result['summary']}
                report['jobs'].append(record);print(kind+': completed',flush=True)
                return result
            train=run('training',model)
            trained=train['summary']['model_id']
            run('inference',trained)
            quant=run('quantization',trained)
            run('int8_inference',quant['summary']['model_id'])
            report['quantization']=client.request('GET',f"/api/jobs/{quant['id']}/quantization-report")
            report['status']='passed'
        finally:
            client.close();process.terminate()
            try:process.wait(timeout=20)
            except subprocess.TimeoutExpired:process.kill();process.wait()
            (data/'acceptance.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print('Report: '+str(data/'acceptance.json'),flush=True)
    return report


if __name__=='__main__':main()
