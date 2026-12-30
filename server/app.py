import asyncio
from collections import OrderedDict
from contextlib import asynccontextmanager
import hashlib
import json
from pathlib import Path
import secrets
import threading
import time
import uuid
from typing import Literal
from fastapi import FastAPI, Request, Header, Depends, HTTPException, UploadFile, File, WebSocket, WebSocketDisconnect, Query
from fastapi.responses import FileResponse, JSONResponse
from fastapi.exceptions import RequestValidationError
from sqlalchemy import select, delete, update
from sqlalchemy.exc import IntegrityError
from .config import Settings
from .db import (Database, User, LoginSession, Dataset, Category, Image, Annotation, Asset, Model,
                 Job, JobEvent, Metric, Frame, Detection, QuantizationReport, Audit)
from .security import authenticate, create_user, verify_password, token_digest
from .contracts import Login, NewUser, NewDataset, SaveAnnotation, NewJob
from .storage import persist_file, safe_path, image_info, normalize_shapes
from .service import require, claim_image, save_annotation, submit_job, stop_job
from .worker import Worker, TERMINAL
from .limits import BodyLimit


def user_public(value):
    return {'id':value.id,'username':value.username,'role':value.role,'enabled':value.enabled}


def image_public(value):
    return {k:getattr(value,k) for k in ('id','dataset_id','asset_id','uploader_id','filename','split','width','height','revision','claim_user','claim_expires')}


def model_public(value):
    return {k:getattr(value,k) for k in ('id','name','asset_id','format','int8','parent_id','job_id','uploader_id','created')}


def job_public(value):
    return {k:getattr(value,k) for k in ('id','kind','owner_id','model_id','dataset_id','parameters','status','stop_requested','created','started','finished','exit_code','error','summary')}


class LoginLimiter:
    def __init__(self):
        self.items=OrderedDict();self.lock=threading.Lock()

    def check(self,key):
        with self.lock:
            failures=[t for t in self.items.get(key,[]) if t>time.monotonic()-60]
            if len(failures)>=10:raise HTTPException(429,'Try again later')
            failures.append(time.monotonic());self.items[key]=failures
            while len(self.items)>5000:self.items.popitem(last=False)


def create_app(settings=None):
    settings=settings or Settings.env()
    db=Database(settings.database_url);worker=Worker(settings,db);limiter=LoginLimiter()

    @asynccontextmanager
    async def lifespan(app):
        worker.start()
        try:yield
        finally:
            worker.close();db.engine.dispose()

    app=FastAPI(title='Bottle Lab Server',version='1.0',lifespan=lifespan)
    app.state.db=db;app.state.worker=worker;app.state.settings=settings

    @app.exception_handler(IntegrityError)
    async def integrity_error(request,error):
        return JSONResponse(status_code=409,content={'detail':'Record already exists or a concurrent change occurred; reload and retry'})

    @app.exception_handler(RequestValidationError)
    async def invalid_request(request,error):
        return JSONResponse(status_code=422,content={'detail':[{'loc':e['loc'],'msg':e['msg'],'type':e['type']} for e in error.errors()]})

    @app.middleware('http')
    async def limit_and_auth(request,call_next):
        length=request.headers.get('content-length')
        if length and (not length.isdigit() or int(length)>settings.upload_limit+1_048_576):
            return JSONResponse(status_code=413,content={'detail':'Request too large'})
        if request.url.path.startswith('/api/') and request.url.path!='/api/auth/login':
            try:authenticate(db,request.headers.get('authorization'))
            except HTTPException as error:return JSONResponse(status_code=error.status_code,content={'detail':error.detail})
        return await call_next(request)

    def current(authorization: str | None=Header(default=None)):
        return authenticate(db,authorization)

    def admin(user=Depends(current)):
        if user.role!='admin':raise HTTPException(403,'Administrator required')
        return user

    @app.get('/health')
    def health():
        return {'status':'ok','api_version':1,'workspace':'shared','worker_enabled':settings.worker_enabled}

    @app.post('/api/auth/login')
    def login(body:Login,request:Request):
        limiter.check((request.client.host if request.client else '',body.username))
        with db.session() as s:
            user=s.scalar(select(User).where(User.username==body.username))
            # Constant-cost verification for unknown names too; never log credentials.
            dummy='0'*32+':'+'0'*128
            valid=verify_password(body.password,user.password_hash if user else dummy)
            if not user or not user.enabled or not valid:raise HTTPException(401,'Invalid username or password')
            token=secrets.token_urlsafe(32)
            s.add(LoginSession(digest=token_digest(token),user_id=user.id,expires=int(time.time())+settings.session_seconds))
            return {'access_token':token,'token_type':'bearer','expires_in':settings.session_seconds,'user':user_public(user)}

    @app.get('/api/auth/me')
    def me(user=Depends(current)):return user_public(user)

    @app.post('/api/auth/logout',status_code=204)
    def logout(authorization:str=Header(),user=Depends(current)):
        with db.session() as s:s.execute(delete(LoginSession).where(LoginSession.digest==token_digest(authorization[7:])))

    @app.post('/api/users',status_code=201)
    def add_user(body:NewUser,user=Depends(admin)):
        created=create_user(db,body.username,body.password,body.role)
        with db.session() as s:s.add(Audit(actor_id=user.id,action='user_created',entity_id=created.id))
        return user_public(created)

    @app.get('/api/users')
    def users(user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:return [user_public(u) for u in s.scalars(select(User).order_by(User.id).offset(offset).limit(limit))]

    @app.post('/api/users/{identifier}/disable',status_code=204)
    def disable(identifier:int,user=Depends(admin)):
        if identifier==user.id:raise HTTPException(409,'Cannot disable your current administrator account')
        with db.session() as s:
            require(s,User,identifier).enabled=False
            s.execute(delete(LoginSession).where(LoginSession.user_id==identifier))
            s.add(Audit(actor_id=user.id,action='user_disabled',entity_id=identifier))

    @app.get('/api/categories')
    def categories(user=Depends(current)):
        with db.session() as s:return [{'id':c.id,'name':c.name} for c in s.scalars(select(Category).order_by(Category.id))]

    @app.post('/api/datasets',status_code=201)
    def dataset(body:NewDataset,user=Depends(current)):
        with db.session() as s:
            item=Dataset(name=body.name,description=body.description,uploader_id=user.id)
            s.add(item);s.flush();s.add(Audit(actor_id=user.id,action='dataset_created',entity_id=item.id))
            return {'id':item.id,'name':item.name,'description':item.description,'uploader_id':user.id,'created':item.created}

    @app.get('/api/datasets')
    def datasets(user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:return [{k:getattr(d,k) for k in ('id','name','description','uploader_id','created')} for d in s.scalars(select(Dataset).order_by(Dataset.id).offset(offset).limit(limit))]

    async def receive(upload):
        folder=settings.data/'incoming';folder.mkdir(exist_ok=True)
        path=folder/(uuid.uuid4().hex+'.part');size=0
        try:
            with path.open('wb') as f:
                while chunk:=await upload.read(1024*1024):
                    size+=len(chunk)
                    if size>settings.upload_limit:raise HTTPException(413,'File too large')
                    f.write(chunk)
            if not size:raise HTTPException(422,'Empty file')
            return path
        except BaseException:
            path.unlink(missing_ok=True);raise
        finally:await upload.close()

    @app.post('/api/datasets/{identifier}/images',status_code=201)
    async def upload_image(identifier:int,file:UploadFile=File(),split:Literal['train','val','test']='train',user=Depends(current)):
        filename=Path((file.filename or 'image').replace('\\','/')).name[:160]
        with db.session() as s:require(s,Dataset,identifier)
        path=await receive(file)
        try:
            (width,height),(suffix,media)=image_info(path)
            with db.session() as s:
                asset=persist_file(settings,s,path,suffix,media,user.id)
                item=Image(dataset_id=identifier,asset_id=asset.id,uploader_id=user.id,
                           filename=filename,split=split,width=width,height=height)
                s.add(item);s.flush();s.add(Audit(actor_id=user.id,action='image_uploaded',entity_id=item.id))
                return image_public(item)
        finally:path.unlink(missing_ok=True)

    @app.get('/api/datasets/{identifier}/images')
    def images(identifier:int,user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:
            require(s,Dataset,identifier)
            return [image_public(v) for v in s.scalars(select(Image).where(Image.dataset_id==identifier).order_by(Image.id).offset(offset).limit(limit))]

    @app.post('/api/images/{identifier}/claim')
    def claim(identifier:int,user=Depends(current)):
        with db.session() as s:return claim_image(s,identifier,user.id,settings.claim_seconds)

    @app.delete('/api/images/{identifier}/claim',status_code=204)
    def release(identifier:int,user=Depends(current)):
        with db.session() as s:
            image=require(s,Image,identifier)
            if image.claim_user not in {None,user.id} and user.role!='admin':raise HTTPException(403,'Claim belongs to another user')
            image.claim_user=None;image.claim_expires=0

    @app.put('/api/images/{identifier}/annotation')
    def annotate(identifier:int,body:SaveAnnotation,user=Depends(current)):
        with db.session() as s:
            image=require(s,Image,identifier)
            shapes,boxes=normalize_shapes(body.shapes,image.width,image.height)
            asset=require(s,Asset,image.asset_id)
            labelme={'version':'5.0.0','flags':{},'shapes':shapes,'imageData':None,
                     'imagePath':str(image.id)+Path(asset.path).suffix,
                     'imageWidth':image.width,'imageHeight':image.height}
            revision=save_annotation(s,identifier,user.id,body.expected_revision,labelme,boxes)
            return {'image_id':identifier,'revision':revision,'annotator_id':user.id,'boxes':len(boxes)}

    @app.get('/api/images/{identifier}/annotations')
    def annotations(identifier:int,user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:
            require(s,Image,identifier)
            return [{k:getattr(a,k) for k in ('id','image_id','revision','annotator_id','labelme','boxes','created')} for a in s.scalars(select(Annotation).where(Annotation.image_id==identifier).order_by(Annotation.revision.desc()).offset(offset).limit(limit))]

    @app.get('/api/images/{identifier}/annotation-package')
    def annotation_package(identifier:int,user=Depends(current)):
        with db.session() as s:
            image=require(s,Image,identifier);asset=require(s,Asset,image.asset_id)
            annotation=s.scalar(select(Annotation).where(Annotation.image_id==identifier,Annotation.revision==image.revision))
            filename=str(image.id)+Path(asset.path).suffix
            labelme=annotation.labelme if annotation else {'version':'5.0.0','flags':{},'shapes':[],
                'imageData':None,'imagePath':filename,'imageWidth':image.width,'imageHeight':image.height}
            return {'image':image_public(image),'image_filename':filename,'sha256':asset.sha256,
                    'image_url':f'/api/files/{asset.id}','labelme':labelme}

    @app.get('/api/files/{identifier}')
    def download(identifier:int,user=Depends(current)):
        with db.session() as s:
            asset=require(s,Asset,identifier);path=safe_path(settings,asset.path)
            if not path.is_file():raise HTTPException(404,'Managed file unavailable')
            return FileResponse(path,media_type=asset.media_type,filename=str(asset.id)+path.suffix,
                                headers={'X-Content-Type-Options':'nosniff','Cache-Control':'no-store'})

    @app.post('/api/models',status_code=201)
    async def upload_model(file:UploadFile=File(),user=Depends(admin)):
        name=Path((file.filename or '').replace('\\','/')).name[:160];suffix=Path(name).suffix.lower()
        if suffix not in {'.pt','.onnx'}:raise HTTPException(422,'PT or self-contained ONNX required')
        path=await receive(file)
        try:
            quantized=False
            if suffix=='.onnx':
                import onnx
                try:
                    graph=onnx.load_model_from_string(path.read_bytes())
                    if any(t.data_location==onnx.TensorProto.EXTERNAL for t in graph.graph.initializer):raise ValueError('External tensors not allowed')
                    onnx.checker.check_model(graph)
                    quantized=(any(t.data_type==onnx.TensorProto.INT8 for t in graph.graph.initializer) and
                               any(n.op_type=='QuantizeLinear' for n in graph.graph.node))
                except Exception as error:raise HTTPException(422,'Invalid or externally referenced ONNX') from error
            with db.session() as s:
                asset=persist_file(settings,s,path,suffix,'application/octet-stream',user.id)
                model=Model(name=name,asset_id=asset.id,format=suffix[1:],int8=quantized,uploader_id=user.id)
                s.add(model);s.flush();s.add(Audit(actor_id=user.id,action='trusted_model_uploaded',entity_id=model.id))
                return model_public(model)
        finally:path.unlink(missing_ok=True)

    @app.get('/api/models')
    def models(user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:return [model_public(v) for v in s.scalars(select(Model).order_by(Model.id).offset(offset).limit(limit))]

    @app.post('/api/jobs',status_code=201)
    def create_job(body:NewJob,user=Depends(current)):
        with db.session() as s:
            if s.scalar(select(Job).where(Job.status.in_(['queued','running'])).offset(100).limit(1)):
                raise HTTPException(429,'Server queue is full')
            job=submit_job(s,body,user.id,settings)
            s.add(JobEvent(job_id=job.id,kind='queued',payload={'event':'queued','job_id':job.id}))
            return job_public(job)

    @app.get('/api/jobs')
    def jobs(user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:return [job_public(v) for v in s.scalars(select(Job).order_by(Job.id.desc()).offset(offset).limit(limit))]

    @app.get('/api/jobs/{identifier}')
    def job(identifier:int,user=Depends(current)):
        with db.session() as s:return job_public(require(s,Job,identifier))

    @app.get('/api/jobs/{identifier}/snapshot')
    def snapshot(identifier:int,user=Depends(current)):
        with db.session() as s:return require(s,Job,identifier).snapshot

    @app.post('/api/jobs/{identifier}/stop')
    def stop(identifier:int,user=Depends(current)):
        with db.session() as s:return job_public(stop_job(s,identifier,user))

    @app.get('/api/jobs/{identifier}/events')
    def events(identifier:int,user=Depends(current),after:int=Query(0,ge=0),limit:int=Query(200,ge=1,le=500)):
        with db.session() as s:
            require(s,Job,identifier)
            return [{'id':v.id,'event':v.kind,'payload':v.payload,'created':v.created} for v in s.scalars(select(JobEvent).where(JobEvent.job_id==identifier,JobEvent.id>after).order_by(JobEvent.id).limit(limit))]

    @app.get('/api/jobs/{identifier}/metrics')
    def metrics(identifier:int,user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(200,ge=1,le=500)):
        with db.session() as s:
            require(s,Job,identifier)
            return [{k:getattr(m,k) for k in ('id','stage','epoch','batch','values')} for m in s.scalars(select(Metric).where(Metric.job_id==identifier).order_by(Metric.id).offset(offset).limit(limit))]

    @app.get('/api/jobs/{identifier}/frames')
    def frames(identifier:int,user=Depends(current),offset:int=Query(0,ge=0),limit:int=Query(100,ge=1,le=500)):
        with db.session() as s:
            require(s,Job,identifier);rows=[]
            for frame in s.scalars(select(Frame).where(Frame.job_id==identifier).order_by(Frame.id).offset(offset).limit(limit)):
                row={k:getattr(frame,k) for k in ('id','stage','frame_index','file_id','width','height','inference_ms','end_to_end_ms')}
                row['detections']=[{'label':d.label,'confidence':d.confidence,'xyxy':d.xyxy} for d in s.scalars(select(Detection).where(Detection.frame_id==frame.id))]
                rows.append(row)
            return rows

    @app.get('/api/jobs/{identifier}/quantization-report')
    def report(identifier:int,user=Depends(current)):
        with db.session() as s:
            require(s,Job,identifier);r=s.scalar(select(QuantizationReport).where(QuantizationReport.job_id==identifier))
            if not r:raise HTTPException(404,'Quantization report not available')
            return r.report

    @app.websocket('/api/jobs/{identifier}/ws')
    async def stream(socket:WebSocket,identifier:int,after:int=0):
        authorization=socket.headers.get('authorization')
        try:
            authenticate(db,authorization)
            if after<0:raise HTTPException(422,'Invalid cursor')
            with db.session() as s:require(s,Job,identifier)
        except HTTPException:
            await socket.close(code=1008);return
        await socket.accept();cursor=after
        try:
            while True:
                authenticate(db,authorization)
                # Short DB sessions; never hold a transaction while waiting on a socket.
                with db.session() as s:
                    job=s.get(Job,identifier);status=job.status
                    batch=s.scalars(select(JobEvent).where(JobEvent.job_id==identifier,JobEvent.id>cursor).order_by(JobEvent.id).limit(500)).all()
                for item in batch:
                    await socket.send_json({'id':item.id,'event':item.kind,'payload':item.payload});cursor=item.id
                if status in TERMINAL and len(batch)<500:
                    await socket.send_json({'event':'job_status','status':status,'cursor':cursor});await socket.close();return
                await asyncio.sleep(.25)
        except HTTPException:await socket.close(code=1008)
        except (WebSocketDisconnect,RuntimeError):pass

    app.add_middleware(BodyLimit,limit=settings.upload_limit+1_048_576)
    return app
