"""Private Qt test fixture. Startup secrets arrive over stdin, never argv or stdout."""
import json
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import uvicorn
from server.app import create_app
from server.config import Settings
from server.security import create_user


if __name__=='__main__':
    configuration=json.loads(sys.stdin.readline())
    app=create_app(Settings(Path(configuration['data']),worker_enabled=configuration.get('worker',False)))
    for username,role in [('admin','admin'),('member','member')]:
        create_user(app.state.db,username,configuration['credential'],role)
    uvicorn.run(app,host='127.0.0.1',port=int(configuration['port']),log_level='warning',access_log=False)
