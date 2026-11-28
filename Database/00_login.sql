-- RC627GameLocal: the SQL login the RayCity 627 server processes use (CenterServer\config.xml, account=...).
-- The password is NOT stored here. install.cmd passes it in through the RC627_LOGIN_PW environment variable
-- (sqlcmd substitutes it from the environment). Avoid single quotes in the password.
SET NOCOUNT ON;
GO
IF SUSER_ID(N'RC627GameLocal') IS NULL
BEGIN
    CREATE LOGIN [RC627GameLocal] WITH PASSWORD = N'$(RC627_LOGIN_PW)', CHECK_POLICY = OFF, CHECK_EXPIRATION = OFF, DEFAULT_DATABASE = [master], DEFAULT_LANGUAGE = [us_english];
    PRINT N'login RC627GameLocal created';
END
ELSE
    PRINT N'login RC627GameLocal already exists (left unchanged)';
GO
