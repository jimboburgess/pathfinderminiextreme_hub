"""Narrow root-sidecar updater; no public socket and no game-state access."""
import os
import time

os.environ.setdefault('DJANGO_SETTINGS_MODULE', 'pfme_accounts.settings')
import django
django.setup()

from .admission_sync import sync_once


def main():
    while True:
        try:
            if sync_once():
                print('Native admission synchronized.', flush=True)
        except Exception:
            # No policy, account, or request details in logs.
            print('Admission sync failed; retrying.', flush=True)
        time.sleep(2)


if __name__ == '__main__':
    main()
