@echo off
:: Jalankan sebagai administrator jika perlu menghapus/reset service SIGAP,
:: misalnya sebelum menjalankan ulang install_services.bat setelah ada
:: perubahan konfigurasi.

net stop SIGAP-Dashboard
net stop SIGAP-Mosquitto
nssm remove SIGAP-Dashboard confirm
nssm remove SIGAP-Mosquitto confirm

echo Kedua service SIGAP telah dihapus.
pause
