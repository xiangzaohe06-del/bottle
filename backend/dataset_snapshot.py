"""Freeze validated YOLO data for one task, with a small file-based Qt manifest."""
import json
import shutil
from pathlib import Path
import yaml


def freeze_dataset(data, output, source_config):
    from backend.labels import label_path
    base, output = Path(data['path']), Path(output).resolve()
    output.mkdir(parents=True, exist_ok=False)
    images = []
    for split in ('train', 'val'):
        source = (base / data[split]).resolve()
        for image in sorted(source.iterdir()):
            if image.suffix.lower() not in {'.jpg', '.jpeg', '.png', '.bmp'}:
                continue
            target = output / 'images' / split / image.name
            label = output / 'labels' / split / (image.stem + '.txt')
            target.parent.mkdir(parents=True, exist_ok=True)
            label.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(image, target)
            shutil.copyfile(label_path(image), label)
            annotation = image.with_suffix('.json')
            if annotation.exists():
                shutil.copyfile(annotation, target.with_suffix('.json'))
            images.append({'path': str(target), 'original_path': str(image.resolve()), 'split': split})
    config = output / 'data.yaml'
    config.write_text(yaml.safe_dump({'path': str(output), 'train': 'images/train',
                                    'val': 'images/val', 'names': {0: 'bottle'}}), encoding='utf-8')
    # Revalidate frozen bytes so a source edit during copying cannot silently bypass checks.
    from backend.training import validate_dataset
    frozen, counts = validate_dataset(config)
    manifest = output / 'manifest.json'
    manifest.write_text(json.dumps({'root': str(Path(source_config).resolve().parent),
                         'name': Path(source_config).parent.name,
                         'images': images}, ensure_ascii=False, indent=2), encoding='utf-8')
    return frozen, counts, manifest
