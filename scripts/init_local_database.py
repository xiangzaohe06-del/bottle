"""Initialize/upgrade an offline local database using the submitted SQL script."""
import argparse
import sqlite3
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def initialize(path):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with closing(sqlite3.connect(path)) as connection, connection:
        version = connection.execute('PRAGMA user_version').fetchone()[0]
        if version > 2:
            raise ValueError('Database is newer than this application')
        connection.executescript((ROOT / 'database/sqlite/schema.sql').read_text(encoding='utf-8'))
        if connection.execute('PRAGMA foreign_key_check').fetchall():
            raise ValueError('Foreign key check failed')
        if connection.execute('PRAGMA integrity_check').fetchone()[0] != 'ok':
            raise ValueError('Database integrity check failed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--database', required=True, type=Path,
                        help='SQLite file; close the application before upgrading an existing file')
    args = parser.parse_args()
    initialize(args.database)
    print('Local schema version 2 ready (admin, roles, menus and associations included).')


if __name__ == '__main__':
    main()
