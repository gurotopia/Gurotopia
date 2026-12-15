@echo off

set "PATH=c:\msys64\ucrt64\bin;c:\msys64\usr\bin;%PATH%"

"c:\msys64\usr\bin\bash.exe" -c "make -j`nproc`" && main.exe

:: exits during SIG (main.exe)