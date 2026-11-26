-- 627-only features whose state has no place in the 580/590 schema (written 2026-11-25, NOT installed by writing it).
-- Spec: analysis-v2\60-server627-spec\features\schema-additions.md S1..S3 (approved by the user 2026-11-25),
--       features\02-bonus-capsule.md, 03-quest-autocomplete.md, 08-play-event.md.
-- Caller: rc627gs.dll through its own ODBC connection (native627\src\gs\db.cpp), never the 580 server's DbSp classes.
--         The DLL calls every procedure as  {? = call dbo.RAY_X(?, ...)}  with int parameters in declaration order.
-- Database: the game DB (gameDbList/gameDb of the center server's slaveNote; GameDB00 here). With more than one game DB
--           the DLL uses the same shard the server uses for the racer (CharacterID % number of game DBs), so this file
--           has to be installed in each of them.
-- Rules kept from the 580 contracts (db-framework.md 6): SET NOCOUNT ON, every OUTPUT is always SET to a non-NULL
--           value, RETURN 0 on every path (a refusal is reported in @Result).
-- Tables hold only what the features need to survive a server restart; everything else (money, items, quest state)
-- stays in the 580 tables and is changed by the server's own code.
-- Install: install-ray-features627.py (dry run by default; --apply --servers-stopped).

-- @@DATABASE GameDB00
USE [GameDB00]
GO
-- S1: bonus capsule points. DayKey = yyyymmdd of the "capsule day", which starts at 04:00 local time.
IF OBJECT_ID(N'dbo.RAY_BonusCapsule', N'U') IS NULL
    CREATE TABLE dbo.RAY_BonusCapsule (
        CharacterID int NOT NULL CONSTRAINT PK_RAY_BonusCapsule PRIMARY KEY,
        Points tinyint NOT NULL,
        EarnedToday tinyint NOT NULL,
        DayKey int NOT NULL,
        UpdatedAt smalldatetime NOT NULL
    )
GO
-- S2: quest auto-complete point balance.
IF OBJECT_ID(N'dbo.RAY_QuestAutoPoint', N'U') IS NULL
    CREATE TABLE dbo.RAY_QuestAutoPoint (
        CharacterID int NOT NULL CONSTRAINT PK_RAY_QuestAutoPoint PRIMARY KEY,
        Point int NOT NULL
    )
GO
-- S3: play event progress (PcPlayEventLog value = how many times the event ran for the racer).
IF OBJECT_ID(N'dbo.RAY_PlayEventLog', N'U') IS NULL
    CREATE TABLE dbo.RAY_PlayEventLog (
        CharacterID int NOT NULL,
        EventID int NOT NULL,
        Value int NOT NULL,
        CONSTRAINT PK_RAY_PlayEventLog PRIMARY KEY (CharacterID, EventID)
    )
GO
CREATE PROCEDURE dbo.RAY_GetBonusCapsule
    @CharacterID int,
    @Points tinyint OUTPUT,
    @EarnedToday tinyint OUTPUT,
    @DayKey int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @P tinyint, @E tinyint, @D int;
    SELECT @P = Points, @E = EarnedToday, @D = DayKey FROM dbo.RAY_BonusCapsule WHERE CharacterID = @CharacterID;
    -- no row: nothing earned yet, in the capsule day that is running now (the day changes at 04:00)
    SET @Points = ISNULL(@P, 0);
    SET @EarnedToday = ISNULL(@E, 0);
    SET @DayKey = ISNULL(@D, CONVERT(int, CONVERT(char(8), DATEADD(hour, -4, GETDATE()), 112)));
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.RAY_SetBonusCapsule
    @CharacterID int,
    @Points tinyint,
    @EarnedToday tinyint,
    @DayKey int
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RAY_BonusCapsule
       SET Points = @Points, EarnedToday = @EarnedToday, DayKey = @DayKey, UpdatedAt = GETDATE()
     WHERE CharacterID = @CharacterID;
    IF @@ROWCOUNT = 0
        INSERT dbo.RAY_BonusCapsule (CharacterID, Points, EarnedToday, DayKey, UpdatedAt)
        VALUES (@CharacterID, @Points, @EarnedToday, @DayKey, GETDATE());
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.RAY_GetQuestAutoPoint
    @CharacterID int,
    @Point int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @P int;
    SELECT @P = Point FROM dbo.RAY_QuestAutoPoint WHERE CharacterID = @CharacterID;
    SET @Point = ISNULL(@P, 0);
    RETURN 0;
END;
GO
-- @Result 0: balance changed by @Delta (the sum is cut at 9999, the arbitrary upper limit of the feature);
--         1: the balance would become negative, nothing changed. @Point is the balance after the call in both cases.
CREATE PROCEDURE dbo.RAY_AddQuestAutoPoint
    @CharacterID int,
    @Delta int,
    @Point int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Old int, @New bigint;
    SELECT @Old = Point FROM dbo.RAY_QuestAutoPoint WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
    SET @New = CONVERT(bigint, ISNULL(@Old, 0)) + ISNULL(@Delta, 0);
    IF @New < 0
    BEGIN
        SET @Point = ISNULL(@Old, 0);
        SET @Result = 1;
        RETURN 0;
    END;
    IF @New > 9999 SET @New = 9999;
    IF @Old IS NULL
        INSERT dbo.RAY_QuestAutoPoint (CharacterID, Point) VALUES (@CharacterID, CONVERT(int, @New));
    ELSE
        UPDATE dbo.RAY_QuestAutoPoint SET Point = CONVERT(int, @New) WHERE CharacterID = @CharacterID;
    SET @Point = CONVERT(int, @New);
    SET @Result = 0;
    RETURN 0;
END;
GO
-- Result set: EventID int, Value int (0..N rows, ordered by EventID).
CREATE PROCEDURE dbo.RAY_GetPlayEventLog
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT EventID, Value FROM dbo.RAY_PlayEventLog WHERE CharacterID = @CharacterID ORDER BY EventID;
    RETURN 0;
END;
GO
-- Value + 1 (first time: 1). @Value is the value after the call.
CREATE PROCEDURE dbo.RAY_AddPlayEventLog
    @CharacterID int,
    @EventID int,
    @Value int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Old int;
    SELECT @Old = Value FROM dbo.RAY_PlayEventLog WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID AND EventID = @EventID;
    IF @Old IS NULL
    BEGIN
        INSERT dbo.RAY_PlayEventLog (CharacterID, EventID, Value) VALUES (@CharacterID, @EventID, 1);
        SET @Value = 1;
    END
    ELSE
    BEGIN
        SET @Value = CASE WHEN @Old >= 2147483647 THEN @Old ELSE @Old + 1 END;
        UPDATE dbo.RAY_PlayEventLog SET Value = @Value WHERE CharacterID = @CharacterID AND EventID = @EventID;
    END;
    RETURN 0;
END;
GO
