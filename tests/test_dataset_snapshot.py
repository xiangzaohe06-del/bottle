import tempfile
import unittest
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PIL import Image
from backend.dataset_snapshot import freeze_dataset
from backend.training import validate_dataset


class SnapshotTests(unittest.TestCase):
    def test_frozen_data_survives_source_edit(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for index, split in enumerate(('train', 'val')):
                images, labels = root/'images'/split, root/'labels'/split
                images.mkdir(parents=True); labels.mkdir(parents=True)
                Image.new('RGB', (100, 80), (index*100, 20, 30)).save(images/'a.png')
                (labels/'a.txt').write_text('0 .5 .5 .2 .2\n')
            config = root/'data.yaml'
            config.write_text('path: .\ntrain: images/train\nval: images/val\nnames: [bottle]\n')
            data, _ = validate_dataset(config)
            frozen, counts, manifest = freeze_dataset(data, root/'snapshot', config)
            original = (root/'snapshot/labels/train/a.txt').read_text()
            (root/'labels/train/a.txt').write_text('0 .5 .5 .1 .1\n')
            (root/'images/train/a.png').unlink()
            self.assertEqual((root/'snapshot/labels/train/a.txt').read_text(), original)
            self.assertEqual(validate_dataset(root/'snapshot/data.yaml')[1], counts)
            self.assertEqual(Path(frozen['path']).resolve(), (root/'snapshot').resolve())
            self.assertTrue(manifest.is_file())

    def test_refuses_existing_snapshot(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(FileExistsError):
                freeze_dataset({'path':folder}, folder, Path(folder)/'data.yaml')
