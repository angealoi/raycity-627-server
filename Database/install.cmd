@echo off
rem ---------------------------------------------------------------------------
rem  RayCity 627 database installer (sqlcmd only, no Python).
rem
rem  usage:  install.cmd [server] [login-password]
rem
rem    server          SQL Server / LocalDB instance.  default: (localdb)\RC627
rem                    e.g.  install.cmd (localdb)\RC627 MyLoginPassword
rem                          install.cmd localhost\SQLEXPRESS MyLoginPassword
rem    login-password  password for the SQL login RC627GameLocal that the game servers use.
rem                    If omitted the login is not created and its database users are skipped.
rem                    Do not use  %  ^  &  "  '  in it  (a "!" is fine).
rem
rem  environment (optional):
rem    SQLCMD       path to sqlcmd.exe (default: sqlcmd on PATH)
rem    SQLCMD_ARGS  extra sqlcmd arguments, e.g. -U sa -P ...   (default: -E, Windows login)
rem
rem  It creates the login (here, not from a .sql file: the password must never be stored in one)
rem  and then the 7 databases, one .sql file each, in this order:
rem    GameCoupon GameDB00 GameDefinition GameEvent GameReport GameStat GlobalAccount
rem  A database that already exists is never touched: the installer stops with an error at that
rem  file; drop the database yourself first if you want a reinstall.
rem ---------------------------------------------------------------------------
rem (delayed expansion stays off while the arguments are read, so a password may contain "!")
setlocal EnableExtensions DisableDelayedExpansion
set "HERE=%~dp0"
set "SERVER=%~1"
set "RC627_LOGIN_PW=%~2"
setlocal EnableDelayedExpansion
if "!SERVER!"=="" set "SERVER=(localdb)\RC627"
if not defined SQLCMD set "SQLCMD=sqlcmd"
if not defined SQLCMD_ARGS set "SQLCMD_ARGS=-E"
set "DBS=GameCoupon GameDB00 GameDefinition GameEvent GameReport GameStat GlobalAccount"
set /a NDB=0

"!SQLCMD!" -? >nul 2>&1
if errorlevel 1 (
    echo [error] sqlcmd was not found. Install the SQL Server command line utilities, or set SQLCMD=full\path\to\sqlcmd.exe
    exit /b 2
)
for %%D in (%DBS%) do (
    if not exist "!HERE!%%D.sql" ( echo [error] missing file: !HERE!%%D.sql & exit /b 2 )
)

rem --- LocalDB: create / start the instance if the server is (localdb)\NAME
set "PFX=!SERVER:~0,10!"
if /i "!PFX!"=="(localdb)\" (
    set "LDBNAME=!SERVER:~10!"
    sqllocaldb info | findstr /i /x /c:"!LDBNAME!" >nul 2>&1
    if errorlevel 1 (
        echo creating LocalDB instance !LDBNAME!
        sqllocaldb create "!LDBNAME!"
        if errorlevel 1 ( echo [error] could not create the LocalDB instance & exit /b 2 )
    )
    sqllocaldb start "!LDBNAME!" >nul 2>&1
    rem connect through the instance's pipe name: some sqlcmd builds (the Go one) cannot resolve (localdb)\NAME
    for /f "tokens=* delims=" %%L in ('sqllocaldb info "!LDBNAME!" ^| findstr /c:"np:"') do set "LDBLINE=%%L"
    if defined LDBLINE set "CONN=np:!LDBLINE:*np:=!"
    rem sqllocaldb ends its lines with CR CR LF: drop the stray CR that is left after "\tsql\query"
    if defined CONN set "LDBTAIL=!CONN:*\tsql\query=!"
    if defined LDBTAIL set "CONN=!CONN:~0,-1!"
)
if not defined CONN set "CONN=!SERVER!"

echo server: !SERVER!
if not defined RC627_LOGIN_PW goto :nologin
echo --- login RC627GameLocal
rem sqlcmd substitutes $(RC627_LOGIN_PW) from the environment variable set above; it is not written anywhere.
"!SQLCMD!" -S "!CONN!" !SQLCMD_ARGS! -C -b -d master -Q "SET NOCOUNT ON; IF SUSER_ID(N'RC627GameLocal') IS NULL BEGIN CREATE LOGIN [RC627GameLocal] WITH PASSWORD = N'$(RC627_LOGIN_PW)', CHECK_POLICY = OFF, CHECK_EXPIRATION = OFF, DEFAULT_DATABASE = [master], DEFAULT_LANGUAGE = [us_english]; PRINT N'login RC627GameLocal created'; END ELSE PRINT N'login RC627GameLocal already exists (left unchanged)';"
if errorlevel 1 ( set "FAILED=login RC627GameLocal" & goto :failed )
goto :databases
:nologin
echo [note] no login password given: login RC627GameLocal not created
:databases

for %%D in (%DBS%) do (
    echo --- database %%D  ^(%%D.sql^)
    rem -x: no $(var) substitution inside data / procedure text
    "!SQLCMD!" -S "!CONN!" !SQLCMD_ARGS! -C -b -x -d master -i "!HERE!%%D.sql"
    if errorlevel 1 ( set "FAILED=%%D.sql" & goto :failed )
    set /a NDB+=1
)
echo done: !NDB! databases installed on !SERVER!
exit /b 0

:failed
rem (reported here, outside the loop, so that the exit code really is 1)
echo [error] stopped at: !FAILED!   ^(databases installed before it: !NDB! of 7^)
exit /b 1
