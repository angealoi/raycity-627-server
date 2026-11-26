@echo off
rem native627 build of rc627ta.dll, rc627ma.dll, rc627ca.dll, rc627cs.dll (TrafficAgent, MessengerAgent, ChatAgent,
rem CenterServer). Separate from build.cmd so it can run while another build is using build\bin and build\obj:
rem output build\bin-agents\, intermediates build\obj-agents\.
rem usage: build_agents.cmd          builds the four DLLs + ta_tests.exe + agent_image_host.exe/agent_image_test.dll
rem        build_agents.cmd test     also runs ta_tests (codec + hook bodies), the image test of each built DLL on a
rem                                  copy of its original EXE image, and tools\check_hooks_agents.py
rem The DLLs are copied to dist\<module>\ at the end (after the tests when `test` is given).
setlocal
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
call "C:\Users\sadisty\Downloads\DEV\TOOLS\msvc\setup_x86.bat" >nul || exit /b 1
set "BIN=%ROOT%\build\bin-agents"
set "OBJ=%ROOT%\build\obj-agents"
if not exist "%BIN%" mkdir "%BIN%"
if not exist "%OBJ%\tests" mkdir "%OBJ%\tests"
if not exist "%OBJ%\image" mkdir "%OBJ%\image"
set "COMMON=%ROOT%\src\common\hook.cpp %ROOT%\src\common\log.cpp %ROOT%\src\common\ini.cpp %ROOT%\src\common\bootstrap.cpp"
rem src\ta\agent.cpp is the code the four DLLs share (connection context, DestinationItem, operational patches)
set "AGENT=%ROOT%\src\ta\agent.cpp %ROOT%\src\codec\traffic_codec.cpp"
set "SRC_ta=%ROOT%\src\ta\dllmain.cpp %ROOT%\src\ta\h_npc.cpp %ROOT%\src\ta\h_guard.cpp"
set "SRC_ma=%ROOT%\src\ma\dllmain.cpp %ROOT%\src\ma\h_cheat.cpp %ROOT%\src\ma\h_guild_login.cpp %ROOT%\src\ma\h_guild_keys.cpp %ROOT%\src\ma\h_skill_result.cpp"
set "SRC_ca=%ROOT%\src\ca\dllmain.cpp"
set "SRC_cs=%ROOT%\src\cs\dllmain.cpp"
set "DEFS=/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS"
set "CF=/nologo /MT /O2 /EHa /W4 /WX /Zi %DEFS%"

for %%M in (ta ma ca cs) do call :dll %%M || exit /b 1

cl %CF% /Fo"%OBJ%\tests\\" /Fd"%OBJ%\tests\\" /Fe"%BIN%\ta_tests.exe" ^
   "%ROOT%\tests\ta_tests.cpp" "%ROOT%\src\codec\traffic_codec.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%BIN%\ta_tests.pdb" || exit /b 1

rem agent_image_host.exe + agent_image_test.dll: a built DLL on a copy of its original EXE image
rem (tests\agent_image_test.cpp). The host is linked at 0x400000 and only reserves the servers' address range.
cl /nologo /MD /O2 /EHsc /W4 /Zi %DEFS% /Fo"%OBJ%\image\\" /Fd"%OBJ%\image\\" /Fe"%BIN%\agent_image_host.exe" ^
   "%ROOT%\tests\agent_image_host.cpp" ^
   /link /INCREMENTAL:NO /BASE:0x400000 /FIXED /DYNAMICBASE:NO /SECTION:.0hole,ERW /PDB:"%BIN%\agent_image_host.pdb" || exit /b 1
cl /nologo /LD /MD /O2 /EHsc /W4 /Zi %DEFS% /Fo"%OBJ%\image\\" /Fd"%OBJ%\image\\" /Fe"%BIN%\agent_image_test.dll" ^
   "%ROOT%\tests\agent_image_test.cpp" ^
   /link /INCREMENTAL:NO /PDB:"%BIN%\agent_image_test.pdb" /IMPLIB:"%OBJ%\image\agent_image_test.lib" || exit /b 1

if /i "%1"=="test" (
  "%BIN%\ta_tests.exe" || exit /b 1
  "%BIN%\agent_image_host.exe" ta "%ROOT%\backup-original\Agent\Traffic\TrafficAgent.exe" "%BIN%\rc627ta.dll" || exit /b 1
  "%BIN%\agent_image_host.exe" ma "%ROOT%\backup-original\Agent\Messenger\MessengerAgent.exe" "%BIN%\rc627ma.dll" || exit /b 1
  rem the same DLL loaded with [features] guild_login_notify=0 (the host writes and removes its own rc627.ini)
  "%BIN%\agent_image_host.exe" ma "%ROOT%\backup-original\Agent\Messenger\MessengerAgent.exe" "%BIN%\rc627ma.dll" guild_login_notify0 || exit /b 1
  rem and with [features] guild_keys_forced=0 and content_setting_log=0 (round 20)
  "%BIN%\agent_image_host.exe" ma "%ROOT%\backup-original\Agent\Messenger\MessengerAgent.exe" "%BIN%\rc627ma.dll" guild_keys0 || exit /b 1
  rem and with [features] skill_result_remap=0 (round 21)
  "%BIN%\agent_image_host.exe" ma "%ROOT%\backup-original\Agent\Messenger\MessengerAgent.exe" "%BIN%\rc627ma.dll" skill_result0 || exit /b 1
  "%BIN%\agent_image_host.exe" ca "%ROOT%\backup-original\Agent\Chat\ChatAgent.exe" "%BIN%\rc627ca.dll" || exit /b 1
  "%BIN%\agent_image_host.exe" cs "%ROOT%\backup-original\CenterServer\CenterServer.exe" "%BIN%\rc627cs.dll" || exit /b 1
  rem the pe-review interpreter has capstone, which the prologue decode step needs; --require-decode fails without it
  "C:\Users\sadisty\Downloads\DEV\TOOLS\pe-review\venv\Scripts\python.exe" "%ROOT%\tools\check_hooks_agents.py" --require-decode || exit /b 1
)

for %%M in (ta ma ca cs) do (
  if not exist "%ROOT%\dist\%%M" mkdir "%ROOT%\dist\%%M"
  copy /y "%BIN%\rc627%%M.dll" "%ROOT%\dist\%%M\rc627%%M.dll" >nul || exit /b 1
)
echo BUILD AGENTS OK
exit /b 0

:dll
if not exist "%OBJ%\%1" mkdir "%OBJ%\%1"
call set "MODSRC=%%SRC_%1%%"
cl %CF% /LD /Fo"%OBJ%\%1\\" /Fd"%OBJ%\%1\\" /Fe"%BIN%\rc627%1.dll" %MODSRC% %AGENT% %COMMON% ^
   /link /INCREMENTAL:NO /SAFESEH /PDB:"%BIN%\rc627%1.pdb" /IMPLIB:"%OBJ%\%1\rc627%1.lib" kernel32.lib || exit /b 1
exit /b 0
