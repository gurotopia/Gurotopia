@echo off
set "gurotopia=%~dp0"

if exist ".git" (
    git pull
) else (
    git init
    git remote add origin "https://github.com/gurotopia/Gurotopia"
    git fetch origin
    git reset origin/master
    git branch -f master origin/master
    git branch --set-upstream-to=origin/master
)

net session >nul 2>&1
if %errorlevel% == 0 (
    certutil -addstore -f "ROOT" %gurotopia%/resources/ctx/server.crt
    
) else (
    echo warning: run as admin to add certificate to CA
)

set "PATH=c:\msys64\ucrt64\bin;c:\msys64\usr\bin;%PATH%"

"bash.exe" -c "make -j`nproc`" && main.exe

:: exits during SIG (main.exe)