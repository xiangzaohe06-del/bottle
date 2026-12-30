import hashlib
import json
import time
from fastapi import HTTPException
from sqlalchemy import select, update, or_
from .db import Dataset, Image, Annotation, Asset, Model, Job, Audit, now


def require(session, cls, identifier):
    value = session.get(cls, identifier)
    if not value:
        raise HTTPException(404, 'Record not found')
    return value


def claim_image(session, image_id, actor, seconds):
    require(session, Image, image_id)
    expiry = int(time.time())
    result = session.execute(update(Image).where(Image.id == image_id,
        or_(Image.claim_user.is_(None), Image.claim_user == actor,
            Image.claim_expires <= expiry)).values(claim_user=actor, claim_expires=expiry+seconds))
    if result.rowcount != 1:
        raise HTTPException(409, 'Image claimed by another annotator')
    session.flush()
    image = session.get(Image, image_id, populate_existing=True)
    return {'image_id':image.id,'revision':image.revision,'claim_expires':image.claim_expires}


def save_annotation(session, image_id, actor, expected_revision, labelme, boxes):
    result = session.execute(update(Image).where(Image.id == image_id,
        Image.revision == expected_revision, Image.claim_user == actor,
        Image.claim_expires > int(time.time())).values(revision=expected_revision+1,
                                                      claim_user=None, claim_expires=0))
    if result.rowcount != 1:
        raise HTTPException(409, 'Revision conflict or claim expired; reload and claim again')
    revision = Annotation(image_id=image_id, revision=expected_revision+1,
                          annotator_id=actor, labelme=labelme, boxes=boxes)
    session.add(revision)
    session.add(Audit(actor_id=actor, action='annotation_saved', entity_id=image_id))
    return expected_revision+1


def image_snapshot(session, image):
    asset = require(session, Asset, image.asset_id)
    annotation = session.scalar(select(Annotation).where(Annotation.image_id == image.id,
                                                        Annotation.revision == image.revision))
    return {'image_id':image.id,'asset_id':asset.id,'sha256':asset.sha256,'filename':image.filename,
            'width':image.width,'height':image.height,'split':image.split,'revision':image.revision,
            'annotator_id':annotation.annotator_id if annotation else None,
            'boxes':annotation.boxes if annotation else None}


def submit_job(session, request, actor, settings):
    model = require(session, Model, request.model_id)
    if request.device not in {'cpu', settings.device}:
        raise HTTPException(422, 'Device not enabled by server')
    if request.kind == 'training' and model.format != 'pt':
        raise HTTPException(422, 'Training requires PT weights')
    if request.kind == 'int8_inference' and not model.int8:
        raise HTTPException(422, 'Select a verified INT8 model')
    images = []
    if request.dataset_id:
        require(session, Dataset, request.dataset_id)
        images = session.scalars(select(Image).where(Image.dataset_id == request.dataset_id).order_by(Image.id)).all()
    if request.kind in {'training','quantization'}:
        if not request.dataset_id:
            raise HTTPException(422, 'Dataset required')
        images = [im for im in images if im.split in {'train','val'}]
        if len(images) > 5000:
            raise HTTPException(422, 'First server version supports at most 5000 training images')
        snapshot_images = [image_snapshot(session, im) for im in images]
        hashes = [im['sha256'] for im in snapshot_images]
        if len(hashes) != len(set(hashes)):
            raise HTTPException(422, 'Duplicate image content or train/val leakage')
        for split in ('train','val'):
            subset = [im for im in snapshot_images if im['split'] == split]
            if not subset or any(im['boxes'] is None for im in subset) or not any(im['boxes'] for im in subset):
                raise HTTPException(422, 'Both train/val need saved annotations and bottle boxes')
    else:
        snapshot_images = []
    if request.image_ids:
        if len(set(request.image_ids)) != len(request.image_ids):
            raise HTTPException(422, 'Duplicate image ids')
        sources = [require(session, Image, i) for i in request.image_ids]
    else:
        sources = [im for im in images if im.split == 'val'][:request.max_frames]
    if request.kind != 'training' and not sources:
        raise HTTPException(422, 'Select inference images or a dataset with val images')
    source_images = [image_snapshot(session, im) for im in sources[:request.max_frames]]
    snapshot = {'dataset_id':request.dataset_id,'images':snapshot_images,'sources':source_images}
    snapshot['sha256'] = hashlib.sha256(json.dumps(snapshot,sort_keys=True).encode()).hexdigest()
    job = Job(kind=request.kind,owner_id=actor,model_id=model.id,dataset_id=request.dataset_id,
              parameters=request.model_dump(),snapshot=snapshot,status='queued')
    session.add(job);session.flush()
    session.add(Audit(actor_id=actor,action='job_submitted',entity_id=job.id))
    return job


def stop_job(session, identifier, actor):
    job = require(session, Job, identifier)
    if actor.role != 'admin' and job.owner_id != actor.id:
        raise HTTPException(403, 'Only the job owner or administrator may stop it')
    session.execute(update(Job).where(Job.id==identifier,Job.status=='queued').values(
        status='stopped',finished=now(),stop_requested=True))
    session.execute(update(Job).where(Job.id==identifier,Job.status=='running').values(stop_requested=True))
    session.refresh(job)
    session.add(Audit(actor_id=actor.id,action='job_stop_requested',entity_id=job.id))
    return job
