@echo off
rem Shim so platform.txt can call the probe-selecting uploader as one command.
rem All arguments are forwarded verbatim; the real work is in openocd_upload.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0openocd_upload.ps1" %*
exit /b %ERRORLEVEL%
