"""Export active Django accounts to the root-owned native admission file."""
import json
import os
import stat
from pathlib import Path

from django.conf import settings

from .models import AccountProfile

MAX_ACTIVE_ACCOUNTS = 32


def sync_once():
    if not hasattr(os, 'geteuid') or os.geteuid() != 0:
        raise RuntimeError('Admission sync requires the root backend-group helper')
    path = Path(settings.PFME_ADMISSION_FILE)
    state = path.stat()
    if not stat.S_ISREG(state.st_mode) or state.st_uid != 0 or state.st_nlink != 1 or state.st_mode & 0o022:
        raise RuntimeError('Unexpected admission file permissions')
    raw = path.read_text()
    if len(raw) > 8192:
        raise RuntimeError('Admission file too large')
    previous = json.loads(raw)
    if previous.get('version') != 1 or not isinstance(previous.get('revision'), int) or previous['revision'] < 1:
        raise RuntimeError('Unexpected admission format')
    users = [{'login': profile.login, 'principal': profile.principal} for profile in
             AccountProfile.objects.filter(user__is_active=True).order_by('user_id')]
    if len(users) > MAX_ACTIVE_ACCOUNTS:
        raise RuntimeError('Too many active accounts for native admission')
    known = {entry['login'] for entry in users}
    admins = previous.get('admins', [])
    if not isinstance(admins, list) or any(not isinstance(login, str) for login in admins):
        raise RuntimeError('Unexpected admin grants')
    admins = [login for login in admins if login in known]
    if previous['users'] == users and previous.get('admins', []) == admins:
        return False
    updated = {'version': 1, 'revision': previous['revision'] + 1, 'users': users, 'admins': admins}
    encoded = json.dumps(updated, separators=(',', ':'))
    if len(encoded) > 8192:
        raise RuntimeError('Admission file would exceed native limit')
    temporary = path.with_name('admission.new')
    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o640)
    try:
        with os.fdopen(fd, 'w') as stream:
            stream.write(encoded)
            stream.flush()
            os.fsync(stream.fileno())
        temporary.replace(path)
    finally:
        if temporary.exists():
            temporary.unlink()
    return True
