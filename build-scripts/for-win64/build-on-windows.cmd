@echo off
rem Builds GrandOrgue for Windows natively, inside an MSYS2 UCRT64 shell.
rem
rem %1 - Version
rem %2 - Build version
rem %3 - Go source Dir. If not set then relative to this script's location
rem %4 - pkg_suffix (unused for now, accepted for parity with build-on-linux.sh)
rem %5 - release flag (ON/OFF, default: OFF)
rem %6 - optional: "asan" to enable AddressSanitizer
rem Environment variable GO_CMAKE_EXTRA_PRMS - additional parameters for cmake

setlocal

if not defined MSYS2_DIR set "MSYS2_DIR=C:\msys64"

if not exist "%MSYS2_DIR%\msys2_shell.cmd" (
  echo MSYS2 not found at "%MSYS2_DIR%".
  echo Run prepare-windows.cmd first, or set MSYS2_DIR to where it is installed.
  exit /b 1
)

set "SCRIPT_DIR=%~dp0"
set "SCRIPT_DIR=%SCRIPT_DIR:\=/%"

rem Backslashes in arguments (eg. a Windows-style SRC_DIR path) would
rem otherwise be eaten as bash escape characters once forwarded into the
rem quoted -c string below; forward slashes work fine on Windows too.
set "ARGS=%*"
rem "set VAR=" (even quoted) unsets the variable rather than making it
rem empty, so only run the substitution when an argument was actually given.
if defined ARGS set "ARGS=%ARGS:\=/%"

"%MSYS2_DIR%\msys2_shell.cmd" -ucrt64 -here -no-start -defterm -c "'%SCRIPT_DIR%build-on-msys2.sh' %ARGS%"
if errorlevel 1 exit /b %errorlevel%

endlocal
