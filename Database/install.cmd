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
rem  It creates the 8 databases (GameCoupon GameDB00 GameDefinition GameEvent GameReport GameStat
rem  GlobalAccount Ray627TransformReference).  A database that already exists is never touched:
rem  the installer stops with an error; drop it yourself first if you want a reinstall.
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

"!SQLCMD!" -? >nul 2>&1
if errorlevel 1 (
    echo [error] sqlcmd was not found. Install the SQL Server command line utilities, or set SQLCMD=full\path\to\sqlcmd.exe
    exit /b 2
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
)

echo server: !SERVER!
if defined RC627_LOGIN_PW (
    echo --- login RC627GameLocal
    "!SQLCMD!" -S "!SERVER!" !SQLCMD_ARGS! -C -b -d master -i "!HERE!00_login.sql"
    if errorlevel 1 ( echo [error] login script failed & exit /b 1 )
) else (
    echo [note] no login password given: login RC627GameLocal not created
)

set /a NDB=0
for /d %%D in ("!HERE!*") do (
    if exist "%%~fD\01_database.sql" (
        echo --- database %%~nxD
        for %%F in ("%%~fD\*.sql") do (
            echo     %%~nxF
            rem -x: no $(var) substitution inside data / procedure text
            "!SQLCMD!" -S "!SERVER!" !SQLCMD_ARGS! -C -b -x -d master -i "%%~fF"
            if errorlevel 1 ( echo [error] failed: %%~fF & exit /b 1 )
        )
        set /a NDB+=1
    )
)
echo done: !NDB! databases installed on !SERVER!
exit /b 0
