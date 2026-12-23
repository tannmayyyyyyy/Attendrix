@echo off
cd /d "%~dp0"
gcc -std=gnu99 tracker.c -o tracker.exe || goto fail
gcc -std=gnu99 server.c -o server.exe -lws2_32 || goto fail
start "" http://localhost:8080
server.exe
pause
exit /b
:fail
echo Compilation failed. Make sure gcc (MinGW) is installed and added to PATH.
pause
