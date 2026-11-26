-- Wave 3, file 6 (written 2026-11-25, NOT INSTALLED): MessengerAgent guild skill undo (UndoGuildSkill,
-- UndoAllGuildSkill, UndoGuildSkillImprove), Facebook publish list (AddFacebook, GetFacebook, SetFacebook) and the
-- GM kick list (GS_GetLockUserList). 'new' rows of db-gap\agents\worklist-agents.csv and db-gap\worklist.csv; headers
-- from the contract CSVs. Tables are RC627_, created with IF OBJECT_ID ... IS NULL. Install after guild-progression627.sql
-- (RC627_GuildSkill, RC627_GuildSkillImprove, IDX_GuildInfo_Table are its tables).
--
-- Arbitrary rules (add to features\arbitrary-rules.csv):
--  C1 Guild skill undo: the server sends the guild points to give back (@GuildPoint, computed from its own price table);
--     the skill rows are removed and the points are added to GameDB00.IDX_GuildInfo_Table.CurrentGP. @RetGuildPoint is
--     the new balance. UndoGuildSkill removes the improvements of the skill when @IncludeSkillImprove=1.
--     UndoGuildSkillImprove lowers the improve level by one (removes the row at level 1) and returns the new level.
--     Result 0 ok, 1 the skill/improvement does not exist or the guild is unknown (nothing changes).
--  C2 Facebook publish list: RC627_Facebook, state 0 waiting, 1 published, 9 deleted; an entry expires 30 days after it
--     was added (GetFacebook still returns it; MessengerAgent closes expired ones with SetFacebook).
--  C3 GS_GetLockUserList: accounts that are banned (RC_Account.Ban<>0) and still marked as logged in (Session=1): the
--     GameServer kicks them. @BasePeriod is not used (the contract has no lock date column).

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
CREATE OR ALTER PROCEDURE dbo.GS_GetLockUserList
    @BasePeriod smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(int,AccountID) FROM dbo.RC_Account WHERE Ban<>0 AND Session=1 ORDER BY AccountID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.UndoGuildSkill
    @GuildIDX int,
    @SkillID smallint,
    @GuildPoint int,
    @IncludeSkillImprove tinyint,
    @Result tinyint OUTPUT,
    @RetGuildPoint int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1, @RetGuildPoint=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION UndoSkill;
    BEGIN TRY
        IF NOT EXISTS(SELECT 1 FROM dbo.RC627_GuildSkill WITH(UPDLOCK,HOLDLOCK) WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID)
            THROW 50692, 'The guild skill does not exist.', 1;
        -- RC627_GuildSkillImprove has a foreign key to RC627_GuildSkill: improvements are removed first. With
        -- @IncludeSkillImprove=0 a skill that still has improvements cannot be removed alone (refusal, Result 1).
        IF @IncludeSkillImprove=1
            DELETE FROM dbo.RC627_GuildSkillImprove WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID;
        ELSE IF EXISTS(SELECT 1 FROM dbo.RC627_GuildSkillImprove WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID)
            THROW 50692, 'The guild skill still has improvements.', 1;
        DELETE FROM dbo.RC627_GuildSkill WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID;
        DECLARE @Changed TABLE(Balance int);
        UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=CONVERT(int,CASE
                 WHEN CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint<0 THEN 0
                 WHEN CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint>2147483647 THEN 2147483647
                 ELSE CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint END)
        OUTPUT inserted.CurrentGP INTO @Changed WHERE GuildIDX=@GuildIDX;
        IF NOT EXISTS(SELECT 1 FROM @Changed) THROW 50692, 'The guild for the skill undo does not exist.', 1;
        SELECT @RetGuildPoint=Balance FROM @Changed;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION UndoSkill;
        -- a missing skill is a normal refusal (Result 1); only unexpected errors are raised
        IF ERROR_NUMBER()=50692 BEGIN SET @Result=1; RETURN 0; END;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.UndoAllGuildSkill
    @GuildIDX int,
    @GuildPoint int,
    @Result tinyint OUTPUT,
    @RetGuildPoint int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1, @RetGuildPoint=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION UndoAll;
    BEGIN TRY
        IF NOT EXISTS(SELECT 1 FROM dbo.RC627_GuildSkill WITH(UPDLOCK,HOLDLOCK) WHERE GuildIDX=@GuildIDX)
            THROW 50692, 'The guild has no skill to undo.', 1;
        DELETE FROM dbo.RC627_GuildSkillImprove WHERE GuildIDX=@GuildIDX;
        DELETE FROM dbo.RC627_GuildSkill WHERE GuildIDX=@GuildIDX;
        DECLARE @Changed TABLE(Balance int);
        UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=CONVERT(int,CASE
                 WHEN CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint<0 THEN 0
                 WHEN CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint>2147483647 THEN 2147483647
                 ELSE CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint END)
        OUTPUT inserted.CurrentGP INTO @Changed WHERE GuildIDX=@GuildIDX;
        IF NOT EXISTS(SELECT 1 FROM @Changed) THROW 50692, 'The guild for the skill undo does not exist.', 1;
        SELECT @RetGuildPoint=Balance FROM @Changed;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION UndoAll;
        -- a missing skill is a normal refusal (Result 1); only unexpected errors are raised
        IF ERROR_NUMBER()=50692 BEGIN SET @Result=1; RETURN 0; END;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.UndoGuildSkillImprove
    @GuildIDX int,
    @SkillID smallint,
    @ImproveType tinyint,
    @GuildPoint int,
    @Result tinyint OUTPUT,
    @RetGuildPoint int OUTPUT,
    @RetImproveLevel smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1, @RetGuildPoint=0, @RetImproveLevel=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION UndoImp;
    BEGIN TRY
        DECLARE @Level smallint;
        SELECT @Level=ImproveLevel FROM dbo.RC627_GuildSkillImprove WITH(UPDLOCK,HOLDLOCK)
         WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID AND ImproveType=@ImproveType;
        IF @Level IS NULL THROW 50692, 'The guild skill improvement does not exist.', 1;
        IF @Level<=1
        BEGIN
            DELETE FROM dbo.RC627_GuildSkillImprove WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID AND ImproveType=@ImproveType;
            SET @RetImproveLevel=0;
        END
        ELSE
        BEGIN
            UPDATE dbo.RC627_GuildSkillImprove SET ImproveLevel=ImproveLevel-1
             WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID AND ImproveType=@ImproveType;
            SET @RetImproveLevel=@Level-1;
        END;
        DECLARE @Changed TABLE(Balance int);
        UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=CONVERT(int,CASE
                 WHEN CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint<0 THEN 0
                 WHEN CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint>2147483647 THEN 2147483647
                 ELSE CONVERT(bigint,ISNULL(CurrentGP,0))+@GuildPoint END)
        OUTPUT inserted.CurrentGP INTO @Changed WHERE GuildIDX=@GuildIDX;
        IF NOT EXISTS(SELECT 1 FROM @Changed) THROW 50692, 'The guild for the skill undo does not exist.', 1;
        SELECT @RetGuildPoint=Balance FROM @Changed;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION UndoImp;
        -- a missing skill is a normal refusal (Result 1); only unexpected errors are raised
        IF ERROR_NUMBER()=50692 BEGIN SET @Result=1; RETURN 0; END;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO

-- @@DATABASE GameEvent
USE [GameEvent]
GO
IF OBJECT_ID(N'dbo.RC627_Facebook',N'U') IS NULL
    CREATE TABLE dbo.RC627_Facebook (
        FacebookIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        PublishType tinyint NOT NULL,
        Content nvarchar(2000) NOT NULL,
        ImageName nvarchar(200) NOT NULL,
        FacebookState tinyint NOT NULL,
        CreatedAt smalldatetime NOT NULL DEFAULT(GETDATE()),
        ExpireAt smalldatetime NOT NULL DEFAULT(DATEADD(day,30,GETDATE()))
    );
GO
CREATE OR ALTER PROCEDURE dbo.AddFacebook
    @CharacterID int,
    @PublishType tinyint,
    @Content nvarchar(2000),
    @ImageName nvarchar(200),
    @FacebookState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_Facebook(CharacterID,PublishType,Content,ImageName,FacebookState)
    VALUES(@CharacterID,@PublishType,@Content,@ImageName,@FacebookState);
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetFacebook
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT FacebookIDX, CharacterID, PublishType, CONVERT(nvarchar(2000),Content), CONVERT(nvarchar(200),ImageName),
           FacebookState, CreatedAt, ExpireAt
      FROM dbo.RC627_Facebook WHERE CharacterID=@CharacterID AND FacebookState<>9 ORDER BY FacebookIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetFacebook
    @FacebookIDX int,
    @CharacterID int,
    @FacebookState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_Facebook SET FacebookState=@FacebookState WHERE FacebookIDX=@FacebookIDX AND CharacterID=@CharacterID;
    RETURN 0;
END;
GO
