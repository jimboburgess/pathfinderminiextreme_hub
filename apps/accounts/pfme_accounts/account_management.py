"""Small account console authorized by the existing native admin grant."""
import json
from collections import Counter
from datetime import timedelta
from pathlib import Path

from django.conf import settings
from django.contrib.auth.decorators import login_required
from django.contrib.auth.models import User
from django.contrib.sessions.models import Session
from django.db import transaction
from django.db.models import F
from django.http import HttpResponseBadRequest, HttpResponseForbidden
from django.shortcuts import redirect, render
from django.utils import timezone
from django.views.decorators.http import require_http_methods

from .models import AccountProfile, BlockedNetwork, RegistrationGate
from .public_registration import MAX_ACTIVE_ACCOUNTS


def is_account_operator(user):
    if not user.is_authenticated or not user.is_active:
        return False
    try:
        profile = AccountProfile.objects.get(user=user)
        raw = Path(settings.PFME_ADMISSION_FILE).read_text()
        if len(raw) > 32768:
            return False
        policy = json.loads(raw)
        return profile.login in policy.get('admins', []) and any(
            entry.get('login') == profile.login and entry.get('principal') == profile.principal
            for entry in policy['users'])
    except (AccountProfile.DoesNotExist, OSError, ValueError, KeyError, TypeError, AttributeError):
        return False


def revoke_sessions(user_id):
    for session in Session.objects.iterator(chunk_size=100):
        if session.get_decoded().get('_auth_user_id') == str(user_id):
            session.delete()


@login_required
@require_http_methods(['GET', 'POST'])
def manage_accounts(request):
    if not is_account_operator(request.user):
        return HttpResponseForbidden('Account management requires a server admin grant.')

    if request.method == 'POST':
        action = request.POST.get('action', '')
        if action in ('pause', 'open', 'require_approval', 'automatic_approval'):
            gate, _ = RegistrationGate.objects.get_or_create(pk=1)
            if action in ('pause', 'open'):
                gate.open = action == 'open'
                gate.save(update_fields=['open'])
            else:
                gate.approval_required = action == 'require_approval'
                gate.save(update_fields=['approval_required'])
        elif action in ('enable', 'disable', 'block_network', 'unblock_network'):
            try:
                target = User.objects.select_related('accountprofile').get(pk=int(request.POST.get('user_id', '')))
            except (TypeError, ValueError, User.DoesNotExist):
                return HttpResponseBadRequest('Unknown account.')
            if action in ('enable', 'disable'):
                if target.pk == request.user.pk:
                    return HttpResponseBadRequest('You cannot change your own access here.')
                with transaction.atomic():
                    gate, _ = RegistrationGate.objects.get_or_create(pk=1)
                    RegistrationGate.objects.filter(pk=gate.pk).update(open=F('open'))
                    if action == 'enable' and User.objects.filter(is_active=True).count() >= MAX_ACTIVE_ACCOUNTS:
                        return HttpResponseBadRequest('The 32 active-account limit has been reached.')
                    target.is_active = action == 'enable'
                    target.save(update_fields=['is_active'])
                    profile = target.accountprofile
                    profile.review_status = 'active' if target.is_active else 'disabled'
                    profile.save(update_fields=['review_status'])
                if not target.is_active:
                    revoke_sessions(target.pk)
            else:
                network = target.accountprofile.signup_network
                if not network:
                    return HttpResponseBadRequest('No signup network is recorded for this account.')
                if action == 'block_network':
                    BlockedNetwork.objects.update_or_create(network=network,
                        defaults={'until': timezone.now() + timedelta(days=7)})
                else:
                    BlockedNetwork.objects.filter(network=network).delete()
        else:
            return HttpResponseBadRequest('Unknown action.')
        return redirect('/accounts/manage/')

    gate = RegistrationGate.objects.filter(pk=1).first() or RegistrationGate()
    users = list(User.objects.select_related('accountprofile').order_by('-date_joined')[:256])
    networks = Counter(u.accountprofile.signup_network for u in users if u.accountprofile.signup_network)
    blocks = {b.network for b in BlockedNetwork.objects.filter(until__gt=timezone.now())}
    rows = [{'user': u, 'source': u.accountprofile.registration_source,
             'state': 'active' if u.is_active else ('pending' if u.accountprofile.review_status == 'pending' else 'disabled'),
             'network': u.accountprofile.signup_network[:10],
             'shared_count': networks.get(u.accountprofile.signup_network, 0),
             'network_blocked': u.accountprofile.signup_network in blocks}
            for u in users]
    return render(request, 'manage_accounts.html', {'rows': rows, 'gate': gate,
        'active_count': sum(u.is_active for u in users), 'account_count': len(users),
        'pending_count': sum(row['state'] == 'pending' for row in rows)})
