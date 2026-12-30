"""Server contracts, permissions, transactions, immutable snapshots and process lifecycle."""
import io
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import uuid
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from PIL import Image as PILImage
from fastapi.testclient import TestClient
from starlette.websockets import WebSocketDisconnect
from sqlalchemy import select,create_engine,text
from sqlalchemy.engine import make_url
from server.app import create_app
from server.config import Settings
from server.db import User, LoginSession, Job, JobEvent, Model, Frame, Detection
from server.security import create_user, token_digest


class ServerTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.pg=None
        database_url=''
        if os.getenv('BOTTLE_TEST_DATABASE_URL'):
            self.pg=create_engine(os.environ['BOTTLE_TEST_DATABASE_URL'])
            if self.pg.dialect.name!='postgresql':raise RuntimeError('Optional test URL must use PostgreSQL')
            self.schema='bottle_test_'+uuid.uuid4().hex
            with self.pg.begin() as c:c.execute(text('CREATE SCHEMA '+self.schema))
            database_url=make_url(os.environ['BOTTLE_TEST_DATABASE_URL']).update_query_dict(
                {'options':'-csearch_path='+self.schema}).render_as_string(hide_password=False)
        self.settings=Settings(Path(self.tmp.name),database_url=database_url,worker_enabled=False)
        self.app=create_app(self.settings)
        self.password=secrets.token_urlsafe(20)
        self.admin=create_user(self.app.state.db,'admin',self.password,'admin')
        self.member=create_user(self.app.state.db,'alice',self.password,'member')
        create_user(self.app.state.db,'bob',self.password,'member')
        self.client=TestClient(self.app);self.client.__enter__()
        self.tokens={u:self.client.post('/api/auth/login',json={'username':u,'password':self.password}).json()['access_token'] for u in ['admin','alice','bob']}

    def tearDown(self):
        self.client.__exit__(None,None,None)
        if self.pg:
            with self.pg.begin() as c:c.execute(text('DROP SCHEMA '+self.schema+' CASCADE'))
            self.pg.dispose()
        self.tmp.cleanup()

    def headers(self,user='alice'):
        return {'Authorization':'Bearer '+self.tokens[user]}

    def dataset(self):
        r=self.client.post('/api/datasets',json={'name':'Bottle 数据集','description':'test'},headers=self.headers())
        self.assertEqual(r.status_code,201,r.text)
        return r.json()['id']

    def upload(self,dataset,split='train',color=(255,0,0)):
        stream=io.BytesIO();PILImage.new('RGB',(100,80),color).save(stream,'PNG')
        r=self.client.post(f'/api/datasets/{dataset}/images',params={'split':split},
                           files={'file':('../photo.png',stream.getvalue(),'image/png')},headers=self.headers())
        self.assertEqual(r.status_code,201,r.text);return r.json()

    def annotate(self,image,user='alice',revision=0):
        r=self.client.post(f'/api/images/{image}/claim',headers=self.headers(user));self.assertEqual(r.status_code,200,r.text)
        r=self.client.put(f'/api/images/{image}/annotation',headers=self.headers(user),json={
            'expected_revision':revision,'shapes':[{'label':'bottle','shape_type':'rectangle','points':[[10,10],[40,50]]}]})
        self.assertEqual(r.status_code,200,r.text);return r.json()

    def model(self):
        r=self.client.post('/api/models',headers=self.headers('admin'),files={'file':('test.pt',b'trusted unit-test placeholder','application/octet-stream')})
        self.assertEqual(r.status_code,201,r.text);return r.json()['id']

    def train_job(self):
        dataset=self.dataset();a=self.upload(dataset);b=self.upload(dataset,'val',(0,255,0))
        self.annotate(a['id']);self.annotate(b['id'])
        r=self.client.post('/api/jobs',headers=self.headers(),json={'kind':'training','model_id':self.model(),'dataset_id':dataset})
        self.assertEqual(r.status_code,201,r.text);return r.json(),a

    def test_auth_roles_logout_and_no_plaintext(self):
        self.assertEqual(self.client.get('/api/datasets').status_code,401)
        self.assertEqual(self.client.post('/api/users',headers=self.headers(),json={'username':'unauthorized','password':self.password}).status_code,403)
        self.assertEqual(self.client.post('/api/models',headers=self.headers(),files={'file':('bad.pt',b'bad')}).status_code,403)
        with self.app.state.db.session() as s:
            self.assertNotEqual(s.get(User,self.admin.id).password_hash,self.password)
            self.assertIsNone(s.get(LoginSession,self.tokens['alice']))
            self.assertIsNotNone(s.get(LoginSession,token_digest(self.tokens['alice'])))
        self.assertEqual(self.client.post('/api/auth/logout',headers=self.headers()).status_code,204)
        self.assertEqual(self.client.get('/api/auth/me',headers=self.headers()).status_code,401)

    def test_upload_download_validation_and_traversal(self):
        dataset=self.dataset();image=self.upload(dataset)
        self.assertEqual(image['filename'],'photo.png')
        r=self.client.get(f"/api/files/{image['asset_id']}",headers=self.headers('bob'))
        self.assertEqual(r.status_code,200);self.assertTrue(r.content.startswith(b'\x89PNG'))
        self.assertEqual(self.client.get(f"/api/files/{image['asset_id']}").status_code,401)
        bad=self.client.post(f'/api/datasets/{dataset}/images',headers=self.headers(),files={'file':('fake.png',b'not image')})
        self.assertEqual(bad.status_code,422)
        duplicate=self.client.post(f'/api/datasets/{dataset}/images',headers=self.headers(),files={'file':('same.png',r.content)})
        self.assertEqual(duplicate.status_code,409)
        listing=self.client.get(f'/api/datasets/{dataset}/images',headers=self.headers()).json();self.assertEqual(len(listing),1)
        self.assertNotIn(str(self.settings.data),json.dumps(listing))

    def test_annotation_claim_conflict_revision_and_attribution(self):
        image=self.upload(self.dataset())['id']
        self.assertEqual(self.client.post(f'/api/images/{image}/claim',headers=self.headers()).status_code,200)
        self.assertEqual(self.client.post(f'/api/images/{image}/claim',headers=self.headers('bob')).status_code,409)
        self.annotate(image)
        self.assertEqual(self.client.post(f'/api/images/{image}/claim',headers=self.headers('bob')).status_code,200)
        body={'expected_revision':0,'shapes':[]}
        self.assertEqual(self.client.put(f'/api/images/{image}/annotation',headers=self.headers('bob'),json=body).status_code,409)
        body['expected_revision']=1
        self.assertEqual(self.client.put(f'/api/images/{image}/annotation',headers=self.headers('bob'),json=body).status_code,200)
        history=self.client.get(f'/api/images/{image}/annotations',headers=self.headers()).json()
        self.assertEqual([a['revision'] for a in history],[2,1]);self.assertEqual(history[0]['boxes'],[])
        self.assertNotEqual(history[0]['annotator_id'],history[1]['annotator_id'])

    def test_invalid_shapes_do_not_advance_revision(self):
        image=self.upload(self.dataset())['id'];self.client.post(f'/api/images/{image}/claim',headers=self.headers())
        bad={'expected_revision':0,'shapes':[{'label':'bottle','points':[[-1,0],[20,20]]}]}
        self.assertEqual(self.client.put(f'/api/images/{image}/annotation',headers=self.headers(),json=bad).status_code,422)
        self.assertEqual(self.client.get(f'/api/images/{image}/annotations',headers=self.headers()).json(),[])
        self.annotate(image)

    def test_queued_snapshot_immutable_and_cancel_permissions(self):
        job,image=self.train_job();self.annotate(image['id'],'bob',1)
        snapshot=self.client.get(f"/api/jobs/{job['id']}/snapshot",headers=self.headers()).json()
        self.assertEqual(snapshot['images'][0]['revision'],1)
        self.assertEqual(self.client.post(f"/api/jobs/{job['id']}/stop",headers=self.headers('bob')).status_code,403)
        result=self.client.post(f"/api/jobs/{job['id']}/stop",headers=self.headers())
        self.assertEqual(result.json()['status'],'stopped')

    def test_job_arguments_reject_server_paths_and_int8_spoof(self):
        model=self.model()
        for body in [{'kind':'inference','model_id':model,'source':'/etc/passwd'},
                     {'kind':'inference','model_id':model,'imgsz':33},
                     {'kind':'int8_inference','model_id':model},
                     {'kind':'training','model_id':model,'device':'0;echo bad'}]:
            self.assertEqual(self.client.post('/api/jobs',headers=self.headers(),json=body).status_code,422)

    def test_websocket_replay_cursor_and_authentication(self):
        job,_=self.train_job();self.client.post(f"/api/jobs/{job['id']}/stop",headers=self.headers())
        with self.assertRaises(WebSocketDisconnect):
            with self.client.websocket_connect(f"/api/jobs/{job['id']}/ws"):pass
        with self.client.websocket_connect(f"/api/jobs/{job['id']}/ws",headers=self.headers()) as ws:
            first=ws.receive_json();self.assertEqual(first['event'],'queued')
            terminal=ws.receive_json();self.assertEqual(terminal['status'],'stopped')
        with self.client.websocket_connect(f"/api/jobs/{job['id']}/ws?after={first['id']}",headers=self.headers()) as ws:
            self.assertEqual(ws.receive_json()['event'],'job_status')

    def test_process_event_persistence_and_safe_result_file_ids(self):
        dataset=self.dataset();image=self.upload(dataset);model=self.model()
        job=self.client.post('/api/jobs',headers=self.headers(),json={'kind':'inference','model_id':model,'image_ids':[image['id']]}).json()
        with self.app.state.db.session() as s:s.get(Job,job['id']).status='running'
        result=self.settings.data/'jobs'/str(job['id'])/'result.jpg'
        # Test subprocess writes a real image and emits a synthetic detection; no fake ML accuracy claim.
        code="""import json,sys
from pathlib import Path
from PIL import Image
p=Path(sys.argv[1]);Image.new('RGB',(100,80)).save(p)
for e in [{'event':'frame','index':1,'image':str(p),'width':100,'height':80,'detections':[{'label':'bottle','confidence':.8,'xyxy':[10,10,20,30]}]}, {'event':'done','frames':1,'detections':1}]:
 e['protocol']=1;print('@@BOTTLE_EVENT@@'+json.dumps(e),flush=True)
"""
        self.app.state.worker.execute(job['id'],[sys.executable,'-u','-c',code,str(result)])
        r=self.client.get(f"/api/jobs/{job['id']}",headers=self.headers()).json();self.assertEqual(r['status'],'completed')
        frames=self.client.get(f"/api/jobs/{job['id']}/frames",headers=self.headers()).json()
        self.assertEqual(len(frames),1);self.assertEqual(len(frames[0]['detections']),1)
        self.assertEqual(self.client.get(f"/api/files/{frames[0]['file_id']}",headers=self.headers()).status_code,200)
        events=self.client.get(f"/api/jobs/{job['id']}/events",headers=self.headers()).json()
        self.assertNotIn(str(self.settings.data),json.dumps(events))

    def test_worker_stop_and_missing_done_are_not_success(self):
        dataset=self.dataset();image=self.upload(dataset);model=self.model()
        def make_job():
            j=self.client.post('/api/jobs',headers=self.headers(),json={'kind':'inference','model_id':model,'image_ids':[image['id']]}).json()
            with self.app.state.db.session() as s:s.get(Job,j['id']).status='running'
            return j['id']
        missing=make_job();self.app.state.worker.execute(missing,[sys.executable,'-c','print("ordinary log")'])
        self.assertEqual(self.client.get(f'/api/jobs/{missing}',headers=self.headers()).json()['status'],'failed')
        stop=make_job();thread=threading.Thread(target=self.app.state.worker.execute,args=(stop,[sys.executable,'-u','-c','import sys;sys.stdin.readline()']))
        thread.start()
        try:
            self.client.post(f'/api/jobs/{stop}/stop',headers=self.headers());thread.join(10);self.assertFalse(thread.is_alive())
            self.assertEqual(self.client.get(f'/api/jobs/{stop}',headers=self.headers()).json()['status'],'stopped')
        finally:
            if thread.is_alive():self.app.state.worker.shutdown.set();thread.join(10)

    def test_chunked_request_limit(self):
        self.client.__exit__(None,None,None)
        self.settings.upload_limit=128
        self.app=create_app(self.settings);self.client=TestClient(self.app);self.client.__enter__()
        def chunks():
            yield b'a'*(1024*1024)
            yield b'b'*256
        result=self.client.post('/api/datasets',headers=self.headers(),content=chunks())
        self.assertEqual(result.status_code,413,result.text)

    def test_disabled_user_loses_existing_session(self):
        result=self.client.post(f'/api/users/{self.member.id}/disable',headers=self.headers('admin'))
        self.assertEqual(result.status_code,204)
        self.assertEqual(self.client.get('/api/datasets',headers=self.headers()).status_code,401)

    def test_onnx_rename_cannot_claim_int8(self):
        result=self.client.post('/api/models',headers=self.headers('admin'),files={'file':('pretend.onnx',b'not ONNX')})
        self.assertEqual(result.status_code,422)

    def test_valid_fp32_named_int8_is_not_quantized(self):
        import onnx
        from onnx import helper,TensorProto
        shape=[1,3,32,32]
        graph=helper.make_graph([helper.make_node('Identity',['x'],['y'])],'fp32',
            [helper.make_tensor_value_info('x',TensorProto.FLOAT,shape)],
            [helper.make_tensor_value_info('y',TensorProto.FLOAT,shape)])
        model=helper.make_model(graph,opset_imports=[helper.make_opsetid('',17)])
        result=self.client.post('/api/models',headers=self.headers('admin'),files={'file':('renamed.int8.onnx',model.SerializeToString())})
        self.assertEqual(result.status_code,201,result.text);self.assertFalse(result.json()['int8'])
        request=self.client.post('/api/jobs',headers=self.headers(),json={'kind':'int8_inference','model_id':result.json()['id']})
        self.assertEqual(request.status_code,422)

    def test_labelme_package_uses_managed_filename(self):
        image=self.upload(self.dataset())
        result=self.client.get(f"/api/images/{image['id']}/annotation-package",headers=self.headers())
        self.assertEqual(result.status_code,200)
        bundle=result.json();self.assertEqual(bundle['image_filename'],str(image['id'])+'.png')
        self.assertEqual(bundle['labelme']['imagePath'],bundle['image_filename'])
        self.assertEqual(len(bundle['sha256']),64)

    def test_double_server_instance_rejected(self):
        from server.worker import Worker
        other=Worker(self.settings,self.app.state.db)
        with self.assertRaises(RuntimeError):other.start()

    def test_queue_continues_after_worker_failure(self):
        dataset=self.dataset();image=self.upload(dataset);model=self.model()
        ids=[]
        for _ in range(2):
            response=self.client.post('/api/jobs',headers=self.headers(),json={'kind':'inference','model_id':model,'image_ids':[image['id']]})
            self.assertEqual(response.status_code,201);ids.append(response.json()['id'])
        worker=self.app.state.worker;original=worker.materialize
        def controlled(job):
            folder,_=original(job)
            code='print("ordinary log")' if job.id==ids[0] else 'print(\'@@BOTTLE_EVENT@@{"protocol":1,"event":"done"}\')'
            return folder,[sys.executable,'-u','-c',code]
        worker.materialize=controlled
        worker.thread=threading.Thread(target=worker.loop,daemon=True);worker.thread.start()
        end=time.monotonic()+10
        while time.monotonic()<end:
            with self.app.state.db.session() as s:statuses=[s.get(Job,i).status for i in ids]
            if statuses==['failed','completed']:break
            time.sleep(.05)
        self.assertEqual(statuses,['failed','completed'])

    def test_websocket_session_revocation(self):
        job,_=self.train_job()
        with self.client.websocket_connect(f"/api/jobs/{job['id']}/ws",headers=self.headers()) as ws:
            self.assertEqual(ws.receive_json()['event'],'queued')
            self.client.post('/api/auth/logout',headers=self.headers())
            with self.assertRaises(WebSocketDisconnect):ws.receive_json()

    def test_restart_marks_running_interrupted_preserves_queue(self):
        job,_=self.train_job()
        with self.app.state.db.session() as s:s.get(Job,job['id']).status='running'
        self.client.__exit__(None,None,None)
        self.app=create_app(self.settings);self.client=TestClient(self.app);self.client.__enter__()
        with self.app.state.db.session() as s:self.assertEqual(s.get(Job,job['id']).status,'interrupted')


if __name__=='__main__':unittest.main()
