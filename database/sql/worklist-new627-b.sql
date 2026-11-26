-- Wave 3, file 5 (written 2026-11-25, NOT INSTALLED): audit/report procedures of the GM tool (PqGetAuditReport,
-- PqGetAuditFullReport), the track ranking reset, and three procedures that no live code path calls (db-gap marks them
-- dead: GetDayReport, SetApplyEventFromItem, SetEventReset, SetItemTransformExpireDate) but that the contract lists.
-- 'new' rows of db-gap\worklist.csv, headers from the contract CSVs. New tables are RC627_, created with
-- IF OBJECT_ID ... IS NULL (the two report tables have the same text as in stub-impl627.sql, which fills them).
-- Install after stub-impl627.sql and worklist-new627-a.sql (reads RC627_CashLog, RC627_CouponUse, Rc_GameConcurrentUser).
--
-- Arbitrary rules (add to features\arbitrary-rules.csv):
--  B1 GetCashChargeAmount: rows of RC627_CashCharge (a GM or the first payment tool writes them; the game has no
--     payment server, D15); empty until then.
--  B2 GetCashItemAmount: one row per cash stock sold on the day: (stock id, stock name, pieces, total price, highest price,
--     day). Names from GameDefinition.RC_GetStockList.
--  B3 GetCouponRewardAmount: (issue index, uses) per day from GameCoupon.RC627_CouponUse.
--  B4 RSP_DW_GetRaycityLog: the data-warehouse feed is the concurrent-user samples: (country, type, channel, login users,
--     concurrent users, 0, login users as bigint); the contract gives no column names.
--  B5 ResetTrackRanking moves every RC627_CharacterTrack row to RC627_CharacterTrackArchive (nothing is lost) and
--     SetEventReset moves the applications of the event to RC627_EventApplicationArchive.
--  B6 SetApplyEventFromItem: one application per account (@ChkAccount=1) and/or per racer (@ChkCharacter=1) and event
--     type; Result 0 ok, 1 refused (already applied), 2 unknown racer. The item is not consumed here.
--  B7 SetItemTransformExpireDate: the SetItemTransform shape with rewards that carry an expiry date; Result 0 ok, 1 invalid
--     (racer, missing source item), 2 not enough money, 3 reward cell not free.

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
IF OBJECT_ID(N'dbo.RC627_CashCharge',N'U') IS NULL
    CREATE TABLE dbo.RC627_CashCharge (
        ChargeIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        AccountID int NOT NULL,
        Amount int NOT NULL,
        ChargedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
CREATE OR ALTER PROCEDURE dbo.GetCashChargeAmount
    @RqDate nvarchar(20)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Day date=CASE WHEN ISDATE(@RqDate)=1 THEN CONVERT(date,@RqDate) ELSE CONVERT(date,GETDATE()) END;
    SELECT AccountID, SUM(Amount) FROM dbo.RC627_CashCharge WHERE CONVERT(date,ChargedAt)=@Day GROUP BY AccountID ORDER BY AccountID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetCashItemAmount
    @RqDate nvarchar(20)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Day date=CASE WHEN ISDATE(@RqDate)=1 THEN CONVERT(date,@RqDate) ELSE CONVERT(date,GETDATE()) END;
    SELECT L.StockID,
           CONVERT(nvarchar(100),ISNULL((SELECT TOP(1) S.StockName FROM GameDefinition.dbo.RC_GetStockList AS S WHERE S.StockID=L.StockID),N'')),
           COUNT(*), SUM(L.Price), MAX(L.Price), CONVERT(smalldatetime,@Day)
      FROM dbo.RC627_CashLog AS L WHERE CONVERT(date,L.LoggedAt)=@Day AND L.Price>0
     GROUP BY L.StockID ORDER BY L.StockID;
    RETURN 0;
END;
GO

-- @@DATABASE GameDB00
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.SetApplyEventFromItem
    @AccountID int,
    @CharacterID int,
    @CarInventoryItemIDX bigint,
    @EventID int,
    @EventApplyType tinyint,
    @ChkAccount tinyint,
    @ChkCharacter tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION ApplyEvent;
    BEGIN TRY
        IF NOT EXISTS(SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID AND AccountID=@AccountID)
            SET @Result=2;
        ELSE IF (@ChkAccount=1 AND EXISTS(SELECT 1 FROM GameEvent.dbo.RC627_EventApplication WITH(UPDLOCK,HOLDLOCK)
                                           WHERE EventID=@EventID AND AccountID=@AccountID AND EventApplyType=@EventApplyType))
             OR (@ChkCharacter=1 AND EXISTS(SELECT 1 FROM GameEvent.dbo.RC627_EventApplication WITH(UPDLOCK,HOLDLOCK)
                                             WHERE EventID=@EventID AND CharacterID=@CharacterID AND EventApplyType=@EventApplyType))
            SET @Result=1;
        ELSE
        BEGIN
            DECLARE @ItemID int=ISNULL((SELECT ItemID FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=@CarInventoryItemIDX
                                         AND CharacterID=@CharacterID),0);
            INSERT GameEvent.dbo.RC627_EventApplication(EventID,AccountID,CharacterID,EventApplyType,AppliedAt,ItemID,Price)
            VALUES(@EventID,@AccountID,@CharacterID,@EventApplyType,GETDATE(),@ItemID,0);
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ApplyEvent;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetItemTransformExpireDate
    @CharacterID int,
    @ReqMoney int,
    @SrcCarInventoryIDX int,
    @RwdCarInventoryIDX int,
    @_MA_SrcItemID int,
    @_0x_SrcItemID int,
    @_1x_SrcItemID int,
    @_MA_SrcInventoryCellNo tinyint,
    @_0x_SrcInventoryCellNo tinyint,
    @_1x_SrcInventoryCellNo tinyint,
    @_MA_SrcCarInventoryItemIDX bigint,
    @_00_SrcCarInventoryItemIDX bigint,
    @_01_SrcCarInventoryItemIDX bigint,
    @_02_SrcCarInventoryItemIDX bigint,
    @_03_SrcCarInventoryItemIDX bigint,
    @_04_SrcCarInventoryItemIDX bigint,
    @_05_SrcCarInventoryItemIDX bigint,
    @_06_SrcCarInventoryItemIDX bigint,
    @_07_SrcCarInventoryItemIDX bigint,
    @_08_SrcCarInventoryItemIDX bigint,
    @_09_SrcCarInventoryItemIDX bigint,
    @_10_SrcCarInventoryItemIDX bigint,
    @_11_SrcCarInventoryItemIDX bigint,
    @_12_SrcCarInventoryItemIDX bigint,
    @_13_SrcCarInventoryItemIDX bigint,
    @_14_SrcCarInventoryItemIDX bigint,
    @_15_SrcCarInventoryItemIDX bigint,
    @_16_SrcCarInventoryItemIDX bigint,
    @_17_SrcCarInventoryItemIDX bigint,
    @_18_SrcCarInventoryItemIDX bigint,
    @_19_SrcCarInventoryItemIDX bigint,
    @_00_RwdInventoryCellNo tinyint,
    @_00_RewAmount tinyint,
    @_00_RwdItemID int,
    @_00_RwdBonding tinyint,
    @_00_RwdEndurance smallint,
    @_00_RwdExpireDate smalldatetime,
    @_00_RwdItemOption1 int,
    @_00_RwdItemOption2 int,
    @_00_RwdItemOption3 int,
    @_01_RwdInventoryCellNo tinyint,
    @_01_RewAmount tinyint,
    @_01_RwdItemID int,
    @_01_RwdBonding tinyint,
    @_01_RwdEndurance smallint,
    @_01_RwdExpireDate smalldatetime,
    @_01_RwdItemOption1 int,
    @_01_RwdItemOption2 int,
    @_01_RwdItemOption3 int,
    @_02_RwdInventoryCellNo tinyint,
    @_02_RewAmount tinyint,
    @_02_RwdItemID int,
    @_02_RwdBonding tinyint,
    @_02_RwdEndurance smallint,
    @_02_RwdExpireDate smalldatetime,
    @_02_RwdItemOption1 int,
    @_02_RwdItemOption2 int,
    @_02_RwdItemOption3 int,
    @CharacterMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Pays @ReqMoney, consumes the listed source inventory rows (all must belong to the racer) and creates the reward
    -- rows in @RwdCarInventoryIDX with the given expiry dates.
    SELECT @CharacterMoney=0, @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION TransformExpire;
    BEGIN TRY
        DECLARE @Money int;
        SELECT @Money=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        DECLARE @Src TABLE(N int, Id bigint);
        INSERT @Src VALUES (0, @_MA_SrcCarInventoryItemIDX),(1, @_00_SrcCarInventoryItemIDX),(2, @_01_SrcCarInventoryItemIDX),(3, @_02_SrcCarInventoryItemIDX),(4, @_03_SrcCarInventoryItemIDX),(5, @_04_SrcCarInventoryItemIDX),(6, @_05_SrcCarInventoryItemIDX),(7, @_06_SrcCarInventoryItemIDX),(8, @_07_SrcCarInventoryItemIDX),(9, @_08_SrcCarInventoryItemIDX),(10, @_09_SrcCarInventoryItemIDX),(11, @_10_SrcCarInventoryItemIDX),(12, @_11_SrcCarInventoryItemIDX),(13, @_12_SrcCarInventoryItemIDX),(14, @_13_SrcCarInventoryItemIDX),(15, @_14_SrcCarInventoryItemIDX),(16, @_15_SrcCarInventoryItemIDX),(17, @_16_SrcCarInventoryItemIDX),(18, @_17_SrcCarInventoryItemIDX),(19, @_18_SrcCarInventoryItemIDX),(20, @_19_SrcCarInventoryItemIDX);
        DELETE FROM @Src WHERE ISNULL(Id,0)=0;
        DECLARE @Rwd TABLE(N int, Cell tinyint, Amount tinyint, ItemID int, Bonding tinyint, Endurance smallint, Expire smalldatetime,
                           O1 int, O2 int, O3 int);
        INSERT @Rwd VALUES (0,@_00_RwdInventoryCellNo,@_00_RewAmount,@_00_RwdItemID,@_00_RwdBonding,@_00_RwdEndurance,@_00_RwdExpireDate,@_00_RwdItemOption1,@_00_RwdItemOption2,@_00_RwdItemOption3),(1,@_01_RwdInventoryCellNo,@_01_RewAmount,@_01_RwdItemID,@_01_RwdBonding,@_01_RwdEndurance,@_01_RwdExpireDate,@_01_RwdItemOption1,@_01_RwdItemOption2,@_01_RwdItemOption3),(2,@_02_RwdInventoryCellNo,@_02_RewAmount,@_02_RwdItemID,@_02_RwdBonding,@_02_RwdEndurance,@_02_RwdExpireDate,@_02_RwdItemOption1,@_02_RwdItemOption2,@_02_RwdItemOption3);
        DELETE FROM @Rwd WHERE ISNULL(ItemID,0)<=0;
        IF @Money IS NULL
            SET @Result=1;
        ELSE IF (SELECT COUNT(*) FROM @Src AS S JOIN dbo.RC_GetInventoryItem AS I
                   ON I.InventoryItemIDX=S.Id AND I.CharacterID=@CharacterID)<>(SELECT COUNT(*) FROM @Src)
            SET @Result=1;
        ELSE IF @ReqMoney<0 OR @Money<@ReqMoney
        BEGIN
            SELECT @Result=2, @CharacterMoney=@Money;
        END
        ELSE IF EXISTS(SELECT 1 FROM @Rwd AS R WHERE EXISTS(SELECT 1 FROM dbo.RC_GetInventoryItem AS X
                          WHERE X.CharacterID=@CharacterID AND X.CarInventoryIDX=@RwdCarInventoryIDX AND X.InventoryCellNo=R.Cell
                            AND X.InventoryItemIDX NOT IN (SELECT Id FROM @Src)))
        BEGIN
            SELECT @Result=3, @CharacterMoney=@Money;
        END
        ELSE
        BEGIN
            DELETE I FROM dbo.RC_GetInventoryItem AS I JOIN @Src AS S ON S.Id=I.InventoryItemIDX WHERE I.CharacterID=@CharacterID;
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney=CharacterMoney-@ReqMoney WHERE CharacterID=@CharacterID;
            DECLARE @n int=0,@k int,@Cell tinyint,@Amt tinyint,@Id int,@Bd tinyint,@En smallint,@Ex smalldatetime,@a int,@b int,@c int,@Ix bigint;
            WHILE @n<3
            BEGIN
                SET @Id=NULL;
                SELECT @Cell=Cell,@Amt=Amount,@Id=ItemID,@Bd=Bonding,@En=Endurance,@Ex=Expire,@a=O1,@b=O2,@c=O3 FROM @Rwd WHERE N=@n;
                SET @k=0;
                WHILE @Id>0 AND @k<ISNULL(NULLIF(@Amt,0),1)
                BEGIN
                    INSERT dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                                                   ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
                    VALUES(@CharacterID,@RwdCarInventoryIDX,@Cell,0,@Id,@En,@En,@Ex,@a,@b,@c,@Bd);
                    SET @Ix=SCOPE_IDENTITY();
                    UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@Ix WHERE InventoryItemIDX=@Ix;
                    SET @k+=1;
                END;
                SET @n+=1;
            END;
            SELECT @CharacterMoney=@Money-@ReqMoney, @Result=0;
        END;
        IF @Result<>0 AND XACT_STATE()=1
        BEGIN
            IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION TransformExpire;
        END
        ELSE IF @Own=1 AND XACT_STATE()=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION TransformExpire;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO

-- @@DATABASE GameEvent
USE [GameEvent]
GO
IF OBJECT_ID(N'dbo.RC627_CharacterTrackArchive',N'U') IS NULL
    CREATE TABLE dbo.RC627_CharacterTrackArchive (
        ArchiveIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ArchivedAt datetime NOT NULL DEFAULT(GETDATE()),
        CharacterID int NOT NULL, TrackID int NOT NULL, Duration int NOT NULL, MaxSpeed int NOT NULL, AvgSpeed int NOT NULL
    );
GO
IF OBJECT_ID(N'dbo.RC627_EventApplicationArchive',N'U') IS NULL
    CREATE TABLE dbo.RC627_EventApplicationArchive (
        ArchiveIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ArchivedAt datetime NOT NULL DEFAULT(GETDATE()),
        ApplicationIDX bigint NOT NULL, EventID int NOT NULL, AccountID int NOT NULL, CharacterID int NOT NULL,
        EventApplyType tinyint NOT NULL, AppliedAt datetime NOT NULL, ItemID int NOT NULL, Price int NOT NULL
    );
GO
CREATE OR ALTER PROCEDURE dbo.GetCouponRewardAmount
    @RqDate nvarchar(20)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Day date=CASE WHEN ISDATE(@RqDate)=1 THEN CONVERT(date,@RqDate) ELSE CONVERT(date,GETDATE()) END;
    SELECT IssueCouponIDX, COUNT(*) FROM GameCoupon.dbo.RC627_CouponUse WHERE CONVERT(date,UsedAt)=@Day
     GROUP BY IssueCouponIDX ORDER BY IssueCouponIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.ResetTrackRanking
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION ResetRank;
    BEGIN TRY
        INSERT dbo.RC627_CharacterTrackArchive(CharacterID,TrackID,Duration,MaxSpeed,AvgSpeed)
        SELECT CharacterID,TrackID,Duration,MaxSpeed,AvgSpeed FROM dbo.RC627_CharacterTrack;
        DELETE FROM dbo.RC627_CharacterTrack;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ResetRank;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetEventReset
    @EventID int,
    @LastUpdateDate smalldatetime OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @LastUpdateDate=CONVERT(smalldatetime,GETDATE()), @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION ResetEvent;
    BEGIN TRY
        INSERT dbo.RC627_EventApplicationArchive(ApplicationIDX,EventID,AccountID,CharacterID,EventApplyType,AppliedAt,ItemID,Price)
        SELECT ApplicationIDX,EventID,AccountID,CharacterID,EventApplyType,AppliedAt,ItemID,Price
          FROM dbo.RC627_EventApplication WHERE EventID=@EventID;
        DELETE FROM dbo.RC627_EventApplication WHERE EventID=@EventID;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ResetEvent;
        THROW;
    END CATCH;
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
CREATE OR ALTER PROCEDURE dbo.GetGameConcurrentUser
    @RqDate nvarchar(20)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Day date=CASE WHEN ISDATE(@RqDate)=1 THEN CONVERT(date,@RqDate) ELSE CONVERT(date,GETDATE()) END;
    SELECT CONVERT(tinyint,ConcurrentUserType), ChannelID, LoginUser, LogoutUser, NormalLogoutUser, ConcurrentUser,
           CONVERT(smalldatetime,BasePeriod)
      FROM dbo.Rc_GameConcurrentUser WHERE CONVERT(date,BasePeriod)=@Day ORDER BY BasePeriod, ChannelID, ConcurrentUserType;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetGameDayReport
    @startDate smalldatetime,
    @endDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ReportDate, PeakUser, AvgUser, LoginUser, PlayMinutes, NewUser, CashMinutes, RaceCount,
           Col9, Col10, Col11, Col12, Col13
      FROM dbo.RC627_GameDayReport WHERE ReportDate>=@startDate AND ReportDate<=@endDate ORDER BY ReportDate;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDayReport
    @startDate smalldatetime,
    @endDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ReportDate, PeakUser, AvgUser, LoginUser, NewUser, PlayMinutes, RaceCount, CashMinutes
      FROM dbo.RC627_GameDayReport WHERE ReportDate>=@startDate AND ReportDate<=@endDate ORDER BY ReportDate;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetGameSummaryReport
    @startDate smalldatetime,
    @endDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ReportDate, PeakUser, LoginUser, NormalLogoutUser, PeriodBegin, PeriodEnd, Kind
      FROM dbo.RC627_GameSummaryReport WHERE ReportDate>=@startDate AND ReportDate<=@endDate ORDER BY ReportDate, SummaryIDX;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.RSP_DW_GetRaycityLog
    @BasePeriod smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(nvarchar(16),N'KR'), CONVERT(tinyint,ConcurrentUserType), CONVERT(tinyint,ChannelID),
           CONVERT(smallint,CASE WHEN LoginUser>32767 THEN 32767 ELSE LoginUser END),
           CONVERT(smallint,CASE WHEN ConcurrentUser>32767 THEN 32767 ELSE ConcurrentUser END),
           CONVERT(tinyint,0), CONVERT(bigint,LoginUser)
      FROM dbo.Rc_GameConcurrentUser WHERE BasePeriod>=@BasePeriod ORDER BY BasePeriod, ChannelID;
    RETURN 0;
END;
GO
