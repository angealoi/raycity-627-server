@echo off
rem native627 build: x86, static CRT (/MT), /EHa. Output: build\bin\*.dll|exe, intermediates in build\obj.
rem usage: build.cmd            builds rc627gs/ra/aa.dll + test executables
rem        build.cmd test       also runs fatal_test, hook_tests, codec_tests (golden), gs_tests and tools\check_hooks.py
setlocal
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
call "C:\Users\sadisty\Downloads\DEV\TOOLS\msvc\setup_x86.bat" >nul || exit /b 1
if not exist "%ROOT%\build\bin" mkdir "%ROOT%\build\bin"
set "COMMON=%ROOT%\src\common\hook.cpp %ROOT%\src\common\log.cpp %ROOT%\src\common\ini.cpp %ROOT%\src\common\bootstrap.cpp"
set "CODEC=%ROOT%\src\codec\login_codec.cpp %ROOT%\src\codec\clock_codec.cpp %ROOT%\src\codec\channel_codec.cpp"
set "CF=/nologo /MT /O2 /EHa /W4 /Zi /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS"

rem ---- rc627gs.dll (GameServer): EVERY src\gs\*.cpp and src\codec\*.cpp (wildcards: a new h_<area>.cpp or
rem      <x>_codec.cpp is picked up without editing this file; stale objects of deleted sources are removed first)
if not exist "%ROOT%\build\obj\gs" mkdir "%ROOT%\build\obj\gs"
del /q "%ROOT%\build\obj\gs\*.obj" 2>nul
cl %CF% /LD /Fo"%ROOT%\build\obj\gs\\" /Fd"%ROOT%\build\obj\gs\\" /Fe"%ROOT%\build\bin\rc627gs.dll" ^
   "%ROOT%\src\gs\*.cpp" "%ROOT%\src\codec\*.cpp" %COMMON% ^
   /link /INCREMENTAL:NO /SAFESEH /PDB:"%ROOT%\build\bin\rc627gs.pdb" /IMPLIB:"%ROOT%\build\obj\gs\rc627gs.lib" kernel32.lib || exit /b 1

rem ---- rc627ra.dll (RaceAgent): src\ra plus the race codec. Its tests and dist\ra copy: build_ra.cmd test
if not exist "%ROOT%\build\obj\ra" mkdir "%ROOT%\build\obj\ra"
cl %CF% /LD /Fo"%ROOT%\build\obj\ra\\" /Fd"%ROOT%\build\obj\ra\\" /Fe"%ROOT%\build\bin\rc627ra.dll" ^
   "%ROOT%\src\ra\dllmain.cpp" "%ROOT%\src\ra\ctx.cpp" "%ROOT%\src\ra\h_race.cpp" "%ROOT%\src\ra\reg.cpp" "%ROOT%\src\ra\h_result.cpp" "%ROOT%\src\ra\h_match.cpp" "%ROOT%\src\ra\h_room.cpp" "%ROOT%\src\ra\h_ops.cpp" "%ROOT%\src\ra\h_guard.cpp" "%ROOT%\src\ra\h_anticheat.cpp" "%ROOT%\src\codec\race_codec.cpp" "%ROOT%\src\codec\race_rules.cpp" "%ROOT%\src\gs\wire_reg.cpp" %COMMON% ^
   /link /INCREMENTAL:NO /SAFESEH /PDB:"%ROOT%\build\bin\rc627ra.pdb" /IMPLIB:"%ROOT%\build\obj\ra\rc627ra.lib" kernel32.lib || exit /b 1

rem ---- rc627aa.dll (still stage 0)
for %%M in (aa) do (
  if not exist "%ROOT%\build\obj\%%M" mkdir "%ROOT%\build\obj\%%M"
  cl %CF% /LD /Fo"%ROOT%\build\obj\%%M\\" /Fd"%ROOT%\build\obj\%%M\\" /Fe"%ROOT%\build\bin\rc627%%M.dll" ^
     "%ROOT%\src\%%M\dllmain.cpp" %COMMON% ^
     /link /INCREMENTAL:NO /SAFESEH /PDB:"%ROOT%\build\bin\rc627%%M.pdb" /IMPLIB:"%ROOT%\build\obj\%%M\rc627%%M.lib" kernel32.lib || exit /b 1
)

if not exist "%ROOT%\build\obj\tests\hook" mkdir "%ROOT%\build\obj\tests\hook"
if not exist "%ROOT%\build\obj\tests\codec" mkdir "%ROOT%\build\obj\tests\codec"
if not exist "%ROOT%\build\obj\tests\gs" mkdir "%ROOT%\build\obj\tests\gs"
cl %CF% /Fo"%ROOT%\build\obj\tests\hook\\" /Fd"%ROOT%\build\obj\tests\hook\\" /Fe"%ROOT%\build\bin\hook_tests.exe" ^
   "%ROOT%\tests\hook_tests.cpp" "%ROOT%\src\common\hook.cpp" "%ROOT%\src\common\log.cpp" "%ROOT%\src\common\ini.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%ROOT%\build\bin\hook_tests.pdb" || exit /b 1
cl %CF% /Fo"%ROOT%\build\obj\tests\codec\\" /Fd"%ROOT%\build\obj\tests\codec\\" /Fe"%ROOT%\build\bin\codec_tests.exe" ^
   "%ROOT%\tests\codec_tests.cpp" "%ROOT%\src\codec\*.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%ROOT%\build\bin\codec_tests.pdb" || exit /b 1
rem gs_tests.exe: every tests\gs_tests*.cpp + the Win32-free serializer-level sources src\gs\wire*.cpp + all codecs
del /q "%ROOT%\build\obj\tests\gs\*.obj" 2>nul
cl %CF% /Fo"%ROOT%\build\obj\tests\gs\\" /Fd"%ROOT%\build\obj\tests\gs\\" /Fe"%ROOT%\build\bin\gs_tests.exe" ^
   "%ROOT%\tests\gs_tests*.cpp" "%ROOT%\src\gs\wire*.cpp" "%ROOT%\src\codec\*.cpp" "%ROOT%\src\common\hook.cpp" "%ROOT%\src\common\log.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%ROOT%\build\bin\gs_tests.pdb" || exit /b 1
rem gs_image_host.exe + gs_image_test.dll: the built rc627gs.dll on a copy of the original GameServer.exe image
rem (tests\gs_image_test.cpp). The host is linked at 0x400000 and only reserves the server's address range.
if not exist "%ROOT%\build\obj\tests\gsimage" mkdir "%ROOT%\build\obj\tests\gsimage"
cl /nologo /MD /O2 /EHsc /W4 /Zi /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS ^
   /Fo"%ROOT%\build\obj\tests\gsimage\\" /Fd"%ROOT%\build\obj\tests\gsimage\\" /Fe"%ROOT%\build\bin\gs_image_host.exe" ^
   "%ROOT%\tests\gs_image_host.cpp" ^
   /link /INCREMENTAL:NO /BASE:0x400000 /FIXED /DYNAMICBASE:NO /SECTION:.0hole,ERW /PDB:"%ROOT%\build\bin\gs_image_host.pdb" || exit /b 1
cl /nologo /LD /MD /O2 /EHsc /W4 /Zi /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS ^
   /Fo"%ROOT%\build\obj\tests\gsimage\\" /Fd"%ROOT%\build\obj\tests\gsimage\\" /Fe"%ROOT%\build\bin\gs_image_test.dll" ^
   "%ROOT%\tests\gs_image_test.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%ROOT%\build\bin\gs_image_test.pdb" /IMPLIB:"%ROOT%\build\obj\tests\gsimage\gs_image_test.lib" || exit /b 1

if not exist "%ROOT%\build\obj\tests\fatal" mkdir "%ROOT%\build\obj\tests\fatal"
cl %CF% /Fo"%ROOT%\build\obj\tests\fatal\\" /Fd"%ROOT%\build\obj\tests\fatal\\" /Fe"%ROOT%\build\bin\fatal_test.exe" ^
   "%ROOT%\tests\fatal_test.cpp" %COMMON% ^
   /link /INCREMENTAL:NO /BASE:0x400000 /FIXED /DYNAMICBASE:NO /PDB:"%ROOT%\build\bin\fatal_test.pdb" || exit /b 1

if /i "%1"=="test" (
  "%ROOT%\build\bin\fatal_test.exe" ok || exit /b 1
  "%ROOT%\build\bin\fatal_test.exe" fail
  if not errorlevel 1575 ( echo fatal_test: exit code below 0x627 & exit /b 1 )
  if errorlevel 1576 ( echo fatal_test: exit code above 0x627 & exit /b 1 )
  echo fatal_test: required-patch failure terminates with 0x627 - ok
  "%ROOT%\build\bin\hook_tests.exe" || exit /b 1
  "%ROOT%\build\bin\codec_tests.exe" "%ROOT%\tests\golden\cases.tsv" "%ROOT%\tests\golden\cases_channel.tsv" --override "%ROOT%\tests\golden\cases_native.tsv" || exit /b 1
  "%ROOT%\build\bin\gs_tests.exe" "%ROOT%\backup-original\GameServer\GameServer.exe" || exit /b 1
  "%ROOT%\build\bin\gs_image_host.exe" "%ROOT%\backup-original\GameServer\GameServer.exe" "%ROOT%\build\bin\rc627gs.dll" || exit /b 1
  rem round 12: the same image with the test switch [test] anticheat=0 (the host writes and removes its own rc627.ini)
  "%ROOT%\build\bin\gs_image_host.exe" "%ROOT%\backup-original\GameServer\GameServer.exe" "%ROOT%\build\bin\rc627gs.dll" anticheat0 || exit /b 1
  py -3 "%ROOT%\tools\check_hooks.py" || exit /b 1
)

rem ---- rc627ta/ma/ca/cs.dll (TrafficAgent, MessengerAgent, ChatAgent, CenterServer): own script, own folders
rem      (build\bin-agents, build\obj-agents; DLLs copied to dist\ta, dist\ma, dist\ca, dist\cs). `test` is passed on.
call "%ROOT%\build_agents.cmd" %1 || exit /b 1
echo BUILD OK
exit /b 0
