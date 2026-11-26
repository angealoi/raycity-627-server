-- Guild creation, joining, leaving, authority and the guild read paths (580 GameServer / MessengerAgent / RaceAgent contracts).
-- The file holds the batches of three databases. install-recovery-guild-membership627.py splits it at the
-- "-- @@DB <name>" lines and installs each part into its own database (GameDB00 first, it owns the new tables).
--
-- Membership stays where the installed lookups already read it: GameDB00.dbo.IDX_GuildGroupList_Table, one row per
-- member (GuildIDX, GuildGroupIDX, GuildGroupRole, CharacterID). New tables only add what no column can hold:
--   RC627_GuildGroup   the four groups (types 252..255) of each guild and their authority bits
--   RC627_GuildMember  join date of a member (7 day kick limit, member list date column)
--   RC627_GuildLeave   last leave of a racer (3 day rejoin limit)
-- No row of an existing table is changed by the install. A guild that exists before the install gets its four
-- group rows here; the group number its legacy member already carries becomes that guild's master group (255).
--
-- Every procedure here ends with RETURN 0: the server treats a non-zero RETURN as a failed call
-- (0x00551200 / 0x00551270 / 0x00551300). Outcomes travel in @Result.

-- @@DB GameDB00
IF OBJECT_ID(N'dbo.RC627_GuildGroup',N'U') IS NULL
    CREATE TABLE dbo.RC627_GuildGroup (
        GuildGroupIDX int NOT NULL CONSTRAINT PK_RC627_GuildGroup PRIMARY KEY,
        GuildIDX int NOT NULL,
        GroupType tinyint NOT NULL CONSTRAINT CK_RC627_GuildGroup_Type CHECK (GroupType BETWEEN 252 AND 255),
        GroupRole tinyint NOT NULL,
        CONSTRAINT UQ_RC627_GuildGroup_Guild_Type UNIQUE (GuildIDX, GroupType)
    );
GO
IF OBJECT_ID(N'dbo.RC627_GuildMember',N'U') IS NULL
    CREATE TABLE dbo.RC627_GuildMember (
        CharacterID int NOT NULL CONSTRAINT PK_RC627_GuildMember PRIMARY KEY,
        GuildMemberIDX int IDENTITY(1,1) NOT NULL CONSTRAINT UQ_RC627_GuildMember_IDX UNIQUE,
        JoinDate smalldatetime NOT NULL
    );
GO
IF OBJECT_ID(N'dbo.RC627_GuildLeave',N'U') IS NULL
    CREATE TABLE dbo.RC627_GuildLeave (
        CharacterID int NOT NULL CONSTRAINT PK_RC627_GuildLeave PRIMARY KEY,
        GuildIDX int NOT NULL,
        LeftAt smalldatetime NOT NULL,
        SourceType tinyint NOT NULL
    );
GO
-- Groups of the guilds that exist before this install. Authority bits (0x01 invite, 0x02 kick; the only bits the
-- server tests) are 255 for the master group, 3 for managers, 0 for regular and associate members.
INSERT dbo.RC627_GuildGroup (GuildGroupIDX, GuildIDX, GroupType, GroupRole)
SELECT P.GroupIDX, G.GuildIDX, T.GroupType, T.GroupRole
  FROM dbo.IDX_GuildInfo_Table AS G
 CROSS JOIN (VALUES (252,0),(253,0),(254,3),(255,255)) AS T(GroupType, GroupRole)
 CROSS APPLY (
        SELECT CASE WHEN T.GroupType = 255 AND L.Legacy IS NOT NULL THEN L.Legacy
                    ELSE G.GuildIDX * 4 + (T.GroupType - 252) END AS GroupIDX
          FROM (SELECT MIN(M.GuildGroupIDX) AS Legacy FROM dbo.IDX_GuildGroupList_Table AS M
                 WHERE M.GuildIDX = G.GuildIDX) AS L
      ) AS P
 WHERE G.GuildIDX > 0
   AND NOT EXISTS (SELECT 1 FROM dbo.RC627_GuildGroup AS X WHERE X.GuildIDX = G.GuildIDX AND X.GroupType = T.GroupType)
   AND NOT EXISTS (SELECT 1 FROM dbo.RC627_GuildGroup AS X WHERE X.GuildGroupIDX = P.GroupIDX);
GO
CREATE PROCEDURE dbo.ChkGuildJoinMail @CharacterID int, @ApproveCharacterID int, @GuildIDX int, @Result tinyint OUTPUT
AS
BEGIN
    -- MessengerAgent guild application (0x00492910 / 0x00492EC0). Result 1 = the application mail that
    -- SendMail stored for @CharacterID (from the applicant, MailType 103, body = the guild number) is still there.
    -- The mail state is not tested: the contract does not say that a read or deleted mail ends the application.
    SET NOCOUNT ON;
    SET @Result = 0;
    IF @CharacterID IS NULL OR @ApproveCharacterID IS NULL OR @GuildIDX IS NULL RETURN 0;
    IF EXISTS (SELECT 1 FROM dbo.RC627_Mail
                WHERE CharacterID = @CharacterID AND FromCharacterID = @ApproveCharacterID AND MailType = 103
                  AND Content = CONVERT(nvarchar(20), @GuildIDX))
        SET @Result = 1;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetIncreaseGuildMember @CharacterID int, @GuildIDX int, @CarInventoryItemIDX bigint,
    @RemainNextItemCount smallint OUTPUT, @Result int OUTPUT
AS
BEGIN
    -- Accumulating expansion item (GameServer 0x00587530, GameDB00 form). One item is consumed per call. The guild
    -- needs @Step items for each increase of @Grow members; RemainNextItemCount counts the items still missing.
    -- @Step and @Grow are not in any contract (unconfirmed values).
    SET NOCOUNT ON;
    SELECT @RemainNextItemCount = 0, @Result = 1;
    IF @CharacterID IS NULL OR @GuildIDX IS NULL OR @CarInventoryItemIDX IS NULL RETURN 0;
    DECLARE @Step smallint = 10, @Grow smallint = 10;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetIncreaseGuildMember;
    BEGIN TRY
        DECLARE @Found bit = 0, @Remain int, @Max int;
        SELECT @Found = 1, @Remain = ISNULL(RemainNextItemCount, 0), @Max = ISNULL(MaxGuildMember, 0)
          FROM dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildIDX = @GuildIDX;
        IF @Found = 1
           AND EXISTS (SELECT 1 FROM dbo.IDX_GuildGroupList_Table WHERE GuildIDX = @GuildIDX AND CharacterID = @CharacterID)
           AND EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                        WHERE InventoryItemIDX = @CarInventoryItemIDX AND CharacterID = @CharacterID)
        BEGIN
            IF @Remain <= 0 SET @Remain = @Step;
            SET @Remain -= 1;
            IF @Remain = 0
            BEGIN
                SET @Max = CASE WHEN @Max + @Grow > 32767 THEN 32767 ELSE @Max + @Grow END;
                SET @Remain = @Step;
            END;
            DELETE dbo.RC_GetInventoryItem WHERE InventoryItemIDX = @CarInventoryItemIDX AND CharacterID = @CharacterID;
            UPDATE dbo.IDX_GuildInfo_Table SET RemainNextItemCount = @Remain, MaxGuildMember = @Max WHERE GuildIDX = @GuildIDX;
            SELECT @RemainNextItemCount = @Remain, @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @RemainNextItemCount = 0, @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetIncreaseGuildMember;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetGuildNameFromItem @CharacterID int, @CarInventoryItemIDX bigint, @GuildIDX int,
    @GuildName nvarchar(50), @Result tinyint OUTPUT
AS
BEGIN
    -- GameServer 0x0059C670. @Result is sent to the client unchanged as the PrSetGuildName code. The server itself
    -- answers 2 when the racer is not the master, so 2 is reused here for the same reason. Other codes are not
    -- in any contract: 0 renamed, 1 name unusable or taken, 2 not the master of this guild, 3 the item is not
    -- the racer's, 4 anything else.
    SET NOCOUNT ON;
    SET @Result = 4;
    DECLARE @Name nvarchar(50) = LTRIM(RTRIM(ISNULL(@GuildName, N'')));
    IF @CharacterID IS NULL OR @GuildIDX IS NULL OR @CarInventoryItemIDX IS NULL RETURN 0;
    IF LEN(@Name) = 0 OR LEN(@Name) > 20
    BEGIN
        SET @Result = 1;
        RETURN 0;
    END;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetGuildNameFromItem;
    BEGIN TRY
        DECLARE @Found bit = 0;
        SELECT @Found = 1 FROM dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildIDX = @GuildIDX;
        IF @Found = 0
           OR NOT EXISTS (SELECT 1 FROM dbo.IDX_GuildGroupList_Table AS M
                            JOIN dbo.RC627_GuildGroup AS G ON G.GuildGroupIDX = M.GuildGroupIDX AND G.GroupType = 255
                           WHERE M.GuildIDX = @GuildIDX AND M.CharacterID = @CharacterID)
            SET @Result = 2;
        ELSE IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                             WHERE InventoryItemIDX = @CarInventoryItemIDX AND CharacterID = @CharacterID)
            SET @Result = 3;
        ELSE IF EXISTS (SELECT 1 FROM dbo.IDX_GuildInfo_Table WHERE GuildName = @Name)
            SET @Result = 1;
        ELSE
        BEGIN
            DELETE dbo.RC_GetInventoryItem WHERE InventoryItemIDX = @CarInventoryItemIDX AND CharacterID = @CharacterID;
            UPDATE dbo.IDX_GuildInfo_Table SET GuildName = @Name WHERE GuildIDX = @GuildIDX;
            SET @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 4;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetGuildNameFromItem;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.BuyGuildItem @CharacterID int, @CharacterLevel smallint, @GuildIDX int, @StockID int, @Price int,
    @CarInventoryIDX int, @InventoryCellNo tinyint, @MaxStackCnt tinyint, @Amount tinyint, @ItemID int,
    @Bonding tinyint, @Endurance smallint, @Duration smallint, @ItemOption1 int, @ItemOption2 int, @ItemOption3 int,
    @RetAccumulateGP int OUTPUT, @RetCurrentGP int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Guild shop purchase (GameServer 0x006131D0). The server checks the rank (master or manager); the guild
    -- point balance is spent here and the item rows follow the BuyItem rules (cell stacking, expiry, ItemIDX).
    -- The server does not read the two GP values back; they are filled anyway. @Result: 0 bought, 1 refused.
    SET NOCOUNT ON;
    SELECT @RetAccumulateGP = 0, @RetCurrentGP = 0, @Result = 1;
    IF @CharacterID IS NULL OR @GuildIDX IS NULL OR @Price IS NULL OR @Price < 0 OR @ItemID IS NULL OR @ItemID <= 0
       OR @InventoryCellNo IS NULL OR @CarInventoryIDX IS NULL OR ISNULL(@Amount, 0) < 1 OR @Bonding IS NULL
       OR @Endurance IS NULL OR @ItemOption1 IS NULL OR @ItemOption2 IS NULL OR @ItemOption3 IS NULL
        RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION BuyGuildItem;
    BEGIN TRY
        DECLARE @Found bit = 0, @Accumulate int, @Current int, @Capacity int, @CellCount int, @Stack int, @Index bigint,
                @Now datetime = GETDATE(), @Left int = ISNULL(@Amount, 0);
        SELECT @Found = 1, @Accumulate = ISNULL(AccumulateGP, 0), @Current = ISNULL(CurrentGP, 0)
          FROM dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildIDX = @GuildIDX;
        SELECT @RetAccumulateGP = ISNULL(@Accumulate, 0), @RetCurrentGP = ISNULL(@Current, 0);

        IF @Found = 1 AND @Current >= @Price
           AND EXISTS (SELECT 1 FROM dbo.IDX_GuildGroupList_Table WHERE GuildIDX = @GuildIDX AND CharacterID = @CharacterID)
        BEGIN
            SELECT @Capacity = C.InventorySize
              FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID
             WHERE C.CharacterID = @CharacterID AND @CarInventoryIDX IN (C.GarageIDX, W.InventoryIDX);
            IF @Capacity IS NULL
                SELECT @Capacity = CASE L.InventoryType WHEN 1 THEN 44 ELSE V.CarInventorySize END
                  FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
                 WHERE L.CharacterID = @CharacterID AND L.InventoryItemIDX = @CarInventoryIDX;
            SELECT @CellCount = COUNT(*) FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
             WHERE CharacterID = @CharacterID AND CarInventoryIDX = @CarInventoryIDX AND InventoryCellNo = @InventoryCellNo;
            SET @Stack = CASE WHEN @MaxStackCnt > 1 THEN @MaxStackCnt ELSE 1 END;

            IF @Capacity IS NOT NULL AND @InventoryCellNo < @Capacity AND @CellCount + @Left <= @Stack
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                                WHERE CharacterID = @CharacterID AND CarInventoryIDX = @CarInventoryIDX
                                  AND InventoryCellNo = @InventoryCellNo AND ItemID <> @ItemID)
            BEGIN
                UPDATE dbo.IDX_GuildInfo_Table SET CurrentGP = @Current - @Price WHERE GuildIDX = @GuildIDX;
                WHILE @Left > 0
                BEGIN
                    INSERT dbo.RC_GetInventoryItem (
                        CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, MaxEndurance, CurEndurance,
                        ExpireDate, ItemOption1, ItemOption2, ItemOption3, Bonding
                    ) VALUES (
                        @CharacterID, @CarInventoryIDX, @InventoryCellNo, 0, @ItemID, @Endurance, @Endurance,
                        CASE WHEN @Duration > 0 THEN DATEADD(day, @Duration, @Now) ELSE CONVERT(datetime, '20790606', 112) END,
                        @ItemOption1, @ItemOption2, @ItemOption3, @Bonding
                    );
                    SET @Index = SCOPE_IDENTITY();
                    UPDATE dbo.RC_GetInventoryItem SET ItemIDX = @Index WHERE InventoryItemIDX = @Index;
                    SET @Left -= 1;
                END;
                SELECT @RetCurrentGP = @Current - @Price, @Result = 0;
            END;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION BuyGuildItem;
    END CATCH;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.EnterGame
    @AccountID int, @CharacterID int, @CurConnServerID int,
    @ClientIPPrv nvarchar(50), @ClientIPPub nvarchar(50),
    @CharacterName nvarchar(40) OUTPUT, @GarageIDX int OUTPUT, @GuildIDX int OUTPUT,
    @LastUseCarIDX int OUTPUT, @RelaxTime int OUTPUT, @GameTipLevel tinyint OUTPUT,
    @LastTutorialID tinyint OUTPUT, @InventoryErrorState tinyint OUTPUT, @ConnLogKey bigint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Only @GuildIDX differs from the previous definition: the guild of the racer (0 without one) instead of 0.
    SELECT @CharacterName = C.CharacterName, @GarageIDX = C.GarageIDX, @LastUseCarIDX = V.CarIDX,
           @LastTutorialID = COALESCE(A.LastTutorial, 0),
           @GuildIDX = ISNULL((SELECT TOP(1) L.GuildIDX FROM dbo.IDX_GuildGroupList_Table AS L
                                 JOIN dbo.IDX_GuildInfo_Table AS I ON I.GuildIDX = L.GuildIDX
                                WHERE L.CharacterID = C.CharacterID ORDER BY L.GuildIDX), 0),
           @RelaxTime = 0, @GameTipLevel = 0, @InventoryErrorState = 0, @ConnLogKey = 0
      FROM dbo.RC_CharacterInfo AS C
      JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID = C.AccountID
      JOIN dbo.RC_CarInfo AS V ON V.CharacterID = C.CharacterID AND V.CarIDX = C.LastUseCarIDX
     WHERE C.CharacterID = @CharacterID AND C.AccountID = @AccountID;
    IF @@ROWCOUNT <> 1
        THROW 50031, 'The account does not own the selected character and its last vehicle.', 1;
END;

-- @@DB GlobalAccount
IF OBJECT_ID(N'dbo.RC627_GuildDailyLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_GuildDailyLog (
        GuildIDX int NOT NULL,
        CharacterID int NOT NULL,
        ActionType tinyint NOT NULL,
        LogDate date NOT NULL,
        UpdateSource tinyint NOT NULL,
        RecordedAt datetime NOT NULL,
        CONSTRAINT PK_RC627_GuildDailyLog PRIMARY KEY (GuildIDX, CharacterID, ActionType, LogDate)
    );
GO
IF OBJECT_ID(N'dbo.RC627_GuildPlayLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_GuildPlayLog (
        PlayLogIDX int IDENTITY(1,1) NOT NULL CONSTRAINT PK_RC627_GuildPlayLog PRIMARY KEY,
        GuildIDX int NOT NULL,
        CharacterID int NOT NULL,
        CharacterName nvarchar(50) NOT NULL,
        PlayLogMessage nvarchar(500) NOT NULL,
        PlayLogState tinyint NOT NULL,
        RecordedAt datetime NOT NULL
    );
GO
IF OBJECT_ID(N'dbo.RC627_GuildBattleLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_GuildBattleLog (
        BattleLogIDX int IDENTITY(1,1) NOT NULL CONSTRAINT PK_RC627_GuildBattleLog PRIMARY KEY,
        GuildIDX int NOT NULL,
        GuildLevel smallint NOT NULL,
        MemberCount tinyint NOT NULL,
        MatchPoint int NOT NULL,
        RivalGuildIDX int NOT NULL,
        RivalGuildLevel smallint NOT NULL,
        RivalGuildName nvarchar(50) NOT NULL,
        RivalGuildMember tinyint NOT NULL,
        RivalMatchPoint int NOT NULL,
        MatchResult tinyint NOT NULL,
        RecordedAt datetime NOT NULL
    );
GO
CREATE PROCEDURE dbo.AddGuild @CharacterID int, @GuildName nvarchar(50), @MaxGuildMember smallint, @Commission int,
    @GuildMasterGender tinyint, @RetGuildIDX int OUTPUT, @RetCharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- PqMakeGuild (GameServer 0x00583A20). @Result: 0 created, 1 the name is taken, 2 not enough money,
    -- 3 the racer already belongs to a guild, 4 anything else (the server shows "creation failed").
    -- @RetCharacterMoney is the balance after the commission. @MaxGuildMember is the server's InitGuildCount from
    -- GetCountryRelease, which is 0 here; 0 falls back to 20 (not in any contract). The master group number is
    -- GuildIDX * 4 + 3, the other groups follow the same GuildIDX * 4 + (type - 252) rule.
    SET NOCOUNT ON;
    SELECT @RetGuildIDX = 0, @RetCharacterMoney = 0, @Result = 4;
    DECLARE @Name nvarchar(50) = LTRIM(RTRIM(ISNULL(@GuildName, N'')));
    IF @CharacterID IS NULL OR LEN(@Name) = 0 OR LEN(@Name) > 20 OR ISNULL(@Commission, -1) < 0 RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION AddGuild;
    BEGIN TRY
        DECLARE @Found bit = 0, @Money int, @Guild int, @MasterGroup int;
        SELECT @Found = 1, @Money = ISNULL(CharacterMoney, 0)
          FROM GameDB00.dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        IF @Found = 1 SET @RetCharacterMoney = @Money;

        IF @Found = 0
            SET @Result = 4;
        ELSE IF EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID)
            SET @Result = 3;
        ELSE IF EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildName = @Name)
            SET @Result = 1;
        ELSE IF @Money < @Commission
            SET @Result = 2;
        ELSE
        BEGIN
            SELECT @Guild = ISNULL(MAX(X.V), 0) + 1 FROM (
                SELECT MAX(GuildIDX) AS V FROM GameDB00.dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK)
                UNION ALL SELECT MAX(GuildIDX) FROM GameDB00.dbo.IDX_GuildGroupList_Table WITH (UPDLOCK, HOLDLOCK)
                UNION ALL SELECT MAX(GuildIDX) FROM GameDB00.dbo.RC627_GuildGroup WITH (UPDLOCK, HOLDLOCK)
                UNION ALL SELECT MAX(GuildIDX) FROM GameDB00.dbo.RC627_GuildLeave WITH (UPDLOCK, HOLDLOCK)
            ) AS X;
            SET @MasterGroup = @Guild * 4 + 3;

            INSERT GameDB00.dbo.IDX_GuildInfo_Table (
                GuildIDX, GuildName, GuildMessage, MaxGuildMember, CurGuildMember, RemainNextItemCount,
                GuildLevel, GuildExp, AccumulateGP, CurrentGP
            ) VALUES (@Guild, @Name, N'', CASE WHEN @MaxGuildMember > 0 THEN @MaxGuildMember ELSE 20 END, 1, 0, 1, 0, 0, 0);
            INSERT GameDB00.dbo.RC627_GuildGroup (GuildGroupIDX, GuildIDX, GroupType, GroupRole)
            VALUES (@Guild * 4, @Guild, 252, 0), (@Guild * 4 + 1, @Guild, 253, 0),
                   (@Guild * 4 + 2, @Guild, 254, 3), (@MasterGroup, @Guild, 255, 255);
            INSERT GameDB00.dbo.IDX_GuildGroupList_Table (GuildIDX, GuildGroupIDX, GuildGroupRole, CharacterID)
            VALUES (@Guild, @MasterGroup, 255, @CharacterID);
            DELETE GameDB00.dbo.RC627_GuildMember WHERE CharacterID = @CharacterID;
            INSERT GameDB00.dbo.RC627_GuildMember (CharacterID, JoinDate) VALUES (@CharacterID, CONVERT(smalldatetime, GETDATE()));
            DELETE GameDB00.dbo.RC627_GuildLeave WHERE CharacterID = @CharacterID;

            UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterMoney = CharacterMoney - @Commission WHERE CharacterID = @CharacterID;
            SELECT @RetGuildIDX = @Guild, @RetCharacterMoney = @Money - @Commission, @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @RetGuildIDX = 0, @Result = 4;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION AddGuild;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.AddGuildMember @GuildGroupIDX int, @CharacterID int, @RetGuildIDX int OUTPUT,
    @RetGuildMemberIDX int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- GameServer 0x00585540 and MessengerAgent 0x00492EC0. @GuildGroupIDX is the associate group (252) of the guild.
    -- @Result: 0 joined, 1 the racer already belongs to a guild, 2 the guild is full, 3 the racer left a guild less
    -- than 3 days ago, 4 anything else (unknown group, unknown racer).
    SET NOCOUNT ON;
    SELECT @RetGuildIDX = 0, @RetGuildMemberIDX = 0, @Result = 4;
    IF @GuildGroupIDX IS NULL OR @CharacterID IS NULL RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION AddGuildMember;
    BEGIN TRY
        DECLARE @Guild int, @Type tinyint, @Role tinyint, @GuildFound bit = 0, @Max int, @Count int;
        SELECT @Guild = GuildIDX, @Type = GroupType, @Role = GroupRole
          FROM GameDB00.dbo.RC627_GuildGroup WITH (UPDLOCK, HOLDLOCK) WHERE GuildGroupIDX = @GuildGroupIDX;
        SELECT @GuildFound = 1, @Max = ISNULL(MaxGuildMember, 0)
          FROM GameDB00.dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildIDX = @Guild;
        SELECT @Count = COUNT(*) FROM GameDB00.dbo.IDX_GuildGroupList_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildIDX = @Guild;

        IF @Guild IS NULL OR @GuildFound = 0 OR @Type = 255
           OR NOT EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID)
            SET @Result = 4;
        ELSE IF EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table WHERE CharacterID = @CharacterID)
            SET @Result = 1;
        ELSE IF @Count >= @Max
            SET @Result = 2;
        ELSE IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC627_GuildLeave
                         WHERE CharacterID = @CharacterID AND LeftAt > DATEADD(day, -3, GETDATE()))
            SET @Result = 3;
        ELSE
        BEGIN
            INSERT GameDB00.dbo.IDX_GuildGroupList_Table (GuildIDX, GuildGroupIDX, GuildGroupRole, CharacterID)
            VALUES (@Guild, @GuildGroupIDX, @Role, @CharacterID);
            DELETE GameDB00.dbo.RC627_GuildMember WHERE CharacterID = @CharacterID;
            INSERT GameDB00.dbo.RC627_GuildMember (CharacterID, JoinDate) VALUES (@CharacterID, CONVERT(smalldatetime, GETDATE()));
            DELETE GameDB00.dbo.RC627_GuildLeave WHERE CharacterID = @CharacterID;
            UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurGuildMember = @Count + 1 WHERE GuildIDX = @Guild;
            SELECT @RetGuildIDX = @Guild, @Result = 0,
                   @RetGuildMemberIDX = (SELECT GuildMemberIDX FROM GameDB00.dbo.RC627_GuildMember WHERE CharacterID = @CharacterID);
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @RetGuildIDX = 0, @RetGuildMemberIDX = 0, @Result = 4;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION AddGuildMember;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.DelGuildMember @GuildGroupIDX int, @CharacterID int, @SourceType tinyint, @IsClose tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- PqQuitGuild (GameServer 0x00585AE0). @SourceType 1 = the racer leaves, 2 = the racer is kicked.
    -- @IsClose = 1 dissolves the guild (master alone). The server tells only 0 from the rest, and 2 from the rest
    -- on a kick (answered as "too early"). @Result: 0 done, 1 not a member of that group or not allowed
    -- (the master cannot leave without closing, only the master closes), 2 kick of a member who joined less than
    -- 7 days ago, 3 the guild still has other members, 4 anything else.
    SET NOCOUNT ON;
    SET @Result = 4;
    IF @GuildGroupIDX IS NULL OR @CharacterID IS NULL OR ISNULL(@SourceType, 0) NOT IN (1, 2) OR @IsClose IS NULL RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION DelGuildMember;
    BEGIN TRY
        DECLARE @Guild int, @Type tinyint, @Joined smalldatetime, @Others int;
        SELECT @Guild = M.GuildIDX, @Type = G.GroupType
          FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M WITH (UPDLOCK, HOLDLOCK)
          JOIN GameDB00.dbo.RC627_GuildGroup AS G ON G.GuildGroupIDX = M.GuildGroupIDX AND G.GuildIDX = M.GuildIDX
         WHERE M.CharacterID = @CharacterID AND M.GuildGroupIDX = @GuildGroupIDX;
        SELECT @Joined = JoinDate FROM GameDB00.dbo.RC627_GuildMember WHERE CharacterID = @CharacterID;
        SELECT @Others = COUNT(*) FROM GameDB00.dbo.IDX_GuildGroupList_Table WITH (UPDLOCK, HOLDLOCK)
         WHERE GuildIDX = @Guild AND CharacterID <> @CharacterID;

        IF @Guild IS NULL
            SET @Result = 1;
        ELSE IF @IsClose = 1
        BEGIN
            IF @Type <> 255 OR @SourceType <> 1
                SET @Result = 1;
            ELSE IF @Others > 0
                SET @Result = 3;
            ELSE
            BEGIN
                DELETE GameDB00.dbo.IDX_GuildGroupList_Table WHERE GuildIDX = @Guild AND CharacterID = @CharacterID;
                DELETE GameDB00.dbo.RC627_GuildMember WHERE CharacterID = @CharacterID;
                DELETE GameDB00.dbo.RC627_GuildGroup WHERE GuildIDX = @Guild;
                DELETE GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX = @Guild;
                SET @Result = 0;
            END;
        END
        ELSE IF @Type = 255
            SET @Result = 1;
        ELSE IF @SourceType = 2 AND @Joined IS NOT NULL AND DATEDIFF(day, @Joined, GETDATE()) < 7
            SET @Result = 2;
        ELSE
        BEGIN
            DELETE GameDB00.dbo.IDX_GuildGroupList_Table WHERE GuildIDX = @Guild AND CharacterID = @CharacterID;
            DELETE GameDB00.dbo.RC627_GuildMember WHERE CharacterID = @CharacterID;
            UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurGuildMember = @Others WHERE GuildIDX = @Guild;
            UPDATE GameDB00.dbo.RC627_GuildLeave
               SET GuildIDX = @Guild, LeftAt = CONVERT(smalldatetime, GETDATE()), SourceType = @SourceType
             WHERE CharacterID = @CharacterID;
            IF @@ROWCOUNT = 0
                INSERT GameDB00.dbo.RC627_GuildLeave (CharacterID, GuildIDX, LeftAt, SourceType)
                VALUES (@CharacterID, @Guild, CONVERT(smalldatetime, GETDATE()), @SourceType);
            SET @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 4;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION DelGuildMember;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.ChkGuildJoinDate @GuildGroupIDX int, @CharacterID int, @PastJoinDate smallint OUTPUT
AS
BEGIN
    -- Days since the racer joined the guild (GameServer 0x00585AE0 refuses a kick below 7). A racer without a
    -- recorded join date, or that is not in the group, counts as 32767 days.
    SET NOCOUNT ON;
    SET @PastJoinDate = 32767;
    SELECT @PastJoinDate = CONVERT(smallint, CASE WHEN D.Days > 32767 THEN 32767 WHEN D.Days < 0 THEN 0 ELSE D.Days END)
      FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M
      JOIN GameDB00.dbo.RC627_GuildMember AS J ON J.CharacterID = M.CharacterID
     CROSS APPLY (SELECT DATEDIFF(day, J.JoinDate, GETDATE()) AS Days) AS D
     WHERE M.CharacterID = @CharacterID AND M.GuildGroupIDX = @GuildGroupIDX;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetGuildMaster @OldMasterCharacterID int, @NewMasterCharacterID int, @GuildMasterGroupIDX int,
    @GuildUserGroupIDX int, @Result tinyint OUTPUT
AS
BEGIN
    -- PqSetGuildMaster (GameServer 0x00586E20). The old master moves to @GuildUserGroupIDX, the new master to
    -- @GuildMasterGroupIDX. @Result: 0 done, 1 refused (the old master must be in the master group, the new master
    -- in the same guild, the user group a non-master group of that guild).
    SET NOCOUNT ON;
    SET @Result = 1;
    IF @OldMasterCharacterID IS NULL OR @NewMasterCharacterID IS NULL OR @GuildMasterGroupIDX IS NULL
       OR @GuildUserGroupIDX IS NULL OR @OldMasterCharacterID = @NewMasterCharacterID RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetGuildMaster;
    BEGIN TRY
        DECLARE @Guild int, @MasterRole tinyint, @UserRole tinyint;
        SELECT @Guild = M.GuildIDX, @MasterRole = G.GroupRole
          FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M WITH (UPDLOCK, HOLDLOCK)
          JOIN GameDB00.dbo.RC627_GuildGroup AS G ON G.GuildGroupIDX = M.GuildGroupIDX AND G.GroupType = 255
         WHERE M.CharacterID = @OldMasterCharacterID AND M.GuildGroupIDX = @GuildMasterGroupIDX;
        SELECT @UserRole = GroupRole FROM GameDB00.dbo.RC627_GuildGroup
         WHERE GuildGroupIDX = @GuildUserGroupIDX AND GuildIDX = @Guild AND GroupType < 255;

        IF @Guild IS NOT NULL AND @UserRole IS NOT NULL
           AND EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table WITH (UPDLOCK, HOLDLOCK)
                        WHERE CharacterID = @NewMasterCharacterID AND GuildIDX = @Guild)
        BEGIN
            UPDATE GameDB00.dbo.IDX_GuildGroupList_Table
               SET GuildGroupIDX = @GuildMasterGroupIDX, GuildGroupRole = @MasterRole
             WHERE CharacterID = @NewMasterCharacterID AND GuildIDX = @Guild;
            IF @@ROWCOUNT <> 1 THROW 50801, 'The new master changed while the guild master was handed over.', 1;
            UPDATE GameDB00.dbo.IDX_GuildGroupList_Table
               SET GuildGroupIDX = @GuildUserGroupIDX, GuildGroupRole = @UserRole
             WHERE CharacterID = @OldMasterCharacterID AND GuildIDX = @Guild;
            IF @@ROWCOUNT <> 1 THROW 50802, 'The old master changed while the guild master was handed over.', 1;
            SET @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetGuildMaster;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetGuildMemberGroup @CharacterID int, @SourceGuildGroupIDX int, @TargetGuildGroupIDX int,
    @Result tinyint OUTPUT
AS
BEGIN
    -- PqNominateGuildMember (GameServer 0x005871B0). Moves a member between the non-master groups of one guild.
    -- The server does not send who asks, so only the group rules can be checked here. @Result: 0 done, 1 refused.
    SET NOCOUNT ON;
    SET @Result = 1;
    IF @CharacterID IS NULL OR @SourceGuildGroupIDX IS NULL OR @TargetGuildGroupIDX IS NULL RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetGuildMemberGroup;
    BEGIN TRY
        DECLARE @Guild int, @TargetRole tinyint;
        SELECT @Guild = M.GuildIDX
          FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M WITH (UPDLOCK, HOLDLOCK)
          JOIN GameDB00.dbo.RC627_GuildGroup AS G ON G.GuildGroupIDX = M.GuildGroupIDX AND G.GroupType < 255
         WHERE M.CharacterID = @CharacterID AND M.GuildGroupIDX = @SourceGuildGroupIDX;
        SELECT @TargetRole = GroupRole FROM GameDB00.dbo.RC627_GuildGroup
         WHERE GuildGroupIDX = @TargetGuildGroupIDX AND GuildIDX = @Guild AND GroupType < 255;

        IF @Guild IS NOT NULL AND @TargetRole IS NOT NULL
        BEGIN
            UPDATE GameDB00.dbo.IDX_GuildGroupList_Table
               SET GuildGroupIDX = @TargetGuildGroupIDX, GuildGroupRole = @TargetRole
             WHERE CharacterID = @CharacterID AND GuildIDX = @Guild;
            IF @@ROWCOUNT <> 1 THROW 50803, 'The member changed while the group was changed.', 1;
            SET @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetGuildMemberGroup;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.ChkGuildDailyLog @GuildIDX int, @UpdateSource tinyint, @CharacterID int, @ActionType tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Once a day per guild member and action (GameServer 0x0065DAC0 fuel tax, MessengerAgent 0x004A0360 login bonus).
    -- @Result 0 = first time today, recorded now; 1 = already taken today, or the racer is not in that guild.
    SET NOCOUNT ON;
    SET @Result = 1;
    IF @GuildIDX IS NULL OR @UpdateSource IS NULL OR @CharacterID IS NULL OR @ActionType IS NULL RETURN 0;
    IF NOT EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table WHERE GuildIDX = @GuildIDX AND CharacterID = @CharacterID)
        RETURN 0;
    BEGIN TRY
        DECLARE @Today date = CONVERT(date, GETDATE());
        INSERT dbo.RC627_GuildDailyLog (GuildIDX, CharacterID, ActionType, LogDate, UpdateSource, RecordedAt)
        SELECT @GuildIDX, @CharacterID, @ActionType, @Today, @UpdateSource, GETDATE()
         WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_GuildDailyLog WITH (UPDLOCK, HOLDLOCK)
                            WHERE GuildIDX = @GuildIDX AND CharacterID = @CharacterID AND ActionType = @ActionType
                              AND LogDate = @Today);
        IF @@ROWCOUNT = 1 SET @Result = 0;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetIncreaseGuildMember @CharacterID int, @GuildIDX int, @ItemIDX bigint, @MaxGuildMember smallint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Expansion item with a fixed new size (GameServer 0x00587530, GlobalAccount form). The server has already
    -- checked the size range and the guild level; it deletes the item only from its own memory, so the item row is
    -- deleted here (@ItemIDX is the item instance, equal to InventoryItemIDX for every row the recovery created).
    -- @Result: 0 raised, 1 refused (not a member, size not larger than the present one, item not the racer's).
    SET NOCOUNT ON;
    SET @Result = 1;
    IF @CharacterID IS NULL OR @GuildIDX IS NULL OR @ItemIDX IS NULL OR ISNULL(@MaxGuildMember, 0) <= 0 RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetIncreaseGuildMember;
    BEGIN TRY
        DECLARE @Found bit = 0, @Max int, @Row bigint;
        SELECT @Found = 1, @Max = ISNULL(MaxGuildMember, 0)
          FROM GameDB00.dbo.IDX_GuildInfo_Table WITH (UPDLOCK, HOLDLOCK) WHERE GuildIDX = @GuildIDX;
        SELECT TOP(1) @Row = InventoryItemIDX FROM GameDB00.dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
         WHERE CharacterID = @CharacterID AND ItemIDX = @ItemIDX ORDER BY InventoryItemIDX;
        IF @Row IS NULL
            SELECT TOP(1) @Row = InventoryItemIDX FROM GameDB00.dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
             WHERE CharacterID = @CharacterID AND InventoryItemIDX = @ItemIDX;

        IF @Found = 1 AND @MaxGuildMember > @Max AND @Row IS NOT NULL
           AND EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table WHERE GuildIDX = @GuildIDX AND CharacterID = @CharacterID)
        BEGIN
            DELETE GameDB00.dbo.RC_GetInventoryItem WHERE InventoryItemIDX = @Row;
            UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET MaxGuildMember = @MaxGuildMember WHERE GuildIDX = @GuildIDX;
            SET @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetIncreaseGuildMember;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.NW_AddGuildPlayLog @GuildIDX int, @CharacterID int, @CharacterName nvarchar(50),
    @GuildPlayLogMessage nvarchar(500), @GuildPlayLogState tinyint, @Result tinyint OUTPUT
AS
BEGIN
    -- Guild play log written by the item and race events (GameServer 0x00584100). The server retries up to 5 times
    -- until it gets 0.
    SET NOCOUNT ON;
    SET @Result = 1;
    IF @GuildIDX IS NULL OR @CharacterID IS NULL OR @GuildPlayLogState IS NULL RETURN 0;
    BEGIN TRY
        INSERT dbo.RC627_GuildPlayLog (GuildIDX, CharacterID, CharacterName, PlayLogMessage, PlayLogState, RecordedAt)
        VALUES (@GuildIDX, @CharacterID, ISNULL(@CharacterName, N''), ISNULL(@GuildPlayLogMessage, N''), @GuildPlayLogState, GETDATE());
        SET @Result = 0;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.AddGuildBattleLog @GuildIDX int, @GuildLevel smallint, @MemberCount tinyint, @MatchPoint int,
    @RivalGuildIDX int, @RivalGuildLevel smallint, @RivalGuildName nvarchar(50), @RivalGuildMember tinyint,
    @RivalMatchPoint int, @MatchResult tinyint
AS
BEGIN
    -- Guild battle settlement record (RaceAgent 0x00488AC0). No output; the race server ignores the outcome.
    SET NOCOUNT ON;
    IF @GuildIDX IS NULL OR @RivalGuildIDX IS NULL RETURN 0;
    INSERT dbo.RC627_GuildBattleLog (GuildIDX, GuildLevel, MemberCount, MatchPoint, RivalGuildIDX, RivalGuildLevel,
                                     RivalGuildName, RivalGuildMember, RivalMatchPoint, MatchResult, RecordedAt)
    VALUES (@GuildIDX, ISNULL(@GuildLevel, 0), ISNULL(@MemberCount, 0), ISNULL(@MatchPoint, 0), @RivalGuildIDX,
            ISNULL(@RivalGuildLevel, 0), ISNULL(@RivalGuildName, N''), ISNULL(@RivalGuildMember, 0),
            ISNULL(@RivalMatchPoint, 0), ISNULL(@MatchResult, 0), GETDATE());
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.GetGuildGroupList @GuildIDX int, @GuildName nvarchar(20) OUTPUT, @GuildMessage nvarchar(500) OUTPUT,
    @MaxGuildMember smallint OUTPUT, @CurGuildMember smallint OUTPUT
AS
BEGIN
    -- Guild header through the OUT arguments, then the four groups: (GuildGroupIDX int, authority tinyint,
    -- group type int 252..255). GameServer 0x00584370 and MessengerAgent 0x00490D60 read the third column as the
    -- group type; the previous definition returned CharacterID there.
    SET NOCOUNT ON;
    SELECT @GuildName = N'', @GuildMessage = N'', @MaxGuildMember = 0, @CurGuildMember = 0;
    SELECT @GuildName = ISNULL(GuildName, N''), @GuildMessage = ISNULL(GuildMessage, N''),
           @MaxGuildMember = ISNULL(MaxGuildMember, 0), @CurGuildMember = ISNULL(CurGuildMember, 0)
      FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX = @GuildIDX;

    SELECT CONVERT(int, G.GuildGroupIDX) AS GuildGroupIDX, CONVERT(tinyint, G.GroupRole) AS GuildGroupRole,
           CONVERT(int, G.GroupType) AS GuildGroupType
      FROM GameDB00.dbo.RC627_GuildGroup AS G
     WHERE G.GuildIDX = @GuildIDX
     ORDER BY G.GroupType;
END;
GO
ALTER PROCEDURE dbo.GetGuildMemberList @GuildIDX int
AS
BEGIN
    -- The real members of the guild. Column order and types follow the native row class (GameServer 0x005D0590):
    -- GuildMemberIDX (discarded by the server), GuildGroupIDX, CharacterID, CharacterName, CharacterLevel,
    -- online flag (0: the server tracks connections itself), join date, then five columns whose meaning is not in
    -- any contract (0). A member without a recorded join date shows 1900-01-01.
    SET NOCOUNT ON;
    SELECT CONVERT(int, ISNULL(J.GuildMemberIDX, M.CharacterID)) AS GuildMemberIDX,
           CONVERT(int, M.GuildGroupIDX) AS GuildGroupIDX,
           CONVERT(int, M.CharacterID) AS CharacterID,
           CONVERT(nvarchar(50), ISNULL(C.CharacterName, N'')) AS CharacterName,
           CONVERT(smallint, CASE WHEN C.CharacterLevel > 32767 THEN 32767 WHEN C.CharacterLevel < 0 THEN 0
                                  ELSE ISNULL(C.CharacterLevel, 0) END) AS CharacterLevel,
           CONVERT(tinyint, 0) AS IsOnline,
           CONVERT(smalldatetime, ISNULL(J.JoinDate, CONVERT(smalldatetime, '19000101', 112))) AS JoinDate,
           CONVERT(int, 0) AS Column08,
           CONVERT(tinyint, 0) AS Column09,
           CONVERT(int, 0) AS Column10,
           CONVERT(int, 0) AS Column11,
           CONVERT(tinyint, 0) AS Column12
      FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M
      LEFT JOIN GameDB00.dbo.RC_CharacterInfo AS C ON C.CharacterID = M.CharacterID
      LEFT JOIN GameDB00.dbo.RC627_GuildMember AS J ON J.CharacterID = M.CharacterID
      LEFT JOIN GameDB00.dbo.RC627_GuildGroup AS G ON G.GuildGroupIDX = M.GuildGroupIDX
     WHERE M.GuildIDX = @GuildIDX
     ORDER BY ISNULL(G.GroupType, 0) DESC, M.CharacterID;
END;
