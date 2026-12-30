"""Create users on the server console; never accept passwords as command arguments."""
import argparse
import getpass
from .config import Settings
from .db import Database
from .security import create_user


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--username',required=True)
    parser.add_argument('--role',choices=['admin','member'],default='admin')
    args=parser.parse_args()
    password=getpass.getpass('Password (12+ characters): ')
    if password!=getpass.getpass('Confirm password: '):raise SystemExit('Passwords differ')
    db=Database(Settings.env().database_url)
    try:
        user=create_user(db,args.username,password,args.role)
        print(f'Created {user.role} user: {user.username}')
    finally:db.engine.dispose()


if __name__=='__main__':main()
