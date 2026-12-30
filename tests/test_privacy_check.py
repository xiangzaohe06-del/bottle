import sys
from pathlib import Path
import unittest
import io
import tempfile
from contextlib import redirect_stdout
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from privacy_check import findings
import privacy_check


class PrivacyTests(unittest.TestCase):
    def test_working_tree_scan_accepts_unstaged_moves(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'docs').mkdir()
            (root/'docs'/'guide.md').write_text('Project guide',encoding='utf-8')
            output=io.StringIO()
            with patch.object(privacy_check,'ROOT',root), patch.object(privacy_check,'git',return_value=b'guide.md\0docs/guide.md\0'), patch.object(sys,'argv',['privacy_check.py']), redirect_stdout(output):
                self.assertEqual(privacy_check.main(),0)
            self.assertIn('Checked 1 files; 0 findings.',output.getvalue())

    def test_staged_scan_checks_blob_when_working_path_is_gone(self):
        with tempfile.TemporaryDirectory() as folder:
            output=io.StringIO()
            with patch.object(privacy_check,'ROOT',Path(folder)), patch.object(privacy_check,'git',side_effect=[b'guide.md\0',b'Project guide']), patch.object(sys,'argv',['privacy_check.py','--staged']), redirect_stdout(output):
                self.assertEqual(privacy_check.main(),0)
            self.assertIn('Checked 1 files; 0 findings.',output.getvalue())

    def test_literal_secrets_and_private_paths(self):
        value='synthetic-test-value';key='api_key';scheme='postgresql+psycopg'
        cases=[f'password = "{value}"',
               f'POSTGRES_PASSWORD = "{value}"',
               '{"'+key+'": "'+value+'"}',
               '"sk-'+'a'*40+'"',
               f'x="{scheme}://demo:{value}@db/test"',
               'x="C:/Us'+'ers/example/project"',
               'x="/ho'+'me/example/project"']
        for text in cases:
            with self.subTest(case=cases.index(text)):
                self.assertTrue(list(findings('example.py',text.encode())))

    def test_api_routes_and_generated_credentials_not_false_positives(self):
        cases=['@app.get("/api/users/{id}")',
               'password = getpass.getpass("Password: ")',
               'f.write("POSTGRES_PASSWORD=" + secrets.token_urlsafe(32))',
               'url: postgresql+psycopg://bottle:${POSTGRES_PASSWORD}@db/test']
        for text in cases:
            self.assertEqual(list(findings('example.py',text.encode())),[])

    def test_private_databases_are_blocked_even_if_force_staged(self):
        for path in ['server_storage/assets/a.txt','storage/bottle_lab.sqlite','private.db','private.sqlite-wal']:
            self.assertTrue(list(findings(path,b'test')))

    def test_reports_and_local_model_metadata_are_blocked(self):
        for path in ['report.docx','report.pdf','~$report.docx',
                     'docs/reports/notes.txt','models/metadata.yaml',
                     '.github/modernize/runtime.json']:
            with self.subTest(path=path):
                self.assertTrue(list(findings(path,b'test')))
