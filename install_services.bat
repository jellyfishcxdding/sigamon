@echo off
:: ==========================================================================
:: install_services.bat
:: Jalankan SEKALI SAJA (klik kanan -> Run as administrator) untuk mendaftarkan
:: SIGAP sebagai dua Windows Service yang otomatis menyala saat laptop
:: dinyalakan, dan otomatis restart sendiri kalau proses crash.
::
:: SYARAT SEBELUM MENJALANKAN INI:
::   1. NSSM sudah diunduh dari https://nssm.cc/download dan nssm.exe
::      diletakkan di folder yang sama dengan skrip ini (atau di PATH).
::   2. Mosquitto sudah terinstall di "C:\Program Files\mosquitto".
::   3. Service Mosquitto BAWAAN (installer) sudah di-set Disabled terlebih
::      dahulu (lihat SETUP_24_7.md bagian 1.1) - PENTING, hindari konflik.
::   4. Python & dependency (paho-mqtt, flask) sudah terinstall, dan app.py
::      berada di folder yang sama dengan skrip ini.
:: ==========================================================================

setlocal
:: Pindah ke folder tempat script ini berada -- WAJIB, karena saat dijalankan
:: lewat "Run as administrator", Windows kadang membuka cmd dengan working
:: directory di System32, bukan folder project. Tanpa baris ini, semua
:: pengecekan file relatif (nssm.exe, app.py, dll) akan salah lokasi.
cd /d %~dp0

set PROJECT_DIR=%~dp0
set NSSM_EXE=%PROJECT_DIR%nssm.exe
set MOSQUITTO_EXE=C:\Program Files\mosquitto\mosquitto.exe
set MOSQUITTO_CONF=%PROJECT_DIR%mosquitto.conf

where python >nul 2>&1
if errorlevel 1 (
    echo [ERROR] Python tidak ditemukan di PATH. Install Python lalu coba lagi.
    pause
    exit /b 1
)
for /f "delims=" %%P in ('where python') do set PYTHON_EXE=%%P

if not exist "%NSSM_EXE%" (
    echo [ERROR] nssm.exe tidak ditemukan di folder: %PROJECT_DIR%
    echo Unduh dari https://nssm.cc/download dan salin nssm.exe ke folder proyek.
    pause
    exit /b 1
)

if not exist "%MOSQUITTO_EXE%" (
    echo [ERROR] Mosquitto tidak ditemukan di: %MOSQUITTO_EXE%
    echo Install Mosquitto terlebih dahulu, atau sesuaikan path MOSQUITTO_EXE di script ini.
    pause
    exit /b 1
)

echo ============================================
echo  Mendaftarkan service: SIGAP-Mosquitto
echo ============================================
"%NSSM_EXE%" install SIGAP-Mosquitto "%MOSQUITTO_EXE%" -c "%MOSQUITTO_CONF%" -v
"%NSSM_EXE%" set SIGAP-Mosquitto AppDirectory "%PROJECT_DIR%"
"%NSSM_EXE%" set SIGAP-Mosquitto Start SERVICE_AUTO_START
"%NSSM_EXE%" set SIGAP-Mosquitto AppExit Default Restart
"%NSSM_EXE%" set SIGAP-Mosquitto AppRestartDelay 3000
"%NSSM_EXE%" set SIGAP-Mosquitto AppStdout "%PROJECT_DIR%mosquitto_service.log"
"%NSSM_EXE%" set SIGAP-Mosquitto AppStderr "%PROJECT_DIR%mosquitto_service.log"

echo ============================================
echo  Mendaftarkan service: SIGAP-Dashboard
echo ============================================
"%NSSM_EXE%" install SIGAP-Dashboard "%PYTHON_EXE%" "%PROJECT_DIR%app.py"
"%NSSM_EXE%" set SIGAP-Dashboard AppDirectory "%PROJECT_DIR%"
"%NSSM_EXE%" set SIGAP-Dashboard Start SERVICE_AUTO_START
"%NSSM_EXE%" set SIGAP-Dashboard AppExit Default Restart
"%NSSM_EXE%" set SIGAP-Dashboard AppRestartDelay 3000
:: Jeda 8 detik sebelum start supaya Mosquitto sempat siap menerima koneksi
"%NSSM_EXE%" set SIGAP-Dashboard AppThrottle 8000
"%NSSM_EXE%" set SIGAP-Dashboard DependOnService SIGAP-Mosquitto
"%NSSM_EXE%" set SIGAP-Dashboard AppStdout "%PROJECT_DIR%dashboard_service.log"
"%NSSM_EXE%" set SIGAP-Dashboard AppStderr "%PROJECT_DIR%dashboard_service.log"

echo ============================================
echo  Menjalankan kedua service...
echo ============================================
net start SIGAP-Mosquitto
net start SIGAP-Dashboard

echo.
echo Selesai. Dashboard akan tersedia di http://localhost:5000
echo Kedua service akan otomatis menyala setiap laptop dinyalakan,
echo dan otomatis restart sendiri jika prosesnya berhenti tiba-tiba.
pause