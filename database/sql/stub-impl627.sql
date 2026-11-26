-- Wave 3, file 2 (written 2026-11-25, NOT INSTALLED): real bodies for the procedures that the earlier recovery left as
-- empty or constant stubs (db-gap worklist action "rewrite-stub"), plus the tables they need (all new tables are RC627_,
-- created with IF OBJECT_ID ... IS NULL; nothing existing is altered, dropped or deleted).
-- Headers are the contract headers (contracts-gs-*.csv, agents\contracts-agents-*.csv, CenterServer\db-contracts.csv).
-- Installed by install-recovery-wave3.py (--file stub-impl627); it must run after worklist-new627-a.sql, whose capsule
-- and coupon tables (GameEvent.RC627_CapsuleReward / RC627_CapsuleMachine, GameCoupon.RC627_Coupon*) these procedures read.
--
-- Rules the author chose (nothing in the 590 backup defines them; every one is an "arbitrary rule" to add to
-- features\arbitrary-rules.csv):
--  A1 Account session: Login marks RC_Account.Session=1 and writes RC627_AccountSession; LogOut clears it.
--  A2 Anti-addiction time (CN/HK only) is kept per account in RC627_AntiAddict.
--  A3 Bonus time list (BonusEventSystem, RaceAgent) is the table RC627_BonusTime; no event is seeded.
--  A4 PC-bang IP list (CenterServer ICafe map) is the table RC627_ICafeIP; empty = no PC bang.
--  A5 GetCountryRelease: MaxLevel 50, MaxCarLevel 200 (features\22-level-tables.md), guild counts 0/0 as in the 590 text.
--  A6 Ability point types 1/2/3 = AcquirePoint / ImprovePoint / LegendAcquirePoint of RC_CharacterState (the contract
--     lists the values 1, 2, 3 but not their meaning); amounts are added, never below 0, capped at 32767.
--  A7 Deal system (GetDeal*, SetQuestReward_DealClient): tables RC627_DealItem / RC627_DealClient / RC627_DealInventory;
--     DealItem rows are seeded for the items the definition table lists for deal shop 1677.
--  A8 OJT level ratio: 100 for every level 1..50 and level type 0..2.
--  A9 Rename flag: GetCharacterStateRename answers 255 when RC627_RenameRequired has a row for the racer (GM tool).
--  A10 Auction recovery (GetAuctionSellLog / GetAuctionBuyLog): a listing reserved for a buyer (State 4/5) for more than the
--     given date is returned and then closed by GetAuctionBuyLog (reservation undone, State 1 again).
--  A11 Coupon use limit 1 per account and issue (feature 24): SetUseCoupon answers Result 8 (the EXE mapping at
--     GS 0x0059DA80 must turn 8 into the client's "exceeded" result; without the patch the client shows its error text).
--  A12 Lottery item with no free cell: SetSingleItemTransform is not changed here (see sql-wave3.md); PrLotteryItem 5 needs
--     the EXE to read @Result, the procedure side already refuses with RETURN 1 and @Result 1.
--  A13 Daily and summary game reports are computed from Rc_GameConcurrentUser when UpdateGameDayReport /
--     UpdateGameSummaryReport run.

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
IF OBJECT_ID(N'dbo.RC627_AccountSession',N'U') IS NULL
    CREATE TABLE dbo.RC627_AccountSession (
        AccountID int NOT NULL PRIMARY KEY,
        CurConnServerID tinyint NOT NULL,
        ClientIPPrv nvarchar(40) NOT NULL,
        ClientIPPub nvarchar(40) NOT NULL,
        PCBangID nvarchar(32) NOT NULL,
        LoginAt datetime NOT NULL,
        LogoutAt datetime NULL,
        LoginCount int NOT NULL DEFAULT(1)
    );
GO
IF OBJECT_ID(N'dbo.RC627_AntiAddict',N'U') IS NULL
    CREATE TABLE dbo.RC627_AntiAddict (
        AccountID int NOT NULL PRIMARY KEY,
        TodayPlayTime int NOT NULL,
        TodayOfflineTime int NOT NULL,
        UpdatedAt datetime NOT NULL
    );
GO
IF OBJECT_ID(N'dbo.RC627_BonusTime',N'U') IS NULL
    CREATE TABLE dbo.RC627_BonusTime (
        BonusIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        BonusName nvarchar(100) NOT NULL,
        StartsAt smalldatetime NOT NULL,
        EndsAt smalldatetime NOT NULL,
        Value4 int NOT NULL DEFAULT(0), Value5 int NOT NULL DEFAULT(0), Value6 int NOT NULL DEFAULT(0), Value7 int NOT NULL DEFAULT(0),
        Value8 int NOT NULL DEFAULT(0),
        -- columns 9..13: multipliers x1000 (the servers divide by 1000 and cap at 3.0); 1000 = x1
        ExpRate int NOT NULL DEFAULT(1000), CarExpRate int NOT NULL DEFAULT(1000), RPRate int NOT NULL DEFAULT(1000),
        MoneyRate int NOT NULL DEFAULT(1000), ItemDropRate int NOT NULL DEFAULT(1000)
    );
GO
IF OBJECT_ID(N'dbo.RC627_ICafeIP',N'U') IS NULL
    CREATE TABLE dbo.RC627_ICafeIP (
        IPAddress varchar(40) NOT NULL PRIMARY KEY,
        Grade smallint NOT NULL DEFAULT(1)
    );
GO
CREATE OR ALTER PROCEDURE dbo.Login
    @AccountID int,
    @ClientIPPrv nvarchar(40),
    @ClientIPPub nvarchar(40),
    @PCBangID nvarchar(32),
    @CurConnServerID tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- A1: the account is marked as in game and the connection is remembered.
    UPDATE dbo.RC_Account SET Session=1, LastLoginIP=LEFT(@ClientIPPub,50) WHERE AccountID=@AccountID;
    UPDATE dbo.RC627_AccountSession
       SET CurConnServerID=@CurConnServerID, ClientIPPrv=LEFT(@ClientIPPrv,40), ClientIPPub=LEFT(@ClientIPPub,40),
           PCBangID=LEFT(@PCBangID,32), LoginAt=GETDATE(), LogoutAt=NULL, LoginCount=LoginCount+1
     WHERE AccountID=@AccountID;
    IF @@ROWCOUNT=0
        INSERT dbo.RC627_AccountSession(AccountID,CurConnServerID,ClientIPPrv,ClientIPPub,PCBangID,LoginAt)
        VALUES(@AccountID,@CurConnServerID,LEFT(@ClientIPPrv,40),LEFT(@ClientIPPub,40),LEFT(@PCBangID,32),GETDATE());
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.LogOut
    @AccountID int,
    @TodayPlayTime int = 0,
    @TodayOfflineTime int = 0
AS
BEGIN
    SET NOCOUNT ON;
    -- The variants of the contract: GS 0x0059BE60 sends only @AccountID, the publisher paths also send the day's play
    -- and offline time (kept as in SetAntiAddictTime).
    UPDATE dbo.RC_Account SET Session=0 WHERE AccountID=@AccountID;
    UPDATE dbo.RC627_AccountSession SET LogoutAt=GETDATE() WHERE AccountID=@AccountID;
    IF @TodayPlayTime>0 OR @TodayOfflineTime>0
        EXEC dbo.SetAntiAddictTime @AccountID,@TodayPlayTime,@TodayOfflineTime;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetAntiAddictTime
    @AccountID int,
    @TodayPlayTime int,
    @TodayOfflineTime int
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_AntiAddict SET TodayPlayTime=@TodayPlayTime, TodayOfflineTime=@TodayOfflineTime, UpdatedAt=GETDATE()
     WHERE AccountID=@AccountID;
    IF @@ROWCOUNT=0
        INSERT dbo.RC627_AntiAddict(AccountID,TodayPlayTime,TodayOfflineTime,UpdatedAt)
        VALUES(@AccountID,@TodayPlayTime,@TodayOfflineTime,GETDATE());
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetBonusTime
AS
BEGIN
    SET NOCOUNT ON;
    -- Windows that have not ended yet; the servers poll this every 5 minutes. 13 columns as in the contract.
    SELECT CONVERT(nvarchar(100),BonusName), StartsAt, EndsAt, Value4, Value5, Value6, Value7, Value8,
           ExpRate, CarExpRate, RPRate, MoneyRate, ItemDropRate
      FROM dbo.RC627_BonusTime
     WHERE EndsAt>=GETDATE()
     ORDER BY StartsAt, BonusIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetIPList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT IPAddress, Grade FROM dbo.RC627_ICafeIP ORDER BY IPAddress;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.RecoveryGuildPointDecrease
AS
BEGIN
    SET NOCOUNT ON;
    -- MatchSystem init: a reservation (AddGuildPointDecreaseLog: GP was taken at once) that was never closed belongs to a
    -- zone match that did not finish. The points are given back and the reservation is closed.
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION RecoverGP;
    BEGIN TRY
        DECLARE @Open TABLE(LogIDX int, GuildIDX int, Points int);
        UPDATE dbo.RC627_GuildPointReservation SET ClosedAt=SYSDATETIME()
        OUTPUT inserted.GuildPointDecreaseLogIDX, inserted.GuildIDX, inserted.DecreasePoint INTO @Open
         WHERE ClosedAt IS NULL;
        UPDATE G SET CurrentGP=ISNULL(CurrentGP,0)-S.Points
          FROM GameDB00.dbo.IDX_GuildInfo_Table AS G
          JOIN (SELECT GuildIDX, SUM(Points) AS Points FROM @Open GROUP BY GuildIDX) AS S ON S.GuildIDX=G.GuildIDX;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION RecoverGP;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO

-- @@DATABASE GameDefinition
USE [GameDefinition]
GO
IF OBJECT_ID(N'dbo.RC627_DealItem',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_DealItem (
        DealItemID int NOT NULL PRIMARY KEY,
        SellPriceMin real NOT NULL, SellPriceMax real NOT NULL,   -- price factors of the deal board (arbitrary)
        BuyPriceMin real NOT NULL, BuyPriceMax real NOT NULL,
        DealItemName nvarchar(100) NOT NULL,
        ItemID int NOT NULL,
        DealKind int NOT NULL
    );
    INSERT dbo.RC627_DealItem(DealItemID,SellPriceMin,SellPriceMax,BuyPriceMin,BuyPriceMax,DealItemName,ItemID,DealKind)
    SELECT S.DealSellItem, 0.8, 1.2, 0.5, 0.9,
           ISNULL((SELECT TOP(1) CONVERT(nvarchar(100),I.name) FROM dbo.RC_GetItemList AS I WHERE I.id=S.DealSellItem),
                  N'거래 물품 '+CONVERT(nvarchar(12),S.DealSellItem)),
           S.DealSellItem, 1
      FROM dbo.RC_GetDealSellItemList AS S;
END;
GO
IF OBJECT_ID(N'dbo.RC627_OJTLevelRatio',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_OJTLevelRatio (
        LevelType tinyint NOT NULL,
        Level smallint NOT NULL,
        Ratio int NOT NULL,
        PRIMARY KEY (LevelType, Level)
    );
    INSERT dbo.RC627_OJTLevelRatio(LevelType,Level,Ratio)
    SELECT T.t, L.UserLevel, 100 FROM (VALUES (0),(1),(2)) AS T(t) CROSS JOIN dbo.RC_UserLevel AS L;
END;
GO
IF OBJECT_ID(N'dbo.RC627_Junction',N'U') IS NULL
    CREATE TABLE dbo.RC627_Junction (
        JunctionID int NOT NULL PRIMARY KEY,
        JunctionName nvarchar(100) NOT NULL,
        Kind smallint NOT NULL DEFAULT(0),
        Flags smallint NOT NULL DEFAULT(0),
        Position nvarchar(200) NOT NULL DEFAULT(N'')
    );
GO
IF OBJECT_ID(N'dbo.RC627_JunctionChain',N'U') IS NULL
    CREATE TABLE dbo.RC627_JunctionChain (
        ChainID int NOT NULL PRIMARY KEY,
        JunctionID int NOT NULL,
        NextJunctionID int NOT NULL,
        Kind int NOT NULL DEFAULT(0)
    );
GO
IF OBJECT_ID(N'dbo.RC627_JunctionSpline',N'U') IS NULL
    CREATE TABLE dbo.RC627_JunctionSpline (
        JunctionID int NOT NULL,
        SplineNo int NOT NULL,
        Points nvarchar(2000) NOT NULL,
        PRIMARY KEY (JunctionID, SplineNo)
    );
GO
CREATE OR ALTER PROCEDURE dbo.GetCarSkill
AS
BEGIN
    SET NOCOUNT ON;
    -- (SkillID, car id the skill belongs to) of the car-bound skills (RC_GetSkillList.CarSkill <> 0).
    SELECT CONVERT(smallint,SkillID), CONVERT(smallint,CarSkill)
      FROM dbo.RC_GetSkillList WHERE CarSkill<>0 ORDER BY SkillID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetCountryRelease
    @CountryCode nvarchar(16),
    @MaxLevel tinyint OUTPUT,
    @MaxCarLevel tinyint OUTPUT,
    @InitGuildCount tinyint OUTPUT,
    @MaxGuildCount tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- A5 (feature 22: newUserLevelTable and newCarLevelTable are on).
    SELECT @MaxLevel=50, @MaxCarLevel=200, @InitGuildCount=0, @MaxGuildCount=0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealItemList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT DealItemID, SellPriceMin, SellPriceMax, BuyPriceMin, BuyPriceMax, DealItemName, ItemID, DealKind
      FROM dbo.RC627_DealItem ORDER BY DealItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealItemReward
    @DealItemID int
AS
BEGIN
    SET NOCOUNT ON;
    -- The definition table has no deal item column: every deal item gets the listed reward.
    SELECT CONVERT(int,[Int]), CONVERT(smallint,[Smallint]) FROM dbo.RC_GetDealItemReward;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealSellItemList
    @DealShopID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(int,DealSellItem) FROM dbo.RC_GetDealSellItemList WHERE DealShopID=@DealShopID ORDER BY DealSellItem;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealShopList
AS
BEGIN
    SET NOCOUNT ON;
    -- 8 columns of the contract: shop id, name, region code, two numbers (unknown, 0), then three strings:
    -- the shop position (x y z), the name again and an empty tag (the contract does not say what they are).
    SELECT CONVERT(int,S.DealShopID), CONVERT(nvarchar(255),S.DealShopName), CONVERT(smallint,ISNULL(P.RegionCode,0)),
           CONVERT(int,0), CONVERT(int,0), CONVERT(nvarchar(255),ISNULL(P.Position,N'')),
           CONVERT(nvarchar(255),S.DealShopName), CONVERT(nvarchar(255),N'')
      FROM dbo.RC_GetDealShopList AS S
      LEFT JOIN dbo.RC_GetDealShopPolList AS P ON P.DealShopID=S.DealShopID
     ORDER BY S.DealShopID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealShopPolList
    @DealShopID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(nvarchar(255),Position) FROM dbo.RC_GetDealShopPolList WHERE DealShopID=@DealShopID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetOJTLevelRatioList
    @LevelType tinyint
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Level, Ratio FROM dbo.RC627_OJTLevelRatio WHERE LevelType=@LevelType ORDER BY Level;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetJunctionList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT JunctionID, CONVERT(nvarchar(100),JunctionName), Kind, Flags, CONVERT(nvarchar(200),Position)
      FROM dbo.RC627_Junction ORDER BY JunctionID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetJunctionChainList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ChainID, JunctionID, NextJunctionID, Kind FROM dbo.RC627_JunctionChain ORDER BY ChainID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetJunctionSpline
    @JunctionID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT SplineNo, CONVERT(nvarchar(2000),Points) FROM dbo.RC627_JunctionSpline
     WHERE JunctionID=@JunctionID ORDER BY SplineNo;
    RETURN 0;
END;
GO

-- @@DATABASE GameDB00
USE [GameDB00]
GO
IF OBJECT_ID(N'dbo.RC627_MissionLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_MissionLog (
        MissionLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL, CharacterLevel smallint NOT NULL, MissionID int NOT NULL, CarIDX int NOT NULL,
        CarID smallint NOT NULL, MissionResult tinyint NOT NULL, MissionGrade tinyint NOT NULL, Duration int NOT NULL,
        S_EXP int NOT NULL, S_CarEXP int NOT NULL, S_Money int NOT NULL, Mileage int NOT NULL,
        RecordedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_TutorialLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_TutorialLog (
        TutorialLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL, TutorialID tinyint NOT NULL, StepID tinyint NOT NULL, Duration int NOT NULL,
        Result tinyint NOT NULL, RecordedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_ConnLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_ConnLog (
        ConnLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ConnLogKey bigint NOT NULL, AccountID int NOT NULL, CharacterID int NOT NULL, CurConnServerID int NOT NULL,
        ClientIPPrv nvarchar(40) NOT NULL, ClientIPPub nvarchar(40) NOT NULL, LeftAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_GameOption',N'U') IS NULL
    CREATE TABLE dbo.RC627_GameOption (
        CharacterID int NOT NULL PRIMARY KEY,
        TipLevel tinyint NOT NULL,
        UpdatedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_InventoryError',N'U') IS NULL
    CREATE TABLE dbo.RC627_InventoryError (
        CharacterID int NOT NULL PRIMARY KEY,
        ErrorCount int NOT NULL,
        LastErrorAt datetime NOT NULL
    );
GO
IF OBJECT_ID(N'dbo.RC627_RenameRequired',N'U') IS NULL
    CREATE TABLE dbo.RC627_RenameRequired (
        CharacterID int NOT NULL PRIMARY KEY,
        RequiredAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_DealClient',N'U') IS NULL
    CREATE TABLE dbo.RC627_DealClient (
        DealClientIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        DealClientID int NOT NULL,
        ContractedAt datetime NOT NULL DEFAULT(GETDATE()),
        CONSTRAINT UQ_RC627_DealClient UNIQUE (CharacterID, DealClientID)
    );
GO
IF OBJECT_ID(N'dbo.RC627_DealInventory',N'U') IS NULL
    CREATE TABLE dbo.RC627_DealInventory (
        CharacterID int NOT NULL,
        DealItemID int NOT NULL,
        Amount int NOT NULL,
        AcquiredAt smalldatetime NOT NULL DEFAULT(GETDATE()),
        PRIMARY KEY (CharacterID, DealItemID)
    );
GO
CREATE OR ALTER PROCEDURE dbo.RC627_AddAbilityPoint
    @CharacterID int, @Type tinyint, @Amount smallint, @Result tinyint OUTPUT, @Current smallint OUTPUT
AS
BEGIN
    -- Shared by AddAbilityPoint and AddAbilityPointFromQuest (A6). Result 0 ok, 1 unknown type or racer.
    SET NOCOUNT ON;
    SELECT @Result=1, @Current=0;
    IF @Type NOT IN (1,2,3) RETURN;
    DECLARE @Out TABLE(Points int);
    DECLARE @Delta bigint=ISNULL(@Amount,0);
    IF @Type=1
        UPDATE dbo.RC_CharacterState SET AcquirePoint=CONVERT(int,CASE WHEN AcquirePoint+@Delta<0 THEN 0 WHEN AcquirePoint+@Delta>32767 THEN 32767 ELSE AcquirePoint+@Delta END)
        OUTPUT inserted.AcquirePoint INTO @Out WHERE CharacterID=@CharacterID;
    ELSE IF @Type=2
        UPDATE dbo.RC_CharacterState SET ImprovePoint=CONVERT(int,CASE WHEN ImprovePoint+@Delta<0 THEN 0 WHEN ImprovePoint+@Delta>32767 THEN 32767 ELSE ImprovePoint+@Delta END)
        OUTPUT inserted.ImprovePoint INTO @Out WHERE CharacterID=@CharacterID;
    ELSE
        UPDATE dbo.RC_CharacterState SET LegendAcquirePoint=CONVERT(int,CASE WHEN LegendAcquirePoint+@Delta<0 THEN 0 WHEN LegendAcquirePoint+@Delta>32767 THEN 32767 ELSE LegendAcquirePoint+@Delta END)
        OUTPUT inserted.LegendAcquirePoint INTO @Out WHERE CharacterID=@CharacterID;
    IF EXISTS(SELECT 1 FROM @Out)
        SELECT @Result=0, @Current=CONVERT(smallint,Points) FROM @Out;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddAbilityPoint
    @CharacterID int,
    @CarIDX int,
    @CarLevel smallint,
    @AbilityPointType tinyint,
    @AbilityPointAmount smallint,
    @Result tinyint OUTPUT,
    @CurrentAP smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    EXEC dbo.RC627_AddAbilityPoint @CharacterID,@AbilityPointType,@AbilityPointAmount,@Result OUTPUT,@CurrentAP OUTPUT;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddAbilityPointFromQuest
    @CharacterID int,
    @CarIDX int,
    @QuestID int,
    @AbilityPointType tinyint,
    @AbilityPointAmount smallint,
    @Result tinyint OUTPUT,
    @CurrentAP smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    EXEC dbo.RC627_AddAbilityPoint @CharacterID,@AbilityPointType,@AbilityPointAmount,@Result OUTPUT,@CurrentAP OUTPUT;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddMission
    @CharacterID int,
    @CharacterLevel smallint,
    @MissionID int,
    @CarIDX int,
    @CarID smallint,
    @MissionResult tinyint,
    @MissionGrade tinyint,
    @Duration int,
    @S_EXP int,
    @S_CarEXP int,
    @S_Money int,
    @Mileage int
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_MissionLog(CharacterID,CharacterLevel,MissionID,CarIDX,CarID,MissionResult,MissionGrade,Duration,
                                S_EXP,S_CarEXP,S_Money,Mileage)
    VALUES(@CharacterID,@CharacterLevel,@MissionID,@CarIDX,@CarID,@MissionResult,@MissionGrade,@Duration,
           @S_EXP,@S_CarEXP,@S_Money,@Mileage);
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetTutorialLog
    @CharacterID int,
    @TutorialID tinyint,
    @StepID tinyint,
    @Duration int,
    @Result tinyint
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_TutorialLog(CharacterID,TutorialID,StepID,Duration,Result)
    VALUES(@CharacterID,@TutorialID,@StepID,@Duration,@Result);
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetGameOption_Tip
    @CharacterID int,
    @TipLevel tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_GameOption SET TipLevel=@TipLevel, UpdatedAt=GETDATE() WHERE CharacterID=@CharacterID;
    IF @@ROWCOUNT=0
        INSERT dbo.RC627_GameOption(CharacterID,TipLevel) VALUES(@CharacterID,@TipLevel);
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetInventoryErrorState
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- The server calls this when an item move or transformation answered a database error: the count is kept for support.
    UPDATE dbo.RC627_InventoryError SET ErrorCount=ErrorCount+1, LastErrorAt=GETDATE() WHERE CharacterID=@CharacterID;
    IF @@ROWCOUNT=0
        INSERT dbo.RC627_InventoryError(CharacterID,ErrorCount,LastErrorAt) VALUES(@CharacterID,1,GETDATE());
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.LeaveGame
    @AccountID int,
    @CharacterID int,
    @CurConnServerID int,
    @ClientIPPrv nvarchar(40),
    @ClientIPPub nvarchar(40),
    @ConnLogKey bigint
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_ConnLog(ConnLogKey,AccountID,CharacterID,CurConnServerID,ClientIPPrv,ClientIPPub)
    VALUES(@ConnLogKey,@AccountID,@CharacterID,@CurConnServerID,LEFT(@ClientIPPrv,40),LEFT(@ClientIPPub,40));
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetCharacterStateRename
    @CharacterID int,
    @CharacterState tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- A9: 255 = the racer must choose a new name before entering (GM sets the flag).
    SET @CharacterState=CASE WHEN EXISTS(SELECT 1 FROM dbo.RC627_RenameRequired WHERE CharacterID=@CharacterID) THEN 255 ELSE 0 END;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.ChkExistCarID
    @CharacterID int,
    @CarID smallint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=CASE WHEN EXISTS(SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID=@CharacterID AND CarID=@CarID) THEN 1 ELSE 0 END;
END;
GO
CREATE OR ALTER PROCEDURE dbo.DelExpireRentCar
    @CharacterID int,
    @CarIDX int,
    @CarID smallint,
    @ItemID int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Result 0: the rental was expired and has been removed (car, its inventory list rows, the items in them, the extra
    -- state row). Result 1: no such rented car, or it has not expired yet (nothing changes).
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION DelRentCar;
    BEGIN TRY
        IF EXISTS(SELECT 1 FROM dbo.RC627_CarExt WITH(UPDLOCK,HOLDLOCK)
                   WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID AND RentCarExpireDate IS NOT NULL
                     AND RentCarExpireDate<=GETDATE())
           AND EXISTS(SELECT 1 FROM dbo.RC_CarInfo WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID)
        BEGIN
            DELETE I FROM dbo.RC_GetInventoryItem AS I
             WHERE I.CharacterID=@CharacterID AND I.CarInventoryIDX IN (SELECT InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE CarIDX=@CarIDX);
            DELETE FROM dbo.RC_CarInventoryList WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID;
            DELETE FROM dbo.RC_CarInventoryInfo WHERE CarIDX=@CarIDX;
            DELETE FROM dbo.RC_CarInfo WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID;
            DELETE FROM dbo.RC627_CarExt WHERE CarIDX=@CarIDX;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION DelRentCar;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealClientList
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT DealClientIDX, DealClientID FROM dbo.RC627_DealClient WHERE CharacterID=@CharacterID ORDER BY DealClientIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestReward_DealClient
    @CharacterID int,
    @DealClientID int,
    @DealClientIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Idempotent: contracting the same client twice returns the same index.
    SELECT @DealClientIDX=DealClientIDX FROM dbo.RC627_DealClient WHERE CharacterID=@CharacterID AND DealClientID=@DealClientID;
    IF @DealClientIDX IS NULL
    BEGIN
        INSERT dbo.RC627_DealClient(CharacterID,DealClientID) VALUES(@CharacterID,@DealClientID);
        SET @DealClientIDX=CONVERT(int,SCOPE_IDENTITY());
    END;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealItemList
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT DealItemID, Amount FROM dbo.RC627_DealInventory WHERE CharacterID=@CharacterID ORDER BY DealItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealInventory
    @CharacterID int,
    @BasicDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    -- (deal item, amount, date it was acquired). @BasicDate is the server's reference day; all rows are returned.
    SELECT DealItemID, Amount, AcquiredAt FROM dbo.RC627_DealInventory WHERE CharacterID=@CharacterID ORDER BY DealItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddSkillUsingWithMoney
    @CharacterID int,
    @SkillID int,
    @CarInventoryItemIDX bigint,
    @SpentSP int,
    @WaitTime int,
    @AffectTime int,
    @WaitRemainTick int,
    @AffectRemainTick int,
    @Param0 real,
    @Param1 real,
    @Param2 real,
    @Param3 real,
    @Amount int,
    @Result tinyint OUTPUT,
    @SkillUsingIDX int OUTPUT,
    @RetCharacterMoney int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- The server treats "exec succeeded" as success whatever @Result says (GS 0x0053C84A), so a refusal (unknown racer,
    -- not enough money) is raised as an error and nothing is changed.
    SELECT @Result=1, @SkillUsingIDX=0, @RetCharacterMoney=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SkillWithMoney;
    BEGIN TRY
        DECLARE @Money int;
        SELECT @Money=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @Money IS NULL THROW 50690, 'The racer for the paid skill does not exist.', 1;
        IF @Amount<0 OR @Money<@Amount THROW 50691, 'Not enough money for the skill.', 1;
        UPDATE dbo.RC_CharacterInfo SET CharacterMoney=CharacterMoney-@Amount WHERE CharacterID=@CharacterID;
        SET @RetCharacterMoney=@Money-@Amount;
        SET @SkillUsingIDX=NEXT VALUE FOR dbo.RC627_SkillUsingSequence;
        DELETE dbo.SkillUsingInfo WHERE CharacterID=@CharacterID AND SkillID=@SkillID;
        INSERT dbo.SkillUsingInfo(CharacterID,SkillID,SkillUsingIDX,SpentSP,WaitTime,AffectTime,Param0,Param1,Param2,Param3,
                                  WaitRemainTick,AffectRemainTick)
        VALUES(@CharacterID,@SkillID,@SkillUsingIDX,@SpentSP,@WaitTime,@AffectTime,@Param0,@Param1,@Param2,@Param3,
               @WaitRemainTick,@AffectRemainTick);
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SkillWithMoney;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.ChkExistRandomCapsuleReward
    @RCRIDX int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Result 0: the reward waits to be granted; 1: it was granted already (the caller only deletes the entry);
    -- 2: no such reward.
    SELECT @Result=CASE WHEN R.State=0 THEN 0 ELSE 1 END
      FROM GameEvent.dbo.RC627_CapsuleReward AS R WHERE R.RCRIDX=@RCRIDX;
    IF @Result IS NULL SET @Result=2;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetCapsuleReward_Item
    @CharacterID int,
    @StockID int,
    @RCRIDX int,
    @Param1 int,
    @RandomType tinyint,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @MaxStackCnt tinyint,
    @ItemID int,
    @Bonding tinyint,
    @Endurance smallint,
    @Duration smallint,
    @ItemOption1 int,
    @ItemOption2 int,
    @ItemOption3 int,
    @BonusInventoryCellNo tinyint,
    @BonusMaxStackCnt tinyint,
    @BonusItemID int,
    @BonusBonding tinyint,
    @BonusEndurance smallint,
    @BonusDuration smallint,
    @BonusItemOption1 int,
    @BonusItemOption2 int,
    @BonusItemOption3 int,
    @CarInventoryItemIDX bigint OUTPUT,
    @BonusCarInventoryItemIDX bigint OUTPUT,
    @RetCharacterMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Grants the stored capsule reward: RandomType 1 puts item rows into the cell the server chose (Amount rows, a
    -- stack is one row per piece, as BuyItem does), 2 adds the rain amount (Param1) to the money. A bonus item may come
    -- with it. Result 0 ok, 1 reward unknown / not waiting / not this racer, 2 the cell is not free for this item.
    SELECT @CarInventoryItemIDX=0, @BonusCarInventoryItemIDX=0, @RetCharacterMoney=0, @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleGrant;
    BEGIN TRY
        DECLARE @Kind tinyint,@Item int,@Amount tinyint,@Rain int,@State tinyint,@Owner int,@Money int;
        SELECT @Kind=RandomType,@Item=ItemID,@Amount=Amount,@Rain=Param1,@State=State,@Owner=CharacterID
          FROM GameEvent.dbo.RC627_CapsuleReward WITH(UPDLOCK,HOLDLOCK) WHERE RCRIDX=@RCRIDX;
        SELECT @Money=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @State=0 AND @Owner=@CharacterID AND @Money IS NOT NULL
        BEGIN
            DECLARE @Now datetime=GETDATE(), @Expire datetime, @n int=0, @Free bit=1, @Main bigint, @Bonus bigint;
            SET @Expire=CASE WHEN @Duration>0 THEN DATEADD(day,@Duration,@Now) ELSE CONVERT(datetime,'20790606',112) END;
            IF @Kind=1
            BEGIN
                IF EXISTS(SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
                           AND InventoryCellNo=@InventoryCellNo AND ItemID<>@ItemID)
                   OR (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
                           AND InventoryCellNo=@InventoryCellNo)+@Amount > CASE WHEN @MaxStackCnt>1 THEN @MaxStackCnt ELSE 1 END
                    SET @Free=0;
                IF @Free=1
                    WHILE @n<@Amount
                    BEGIN
                        INSERT dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                                                       ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
                        VALUES(@CharacterID,@CarInventoryIDX,@InventoryCellNo,0,@ItemID,@Endurance,@Endurance,@Expire,
                               @ItemOption1,@ItemOption2,@ItemOption3,@Bonding);
                        SET @Main=SCOPE_IDENTITY();
                        UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@Main WHERE InventoryItemIDX=@Main;
                        SET @n+=1;
                    END;
            END;
            IF @Free=1 AND @BonusItemID>0
            BEGIN
                IF EXISTS(SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
                           AND InventoryCellNo=@BonusInventoryCellNo)
                    SET @Free=0;
                ELSE
                BEGIN
                    INSERT dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                                                   ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
                    VALUES(@CharacterID,@CarInventoryIDX,@BonusInventoryCellNo,0,@BonusItemID,@BonusEndurance,@BonusEndurance,
                           CASE WHEN @BonusDuration>0 THEN DATEADD(day,@BonusDuration,@Now) ELSE CONVERT(datetime,'20790606',112) END,
                           @BonusItemOption1,@BonusItemOption2,@BonusItemOption3,@BonusBonding);
                    SET @Bonus=SCOPE_IDENTITY();
                    UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@Bonus WHERE InventoryItemIDX=@Bonus;
                END;
            END;
            IF @Free=1
            BEGIN
                IF @Kind=2
                    UPDATE dbo.RC_CharacterInfo SET CharacterMoney=CONVERT(int,CASE WHEN CONVERT(bigint,CharacterMoney)+@Rain>2147483647
                           THEN 2147483647 ELSE CONVERT(bigint,CharacterMoney)+@Rain END) WHERE CharacterID=@CharacterID;
                UPDATE GameEvent.dbo.RC627_CapsuleReward SET State=1 WHERE RCRIDX=@RCRIDX;
                SELECT @CarInventoryItemIDX=ISNULL(@Main,0), @BonusCarInventoryItemIDX=ISNULL(@Bonus,0), @Result=0;
            END
            ELSE
                SET @Result=2;
        END;
        SELECT @RetCharacterMoney=ISNULL(CharacterMoney,0) FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
        IF @Result<>0 AND @Own=0 AND XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleGrant;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleGrant;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetAuctionSellLog
    @MaxDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    -- A10: reservations (State 4 or 5) that were made before @MaxDate and are still open. 8 columns of the contract:
    -- auction, buyer, DB id of the seller (0, one shard), seller, item, price, count, the date it was reserved.
    SELECT A.AuctionIDX, ISNULL(A.BuyerID,0), CONVERT(tinyint,0), A.SellerID, A.ItemID, A.SellPrice, A.ItemAmount,
           ISNULL(A.ClosedAt, A.EndsAt)
      FROM dbo.RC627_Auction AS A
     WHERE A.State IN (4,5) AND ISNULL(A.ClosedAt, A.EndsAt)<@MaxDate
     ORDER BY A.AuctionIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetAuctionBuyLog
    @AuctionIDX int,
    @SellCharacterDBID tinyint,
    @SellCharacterID int,
    @SellItemID int,
    @SellItemCount tinyint,
    @BuyCharacterID int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- A10: finishes one row of GetAuctionSellLog: a reservation that never completed is undone (State back to 1, the
    -- buyer cleared, the hidden proceeds mail retired) when it is still State 4; a State 5 purchase (items delivered)
    -- is completed (State 2, proceeds mail visible). Result 0 done, 1 nothing to do.
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION AuctionRecover;
    BEGIN TRY
        DECLARE @State tinyint,@Mail int;
        SELECT @State=State,@Mail=SellerMailIDX FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
         WHERE AuctionIDX=@AuctionIDX AND SellerID=@SellCharacterID AND ItemID=@SellItemID AND ItemAmount=@SellItemCount;
        IF @State=4
        BEGIN
            UPDATE dbo.RC627_Mail SET MailState=0 WHERE MailIDX=@Mail AND MailState=3;
            UPDATE dbo.RC627_Auction SET State=1,BuyerID=NULL,SellerMailIDX=NULL,ClosedAt=NULL WHERE AuctionIDX=@AuctionIDX;
            SET @Result=0;
        END
        ELSE IF @State=5
        BEGIN
            UPDATE dbo.RC627_Mail SET MailState=2 WHERE MailIDX=@Mail AND MailState IN(2,3);
            UPDATE dbo.RC627_Auction SET State=2,ClosedAt=GETDATE() WHERE AuctionIDX=@AuctionIDX;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AuctionRecover;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetUseCoupon
    @CharacterID int,
    @IPAddress nvarchar(40),
    @CountryCode nvarchar(16),
    @GameWorldID tinyint,
    @IssueCouponIDX int,
    @Reward_ON_Car tinyint,
    @Reward_ON_Item tinyint,
    @Reward_ON_Money tinyint,
    @RewardMoney int,
    @_01_CarInventoryIDX int,
    @_01_InventoryCellNo tinyint,
    @_01_MaxStackCnt tinyint,
    @_01_Amount tinyint,
    @_01_ItemID int,
    @_01_Bonding tinyint,
    @_01_Endurance smallint,
    @_01_Duration smallint,
    @_01_ItemOption1 int,
    @_01_ItemOption2 int,
    @_01_ItemOption3 int,
    @_02_CarInventoryIDX int,
    @_02_InventoryCellNo tinyint,
    @_02_MaxStackCnt tinyint,
    @_02_Amount tinyint,
    @_02_ItemID int,
    @_02_Bonding tinyint,
    @_02_Endurance smallint,
    @_02_Duration smallint,
    @_02_ItemOption1 int,
    @_02_ItemOption2 int,
    @_02_ItemOption3 int,
    @_03_CarInventoryIDX int,
    @_03_InventoryCellNo tinyint,
    @_03_MaxStackCnt tinyint,
    @_03_Amount tinyint,
    @_03_ItemID int,
    @_03_Bonding tinyint,
    @_03_Endurance smallint,
    @_03_Duration smallint,
    @_03_ItemOption1 int,
    @_03_ItemOption2 int,
    @_03_ItemOption3 int,
    @_04_CarInventoryIDX int,
    @_04_InventoryCellNo tinyint,
    @_04_MaxStackCnt tinyint,
    @_04_Amount tinyint,
    @_04_ItemID int,
    @_04_Bonding tinyint,
    @_04_Endurance smallint,
    @_04_Duration smallint,
    @_04_ItemOption1 int,
    @_04_ItemOption2 int,
    @_04_ItemOption3 int,
    @_05_CarInventoryIDX int,
    @_05_InventoryCellNo tinyint,
    @_05_MaxStackCnt tinyint,
    @_05_Amount tinyint,
    @_05_ItemID int,
    @_05_Bonding tinyint,
    @_05_Endurance smallint,
    @_05_Duration smallint,
    @_05_ItemOption1 int,
    @_05_ItemOption2 int,
    @_05_ItemOption3 int,
    @CarID smallint,
    @CarName nvarchar(50),
    @CarLevel smallint,
    @CarExp int,
    @FrontBumperID int,
    @RearBumperID int,
    @MainSpoilerID int,
    @LampID int,
    @SkirtID int,
    @RoofID int,
    @HeadLightID int,
    @GrillID int,
    @RearLightID int,
    @HoodID int,
    @DoorOpenID int,
    @EngineID int,
    @GearID int,
    @BoosterID int,
    @SteerID int,
    @TireID int,
    @BrakeID int,
    @PlateID int,
    @GlassID int,
    @WheelID int,
    @DecalID_0 int,
    @DecalID_1 int,
    @DecalID_2 int,
    @DecalID_3 int,
    @PaintID_0 int,
    @PaintID_1 int,
    @PaintID_2 int,
    @FrontBumperEndurance int,
    @RearBumperEndurance int,
    @MainSpoilerEndurance int,
    @LampEndurance int,
    @SkirtEndurance int,
    @RoofEndurance int,
    @HeadLightEndurance int,
    @GrillEndurance int,
    @RearLightEndurance int,
    @HoodEndurance int,
    @DoorOpenEndurance int,
    @EngineEndurance int,
    @GearEndurance int,
    @BoosterEndurance int,
    @SteerEndurance int,
    @TireEndurance int,
    @BrakeEndurance int,
    @PlateEndurance int,
    @GlassEndurance int,
    @WheelEndurance int,
    @DecalEndurance_0 int,
    @DecalEndurance_1 int,
    @DecalEndurance_2 int,
    @DecalEndurance_3 int,
    @PaintEndurance_0 int,
    @PaintEndurance_1 int,
    @PaintEndurance_2 int,
    @CarInventorySize tinyint,
    @CarFuelQuantity real,
    @CharacterMoney int OUTPUT,
    @CarIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Result 0 ok, 8 = the account used this issue already (A11), 1 racer unknown. Grants: money (Reward_ON_Money),
    -- up to five items (_01..._05, one inventory row per piece in the given cell), a car (the installed BuyCar at price 0)
    -- and records the use in GameCoupon.RC627_CouponUse.
    SELECT @CharacterMoney=0, @CarIDX=0, @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION UseCoupon;
    BEGIN TRY
        DECLARE @Money int,@Account int;
        SELECT @Money=CharacterMoney,@Account=AccountID FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @Money IS NULL
        BEGIN
            SET @Result=1;
        END
        ELSE IF EXISTS(SELECT 1 FROM GameCoupon.dbo.RC627_CouponUse WHERE IssueCouponIDX=@IssueCouponIDX AND AccountID=@Account)
        BEGIN
            SELECT @Result=8, @CharacterMoney=@Money;
        END
        ELSE
        BEGIN
            DECLARE @Now datetime=GETDATE();
            DECLARE @Items TABLE(N int, Inv int, Cell tinyint, Stack tinyint, Amount tinyint, ItemID int, Bonding tinyint,
                                 Endurance smallint, Duration smallint, O1 int, O2 int, O3 int);
            INSERT @Items VALUES
              (1,@_01_CarInventoryIDX,@_01_InventoryCellNo,@_01_MaxStackCnt,@_01_Amount,@_01_ItemID,@_01_Bonding,@_01_Endurance,@_01_Duration,@_01_ItemOption1,@_01_ItemOption2,@_01_ItemOption3),
              (2,@_02_CarInventoryIDX,@_02_InventoryCellNo,@_02_MaxStackCnt,@_02_Amount,@_02_ItemID,@_02_Bonding,@_02_Endurance,@_02_Duration,@_02_ItemOption1,@_02_ItemOption2,@_02_ItemOption3),
              (3,@_03_CarInventoryIDX,@_03_InventoryCellNo,@_03_MaxStackCnt,@_03_Amount,@_03_ItemID,@_03_Bonding,@_03_Endurance,@_03_Duration,@_03_ItemOption1,@_03_ItemOption2,@_03_ItemOption3),
              (4,@_04_CarInventoryIDX,@_04_InventoryCellNo,@_04_MaxStackCnt,@_04_Amount,@_04_ItemID,@_04_Bonding,@_04_Endurance,@_04_Duration,@_04_ItemOption1,@_04_ItemOption2,@_04_ItemOption3),
              (5,@_05_CarInventoryIDX,@_05_InventoryCellNo,@_05_MaxStackCnt,@_05_Amount,@_05_ItemID,@_05_Bonding,@_05_Endurance,@_05_Duration,@_05_ItemOption1,@_05_ItemOption2,@_05_ItemOption3);
            DECLARE @Fail bit=0;
            IF @Reward_ON_Item=1
            BEGIN
                -- every item needs a cell that is empty or holds the same item with room
                IF EXISTS(SELECT 1 FROM @Items AS I WHERE I.ItemID>0 AND (
                       EXISTS(SELECT 1 FROM dbo.RC_GetInventoryItem AS X WHERE X.CharacterID=@CharacterID AND X.CarInventoryIDX=I.Inv
                              AND X.InventoryCellNo=I.Cell AND X.ItemID<>I.ItemID)
                    OR (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS X WHERE X.CharacterID=@CharacterID AND X.CarInventoryIDX=I.Inv
                              AND X.InventoryCellNo=I.Cell)+I.Amount > CASE WHEN I.Stack>1 THEN I.Stack ELSE 1 END))
                    SET @Fail=1;
                IF @Fail=0
                BEGIN
                    DECLARE @Row int=1,@k int,@Inv int,@Cell tinyint,@Amt tinyint,@Id int,@Bd tinyint,@En smallint,@Du smallint,@a int,@b int,@c int,@Ix bigint;
                    WHILE @Row<=5
                    BEGIN
                        SELECT @Inv=Inv,@Cell=Cell,@Amt=Amount,@Id=ItemID,@Bd=Bonding,@En=Endurance,@Du=Duration,@a=O1,@b=O2,@c=O3
                          FROM @Items WHERE N=@Row;
                        SET @k=0;
                        WHILE @Id>0 AND @k<@Amt
                        BEGIN
                            INSERT dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                                                           ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
                            VALUES(@CharacterID,@Inv,@Cell,0,@Id,@En,@En,
                                   CASE WHEN @Du>0 THEN DATEADD(day,@Du,@Now) ELSE CONVERT(datetime,'20790606',112) END,@a,@b,@c,@Bd);
                            SET @Ix=SCOPE_IDENTITY();
                            UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@Ix WHERE InventoryItemIDX=@Ix;
                            SET @k+=1;
                        END;
                        SET @Row+=1;
                    END;
                END;
            END;
            IF @Fail=0 AND @Reward_ON_Car=1
            BEGIN
                DECLARE @CarMoney int=@Money,@NewCar int=0,@G tinyint=3;
                EXEC dbo.BuyCar @CharacterID=@CharacterID,@Price=0,
                 @CarID=@CarID,
                 @CarName=@CarName,
                 @CarLevel=@CarLevel,
                 @CarExp=@CarExp,
                 @FrontBumperID=@FrontBumperID,
                 @RearBumperID=@RearBumperID,
                 @MainSpoilerID=@MainSpoilerID,
                 @LampID=@LampID,
                 @SkirtID=@SkirtID,
                 @RoofID=@RoofID,
                 @HeadLightID=@HeadLightID,
                 @GrillID=@GrillID,
                 @RearLightID=@RearLightID,
                 @HoodID=@HoodID,
                 @DoorOpenID=@DoorOpenID,
                 @EngineID=@EngineID,
                 @GearID=@GearID,
                 @BoosterID=@BoosterID,
                 @SteerID=@SteerID,
                 @TireID=@TireID,
                 @BrakeID=@BrakeID,
                 @PlateID=@PlateID,
                 @GlassID=@GlassID,
                 @WheelID=@WheelID,
                 @DecalID_0=@DecalID_0,
                 @DecalID_1=@DecalID_1,
                 @DecalID_2=@DecalID_2,
                 @DecalID_3=@DecalID_3,
                 @PaintID_0=@PaintID_0,
                 @PaintID_1=@PaintID_1,
                 @PaintID_2=@PaintID_2,
                 @FrontBumperEndurance=@FrontBumperEndurance,
                 @RearBumperEndurance=@RearBumperEndurance,
                 @MainSpoilerEndurance=@MainSpoilerEndurance,
                 @LampEndurance=@LampEndurance,
                 @SkirtEndurance=@SkirtEndurance,
                 @RoofEndurance=@RoofEndurance,
                 @HeadLightEndurance=@HeadLightEndurance,
                 @GrillEndurance=@GrillEndurance,
                 @RearLightEndurance=@RearLightEndurance,
                 @HoodEndurance=@HoodEndurance,
                 @DoorOpenEndurance=@DoorOpenEndurance,
                 @EngineEndurance=@EngineEndurance,
                 @GearEndurance=@GearEndurance,
                 @BoosterEndurance=@BoosterEndurance,
                 @SteerEndurance=@SteerEndurance,
                 @TireEndurance=@TireEndurance,
                 @BrakeEndurance=@BrakeEndurance,
                 @PlateEndurance=@PlateEndurance,
                 @GlassEndurance=@GlassEndurance,
                 @WheelEndurance=@WheelEndurance,
                 @DecalEndurance_0=@DecalEndurance_0,
                 @DecalEndurance_1=@DecalEndurance_1,
                 @DecalEndurance_2=@DecalEndurance_2,
                 @DecalEndurance_3=@DecalEndurance_3,
                 @PaintEndurance_0=@PaintEndurance_0,
                 @PaintEndurance_1=@PaintEndurance_1,
                 @PaintEndurance_2=@PaintEndurance_2,
                 @CarInventorySize=@CarInventorySize,
                 @CarFuelQuantity=@CarFuelQuantity,
                 @CharacterMoney=@CarMoney OUTPUT,@CarIDX=@NewCar OUTPUT,@Result=@G OUTPUT;
                IF ISNULL(@G,3)=0 SET @CarIDX=@NewCar; ELSE SET @Fail=1;
            END;
            IF @Fail=1
                SELECT @Result=2, @CharacterMoney=@Money;
            ELSE
            BEGIN
                IF @Reward_ON_Money=1 AND @RewardMoney<>0
                    UPDATE dbo.RC_CharacterInfo SET CharacterMoney=CONVERT(int,CASE
                        WHEN CONVERT(bigint,CharacterMoney)+@RewardMoney<0 THEN 0
                        WHEN CONVERT(bigint,CharacterMoney)+@RewardMoney>2147483647 THEN 2147483647
                        ELSE CONVERT(bigint,CharacterMoney)+@RewardMoney END) WHERE CharacterID=@CharacterID;
                INSERT GameCoupon.dbo.RC627_CouponUse(IssueCouponIDX,AccountID,CharacterID) VALUES(@IssueCouponIDX,@Account,@CharacterID);
                SELECT @CharacterMoney=CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result<>0 AND XACT_STATE()=1
        BEGIN
            IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION UseCoupon;
        END
        ELSE IF @Own=1 AND XACT_STATE()=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION UseCoupon;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO

-- @@DATABASE GameEvent
USE [GameEvent]
GO
CREATE OR ALTER PROCEDURE dbo.GetRandomCapsuleRewardList
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- 8 columns of the contract (A's guess of their meaning, worklist-new627-a.sql): reward id, stock, machine, item,
    -- amount, random type (as int), the rain amount, ... in the order the server reads them.
    SELECT RCRIDX, StockID, RCSIDX, ItemID, CONVERT(int,Amount), CONVERT(int,0), CONVERT(tinyint,RandomType), Param1
      FROM dbo.RC627_CapsuleReward WHERE CharacterID=@CharacterID AND State=0 ORDER BY RCRIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.DelRandomCapsuleReward
    @RCRIDX int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Entries are kept as State 1 (claimed) rows for the support log; waiting rewards are never removed here.
    SET @Result=1;
    UPDATE dbo.RC627_CapsuleReward SET State=1 WHERE RCRIDX=@RCRIDX;
    IF @@ROWCOUNT>0 SET @Result=0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetRandomCapsuleCount
AS
BEGIN
    SET NOCOUNT ON;
    -- Per machine: machine id, number of entries, 1 (active), total weight, rain entries, item entries. (CS#3; the
    -- caller 0x41B600 only counts the rows.)
    SELECT RCSIDX, COUNT(*), CONVERT(tinyint,1), SUM(Weight), SUM(CASE WHEN RandomType=2 THEN 1 ELSE 0 END),
           SUM(CASE WHEN RandomType=1 THEN 1 ELSE 0 END)
      FROM dbo.RC627_CapsuleMachine GROUP BY RCSIDX ORDER BY RCSIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.InitRandomCapsuleMachine
    @CountryCode nvarchar(16)
AS
BEGIN
    SET NOCOUNT ON;
    -- Called at CenterServer start and by the GM command "randomcapsulereset". The capsule machines have no counters
    -- to reset: leftover rewards of a previous run stay claimable. Returns 0 so that init goes on.
    RETURN 0;
END;
GO

-- @@DATABASE GameStat
USE [GameStat]
GO
IF OBJECT_ID(N'dbo.RC627_GameDayReport',N'U') IS NULL
    CREATE TABLE dbo.RC627_GameDayReport (
        ReportDate smalldatetime NOT NULL PRIMARY KEY,
        PeakUser int NOT NULL, AvgUser int NOT NULL, LoginUser int NOT NULL,
        PlayMinutes bigint NOT NULL, NewUser int NOT NULL, CashMinutes bigint NOT NULL,
        RaceCount int NOT NULL, Col9 int NOT NULL DEFAULT(0), Col10 int NOT NULL DEFAULT(0), Col11 int NOT NULL DEFAULT(0),
        Col12 int NOT NULL DEFAULT(0), Col13 int NOT NULL DEFAULT(0)
    );
GO
IF OBJECT_ID(N'dbo.RC627_GameSummaryReport',N'U') IS NULL
    CREATE TABLE dbo.RC627_GameSummaryReport (
        SummaryIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CountryCode nvarchar(16) NOT NULL,
        ReportDate smalldatetime NOT NULL,
        PeakUser int NOT NULL, LoginUser int NOT NULL, NormalLogoutUser int NOT NULL,
        PeriodBegin smalldatetime NOT NULL, PeriodEnd smalldatetime NOT NULL, Kind tinyint NOT NULL
    );
GO
CREATE OR ALTER PROCEDURE dbo.UpdateGameDayReport
AS
BEGIN
    SET NOCOUNT ON;
    -- A13: one row per calendar day from the concurrent user samples (Rc_GameConcurrentUser); rebuilds today and the
    -- days that have samples but no report row.
    DECLARE @Day TABLE(D smalldatetime);
    INSERT @Day SELECT DISTINCT CONVERT(smalldatetime,CONVERT(date,BasePeriod)) FROM dbo.Rc_GameConcurrentUser;
    DELETE R FROM dbo.RC627_GameDayReport AS R WHERE R.ReportDate=CONVERT(smalldatetime,CONVERT(date,GETDATE()));
    INSERT dbo.RC627_GameDayReport(ReportDate,PeakUser,AvgUser,LoginUser,PlayMinutes,NewUser,CashMinutes,RaceCount)
    SELECT D.D, ISNULL(MAX(C.ConcurrentUser),0), ISNULL(AVG(C.ConcurrentUser),0), ISNULL(SUM(C.LoginUser),0),
           CONVERT(bigint,ISNULL(SUM(C.ConcurrentUser),0))*5, 0, 0, 0
      FROM @Day AS D
      LEFT JOIN dbo.Rc_GameConcurrentUser AS C ON CONVERT(date,C.BasePeriod)=CONVERT(date,D.D)
     WHERE NOT EXISTS(SELECT 1 FROM dbo.RC627_GameDayReport AS R WHERE R.ReportDate=D.D)
     GROUP BY D.D;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.UpdateGameSummaryReport
    @CountryCode nvarchar(16),
    @EndDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    -- A13: a summary row for the period that ends at @EndDate (the day before it, all channels).
    DECLARE @Begin smalldatetime=DATEADD(day,-1,CONVERT(smalldatetime,@EndDate)), @End smalldatetime=CONVERT(smalldatetime,@EndDate);
    IF NOT EXISTS(SELECT 1 FROM dbo.RC627_GameSummaryReport WHERE CountryCode=@CountryCode AND PeriodEnd=@End)
        INSERT dbo.RC627_GameSummaryReport(CountryCode,ReportDate,PeakUser,LoginUser,NormalLogoutUser,PeriodBegin,PeriodEnd,Kind)
        SELECT @CountryCode, GETDATE(), ISNULL(MAX(ConcurrentUser),0), ISNULL(SUM(LoginUser),0), ISNULL(SUM(NormalLogoutUser),0),
               @Begin, @End, 1
          FROM dbo.Rc_GameConcurrentUser WHERE BasePeriod>=@Begin AND BasePeriod<@End;
    RETURN 0;
END;
GO
