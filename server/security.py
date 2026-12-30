import hashlib
import hmac
import secrets
import time
from fastapi import HTTPException
from sqlalchemy import select
from .db import User, LoginSession


def password_hash(value):
    salt = secrets.token_bytes(16)
    result = hashlib.scrypt(value.encode(), salt=salt, n=16384, r=8, p=1)
    return salt.hex() + ':' + result.hex()


def verify_password(value, encoded):
    salt, expected = encoded.split(':')
    actual = hashlib.scrypt(value.encode(), salt=bytes.fromhex(salt), n=16384, r=8, p=1)
    return hmac.compare_digest(actual.hex(), expected)


def token_digest(value):
    return hashlib.sha256(value.encode()).hexdigest()


def authenticate(db, authorization):
    if not authorization or not authorization.startswith('Bearer '):
        raise HTTPException(401, 'Authentication required')
    with db.session() as s:
        session = s.get(LoginSession, token_digest(authorization[7:]))
        if not session or session.expires <= int(time.time()):
            raise HTTPException(401, 'Session expired or invalid')
        user = s.get(User, session.user_id)
        if not user or not user.enabled:
            raise HTTPException(401, 'Account unavailable')
        return user


def create_user(db, username, password, role):
    if role not in {'admin', 'member'} or not 1 <= len(username.strip()) <= 80 or not 12 <= len(password) <= 256:
        raise ValueError('Username 1-80 characters; password 12-256 characters; role admin/member')
    with db.session() as s:
        if s.scalar(select(User).where(User.username == username.strip())):
            raise HTTPException(409, 'Username already exists')
        user = User(username=username.strip(), password_hash=password_hash(password), role=role)
        s.add(user); s.flush()
        return user
