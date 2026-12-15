@echo off

net session >nul 2>&1
if %errorlevel% == 0 (
    certutil -addstore -f "ROOT" resources/ctx/server.crt
) else (
    echo warning: run as admin to add certificate to CA
)

set "PATH=c:\msys64\ucrt64\bin;c:\msys64\usr\bin;%PATH%"

"c:\msys64\usr\bin\bash.exe" -c "make -j`nproc`" && main.exe

:: exits during SIG (main.exe)