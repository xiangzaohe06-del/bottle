from dataclasses import dataclass
from pathlib import Path
import os
import sys


@dataclass
class Settings:
    data: Path
    database_url: str = ''
    python: str = sys.executable
    upload_limit: int = 200 * 1024 * 1024
    session_seconds: int = 8 * 3600
    claim_seconds: int = 15 * 60
    worker_enabled: bool = True
    device: str = 'cpu'

    def __post_init__(self):
        self.data = Path(self.data).resolve()
        self.data.mkdir(parents=True, exist_ok=True)
        if not self.database_url:
            self.database_url = 'sqlite:///' + (self.data / 'server.sqlite').as_posix()

    @classmethod
    def env(cls):
        return cls(Path(os.getenv('BOTTLE_SERVER_DATA', 'server_storage')),
                   os.getenv('BOTTLE_DATABASE_URL', ''), os.getenv('BOTTLE_WORKER_PYTHON', sys.executable),
                   device=os.getenv('BOTTLE_DEVICE', 'cpu'))
