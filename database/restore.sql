/*
  RayCity 627 서버 DB 복원 스크립트

  하는 일
    1. 이 폴더의 .bak 8개를 복원한다.
    2. 서버가 DB에 접속할 때 쓰는 SQL 로그인(RC627GameLocal)을 만든다.
    3. 복원한 DB 안의 사용자를 그 로그인에 연결한다.

  쓰는 법
    아래 세 값을 자기 환경에 맞게 고친 뒤, SSMS(또는 다른 SQL 도구)로
    (localdb)\RC627H231127 에 Windows 인증으로 접속해 이 파일 전체를 실행한다.
    이미 같은 이름의 DB가 있으면 그 DB는 건너뛴다(덮어쓰지 않는다).
*/
SET NOCOUNT ON;

DECLARE @bak      nvarchar(260) = N'C:\rc627\database';   -- .bak 파일이 있는 폴더
DECLARE @data     nvarchar(260) = N'C:\rc627\data';       -- DB 파일을 둘 폴더(미리 만들어 둔다)
DECLARE @password nvarchar(128) = N'CHANGE_ME';           -- server-627\CenterServer\config.xml 의 password 값과 같게

IF @password = N'CHANGE_ME'
BEGIN
    RAISERROR(N'@password 를 server-627\CenterServer\config.xml 의 password 값으로 바꾼 뒤 다시 실행하세요.', 16, 1);
    RETURN;
END;

-- DB 이름, 백업 파일, 백업 안의 논리 파일 이름(데이터 / 로그)
DECLARE @list TABLE (db sysname, bakfile nvarchar(128), ldata sysname, llog sysname, needed bit);
INSERT @list VALUES
    (N'GlobalAccount',            N'GlobalAccount.bak',            N'GlobalAccount',  N'GlobalAccount_log',  1),
    (N'GameDB00',                 N'GameDB00.bak',                 N'GameDB00',       N'GameDB00_log',       1),
    (N'GameDefinition',           N'GameDefinition.bak',           N'GameDefinition', N'GameDefinition_log', 1),
    (N'GameEvent',                N'GameEvent.bak',                N'GameEvent',      N'GameEvent_log',      1),
    (N'GameCoupon',               N'GameCoupon.bak',               N'GameCoupon',     N'GameCoupon_log',     1),
    (N'GameStat',                 N'GameStat.bak',                 N'GameStat',       N'GameStat_log',       1),
    (N'GameReport',               N'GameReport.bak',               N'GameReport',     N'GameReport_log',     1),
    -- 참고용 DB. 서버는 쓰지 않는다. 필요 없으면 이 줄을 지워도 된다.
    (N'Ray627TransformReference', N'Ray627TransformReference.bak', N'GameDefinition', N'GameDefinition_log', 0);

DECLARE @db sysname, @bakfile nvarchar(128), @ldata sysname, @llog sysname, @needed bit, @sql nvarchar(max);

-- 1. 복원
DECLARE c CURSOR LOCAL FAST_FORWARD FOR SELECT db, bakfile, ldata, llog, needed FROM @list;
OPEN c;
FETCH NEXT FROM c INTO @db, @bakfile, @ldata, @llog, @needed;
WHILE @@FETCH_STATUS = 0
BEGIN
    IF DB_ID(@db) IS NOT NULL
        PRINT N'건너뜀(이미 있음): ' + @db;
    ELSE
    BEGIN
        SET @sql = N'RESTORE DATABASE ' + QUOTENAME(@db)
                 + N' FROM DISK = N''' + REPLACE(@bak + N'\' + @bakfile, N'''', N'''''') + N''''
                 + N' WITH MOVE N''' + @ldata + N''' TO N''' + REPLACE(@data + N'\' + @db + N'.mdf', N'''', N'''''') + N''','
                 + N' MOVE N''' + @llog + N''' TO N''' + REPLACE(@data + N'\' + @db + N'_log.ldf', N'''', N'''''') + N'''';
        EXEC (@sql);
        PRINT N'복원함: ' + @db;
    END;
    FETCH NEXT FROM c INTO @db, @bakfile, @ldata, @llog, @needed;
END;
CLOSE c; DEALLOCATE c;

-- 2. 서버용 SQL 로그인
IF NOT EXISTS (SELECT 1 FROM sys.sql_logins WHERE name = N'RC627GameLocal')
BEGIN
    SET @sql = N'CREATE LOGIN [RC627GameLocal] WITH PASSWORD = N''' + REPLACE(@password, N'''', N'''''')
             + N''', CHECK_POLICY = OFF, DEFAULT_DATABASE = [master]';
    EXEC (@sql);
    PRINT N'로그인 만듦: RC627GameLocal';
END
ELSE
    PRINT N'로그인이 이미 있음: RC627GameLocal (비밀번호는 바꾸지 않았다)';

-- 3. DB 사용자를 로그인에 연결(서버가 쓰는 7개)
DECLARE c2 CURSOR LOCAL FAST_FORWARD FOR SELECT db FROM @list WHERE needed = 1;
OPEN c2;
FETCH NEXT FROM c2 INTO @db;
WHILE @@FETCH_STATUS = 0
BEGIN
    SET @sql = N'USE ' + QUOTENAME(@db) + N';
        IF EXISTS (SELECT 1 FROM sys.database_principals WHERE name = N''RC627GameLocal'')
            ALTER USER [RC627GameLocal] WITH LOGIN = [RC627GameLocal];
        ELSE
        BEGIN
            CREATE USER [RC627GameLocal] FOR LOGIN [RC627GameLocal];
            ALTER ROLE [db_owner] ADD MEMBER [RC627GameLocal];
        END;';
    EXEC (@sql);
    PRINT N'사용자 연결함: ' + @db;
    FETCH NEXT FROM c2 INTO @db;
END;
CLOSE c2; DEALLOCATE c2;

PRINT N'끝. 이제 server-627\rc627server.exe --check 로 점검하세요.';
