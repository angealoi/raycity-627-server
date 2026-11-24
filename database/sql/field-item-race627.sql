IF OBJECT_ID(N'dbo.RC627_RacerResult',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_RacerResult (
        RecordedIDX bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ResultKind tinyint NOT NULL,
        CharacterID int NOT NULL,
        CharacterLevel smallint NULL,
        CarIDX int NOT NULL,
        RaceID int NOT NULL,
        RaceType tinyint NOT NULL,
        TrackID smallint NULL,
        RewardRP_Limit int NOT NULL,
        RewardRP_RankBase int NOT NULL,
        RewardRP_TimeBase int NOT NULL,
        RewardMoney int NOT NULL,
        GrantedRP int NOT NULL,
        GrantedRain int NOT NULL,
        Rank smallint NOT NULL,
        RaceTime int NOT NULL,
        RaceResult tinyint NOT NULL,
        RecordedAt datetime2(0) NOT NULL DEFAULT(SYSDATETIME())
    );
    CREATE INDEX IX_RC627_RacerResult_RacerSession
        ON dbo.RC627_RacerResult(CharacterID,ResultKind,RaceID,RecordedAt);
END;
GO
IF OBJECT_ID(N'dbo.RC627_RecordRacerResult',N'P') IS NULL
EXEC(N'
CREATE PROCEDURE dbo.RC627_RecordRacerResult @Kind tinyint,@CharacterID int,@CharacterLevel smallint,
    @CarIDX int,@RaceID int,@RaceType tinyint,@TrackID smallint,@RewardRP_Limit int,
    @RewardRP_RankBase int,@RewardRP_TimeBase int,@RewardMoney int,@Rank smallint,@RaceTime int,@RaceResult tinyint,
    @Money int OUTPUT,@CurrentRP int OUTPUT,@AccumulatedRP int OUTPUT,@Updated tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Money=0,@CurrentRP=0,@AccumulatedRP=0,@Updated=0;
    IF @RewardRP_RankBase<0 OR @RewardRP_TimeBase<0 OR @RewardRP_Limit<0 OR @RewardMoney<0
       OR @RaceResult NOT IN(0,1,2) OR @Kind NOT IN(1,2) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION RecordRacerResult;
    BEGIN TRY
        DECLARE @AccountID int,@RP bigint,@Rain int,@Team bit,@Category tinyint;
        SELECT @AccountID=AccountID,@Money=ISNULL(CharacterMoney,0),@CurrentRP=ISNULL(CurrentRP,0),
               @AccumulatedRP=ISNULL(AccumulatedRP,0)
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @AccountID IS NOT NULL
           AND (@CarIDX=0 OR EXISTS(
               SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID=@CharacterID AND CarIDX=@CarIDX
           ))
           AND EXISTS(SELECT 1 FROM GlobalAccount.dbo.RC_Account WHERE AccountID=@AccountID AND ISNULL(Ban,0)=0)
        BEGIN
            IF NOT EXISTS (
                SELECT 1 FROM dbo.RC627_RacerResult
                WHERE CharacterID=@CharacterID AND ResultKind=@Kind AND RaceID=@RaceID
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
                SET @AccumulatedRP=CONVERT(int,CASE WHEN @RP+@AccumulatedRP>2147483647
                                                  THEN 2147483647 ELSE @RP+@AccumulatedRP END);
                SET @Money+=@Rain;
                UPDATE dbo.RC_CharacterInfo
                   SET CharacterMoney=@Money,CurrentRP=@CurrentRP,AccumulatedRP=@AccumulatedRP
                WHERE CharacterID=@CharacterID;
                IF NOT EXISTS(SELECT 1 FROM dbo.RC_CharacterState WHERE CharacterID=@CharacterID)
                    INSERT dbo.RC_CharacterState(CharacterID) VALUES(@CharacterID);
                IF @Kind=1
                    UPDATE dbo.RC_CharacterState
                    SET FieldSoloRaceWin=ISNULL(FieldSoloRaceWin,0)+CASE WHEN @Team=0 AND @Rank=1 AND @RaceTime>=0 THEN 1 ELSE 0 END,
                        FieldSoloRaceLose=ISNULL(FieldSoloRaceLose,0)+CASE WHEN @Team=0 AND @Rank>1 AND @RaceTime>=0 THEN 1 ELSE 0 END,
                        FieldSoloRaceRetire=ISNULL(FieldSoloRaceRetire,0)+CASE WHEN @Team=0 AND (@Rank<=0 OR @RaceTime<0) THEN 1 ELSE 0 END,
                        FieldTeamRaceWin=ISNULL(FieldTeamRaceWin,0)+CASE WHEN @Team=1 AND @RaceResult=1 THEN 1 ELSE 0 END,
                        FieldTeamRaceLose=ISNULL(FieldTeamRaceLose,0)+CASE WHEN @Team=1 AND @RaceResult=2 THEN 1 ELSE 0 END
                    WHERE CharacterID=@CharacterID;
                IF @Kind=2
                    UPDATE dbo.RC_CharacterState
                    SET ItemSoloRaceWin=ISNULL(ItemSoloRaceWin,0)+CASE WHEN @Team=0 AND @Rank=1 AND @RaceTime>=0 THEN 1 ELSE 0 END,
                        ItemSoloRaceLose=ISNULL(ItemSoloRaceLose,0)+CASE WHEN @Team=0 AND @Rank>1 AND @RaceTime>=0 THEN 1 ELSE 0 END,
                        ItemSoloRaceRetire=ISNULL(ItemSoloRaceRetire,0)+CASE WHEN @Team=0 AND (@Rank<=0 OR @RaceTime<0) THEN 1 ELSE 0 END,
                        ItemTeamRaceWin=ISNULL(ItemTeamRaceWin,0)+CASE WHEN @Team=1 AND @RaceResult=1 THEN 1 ELSE 0 END,
                        ItemTeamRaceLose=ISNULL(ItemTeamRaceLose,0)+CASE WHEN @Team=1 AND @RaceResult=2 THEN 1 ELSE 0 END
                    WHERE CharacterID=@CharacterID;
                INSERT dbo.RC627_RacerResult
                    (ResultKind,CharacterID,CharacterLevel,CarIDX,RaceID,RaceType,TrackID,RewardRP_Limit,
                     RewardRP_RankBase,RewardRP_TimeBase,RewardMoney,GrantedRP,GrantedRain,Rank,RaceTime,RaceResult)
                VALUES(@Kind,@CharacterID,@CharacterLevel,@CarIDX,@RaceID,@RaceType,@TrackID,@RewardRP_Limit,
                       @RewardRP_RankBase,@RewardRP_TimeBase,@RewardMoney,@RP,@Rain,@Rank,@RaceTime,@RaceResult);
            END;
            SET @Updated=1;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION RecordRacerResult;
        THROW;
    END CATCH;
END;
');
GO
CREATE PROCEDURE dbo.SetFieldRaceResult @CharacterID int,@CarIDX int,@RaceID int,@RaceType tinyint,
    @RewardRP_Limit int,@RewardRP_RankBase int,@RewardRP_TimeBase int,@RewardMoney int,
    @Rank smallint,@RaceTime int,@RaceResult tinyint,
    @RetFieldSoloRaceWin int OUTPUT,@RetFieldSoloRaceLose int OUTPUT,@RetFieldSoloRaceRetire int OUTPUT,
    @RetFieldTeamRaceWin int OUTPUT,@RetFieldTeamRaceLose int OUTPUT,@RetCharacterMoney int OUTPUT,
    @RetCurrentRP int OUTPUT,@RetAccumulatedRP int OUTPUT,@RetIsUpdatedCurRP tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RetFieldSoloRaceWin=0,@RetFieldSoloRaceLose=0,@RetFieldSoloRaceRetire=0,
           @RetFieldTeamRaceWin=0,@RetFieldTeamRaceLose=0;
    EXEC dbo.RC627_RecordRacerResult 1,@CharacterID,NULL,@CarIDX,@RaceID,@RaceType,NULL,
         @RewardRP_Limit,@RewardRP_RankBase,@RewardRP_TimeBase,@RewardMoney,@Rank,@RaceTime,@RaceResult,
         @RetCharacterMoney OUTPUT,@RetCurrentRP OUTPUT,@RetAccumulatedRP OUTPUT,@RetIsUpdatedCurRP OUTPUT;
    SELECT @RetFieldSoloRaceWin=ISNULL(FieldSoloRaceWin,0),@RetFieldSoloRaceLose=ISNULL(FieldSoloRaceLose,0),
           @RetFieldSoloRaceRetire=ISNULL(FieldSoloRaceRetire,0),@RetFieldTeamRaceWin=ISNULL(FieldTeamRaceWin,0),
           @RetFieldTeamRaceLose=ISNULL(FieldTeamRaceLose,0)
    FROM dbo.RC_CharacterState WHERE CharacterID=@CharacterID;
END;
GO
CREATE PROCEDURE dbo.SetItemRaceResult @CharacterID int,@CharacterLevel smallint,@CarIDX int,
    @RaceID int,@RaceType tinyint,@TrackID smallint,@RewardRP_Limit int,@RewardRP_RankBase int,
    @RewardRP_TimeBase int,@RewardMoney int,@Rank smallint,@RaceTime int,@RaceResult tinyint,
    @RetCharacterMoney int OUTPUT,@RetIsUpdatedCurRP tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @RP int,@Accumulated int;
    EXEC dbo.RC627_RecordRacerResult 2,@CharacterID,@CharacterLevel,@CarIDX,@RaceID,@RaceType,@TrackID,
         @RewardRP_Limit,@RewardRP_RankBase,@RewardRP_TimeBase,@RewardMoney,@Rank,@RaceTime,@RaceResult,
         @RetCharacterMoney OUTPUT,@RP OUTPUT,@Accumulated OUTPUT,@RetIsUpdatedCurRP OUTPUT;
END;
