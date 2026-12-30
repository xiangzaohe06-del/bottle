from contextlib import contextmanager
from datetime import datetime, timezone
from sqlalchemy import (create_engine, event, Integer, String, Text, ForeignKey, JSON,
                        UniqueConstraint, Float, Boolean)
from sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column, sessionmaker


def now():
    return datetime.now(timezone.utc).isoformat()


class Base(DeclarativeBase):
    pass


class SchemaVersion(Base):
    __tablename__ = 'schema_version'
    id: Mapped[int] = mapped_column(primary_key=True)


class User(Base):
    __tablename__ = 'users'
    id: Mapped[int] = mapped_column(primary_key=True)
    username: Mapped[str] = mapped_column(String(80), unique=True)
    password_hash: Mapped[str] = mapped_column(Text)
    role: Mapped[str] = mapped_column(String(20), default='member')
    enabled: Mapped[bool] = mapped_column(Boolean, default=True)
    created: Mapped[str] = mapped_column(String(40), default=now)


class LoginSession(Base):
    __tablename__ = 'login_sessions'
    digest: Mapped[str] = mapped_column(String(64), primary_key=True)
    user_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    expires: Mapped[int] = mapped_column(Integer)


class Asset(Base):
    __tablename__ = 'assets'
    id: Mapped[int] = mapped_column(primary_key=True)
    sha256: Mapped[str] = mapped_column(String(64), unique=True)
    path: Mapped[str] = mapped_column(Text)
    media_type: Mapped[str] = mapped_column(String(100))
    size: Mapped[int] = mapped_column(Integer)
    uploader_id: Mapped[int] = mapped_column(ForeignKey('users.id'))


class Dataset(Base):
    __tablename__ = 'datasets'
    id: Mapped[int] = mapped_column(primary_key=True)
    name: Mapped[str] = mapped_column(String(120))
    description: Mapped[str] = mapped_column(Text, default='')
    uploader_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    created: Mapped[str] = mapped_column(String(40), default=now)


class Category(Base):
    __tablename__ = 'categories'
    id: Mapped[int] = mapped_column(primary_key=True, autoincrement=False)
    name: Mapped[str] = mapped_column(String(80),unique=True)


class Image(Base):
    __tablename__ = 'images'
    __table_args__ = (UniqueConstraint('dataset_id', 'asset_id'),)
    id: Mapped[int] = mapped_column(primary_key=True)
    dataset_id: Mapped[int] = mapped_column(ForeignKey('datasets.id'))
    asset_id: Mapped[int] = mapped_column(ForeignKey('assets.id'))
    uploader_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    filename: Mapped[str] = mapped_column(String(160))
    split: Mapped[str] = mapped_column(String(20))
    width: Mapped[int] = mapped_column(Integer)
    height: Mapped[int] = mapped_column(Integer)
    revision: Mapped[int] = mapped_column(Integer, default=0)
    claim_user: Mapped[int | None] = mapped_column(ForeignKey('users.id'), nullable=True)
    claim_expires: Mapped[int] = mapped_column(Integer, default=0)


class Annotation(Base):
    __tablename__ = 'annotations'
    __table_args__ = (UniqueConstraint('image_id', 'revision'),)
    id: Mapped[int] = mapped_column(primary_key=True)
    image_id: Mapped[int] = mapped_column(ForeignKey('images.id'))
    revision: Mapped[int] = mapped_column(Integer)
    annotator_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    labelme: Mapped[dict] = mapped_column(JSON)
    boxes: Mapped[list] = mapped_column(JSON)
    created: Mapped[str] = mapped_column(String(40), default=now)


class Model(Base):
    __tablename__ = 'models'
    id: Mapped[int] = mapped_column(primary_key=True)
    name: Mapped[str] = mapped_column(String(160))
    asset_id: Mapped[int] = mapped_column(ForeignKey('assets.id'))
    format: Mapped[str] = mapped_column(String(10))
    int8: Mapped[bool] = mapped_column(Boolean, default=False)
    parent_id: Mapped[int | None] = mapped_column(ForeignKey('models.id'), nullable=True)
    job_id: Mapped[int | None] = mapped_column(ForeignKey('jobs.id', use_alter=True,name='fk_models_job'), nullable=True)
    uploader_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    created: Mapped[str] = mapped_column(String(40), default=now)


class Job(Base):
    __tablename__ = 'jobs'
    id: Mapped[int] = mapped_column(primary_key=True)
    kind: Mapped[str] = mapped_column(String(30))
    owner_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    model_id: Mapped[int] = mapped_column(ForeignKey('models.id', use_alter=True,name='fk_jobs_model'))
    dataset_id: Mapped[int | None] = mapped_column(ForeignKey('datasets.id'), nullable=True)
    parameters: Mapped[dict] = mapped_column(JSON)
    snapshot: Mapped[dict] = mapped_column(JSON)
    status: Mapped[str] = mapped_column(String(20), default='queued', index=True)
    stop_requested: Mapped[bool] = mapped_column(Boolean, default=False)
    created: Mapped[str] = mapped_column(String(40), default=now)
    started: Mapped[str | None] = mapped_column(String(40), nullable=True)
    finished: Mapped[str | None] = mapped_column(String(40), nullable=True)
    exit_code: Mapped[int | None] = mapped_column(Integer, nullable=True)
    error: Mapped[str] = mapped_column(Text, default='')
    summary: Mapped[dict] = mapped_column(JSON, default=dict)


class JobEvent(Base):
    __tablename__ = 'job_events'
    id: Mapped[int] = mapped_column(primary_key=True)
    job_id: Mapped[int] = mapped_column(ForeignKey('jobs.id'), index=True)
    kind: Mapped[str] = mapped_column(String(50))
    payload: Mapped[dict] = mapped_column(JSON)
    created: Mapped[str] = mapped_column(String(40), default=now)


class Metric(Base):
    __tablename__ = 'metrics'
    __table_args__ = (UniqueConstraint('job_id', 'stage', 'epoch', 'batch'),)
    id: Mapped[int] = mapped_column(primary_key=True)
    job_id: Mapped[int] = mapped_column(ForeignKey('jobs.id'))
    stage: Mapped[str] = mapped_column(String(30))
    epoch: Mapped[int] = mapped_column(Integer)
    batch: Mapped[int] = mapped_column(Integer, default=0)
    values: Mapped[dict] = mapped_column(JSON)


class Frame(Base):
    __tablename__ = 'frames'
    __table_args__ = (UniqueConstraint('job_id', 'stage', 'frame_index'),)
    id: Mapped[int] = mapped_column(primary_key=True)
    job_id: Mapped[int] = mapped_column(ForeignKey('jobs.id'))
    stage: Mapped[str] = mapped_column(String(40))
    frame_index: Mapped[int] = mapped_column(Integer)
    file_id: Mapped[int] = mapped_column(ForeignKey('assets.id'))
    width: Mapped[int] = mapped_column(Integer)
    height: Mapped[int] = mapped_column(Integer)
    inference_ms: Mapped[float] = mapped_column(Float)
    end_to_end_ms: Mapped[float] = mapped_column(Float)


class Detection(Base):
    __tablename__ = 'detections'
    id: Mapped[int] = mapped_column(primary_key=True)
    frame_id: Mapped[int] = mapped_column(ForeignKey('frames.id'), index=True)
    label: Mapped[str] = mapped_column(String(30))
    confidence: Mapped[float] = mapped_column(Float)
    xyxy: Mapped[list] = mapped_column(JSON)


class QuantizationReport(Base):
    __tablename__ = 'quantization_reports'
    id: Mapped[int] = mapped_column(primary_key=True)
    job_id: Mapped[int] = mapped_column(ForeignKey('jobs.id'), unique=True)
    report: Mapped[dict] = mapped_column(JSON)


class Audit(Base):
    __tablename__ = 'audit'
    id: Mapped[int] = mapped_column(primary_key=True)
    actor_id: Mapped[int] = mapped_column(ForeignKey('users.id'))
    action: Mapped[str] = mapped_column(String(50))
    entity_id: Mapped[int] = mapped_column(Integer)
    created: Mapped[str] = mapped_column(String(40), default=now)


class Database:
    def __init__(self, url):
        self.engine = create_engine(url, pool_pre_ping=True)
        if self.engine.dialect.name == 'sqlite':
            @event.listens_for(self.engine, 'connect')
            def configure(connection, _):
                connection.execute('PRAGMA foreign_keys=ON')
                connection.execute('PRAGMA journal_mode=WAL')
                connection.execute('PRAGMA busy_timeout=10000')
        Base.metadata.create_all(self.engine)
        self.factory = sessionmaker(self.engine, expire_on_commit=False)
        with self.session() as s:
            versions = s.query(SchemaVersion).all()
            if versions and [v.id for v in versions] != [1]:
                raise RuntimeError('Unsupported server database version')
            if not versions:
                s.add(SchemaVersion(id=1))
            if s.get(Category,0) is None:s.add(Category(id=0,name='bottle'))

    @contextmanager
    def session(self):
        with self.factory.begin() as s:
            yield s
