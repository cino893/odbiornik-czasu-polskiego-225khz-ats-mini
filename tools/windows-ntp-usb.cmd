@echo off
rem ATS-Mini V4 PCSK-225: Windows time (w32time) from the radio's USB-NCM NTP server 192.168.7.1.
rem Double-click: menu. Arguments: set | check | panel | reset  (add "pause" to keep the window open).
rem The radio must be in USB mode "Zegar NTP" (or "Wlasny" with NTP + WWW).
setlocal EnableExtensions
chcp 65001 >nul
set "RADIO=192.168.7.1"
set "ACTION=%~1"
set "KEEP=%~2"
title ATS-Mini V4 - zegar Windows z radia %RADIO%

if /i "%ACTION%"=="" goto menu_start
if /i "%ACTION%"=="set" goto need_admin
if /i "%ACTION%"=="ntp" goto need_admin
if /i "%ACTION%"=="reset" goto need_admin
if /i "%ACTION%"=="check" goto run_arg
if /i "%ACTION%"=="panel" goto run_arg
if /i "%ACTION%"=="open" goto run_arg
if /i "%ACTION%"=="help" goto usage
if /i "%ACTION%"=="/?" goto usage
echo Nieznana opcja: %ACTION%
goto usage

:need_admin
call :is_admin
if not errorlevel 1 goto run_arg
call :elevate "%ACTION% pause"
exit /b %ERRORLEVEL%

:run_arg
if /i "%ACTION%"=="set" call :do_set
if /i "%ACTION%"=="ntp" call :do_set
if /i "%ACTION%"=="reset" call :do_reset
if /i "%ACTION%"=="check" call :do_check
if /i "%ACTION%"=="panel" call :do_panel
if /i "%ACTION%"=="open" call :do_panel
set "RC=%ERRORLEVEL%"
if /i "%KEEP%"=="pause" pause
exit /b %RC%

:usage
echo.
echo Użycie: windows-ntp-usb.cmd [set ^| check ^| panel ^| reset] [pause]
echo   (bez argumentów)  menu dla dwukliku
echo   set     ustaw zegar Windows na ATS-Mini V4 (%RADIO%) i zsynchronizuj teraz (Administrator)
echo   check   sprawdź połączenie i różnicę czasu z radiem (ping + w32tm /stripchart)
echo   panel   otwórz panel WWW zegara http://%RADIO%/
echo   reset   przywróć domyślny serwer czasu Windows time.windows.com (Administrator)
exit /b 1

rem ---------------------------------------------------------------- menu (double-click)
:menu_start
call :is_admin
if not errorlevel 1 goto menu
echo Proszę o uprawnienia Administratora (okno UAC Windows) - potrzebne do zmiany ustawień zegara...
call :elevate ""
if not errorlevel 1 exit /b 0
echo.
echo Nie uzyskano uprawnień Administratora. Opcje [1] i [4] nie zadziałają,
echo sprawdzanie [2] i panel WWW [3] działają bez nich.
echo.

:menu
echo.
echo  ==============================================================
echo   ATS-Mini V4 PCSK-225 - zegar atomowy po kablu USB (%RADIO%)
echo  ==============================================================
echo   Radio musi być w trybie USB "Zegar NTP" (domyślny po patchu SSB).
echo.
echo   [1] Ustaw zegar Windows na ATS-Mini V4 (%RADIO%) i zsynchronizuj teraz
echo   [2] Sprawdź połączenie i różnicę czasu z radiem (ping + w32tm /stripchart)
echo   [3] Otwórz panel WWW zegara w przeglądarce (http://%RADIO%/)
echo   [4] Przywróć domyślny serwer czasu Windows (time.windows.com)
echo   [0] Zakończ
echo.
set "CHOICE="
set /p "CHOICE=Wybierz numer i naciśnij Enter: "
if "%CHOICE%"=="1" call :do_set & goto menu_pause
if "%CHOICE%"=="2" call :do_check & goto menu_pause
if "%CHOICE%"=="3" call :do_panel & goto menu
if "%CHOICE%"=="4" call :do_reset & goto menu_pause
if "%CHOICE%"=="0" exit /b 0
echo Wpisz 0, 1, 2, 3 albo 4.
goto menu

:menu_pause
echo.
pause
goto menu

rem ---------------------------------------------------------------- actions
:do_set
call :is_admin
if errorlevel 1 (
  echo BŁĄD: ta opcja wymaga uprawnień Administratora. Uruchom skrypt ponownie i zaakceptuj okno UAC.
  exit /b 5
)
call :ping_radio
if errorlevel 1 exit /b 2
echo.
echo [1/4] Uruchamiam usługę czasu Windows (w32time)...
sc config w32time start= auto >nul 2>&1
net start w32time >nul 2>&1
echo [2/4] Ustawiam serwer czasu: %RADIO% (NTP Stratum 1 z PCSK-225)...
w32tm /config /manualpeerlist:"%RADIO%,0x8" /syncfromflags:manual /reliable:yes /update
if errorlevel 1 (
  echo BŁĄD: w32tm /config nie powiódł się.
  exit /b 3
)
echo [3/4] Synchronizuję zegar teraz...
w32tm /resync /force
echo [4/4] Stan usługi czasu:
w32tm /query /status
echo.
echo Różnica czasu komputer - radio (3 próbki):
w32tm /stripchart /computer:%RADIO% /dataonly /samples:3
echo.
echo GOTOWE: Windows pobiera czas z ATS-Mini V4 (%RADIO%). Internet działa bez zmian.
echo Aby wrócić do time.windows.com, wybierz [4] albo uruchom: windows-ntp-usb.cmd reset
exit /b 0

:do_check
call :ping_radio
if errorlevel 1 exit /b 2
echo.
echo Stan radia (http://%RADIO%/api/status):
curl.exe -s -m 3 http://%RADIO%/api/status
echo.
echo.
echo Różnica czasu komputer - radio (3 próbki, tylko odczyt, bez zmian w ustawieniach):
w32tm /stripchart /computer:%RADIO% /dataonly /samples:3
echo.
echo Obecne źródło czasu Windows:
w32tm /query /source
exit /b 0

:do_panel
echo Otwieram http://%RADIO%/ ...
start "" "http://%RADIO%/"
exit /b 0

:do_reset
call :is_admin
if errorlevel 1 (
  echo BŁĄD: ta opcja wymaga uprawnień Administratora. Uruchom skrypt ponownie i zaakceptuj okno UAC.
  exit /b 5
)
echo Przywracam domyślny serwer czasu Windows: time.windows.com ...
net start w32time >nul 2>&1
w32tm /config /manualpeerlist:"time.windows.com,0x9" /syncfromflags:manual /reliable:no /update
if errorlevel 1 (
  echo BŁĄD: w32tm /config nie powiódł się.
  exit /b 3
)
w32tm /resync
w32tm /query /source
echo GOTOWE: Windows znów używa time.windows.com.
exit /b 0

rem ---------------------------------------------------------------- helpers
:ping_radio
echo Sprawdzam połączenie z radiem %RADIO% ...
ping -n 1 -w 1000 %RADIO% >nul 2>&1
if not errorlevel 1 (
  echo OK: radio odpowiada pod %RADIO%.
  exit /b 0
)
echo.
echo BŁĄD: radio nie odpowiada pod %RADIO%.
echo  - podłącz ATS-Mini V4 kablem USB z transmisją danych i włącz radio,
echo  - ustaw Menu Projektu: Tryb USB = Zegar NTP (albo Własny z "USB: NTP + WWW"),
echo  - poczekaj kilka sekund, aż Windows wykryje kartę sieciową "UsbNcm Host Device".
exit /b 1

:is_admin
fltmc >nul 2>&1
exit /b %ERRORLEVEL%

:elevate
set "ELEV_ARGS=%~1"
if "%ELEV_ARGS%"=="" (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs" >nul 2>&1
) else (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList '%ELEV_ARGS%' -Verb RunAs" >nul 2>&1
)
exit /b %ERRORLEVEL%