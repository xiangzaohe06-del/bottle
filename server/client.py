"""Reference remote client; Qt can use the same HTTP/WS contract in its next integration step."""
from pathlib import Path
from urllib.parse import urlparse
import httpx
from websockets.sync.client import connect


class RemoteClient:
    def __init__(self,base_url,*,allow_insecure=False):
        parsed=urlparse(base_url)
        if parsed.scheme not in {'http','https'} or parsed.username or parsed.password or parsed.query or parsed.fragment:
            raise ValueError('Use a plain HTTP(S) server URL without credentials or query')
        if parsed.scheme!='https' and parsed.hostname not in {'localhost','127.0.0.1','::1'} and not allow_insecure:
            raise ValueError('Use HTTPS for remote connections')
        self.base=base_url.rstrip('/');self.http=httpx.Client(base_url=self.base,timeout=60)
        self.token=None

    def login(self,username,password):
        result=self.http.post('/api/auth/login',json={'username':username,'password':password})
        result.raise_for_status();self.token=result.json()['access_token']
        self.http.headers['Authorization']='Bearer '+self.token
        return result.json()['user']

    def request(self,method,path,**kwargs):
        if not path.startswith('/api/') or path.startswith('//'):
            raise ValueError('Only relative /api/ paths are allowed')
        response=self.http.request(method,path,**kwargs);response.raise_for_status()
        return response.json() if response.content else None

    def upload_image(self,dataset_id,path,split='train'):
        path=Path(path)
        with path.open('rb') as f:
            return self.request('POST',f'/api/datasets/{int(dataset_id)}/images',params={'split':split},files={'file':(path.name,f)})

    def upload_model(self,path):
        path=Path(path)
        with path.open('rb') as f:return self.request('POST','/api/models',files={'file':(path.name,f)})

    def checkout_annotation(self,image_id,directory):
        self.request('POST',f'/api/images/{int(image_id)}/claim')
        bundle=self.request('GET',f'/api/images/{int(image_id)}/annotation-package')
        path=Path(directory)/bundle['image_filename']
        self.download(bundle['image']['asset_id'],path)
        import hashlib,json
        if hashlib.sha256(path.read_bytes()).hexdigest()!=bundle['sha256']:
            path.unlink();raise ValueError('Downloaded image checksum differs')
        path.with_suffix('.json').write_text(json.dumps(bundle['labelme'],ensure_ascii=False,indent=2),encoding='utf-8')
        return {'image_id':int(image_id),'expected_revision':bundle['image']['revision'],
                'image':path,'json':path.with_suffix('.json')}

    def save_labelme(self,image_id,path,expected_revision):
        import json
        labelme=json.loads(Path(path).read_text(encoding='utf-8-sig'))
        shapes=[{k:s[k] for k in ('label','shape_type','points')} for s in labelme['shapes']]
        return self.request('PUT',f'/api/images/{int(image_id)}/annotation',
                            json={'expected_revision':int(expected_revision),'shapes':shapes})

    def download(self,file_id,destination):
        destination=Path(destination)
        temporary=destination.with_suffix(destination.suffix+'.part')
        destination.parent.mkdir(parents=True,exist_ok=True)
        try:
            with self.http.stream('GET',f'/api/files/{int(file_id)}') as response:
                response.raise_for_status()
                with temporary.open('wb') as output:
                    for chunk in response.iter_bytes():output.write(chunk)
            temporary.replace(destination)
        finally:temporary.unlink(missing_ok=True)

    def events(self,job_id,after=0):
        url=self.base.replace('https://','wss://',1).replace('http://','ws://',1)
        with connect(f'{url}/api/jobs/{int(job_id)}/ws?after={int(after)}',
                     additional_headers={'Authorization':'Bearer '+self.token},max_size=2**22) as socket:
            import json
            for message in socket:yield json.loads(message)

    def close(self):
        try:
            if self.token:self.request('POST','/api/auth/logout')
        finally:self.token=None;self.http.close()
