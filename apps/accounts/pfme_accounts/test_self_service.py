import json
import secrets
import tempfile
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from django.contrib.auth.models import User
from django.core.cache import cache
from django.test import Client, TestCase, override_settings

from .admission_sync import sync_once
from .models import AccountProfile, BlockedNetwork, RegistrationGate


class SelfServiceTests(TestCase):
    def setUp(self):
        cache.clear()
        self.password = secrets.token_urlsafe(24)
        self.client = Client(HTTP_HOST='game.noburdenmusics.com', HTTP_CF_CONNECTING_IP='203.0.113.7')

    def signup(self, username, **kwargs):
        return self.client.post('/accounts/create/', {
            'username': username, 'password1': self.password, 'password2': self.password,
        }, secure=True, **kwargs)

    def test_landing_and_signup_then_login(self):
        self.assertContains(self.client.get('/', secure=True), '/accounts/create/')
        self.assertEqual(self.signup('alice').status_code, 302)
        user = User.objects.get(username='alice')
        self.assertTrue(user.is_active)
        self.assertEqual(user.accountprofile.registration_source, 'self')
        self.assertEqual(len(user.accountprofile.signup_network), 64)
        self.assertFalse(user.is_staff or user.is_superuser)
        self.assertTrue(self.client.login(username='alice', password=self.password))
        self.assertEqual(self.client.get('/', secure=True)['Location'], '/play')

    def test_network_limits_and_missing_edge_address(self):
        self.assertEqual(self.signup('alice').status_code, 302)
        self.assertEqual(self.signup('bravo').status_code, 302)
        self.assertEqual(self.signup('charlie').status_code, 400)
        self.assertEqual(self.signup('delta', HTTP_CF_CONNECTING_IP='203.0.113.8').status_code, 302)
        self.assertEqual(self.signup('echo', HTTP_CF_CONNECTING_IP='198.51.100.2').status_code, 302)
        self.assertEqual(self.signup('foxtrot', HTTP_CF_CONNECTING_IP='invalid').status_code, 503)

    def test_signup_validation_gate_and_approval(self):
        self.assertEqual(self.client.post('/accounts/create/', {
            'username': 'alice', 'password1': '123456789012', 'password2': '123456789012',
        }, secure=True).status_code, 400)
        gate = RegistrationGate.objects.create(approval_required=True)
        self.assertEqual(self.signup('alice').status_code, 302)
        user = User.objects.get(username='alice')
        self.assertFalse(user.is_active)
        self.assertEqual(user.accountprofile.review_status, 'pending')
        gate.open = False
        gate.save()
        self.assertEqual(self.signup('bravo').status_code, 400)

    def test_csrf_and_signup_network_block(self):
        checked = Client(enforce_csrf_checks=True, HTTP_HOST='game.noburdenmusics.com',
                         HTTP_CF_CONNECTING_IP='203.0.113.7')
        self.assertEqual(checked.post('/accounts/create/', {}, secure=True).status_code, 403)
        self.signup('alice')
        key = User.objects.get(username='alice').accountprofile.signup_network
        from django.utils import timezone
        from datetime import timedelta
        BlockedNetwork.objects.create(network=key, until=timezone.now() + timedelta(days=7))
        self.assertEqual(self.signup('bravo').status_code, 400)

    def test_active_capacity_creates_pending_account(self):
        for i in range(32):
            user = User.objects.create_user(f'old{i}', password=self.password)
            AccountProfile.objects.create(user=user)
        self.assertEqual(self.signup('alice').status_code, 302)
        self.assertFalse(User.objects.get(username='alice').is_active)


class AccountOperatorTests(TestCase):
    def setUp(self):
        cache.clear()
        self.directory = tempfile.TemporaryDirectory(prefix='pfme-account-operator-')
        self.addCleanup(self.directory.cleanup)
        self.policy = Path(self.directory.name) / 'admission.json'
        self.override = override_settings(PFME_ADMISSION_FILE=str(self.policy))
        self.override.enable()
        self.addCleanup(self.override.disable)
        self.password = secrets.token_urlsafe(24)
        self.host = User.objects.create_user('jimbo', password=self.password)
        self.host_profile = AccountProfile.objects.create(user=self.host)
        self.other = User.objects.create_user('friend', password=self.password)
        self.other_profile = AccountProfile.objects.create(user=self.other, registration_source='self',
                                                            signup_network='a' * 64)
        self.policy.write_text(json.dumps({'version': 1, 'revision': 1,
            'users': [{'login': p.login, 'principal': p.principal}
                      for p in (self.host_profile, self.other_profile)],
            'admins': [self.host_profile.login]}))
        self.client = Client(HTTP_HOST='game.noburdenmusics.com')

    def test_only_admitted_admin_can_manage(self):
        self.assertEqual(self.client.get('/accounts/manage/', secure=True).status_code, 302)
        self.client.login(username='friend', password=self.password)
        self.assertEqual(self.client.get('/accounts/manage/', secure=True).status_code, 403)
        self.client.logout()
        self.client.login(username='jimbo', password=self.password)
        self.assertContains(self.client.get('/accounts/manage/', secure=True), 'Manage accounts')

    def test_pause_approve_disable_block_and_revocation(self):
        self.client.login(username='jimbo', password=self.password)
        other_client = Client(HTTP_HOST='game.noburdenmusics.com')
        other_client.login(username='friend', password=self.password)
        self.assertEqual(self.client.post('/accounts/manage/', {'action': 'pause'}, secure=True).status_code, 302)
        self.assertFalse(RegistrationGate.objects.get(pk=1).open)
        self.assertEqual(self.client.post('/accounts/manage/', {'action': 'disable', 'user_id': self.other.pk},
                                          secure=True).status_code, 302)
        self.other.refresh_from_db()
        self.assertFalse(self.other.is_active)
        self.assertEqual(other_client.get('/accounts/presence/', secure=True).status_code, 401)
        self.assertEqual(self.client.post('/accounts/manage/', {'action': 'enable', 'user_id': self.other.pk},
                                          secure=True).status_code, 302)
        self.assertTrue(User.objects.get(pk=self.other.pk).is_active)
        self.assertEqual(self.client.post('/accounts/manage/', {'action': 'block_network', 'user_id': self.other.pk},
                                          secure=True).status_code, 302)
        self.assertTrue(BlockedNetwork.objects.filter(network='a' * 64).exists())
        self.assertEqual(self.client.post('/accounts/manage/', {'action': 'disable', 'user_id': self.host.pk},
                                          secure=True).status_code, 400)
        self.assertEqual(self.client.post('/accounts/manage/', {'action': 'disable'}, secure=True).status_code, 400)

    def test_sync_preserves_admin_grant_and_removes_disabled_user(self):
        self.other.is_active = False
        self.other.save(update_fields=['is_active'])
        self.policy.chmod(0o640)
        safe_stat = SimpleNamespace(st_mode=0o100640, st_uid=0, st_nlink=1)
        original_stat = Path.stat
        with patch('pfme_accounts.admission_sync.os.geteuid', return_value=0, create=True), \
             patch('pfme_accounts.admission_sync.os.O_NOFOLLOW', 0, create=True), \
             patch('pfme_accounts.admission_sync.Path.stat',
                   lambda path, **kwargs: safe_stat if path == self.policy else original_stat(path, **kwargs)):
            self.assertTrue(sync_once())
        result = json.loads(self.policy.read_text())
        self.assertEqual(result['admins'], [self.host_profile.login])
        self.assertEqual(result['users'], [{'login': self.host_profile.login,
                                            'principal': self.host_profile.principal}])
        self.assertEqual(result['revision'], 2)
