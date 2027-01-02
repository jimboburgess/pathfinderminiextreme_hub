from django.urls import path
from django.contrib.auth.views import LogoutView
from .views import PlayerLogin,PlayerPassword,page,landing,account_css,presence_view
from .registration import register,registration_script
from .public_registration import create_account
from .account_management import manage_accounts
urlpatterns=[path('accounts/register/',register),path('accounts/register.js',registration_script),path('accounts/create/',create_account),path('accounts/manage/',manage_accounts),path('accounts/presence/',presence_view),path('accounts/login/',PlayerLogin.as_view()),path('accounts/logout/',LogoutView.as_view()),
 path('accounts/password/',PlayerPassword.as_view()),path('account.css',account_css),path('',landing),
 path('play',page),path('play.js',page),path('play.css',page),path('audio.js',page)]
