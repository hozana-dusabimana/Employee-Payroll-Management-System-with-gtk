@echo off
REM ---------------------------------------------------------------
REM  Builds payroll.exe with GTK 3 (MSYS2 UCRT64 installed in D:\mysys)
REM  Change MSYS_DIR below if MSYS2 is installed somewhere else.
REM ---------------------------------------------------------------
set MSYS_DIR=D:\mysys\ucrt64
set PATH=%MSYS_DIR%\bin;%PATH%

for /f "delims=" %%i in ('pkg-config --cflags --libs gtk+-3.0') do set GTKFLAGS=%%i
gcc -Wall -o payroll.exe main.c payroll.c %GTKFLAGS%

if %errorlevel%==0 (
    echo Build OK. Starting the program...
    payroll.exe
) else (
    echo Build FAILED.
    pause
)
