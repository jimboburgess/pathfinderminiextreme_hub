"""Self-service signup behind the private Cloudflare Tunnel origin."""
import hashlib
import hmac
import ipaddress
from datetime import timedelta

from django.conf import settings
from django.contrib.auth.models import User
from django.db import IntegrityError, OperationalError, transaction
from django.db.models import F
from django.http import HttpResponse
from django.shortcuts import redirect, render
from django.utils import timezone
from django.views.decorators.http import require_http_methods

from .forms import PublicRegistrationForm
from .models import AccountProfile, BlockedNetwork, RegistrationGate
from .views import limited

MAX_ACTIVE_ACCOUNTS = 32  # Native admission policy limit; pending accounts do not occupy it.
MAX_TOTAL_ACCOUNTS = 256


def network_key(request):
    # The accounts service is reachable only through its Cloudflare Tunnel socket.
    # Never use X-Forwarded-For or an arbitrary browser-provided address.
    value = request.META.get('HTTP_CF_CONNECTING_IP', '')
    try:
        address = ipaddress.ip_address(value)
    except ValueError:
        return None
    if address.version == 6:
        address = ipaddress.ip_network(f'{address}/64', strict=False).network_address
    return hmac.new(settings.SECRET_KEY.encode(), b'pfme-signup-network-v1\0' + address.packed,
                    hashlib.sha256).hexdigest()


@require_http_methods(['GET', 'POST'])
def create_account(request):
    form = PublicRegistrationForm(request.POST if request.method == 'POST' else None)
    if request.method == 'GET':
        return render(request, 'create_account.html', {'form': form})

    network = network_key(request)
    if network is None:
        return HttpResponse('Account creation is temporarily unavailable. Please try again later.', status=503)
    if limited('signup-global', 20) or limited('signup-network-' + network, 5):
        return HttpResponse('Too many signup attempts. Please try again later.', status=429)
    if not form.is_valid():
        return render(request, 'create_account.html', {'form': form}, status=400)

    now = timezone.now()
    try:
        with transaction.atomic():
            gate, _ = RegistrationGate.objects.get_or_create(pk=1)
            # SQLite obtains a write lock here, serializing capacity and network limits.
            RegistrationGate.objects.filter(pk=gate.pk).update(open=F('open'))
            gate.refresh_from_db()
            if not gate.open:
                form.add_error(None, 'New account creation is paused. Please try again later.')
            elif User.objects.count() >= MAX_TOTAL_ACCOUNTS:
                form.add_error(None, 'Account capacity has been reached. Please contact the host.')
            elif BlockedNetwork.objects.filter(network=network, until__gt=now).exists():
                form.add_error(None, 'Account creation from this network is temporarily unavailable.')
            else:
                recent = User.objects.filter(accountprofile__registration_source='self',
                    accountprofile__signup_network=network)
                if recent.filter(date_joined__gte=now-timedelta(days=1)).count() >= 2 or recent.filter(
                        date_joined__gte=now-timedelta(days=30)).count() >= 5:
                    form.add_error(None, 'This network has reached its signup limit. Please contact the host.')
                else:
                    active = not gate.approval_required and User.objects.filter(is_active=True).count() < MAX_ACTIVE_ACCOUNTS
                    user = User.objects.create_user(username=form.cleaned_data['username'],
                        password=form.cleaned_data['password1'], is_active=active)
                    AccountProfile.objects.create(user=user, registration_source='self', signup_network=network,
                        review_status='active' if active else 'pending')
                    return redirect('/accounts/login/?registered=1' if active else '/accounts/login/?pending=1')
    except IntegrityError:
        form.add_error('username', 'That username is unavailable.')
    except OperationalError:
        form.add_error(None, 'Registration is busy. Please retry shortly.')
    return render(request, 'create_account.html', {'form': form}, status=400)
