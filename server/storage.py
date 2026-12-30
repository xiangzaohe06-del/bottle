import hashlib
import math
import shutil
import uuid
from pathlib import Path
from fastapi import HTTPException
from sqlalchemy import select
from PIL import Image as PILImage
from .db import Asset


def safe_path(settings, relative):
    path = (settings.data / relative).resolve()
    if not path.is_relative_to(settings.data):
        raise ValueError('Invalid managed file path')
    return path


def persist_file(settings, session, source, suffix, media_type, actor):
    source = Path(source)
    with source.open('rb') as f:
        digest = hashlib.file_digest(f, 'sha256').hexdigest()
    existing = session.scalar(select(Asset).where(Asset.sha256 == digest))
    if existing:
        return existing
    relative = 'assets/' + digest + suffix
    target = safe_path(settings, relative)
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists():
        temp = target.with_name(uuid.uuid4().hex + '.part')
        shutil.copyfile(source, temp)
        temp.replace(target)
    asset = Asset(sha256=digest, path=relative, media_type=media_type,
                  size=source.stat().st_size, uploader_id=actor)
    session.add(asset); session.flush()
    return asset


def image_info(path):
    try:
        with PILImage.open(path) as image:
            if image.format not in {'JPEG', 'PNG', 'BMP', 'WEBP'} or image.width * image.height > 40_000_000:
                raise ValueError('Unsupported or oversized image')
            size, kind = image.size, image.format
            image.verify()
        return size, {'JPEG':('.jpg','image/jpeg'), 'PNG':('.png','image/png'),
                      'BMP':('.bmp','image/bmp'), 'WEBP':('.webp','image/webp')}[kind]
    except Exception as e:
        raise HTTPException(422, 'Invalid image') from e


def normalize_shapes(shapes, width, height):
    normalized, boxes = [], []
    for shape in shapes:
        points = shape.points
        if (shape.shape_type == 'rectangle' and len(points) != 2) or (shape.shape_type == 'polygon' and len(points) < 3):
            raise HTTPException(422, 'Invalid number of points')
        for point in points:
            if len(point) != 2 or not all(math.isfinite(x) for x in point) or not 0 <= point[0] <= width or not 0 <= point[1] <= height:
                raise HTTPException(422, 'Point outside image or non-finite')
        x1, x2 = min(p[0] for p in points), max(p[0] for p in points)
        y1, y2 = min(p[1] for p in points), max(p[1] for p in points)
        if x1 == x2 or y1 == y2:
            raise HTTPException(422, 'Empty box')
        normalized.append({'label':'bottle', 'shape_type':shape.shape_type,
                           'points':points, 'flags':{}, 'group_id':None})
        boxes.append([x1, y1, x2-x1, y2-y1])
    return normalized, boxes
