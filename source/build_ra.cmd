@echo off
rem native627 build of rc627ra.dll only (RaceAgent). Separate from build.cmd so it can run while another build is
rem using build\bin and build\obj: output build\bin-ra\, intermediates build\obj-ra\.
rem usage: build_ra.cmd          builds rc627ra.dll + ra_tests.exe + ra_image_test.exe
rem        build_ra.cmd test     also runs ra_tests (golden + real 580 writers), ra_image_test (the built DLL on
rem                              RaceAgent's own code pages) and tools\check_hooks_ra.py
rem The DLL is copied to dist\ra\ at the end (after the tests when `test` is given).
setlocal
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
call "C:\Users\sadisty\Downloads\DEV\TOOLS\msvc\setup_x86.bat" >nul || exit /b 1
set "BIN=%ROOT%\build\bin-ra"
set "OBJ=%ROOT%\build\obj-ra"
if not exist "%BIN%" mkdir "%BIN%"
if not exist "%OBJ%\ra" mkdir "%OBJ%\ra"
if not exist "%OBJ%\tests" mkdir "%OBJ%\tests"
if not exist "%OBJ%\image" mkdir "%OBJ%\image"
set "COMMON=%ROOT%\src\common\hook.cpp %ROOT%\src\common\log.cpp %ROOT%\src\common\ini.cpp %ROOT%\src\common\bootstrap.cpp"
rem src\gs\wire_reg.cpp: RTTI records of classes a DLL adds (shared with rc627gs, Win32-free, not modified here)
set "RASRC=%ROOT%\src\ra\dllmain.cpp %ROOT%\src\ra\ctx.cpp %ROOT%\src\ra\h_race.cpp %ROOT%\src\ra\reg.cpp %ROOT%\src\ra\h_result.cpp %ROOT%\src\ra\h_match.cpp %ROOT%\src\ra\h_room.cpp %ROOT%\src\ra\h_ops.cpp %ROOT%\src\ra\h_guard.cpp %ROOT%\src\ra\h_anticheat.cpp %ROOT%\src\codec\race_codec.cpp %ROOT%\src\codec\race_rules.cpp %ROOT%\src\gs\wire_reg.cpp"
set "DEFS=/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS"
set "CF=/nologo /MT /O2 /EHa /W4 /Zi %DEFS%"

cl %CF% /LD /Fo"%OBJ%\ra\\" /Fd"%OBJ%\ra\\" /Fe"%BIN%\rc627ra.dll" %RASRC% %COMMON% ^
   /link /INCREMENTAL:NO /SAFESEH /PDB:"%BIN%\rc627ra.pdb" /IMPLIB:"%OBJ%\ra\rc627ra.lib" kernel32.lib || exit /b 1

cl %CF% /Fo"%OBJ%\tests\\" /Fd"%OBJ%\tests\\" /Fe"%BIN%\ra_tests.exe" ^
   "%ROOT%\tests\ra_tests.cpp" "%ROOT%\tests\ra_tests_features.cpp" "%ROOT%\src\codec\race_codec.cpp" "%ROOT%\src\codec\race_rules.cpp" "%ROOT%\src\gs\wire_reg.cpp" "%ROOT%\src\common\hook.cpp" "%ROOT%\src\common\log.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%BIN%\ra_tests.pdb" || exit /b 1

rem end-to-end test host: linked at 0x400000 with the C runtime DLL (small image), see tests\ra_image_test.cpp
rem /ORDER: the one-page padding function must be the first thing in .text (0x401000), see the test source
cl /nologo /MD /O2 /EHsc /W4 /Zi %DEFS% /Fo"%OBJ%\image\\" /Fd"%OBJ%\image\\" /Fe"%BIN%\ra_image_test.exe" ^
   "%ROOT%\tests\ra_image_test.cpp" ^
   /link /INCREMENTAL:NO /BASE:0x400000 /FIXED /DYNAMICBASE:NO /ORDER:@"%ROOT%\tests\ra_image_test.order" /PDB:"%BIN%\ra_image_test.pdb" || exit /b 1

if /i "%1"=="test" (
  "%BIN%\ra_tests.exe" "%ROOT%\tests\golden\cases_ra.tsv" "%ROOT%\backup-original\Agent\Race\RaceAgent.exe" || exit /b 1
  "%BIN%\ra_image_test.exe" "%ROOT%\backup-original\Agent\Race\RaceAgent.exe" "%BIN%\rc627ra.dll" || exit /b 1
  rem 0.5.0: the same pages with the test switch [test] anticheat=0 (the test writes and removes its own rc627.ini)
  "%BIN%\ra_image_test.exe" "%ROOT%\backup-original\Agent\Race\RaceAgent.exe" "%BIN%\rc627ra.dll" anticheat0 || exit /b 1
  rem the pe-review interpreter has capstone, which the prologue decode step needs; --require-decode fails without it
  "C:\Users\sadisty\Downloads\DEV\TOOLS\pe-review\venv\Scripts\python.exe" "%ROOT%\tools\check_hooks_ra.py" --require-decode || exit /b 1
)

if not exist "%ROOT%\dist\ra" mkdir "%ROOT%\dist\ra"
copy /y "%BIN%\rc627ra.dll" "%ROOT%\dist\ra\rc627ra.dll" >nul || exit /b 1
echo BUILD RA OK
exit /b 0
