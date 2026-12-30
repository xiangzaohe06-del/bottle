from typing import Literal
from pydantic import BaseModel, Field, ConfigDict, field_validator


class Contract(BaseModel):
    model_config = ConfigDict(extra='forbid')


class Login(Contract):
    username: str = Field(min_length=1, max_length=80)
    password: str = Field(min_length=1, max_length=256)


class NewUser(Login):
    password: str = Field(min_length=12, max_length=256)
    role: Literal['admin', 'member'] = 'member'


class NewDataset(Contract):
    name: str = Field(min_length=1, max_length=120)
    description: str = Field(default='', max_length=4000)


class Shape(Contract):
    label: Literal['bottle']
    shape_type: Literal['rectangle', 'polygon'] = 'rectangle'
    points: list[list[float]] = Field(min_length=2, max_length=500)


class SaveAnnotation(Contract):
    expected_revision: int = Field(ge=0)
    shapes: list[Shape] = Field(max_length=1000)


class NewJob(Contract):
    kind: Literal['training', 'inference', 'quantization', 'int8_inference']
    model_id: int = Field(gt=0)
    dataset_id: int | None = Field(default=None, gt=0)
    image_ids: list[int] = Field(default_factory=list, max_length=300)
    epochs: int = Field(default=1, ge=1, le=500)
    batch: int = Field(default=2, ge=1, le=64)
    imgsz: int = Field(default=160, ge=32, le=2048)
    device: str = Field(default='cpu', max_length=10)
    confidence: float = Field(default=.25, gt=0, le=1)
    iou: float = Field(default=.45, gt=0, le=1)
    max_frames: int = Field(default=300, ge=1, le=300)
    samples: int = Field(default=32, ge=1, le=1000)
    preset: Literal['bottle-transfer', 'standard'] = 'bottle-transfer'

    @field_validator('imgsz')
    @classmethod
    def multiple(cls, value):
        if value % 32:
            raise ValueError('imgsz must be divisible by 32')
        return value
