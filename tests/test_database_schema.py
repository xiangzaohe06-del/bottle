"""Verify the delivered SQL can bootstrap and preserve a version-1 database."""
import sqlite3
import sys
import tempfile
import unittest
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.init_local_database import initialize


class SchemaTests(unittest.TestCase):
    def test_bootstrap_idempotency_and_relations(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'local.sqlite'
            initialize(path)
            initialize(path)
            with closing(sqlite3.connect(path)) as db, db:
                self.assertEqual(db.execute('PRAGMA user_version').fetchone()[0], 2)
                self.assertEqual(db.execute('SELECT count(*) FROM roles').fetchone()[0], 2)
                self.assertEqual(db.execute('SELECT count(*) FROM menus').fetchone()[0], 10)
                self.assertEqual(db.execute('SELECT count(*) FROM role_menus').fetchone()[0], 19)
                self.assertEqual(db.execute("SELECT count(*) FROM users WHERE name='admin'").fetchone()[0], 1)
                self.assertEqual(db.execute('PRAGMA foreign_key_check').fetchall(), [])
                db.execute('PRAGMA foreign_keys=ON')
                with self.assertRaises(sqlite3.IntegrityError):
                    db.execute('INSERT INTO user_roles(user_id,role_id) VALUES(-1,-1)')

    def test_upgrade_keeps_existing_user_and_dataset(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'old.sqlite'
            script = (ROOT / 'database/sqlite/schema.sql').read_text(encoding='utf-8')
            old_schema = script.split('CREATE TABLE IF NOT EXISTS roles', 1)[0]
            with closing(sqlite3.connect(path)) as db, db:
                db.executescript(old_schema + "\nPRAGMA user_version=1; COMMIT;")
                db.execute("INSERT INTO users(id,name) VALUES(42,'existing')")
                db.execute("INSERT INTO datasets(id,name,source_root,uploader_id) VALUES(7,'original','sample',42)")
            initialize(path)
            with closing(sqlite3.connect(path)) as db, db:
                self.assertEqual(db.execute('SELECT name,uploader_id FROM datasets WHERE id=7').fetchone(), ('original', 42))
                self.assertEqual(db.execute('SELECT r.code FROM user_roles ur JOIN roles r ON ur.role_id=r.id WHERE ur.user_id=42').fetchone()[0], 'member')
                self.assertEqual(db.execute('PRAGMA foreign_key_check').fetchall(), [])

    def test_newer_schema_is_not_downgraded(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'newer.sqlite'
            with closing(sqlite3.connect(path)) as db, db:
                db.execute('PRAGMA user_version=99')
            with self.assertRaises(ValueError):
                initialize(path)
            with closing(sqlite3.connect(path)) as db, db:
                self.assertEqual(db.execute('PRAGMA user_version').fetchone()[0], 99)

    def test_complete_er_matches_every_table_and_foreign_key(self):
        with closing(sqlite3.connect(':memory:')) as db, db:
            db.executescript((ROOT / 'database/sqlite/schema.sql').read_text(encoding='utf-8'))
            diagram = (ROOT / 'database/LOCAL_ER.mmd').read_text(encoding='utf-8')
            tables = [row[0] for row in db.execute("SELECT name FROM sqlite_master WHERE type='table'")]
            foreign_count = 0
            for table in tables:
                self.assertIn(f'    {table} {{', diagram)
                for column in db.execute(f'PRAGMA table_info("{table}")'):
                    self.assertIn(f' {column[1]}', diagram)
                for relation in db.execute(f'PRAGMA foreign_key_list("{table}")'):
                    self.assertIn(f'{table} : "{relation[3]}"', diagram)
                    foreign_count += 1
            self.assertEqual(diagram.count('--') + diagram.count('..'), foreign_count)


if __name__ == '__main__':
    unittest.main()
