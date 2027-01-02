from django.core.management.base import BaseCommand,CommandError
from pfme_accounts.admission_sync import sync_once
class Command(BaseCommand):
    help='Root-only export of active account IDs to the native read-only admission policy.'
    def handle(self,*args,**options):
        try:
            changed=sync_once()
        except (OSError,ValueError,KeyError,TypeError,RuntimeError) as error:
            raise CommandError(str(error)) from error
        self.stdout.write('Native admission synchronized.' if changed else 'Admission unchanged.')
