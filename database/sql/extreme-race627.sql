IF OBJECT_ID(N'dbo.RC627_ExtremeRace',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_ExtremeRace (
        ExtremeIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ScheduleID int NOT NULL,
        ChannelID tinyint NOT NULL,
        StartsOn AS CONVERT(date,StartsAt) PERSISTED,
        StartsAt smalldatetime NOT NULL,
        FinishesAt smalldatetime NOT NULL,
        Param int NOT NULL,
        CONSTRAINT UQ_RC627_ExtremeRace_Once UNIQUE(ScheduleID,ChannelID,StartsOn)
    );
    CREATE TABLE dbo.RC627_ExtremeRaceResult (
        ExtremeIDX int NOT NULL REFERENCES dbo.RC627_ExtremeRace(ExtremeIDX),
        CharacterID int NOT NULL,
        RoundID tinyint NOT NULL,
        Rank int NOT NULL,
        FinishTime int NOT NULL,
        CharacterLevel tinyint NOT NULL,
        CONSTRAINT PK_RC627_ExtremeRaceResult PRIMARY KEY(ExtremeIDX,CharacterID,RoundID)
    );
END;
GO
ALTER PROCEDURE dbo.ChkExistExtreme @ScheduleID int,@ChannelID tinyint,
    @StartDate smalldatetime,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=CASE WHEN EXISTS (
        SELECT 1 FROM dbo.RC627_ExtremeRace
        WHERE ScheduleID=@ScheduleID AND ChannelID=@ChannelID AND StartsOn=CONVERT(date,@StartDate)
    ) THEN 1 ELSE 0 END;
END;
GO
ALTER PROCEDURE dbo.AddExtreme @ScheduleID int,@ChannelID tinyint,@StartDate smalldatetime,
    @EndDate smalldatetime,@Param int,@ExtreamLogIDX int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @ExtreamLogIDX=0,@Result=1;
    IF @ScheduleID<=0 OR @StartDate IS NULL OR @EndDate IS NULL OR @Param IS NULL RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AddExtremeRace;
    BEGIN TRY
        SELECT @ExtreamLogIDX=ExtremeIDX
        FROM dbo.RC627_ExtremeRace WITH(UPDLOCK,HOLDLOCK)
        WHERE ScheduleID=@ScheduleID AND ChannelID=@ChannelID AND StartsOn=CONVERT(date,@StartDate);
        IF @ExtreamLogIDX=0
        BEGIN
            INSERT dbo.RC627_ExtremeRace(ScheduleID,ChannelID,StartsAt,FinishesAt,Param)
            VALUES(@ScheduleID,@ChannelID,@StartDate,@EndDate,@Param);
            SET @ExtreamLogIDX=CONVERT(int,SCOPE_IDENTITY());
        END;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AddExtremeRace;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.AddExtremeLog @ExtremeIDX int,@CharacterID int,
    @RoundID tinyint,@Rank int,@FinishTime int,@CharacterLevel tinyint,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @ExtremeIDX<=0 OR @CharacterID<=0 OR @RoundID=0 OR @Rank IS NULL OR @FinishTime IS NULL RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AddExtremeRaceResult;
    BEGIN TRY
        IF EXISTS(SELECT 1 FROM dbo.RC627_ExtremeRace WITH(HOLDLOCK) WHERE ExtremeIDX=@ExtremeIDX)
        BEGIN
            IF NOT EXISTS (
                SELECT 1 FROM dbo.RC627_ExtremeRaceResult WITH(UPDLOCK,HOLDLOCK)
                WHERE ExtremeIDX=@ExtremeIDX AND CharacterID=@CharacterID AND RoundID=@RoundID
            )
                INSERT dbo.RC627_ExtremeRaceResult(ExtremeIDX,CharacterID,RoundID,Rank,FinishTime,CharacterLevel)
                VALUES(@ExtremeIDX,@CharacterID,@RoundID,@Rank,@FinishTime,@CharacterLevel);
            IF EXISTS (
                SELECT 1 FROM dbo.RC627_ExtremeRaceResult
                WHERE ExtremeIDX=@ExtremeIDX AND CharacterID=@CharacterID AND RoundID=@RoundID
                  AND Rank=@Rank AND FinishTime=@FinishTime AND CharacterLevel=@CharacterLevel
            ) SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AddExtremeRaceResult;
        THROW;
    END CATCH;
END;
