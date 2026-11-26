-- Corrections of seven installed procedures that disagree with the 580 server call contract.
-- Each section is installed by install-recovery-contract-fixes627.py into the database named by its marker.
-- Every procedure already exists, so every definition is an ALTER and the script is safe to run again.
-- Comments sit inside the procedure bodies because the shared installer reads the first words of each batch.

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
ALTER PROCEDURE dbo.GetGuildLogo @GuildIDX int,@GuildLogo binary(4000) OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    -- MessengerAgent 0x00491930 copies the 4000 bytes only when the RETURN value is 0 and ignores @Result.
    -- A guild without an approved (State=2) logo therefore has to return 1, otherwise the zero padding is
    -- taken as a logo.
    SET NOCOUNT ON;
    SELECT @GuildLogo=0x,@Result=1;
    SELECT @GuildLogo=L.GuildLogo,@Result=0
    FROM dbo.RC627_GuildLogo AS L
    JOIN GameDB00.dbo.IDX_GuildInfo_Table AS G ON G.GuildIDX=L.GuildIDX
    WHERE L.GuildIDX=@GuildIDX AND L.State=2;
    RETURN CONVERT(int,@Result);
END;
GO
-- @@DATABASE GameEvent
USE [GameEvent]
GO
ALTER PROCEDURE dbo.GetTrackRankingTOP1000 @TrackID int
AS
BEGIN
    -- RaceAgent 0x004BF960 reads (Int,Int) rows: the first column is the character id and the second the
    -- record value that RankData orders ascending, so the best (shortest) recorded duration comes first.
    -- A track without records returns no rows.
    SET NOCOUNT ON;
    SELECT TOP (1000) CONVERT(int,CharacterID) AS CharacterID,CONVERT(int,Duration) AS Duration
    FROM dbo.RC627_CharacterTrack
    WHERE TrackID=@TrackID AND Duration>0
    ORDER BY Duration,CharacterID;
END;
GO
-- @@DATABASE GameDB00
USE [GameDB00]
GO
ALTER PROCEDURE dbo.ChkExistCarName @CharacterID int,@CarName nvarchar(50),@Result tinyint OUTPUT
AS
BEGIN
    -- GameServer reads @Result after a successful call: 1 means the name is already used and the purchase,
    -- acquisition or rename is refused (0x0058BA00, 0x0059BF60, 0x00608F30, 0x0060D820). The scope is the
    -- racer's own cars; an empty name never counts as used.
    SET NOCOUNT ON;
    SET @Result=0;
    IF @CarName IS NULL OR LEN(@CarName)=0 RETURN;
    IF EXISTS (SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID=@CharacterID AND NickName=@CarName)
        SET @Result=1;
END;
GO
ALTER PROCEDURE dbo.SetItemEndurance @ItemIDX bigint,@CurEndurance smallint,@RetCurEndurance smallint OUTPUT
AS
BEGIN
    -- GameServer 0x0052AED0, 0x0052BC10 and 0x006578B0 pass the endurance change (negative for wear, -1 for
    -- one use) and store @RetCurEndurance as the new current endurance of the item. The result stays between
    -- 0 and the maximum. An item that is not exactly one inventory row raises an error, which the server
    -- treats as a failed call.
    SET NOCOUNT ON;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetItemEndurance;
    BEGIN TRY
        DECLARE @Updated TABLE (CurEndurance int NOT NULL);
        UPDATE dbo.RC_GetInventoryItem
           SET CurEndurance=CASE WHEN CurEndurance+@CurEndurance<0 THEN 0
                                 WHEN MaxEndurance>0 AND CurEndurance+@CurEndurance>MaxEndurance THEN MaxEndurance
                                 ELSE CurEndurance+@CurEndurance END
        OUTPUT inserted.CurEndurance INTO @Updated
        WHERE ItemIDX=@ItemIDX AND @ItemIDX>0;
        IF (SELECT COUNT(*) FROM @Updated)<>1
            THROW 50670,'The item identifier does not name exactly one inventory item.',1;
        SELECT @RetCurEndurance=CONVERT(smallint,CASE WHEN CurEndurance>32767 THEN 32767 ELSE CurEndurance END)
        FROM @Updated;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetItemEndurance;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.SetCarFuelQuantity @CarIDX int,@FuelQuantity real,@RetFuelQuantity real OUTPUT
AS
BEGIN
    -- GameServer 0x00534C10 sends the fuel change accumulated since the last save (the server keeps the
    -- stored amount plus that pending change) and stores @RetFuelQuantity as the car's stored amount.
    -- The stored fuel never drops below 0. An unknown car raises an error, which the server treats as failure.
    SET NOCOUNT ON;
    DECLARE @Change decimal(18,6)=CONVERT(decimal(18,6),
        CASE WHEN @FuelQuantity>1000000000 THEN 1000000000
             WHEN @FuelQuantity<-1000000000 THEN -1000000000
             ELSE ISNULL(@FuelQuantity,0) END);
    DECLARE @Updated TABLE (FuelQuantity decimal(18,6) NOT NULL);
    UPDATE dbo.RC_CarInfo
       SET FuelQuantity=CASE WHEN FuelQuantity+@Change<0 THEN 0 ELSE FuelQuantity+@Change END
    OUTPUT inserted.FuelQuantity INTO @Updated
    WHERE CarIDX=@CarIDX;
    IF @@ROWCOUNT<>1
        THROW 50671,'The car identifier does not name exactly one car.',1;
    SELECT @RetFuelQuantity=CONVERT(real,FuelQuantity) FROM @Updated;
END;
GO
ALTER PROCEDURE dbo.SetTutorialReward_Item
    @CharacterID int,@TutorialID tinyint,@CarInventoryIDX int,@InventoryCellNo tinyint,@MaxStackCnt tinyint,
    @ItemID int,@Bonding tinyint,@Endurance smallint,@Duration smallint,
    @ItemOption1 int,@ItemOption2 int,@ItemOption3 int,@Result tinyint OUTPUT
AS
BEGIN
    -- GameServer 0x00663C80 treats the reward as given only when the call succeeds and @Result is 0.
    -- The item row is created the way a free purchase creates it (BuyItem with price 0).
    SET NOCOUNT ON;
    SET @Result=1;
    DECLARE @Money int,@ItemResult tinyint;
    EXEC dbo.BuyItem
        @CharacterID=@CharacterID,@CarInventoryIDX=@CarInventoryIDX,@InventoryCellNo=@InventoryCellNo,
        @MaxStackCnt=@MaxStackCnt,@Price=0,@ItemID=@ItemID,@Bonding=@Bonding,@Endurance=@Endurance,
        @Duration=@Duration,@ItemOption1=@ItemOption1,@ItemOption2=@ItemOption2,@ItemOption3=@ItemOption3,
        @CharacterMoney=@Money OUTPUT,@Result=@ItemResult OUTPUT;
    IF @ItemResult=0 SET @Result=0;
END;
GO
ALTER PROCEDURE dbo.SetRaceResult
    @CharacterID int,@CharacterLevel smallint,@CarIDX int,@RaceID int,@RaceType tinyint,@TrackID smallint,
    @RewardRP_Limit int,@RewardRP_RankBase int,@RewardRP_TimeBase int,@RewardMoney int,@Rank smallint,
    @RaceTime int,@RaceResult tinyint,@RetCharacterMoney int OUTPUT,@RetIsUpdatedCurRP tinyint OUTPUT
AS
BEGIN
    -- RaceAgent 0x00448930 reads only @RetIsUpdatedCurRP: 0 makes it show no RP gain (-1) for the racer, so it
    -- is 1 whenever the result was recorded. RaceTime is in milliseconds (timeGetTime difference); a finish
    -- under 500 ms is logged in RC_CheatLog and pays nothing, but no account or address is banned here
    -- because a single address ban would lock out every client of a local server.
    SET NOCOUNT ON;
    SELECT @RetCharacterMoney=0,@RetIsUpdatedCurRP=0;
    DECLARE @Name nvarchar(255),@AccountID int,@Money int,@CurrentRP int,@AccumulatedRP int,
            @RP bigint,@Rain int,@Team bit,@Category tinyint;
    SELECT @Name=CharacterName,@AccountID=AccountID,@Money=ISNULL(CharacterMoney,0)
    FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @AccountID IS NULL RETURN;
    SET @RetCharacterMoney=@Money;
    IF @RewardRP_RankBase<0 OR @RewardRP_TimeBase<0 OR @RewardRP_Limit<0 OR @RewardMoney<0
       OR @RaceResult NOT IN(0,1,2) RETURN;
    IF NOT EXISTS (SELECT 1 FROM GlobalAccount.dbo.RC_Account WHERE AccountID=@AccountID AND ISNULL(Ban,0)=0) RETURN;
    IF @RaceTime>0 AND @RaceTime<500
    BEGIN
        INSERT dbo.RC_CheatLog ([Time],CharacterID,CharacterName,RaceTime,[Rank])
        VALUES (GETDATE(),@CharacterID,@Name,@RaceTime,@Rank);
        RETURN;
    END;
    IF @CarIDX<>0 AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID=@CharacterID AND CarIDX=@CarIDX) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetRaceResult;
    BEGIN TRY
        SELECT @Money=ISNULL(CharacterMoney,0),@CurrentRP=ISNULL(CurrentRP,0),@AccumulatedRP=ISNULL(AccumulatedRP,0)
        FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF NOT EXISTS (
            SELECT 1 FROM dbo.RC627_RacerResult
            WHERE CharacterID=@CharacterID AND ResultKind=3 AND RaceID=@RaceID
              AND CarIDX=@CarIDX AND RaceType=@RaceType AND RaceTime=@RaceTime AND Rank=@Rank
              AND RaceResult=@RaceResult AND RewardMoney=@RewardMoney
              AND RewardRP_RankBase=@RewardRP_RankBase AND RewardRP_TimeBase=@RewardRP_TimeBase
              AND RecordedAt>=DATEADD(minute,-10,SYSDATETIME())
        )
        BEGIN
            SET @Category=CASE @RaceType WHEN 4 THEN 3 WHEN 5 THEN 4 ELSE @RaceType & 15 END;
            SET @Team=CASE WHEN @Category BETWEEN 2 AND 4 THEN 1 ELSE 0 END;
            SET @RP=CONVERT(bigint,@RewardRP_RankBase)+@RewardRP_TimeBase;
            SET @Rain=CASE WHEN @Rank>0 AND @RaceTime>=0 THEN @RewardMoney ELSE 0 END;
            IF @RP>@RewardRP_Limit OR @Rank<=0 OR @RaceTime<0 SET @RP=0;
            IF @RP>2147483647-@CurrentRP SET @RP=2147483647-@CurrentRP;
            IF @Rain>2147483647-@Money SET @Rain=2147483647-@Money;
            SET @CurrentRP+=CONVERT(int,@RP);
            SET @AccumulatedRP=CONVERT(int,CASE WHEN @RP+@AccumulatedRP>2147483647 THEN 2147483647 ELSE @RP+@AccumulatedRP END);
            SET @Money+=@Rain;
            UPDATE dbo.RC_CharacterInfo
               SET CharacterMoney=@Money,CurrentRP=@CurrentRP,AccumulatedRP=@AccumulatedRP
            WHERE CharacterID=@CharacterID;
            IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterState WHERE CharacterID=@CharacterID)
                INSERT dbo.RC_CharacterState (CharacterID) VALUES (@CharacterID);
            UPDATE dbo.RC_CharacterState
            SET SoloRaceWin=ISNULL(SoloRaceWin,0)+CASE WHEN @Team=0 AND @Rank=1 AND @RaceTime>=0 THEN 1 ELSE 0 END,
                SoloRaceLose=ISNULL(SoloRaceLose,0)+CASE WHEN @Team=0 AND @Rank>1 AND @RaceTime>=0 THEN 1 ELSE 0 END,
                SoloRaceRetire=ISNULL(SoloRaceRetire,0)+CASE WHEN @Team=0 AND (@Rank<=0 OR @RaceTime<0) THEN 1 ELSE 0 END,
                TeamRaceWin=ISNULL(TeamRaceWin,0)+CASE WHEN @Team=1 AND @RaceResult=1 THEN 1 ELSE 0 END,
                TeamRaceLose=ISNULL(TeamRaceLose,0)+CASE WHEN @Team=1 AND @RaceResult=2 THEN 1 ELSE 0 END
            WHERE CharacterID=@CharacterID;
            IF @Rank>0 AND @RaceTime>=0
            BEGIN
                IF @Rank=1
                BEGIN
                    UPDATE dbo.RC_MatchRacing SET MatchCount=MatchCount+1 WHERE CharacterID=@CharacterID;
                    IF @@ROWCOUNT=0 INSERT dbo.RC_MatchRacing (CharacterID,MatchCount) VALUES (@CharacterID,1);
                END
                ELSE
                    UPDATE dbo.RC_MatchRacing SET MatchCount=0 WHERE CharacterID=@CharacterID;
            END;
            INSERT dbo.RC627_RacerResult
                (ResultKind,CharacterID,CharacterLevel,CarIDX,RaceID,RaceType,TrackID,RewardRP_Limit,
                 RewardRP_RankBase,RewardRP_TimeBase,RewardMoney,GrantedRP,GrantedRain,Rank,RaceTime,RaceResult)
            VALUES (3,@CharacterID,@CharacterLevel,@CarIDX,@RaceID,@RaceType,@TrackID,@RewardRP_Limit,
                    @RewardRP_RankBase,@RewardRP_TimeBase,@RewardMoney,@RP,@Rain,@Rank,@RaceTime,@RaceResult);
        END;
        SELECT @RetCharacterMoney=@Money,@RetIsUpdatedCurRP=1;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetRaceResult;
        THROW;
    END CATCH;
END;
GO
