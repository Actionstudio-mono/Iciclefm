@echo off
chcp 65001 >nul
cd /d "%~dp0"
where py >nul 2>nul || (echo Нужен Python 3 с сайта python.org & pause & exit /b 1)
py -m pip install --quiet mido python-rtmidi || (echo Не удалось поставить mido и python-rtmidi & pause & exit /b 1)
for %%f in (*.fwsc) do set PKG=%%f
echo Прошивка: %PKG%
echo Не отключайте кабель до перезапуска синтезатора.
pause
py fm1_install.py "%PKG%"
pause
