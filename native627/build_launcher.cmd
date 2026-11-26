@echo off
rem native627 build of the launcher rc627server.exe (x86, static CRT, no dependency beyond Windows).
rem usage: build_launcher.cmd          builds rc627server.exe + launcher_tests.exe + the fake server of the e2e test
rem        build_launcher.cmd test     also runs launcher_tests.exe (settings, server XML, state decisions, byte relay
rem                                    against a named pipe, child start inside a job) and launcher\tests\e2e_fake.ps1
rem                                    (the launcher against seven fake server processes on ports 32080.., no DB)
rem                                    and billing_tests.exe (the billing window against five fake clients, no DB,
rem                                    under a private window title)
rem Outputs: build\bin-launcher\ (exe, pdb, tests), intermediates build\obj-launcher\; at the end
rem dist\launcher\rc627server.exe and dist\launcher\rc627server.ini.sample (copied from launcher\).
rem While a launcher is running from dist\launcher its exe cannot be replaced: set RC627_LAUNCHER_DIST to another
rem folder (e.g. dist\pinned-0.25.0) and the two files go there instead. Set RC627_LAUNCHER_SKIP_E2E=1 to leave out
rem e2e_fake.ps1 (it starts seven fake servers on ports 32080..).
rem Separate from build.cmd / build_ra.cmd: touches none of their folders.
setlocal
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
call "C:\Users\sadisty\Downloads\DEV\TOOLS\msvc\setup_x86.bat" >nul || exit /b 1
set "SRC=%ROOT%\launcher"
set "BIN=%ROOT%\build\bin-launcher"
set "OBJ=%ROOT%\build\obj-launcher"
if not exist "%BIN%\fake" mkdir "%BIN%\fake"
if not exist "%OBJ%\exe" mkdir "%OBJ%\exe"
if not exist "%OBJ%\tests" mkdir "%OBJ%\tests"
if not exist "%OBJ%\fake" mkdir "%OBJ%\fake"
set "LIBSRC=%SRC%\config.cpp %SRC%\status.cpp %SRC%\relay.cpp %SRC%\util.cpp %SRC%\db.cpp %SRC%\billing.cpp"
set "DEFS=/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_WINSOCK_DEPRECATED_NO_WARNINGS"
set "CF=/nologo /utf-8 /MT /O2 /EHsc /W4 /Zi %DEFS%"

cl %CF% /Fo"%OBJ%\exe\\" /Fd"%OBJ%\exe\\" /Fe"%BIN%\rc627server.exe" "%SRC%\main.cpp" %LIBSRC% ^
   /link /INCREMENTAL:NO /SUBSYSTEM:CONSOLE /PDB:"%BIN%\rc627server.pdb" || exit /b 1

cl %CF% /Fo"%OBJ%\tests\\" /Fd"%OBJ%\tests\\" /Fe"%BIN%\launcher_tests.exe" "%SRC%\tests\launcher_tests.cpp" %LIBSRC% ^
   /link /INCREMENTAL:NO /SUBSYSTEM:CONSOLE /PDB:"%BIN%\launcher_tests.pdb" || exit /b 1

rem the billing window: tests + a stand-in for the client's side (same fixed image base as the client, no ASLR, so
rem that the test can put a login id at the client's address 0x0118E864)
if not exist "%OBJ%\billing" mkdir "%OBJ%\billing"
cl %CF% /Fo"%OBJ%\billing\\" /Fd"%OBJ%\billing\\" /Fe"%BIN%\billing_tests.exe" "%SRC%\tests\billing_tests.cpp" %LIBSRC% ^
   /link /INCREMENTAL:NO /SUBSYSTEM:CONSOLE /PDB:"%BIN%\billing_tests.pdb" || exit /b 1
cl %CF% /Fo"%OBJ%\billing\\" /Fd"%OBJ%\billing\\" /Fe"%BIN%\billing_fake_client.exe" "%SRC%\tests\billing_fake_client.cpp" ^
   /link /INCREMENTAL:NO /SUBSYSTEM:CONSOLE /BASE:0x400000 /FIXED /DYNAMICBASE:NO /PDB:"%OBJ%\billing\billing_fake_client.pdb" user32.lib || exit /b 1

rem stand-ins for the server EXEs, used only by launcher\tests\e2e_fake.ps1
cl %CF% /LD /Fo"%OBJ%\fake\\" /Fd"%OBJ%\fake\\" /Fe"%BIN%\fake\rc627fk.dll" "%SRC%\tests\fake_dll.cpp" ^
   /link /INCREMENTAL:NO /IMPLIB:"%OBJ%\fake\rc627fk.lib" /PDB:"%OBJ%\fake\rc627fk.pdb" || exit /b 1
cl %CF% /Fo"%OBJ%\fake\\" /Fd"%OBJ%\fake\\" /Fe"%BIN%\fake\fake_server.exe" "%SRC%\tests\fake_server.cpp" "%OBJ%\fake\rc627fk.lib" ^
   /link /INCREMENTAL:NO /SUBSYSTEM:CONSOLE /PDB:"%OBJ%\fake\fake_server.pdb" || exit /b 1

if /i "%1"=="test" (
  "%BIN%\launcher_tests.exe" || exit /b 1
  "%BIN%\billing_tests.exe" || exit /b 1
  if not "%RC627_LAUNCHER_SKIP_E2E%"=="1" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%SRC%\tests\e2e_fake.ps1" -Bin "%BIN%" || exit /b 1
  )
)

set "DIST=%ROOT%\dist\launcher"
if defined RC627_LAUNCHER_DIST set "DIST=%RC627_LAUNCHER_DIST%"
if not exist "%DIST%" mkdir "%DIST%"
copy /y "%BIN%\rc627server.exe" "%DIST%\rc627server.exe" >nul || exit /b 1
copy /y "%SRC%\rc627server.ini.sample" "%DIST%\rc627server.ini.sample" >nul || exit /b 1
echo copied to %DIST%
echo BUILD LAUNCHER OK
exit /b 0
