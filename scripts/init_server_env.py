"""Generate ignored Compose credentials, refusing to overwrite an existing file."""
from pathlib import Path
import secrets


if __name__=='__main__':
    path=Path(__file__).resolve().parents[1]/'.env'
    with path.open('x',encoding='utf-8') as f:
        f.write('POSTGRES_PASSWORD='+secrets.token_urlsafe(32)+'\n')
    print('Created ignored .env for Docker Compose; no credentials printed.')
