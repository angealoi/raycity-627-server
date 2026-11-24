IF OBJECT_ID(N'dbo.RC627_MotorShowSchedule',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_MotorShowSchedule (
        MotorShowScheduleIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        Subject nvarchar(120) NOT NULL,
        CarID smallint NOT NULL,
        MoneyAmount int NOT NULL,
        RewardItemID int NOT NULL,
        RecommendMoneyAmount int NOT NULL,
        SaveMoneyAmount int NOT NULL,
        StartsAt smalldatetime NOT NULL,
        EndsAt smalldatetime NOT NULL,
        AccumulateMoney int NOT NULL DEFAULT(0)
    );
    CREATE TABLE dbo.RC627_MotorShow (
        MotorShowIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ScheduleIDX int NOT NULL REFERENCES dbo.RC627_MotorShowSchedule(MotorShowScheduleIDX),
        CharacterID int NOT NULL,
        CharacterName nvarchar(50) NOT NULL,
        CharacterLevel smallint NOT NULL,
        Gender tinyint NOT NULL,
        CarID smallint NOT NULL,
        Subject nvarchar(120) NOT NULL,
        CarExtString nvarchar(4000) NOT NULL,
        RegisteredAt smalldatetime NOT NULL,
        UpdatedAt smalldatetime NOT NULL,
        RecommendCount int NOT NULL DEFAULT(0),
        ObjectionCount int NOT NULL DEFAULT(0),
        CONSTRAINT UQ_RC627_MotorShow_Racer UNIQUE(ScheduleIDX,CharacterID)
    );
    CREATE TABLE dbo.RC627_MotorShowVote (
        ScheduleIDX int NOT NULL REFERENCES dbo.RC627_MotorShowSchedule(MotorShowScheduleIDX),
        MotorShowIDX int NOT NULL REFERENCES dbo.RC627_MotorShow(MotorShowIDX),
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        CharacterLevel smallint NOT NULL,
        AdjustType tinyint NOT NULL,
        VotedAt datetime NOT NULL,
        VotedOn AS CONVERT(date,VotedAt) PERSISTED,
        CONSTRAINT UQ_RC627_MotorShowVote_Once UNIQUE(ScheduleIDX,AccountID,VotedOn)
    );
    CREATE TABLE dbo.RC627_MotorShowRank (
        ScheduleIDX int NOT NULL REFERENCES dbo.RC627_MotorShowSchedule(MotorShowScheduleIDX),
        MotorShowIDX int NOT NULL REFERENCES dbo.RC627_MotorShow(MotorShowIDX),
        Rank tinyint NOT NULL,
        CONSTRAINT PK_RC627_MotorShowRank PRIMARY KEY(ScheduleIDX,Rank),
        CONSTRAINT UQ_RC627_MotorShowRank_Entry UNIQUE(ScheduleIDX,MotorShowIDX)
    );
    CREATE TABLE dbo.RC627_MotorShowReward (
        ScheduleIDX int NOT NULL REFERENCES dbo.RC627_MotorShowSchedule(MotorShowScheduleIDX),
        RewardType tinyint NOT NULL,
        RewardValue int NOT NULL,
        CONSTRAINT PK_RC627_MotorShowReward PRIMARY KEY(ScheduleIDX,RewardType,RewardValue)
    );
END;
GO
IF OBJECT_ID(N'dbo.RC627_StoreMotorShowEntry',N'P') IS NULL
EXEC(N'
CREATE PROCEDURE dbo.RC627_StoreMotorShowEntry @MotorShowIDX int OUTPUT,@ScheduleIDX int,
    @CharacterID int,@CharacterName nvarchar(50),@CharacterLevel smallint,@Gender tinyint,@CarID smallint,
    @Subject nvarchar(120),@CarExtString nvarchar(4000),@MoneyAmount int,@SaveMoney int,
    @Result tinyint OUTPUT,@CharacterMoney int OUTPUT,@AccumulateMoney int OUTPUT,@RegDate smalldatetime OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1,@CharacterMoney=0,@AccumulateMoney=0,@RegDate=''19000101'';
    IF @MoneyAmount IS NULL OR @MoneyAmount>0 OR @SaveMoney IS NULL OR @SaveMoney<0 OR @CarID<=0
       OR NULLIF(LTRIM(RTRIM(@Subject)),N'''') IS NULL OR NULLIF(@CarExtString,N'''') IS NULL RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION StoreMotorShowEntry;
    BEGIN TRY
        DECLARE @Pot int,@Now datetime=GETDATE(),@Balance int,@Name nvarchar(50);
        SELECT @Pot=AccumulateMoney FROM dbo.RC627_MotorShowSchedule WITH(UPDLOCK,HOLDLOCK)
        WHERE MotorShowScheduleIDX=@ScheduleIDX AND (CarID=0 OR CarID=@CarID)
          AND @Now>=StartsAt AND @Now<DATEADD(minute,1,CONVERT(datetime,EndsAt));
        IF @Pot IS NOT NULL AND @Pot<=2147483647-@SaveMoney AND EXISTS (
            SELECT 1 FROM GameDB00.dbo.RC_CarInfo WHERE CharacterID=@CharacterID AND CarID=@CarID
        )
        BEGIN
            SELECT @Balance=CharacterMoney,@Name=CharacterName
            FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
            IF @Balance IS NOT NULL AND CONVERT(bigint,@Balance)+@MoneyAmount>=0
            BEGIN
                IF @MotorShowIDX=0
                BEGIN
                    INSERT dbo.RC627_MotorShow(ScheduleIDX,CharacterID,CharacterName,CharacterLevel,Gender,
                         CarID,Subject,CarExtString,RegisteredAt,UpdatedAt)
                    SELECT @ScheduleIDX,@CharacterID,@Name,@CharacterLevel,@Gender,
                           @CarID,@Subject,@CarExtString,@Now,@Now
                    WHERE @Name=@CharacterName AND NOT EXISTS(
                        SELECT 1 FROM dbo.RC627_MotorShow WHERE ScheduleIDX=@ScheduleIDX AND CharacterID=@CharacterID
                    );
                    IF @@ROWCOUNT=1 SELECT @MotorShowIDX=CONVERT(int,SCOPE_IDENTITY()),@Result=0;
                END
                ELSE
                BEGIN
                    UPDATE dbo.RC627_MotorShow
                    SET CarID=@CarID,Subject=@Subject,CarExtString=@CarExtString,
                        RegisteredAt=@Now,UpdatedAt=@Now,RecommendCount=0
                    WHERE MotorShowIDX=@MotorShowIDX AND ScheduleIDX=@ScheduleIDX AND CharacterID=@CharacterID;
                    IF @@ROWCOUNT=1 SET @Result=0;
                END;
                IF @Result=0
                BEGIN
                    SELECT @CharacterMoney=@Balance+@MoneyAmount,@AccumulateMoney=@Pot+@SaveMoney,@RegDate=@Now;
                    UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterMoney=@CharacterMoney WHERE CharacterID=@CharacterID;
                    IF @@ROWCOUNT<>1 THROW 50678,''Ambiguous exhibition racer wallet.'',1;
                    UPDATE dbo.RC627_MotorShowSchedule SET AccumulateMoney=@AccumulateMoney
                    WHERE MotorShowScheduleIDX=@ScheduleIDX;
                END;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION StoreMotorShowEntry;
        THROW;
    END CATCH;
END;
');
GO
CREATE PROCEDURE dbo.AddMotorShow @MotorShowScheduleIDX int,@CharacterID int,@CharacterName nvarchar(50),
    @CharacterLevel smallint,@Gender tinyint,@CarID smallint,@Subject nvarchar(120),@CarExtString nvarchar(4000),
    @MoneyAmount int,@SaveMoney int,@Result tinyint OUTPUT,@MotorShowIDX int OUTPUT,
    @CharacterMoney int OUTPUT,@AccumulateMoney int OUTPUT,@RegDate smalldatetime OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @MotorShowIDX=0;
    EXEC dbo.RC627_StoreMotorShowEntry @MotorShowIDX OUTPUT,@MotorShowScheduleIDX,@CharacterID,@CharacterName,
         @CharacterLevel,@Gender,@CarID,@Subject,@CarExtString,@MoneyAmount,@SaveMoney,@Result OUTPUT,
         @CharacterMoney OUTPUT,@AccumulateMoney OUTPUT,@RegDate OUTPUT;
END;
GO
CREATE PROCEDURE dbo.SetMotorShow @MotorShowIDX int,@MotorShowScheduleIDX int,@CharacterID int,@CarID smallint,
    @Subject nvarchar(120),@CarExtString nvarchar(4000),@MoneyAmount int,@SaveMoney int,@Result tinyint OUTPUT,
    @CharacterMoney int OUTPUT,@AccumulateMoney int OUTPUT,@RegDate smalldatetime OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    IF @MotorShowIDX<=0
    BEGIN
        SELECT @Result=1,@CharacterMoney=0,@AccumulateMoney=0,@RegDate='19000101';
        RETURN;
    END;
    EXEC dbo.RC627_StoreMotorShowEntry @MotorShowIDX OUTPUT,@MotorShowScheduleIDX,@CharacterID,NULL,
         NULL,NULL,@CarID,@Subject,@CarExtString,@MoneyAmount,@SaveMoney,@Result OUTPUT,
         @CharacterMoney OUTPUT,@AccumulateMoney OUTPUT,@RegDate OUTPUT;
END;
GO
ALTER PROCEDURE dbo.GetMotorShowScheduleList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT MotorShowScheduleIDX,Subject,CarID,MoneyAmount,RewardItemID,RecommendMoneyAmount,
           SaveMoneyAmount,StartsAt,EndsAt
    FROM dbo.RC627_MotorShowSchedule ORDER BY StartsAt,MotorShowScheduleIDX;
END;
GO
CREATE PROCEDURE dbo.AddMotorShowSchedule @MotorShowSubject nvarchar(120),@CarID smallint,
    @MoneyAmount int,@RewardItemID int,@RecommendMoneyAmount int,@SaveMoneyAmount int,
    @StartDate smalldatetime,@EndDate smalldatetime,@Result tinyint OUTPUT,@MotorShowScheduleIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1,@MotorShowScheduleIDX=0;
    IF NULLIF(LTRIM(RTRIM(@MotorShowSubject)),N'') IS NULL OR @CarID<0
       OR @MoneyAmount<0 OR @RewardItemID<0 OR @RecommendMoneyAmount<0 OR @SaveMoneyAmount<0
       OR @StartDate IS NULL OR @EndDate IS NULL OR @EndDate<=@StartDate RETURN;
    INSERT dbo.RC627_MotorShowSchedule(Subject,CarID,MoneyAmount,RewardItemID,RecommendMoneyAmount,
                                     SaveMoneyAmount,StartsAt,EndsAt)
    VALUES(@MotorShowSubject,@CarID,@MoneyAmount,@RewardItemID,@RecommendMoneyAmount,@SaveMoneyAmount,@StartDate,@EndDate);
    SELECT @Result=0,@MotorShowScheduleIDX=CONVERT(int,SCOPE_IDENTITY());
END;
GO
CREATE PROCEDURE dbo.AddMotorShowReward @MotorShowScheduleIDX int,@RewardType tinyint,
    @RewardValue int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @RewardType NOT BETWEEN 1 AND 9 OR @RewardValue<=0 OR NOT EXISTS (
        SELECT 1 FROM dbo.RC627_MotorShowSchedule WHERE MotorShowScheduleIDX=@MotorShowScheduleIDX
    ) RETURN;
    INSERT dbo.RC627_MotorShowReward(ScheduleIDX,RewardType,RewardValue)
    SELECT @MotorShowScheduleIDX,@RewardType,@RewardValue
    WHERE NOT EXISTS(
        SELECT 1 FROM dbo.RC627_MotorShowReward WITH(UPDLOCK,HOLDLOCK)
        WHERE ScheduleIDX=@MotorShowScheduleIDX AND RewardType=@RewardType AND RewardValue=@RewardValue
    );
    SET @Result=0;
END;
GO
CREATE PROCEDURE dbo.GetMotorShowRewardList @MotorShowScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT RewardType,RewardValue FROM dbo.RC627_MotorShowReward
    WHERE ScheduleIDX=@MotorShowScheduleIDX ORDER BY RewardType,RewardValue;
END;
GO
CREATE PROCEDURE dbo.GetMotorShow @MotorShowScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT MotorShowIDX,CharacterID,CharacterName,CharacterLevel,Gender,CarID,Subject,CarExtString,
           RegisteredAt,UpdatedAt,RecommendCount,ObjectionCount
    FROM dbo.RC627_MotorShow WHERE ScheduleIDX=@MotorShowScheduleIDX ORDER BY MotorShowIDX;
END;
GO
CREATE PROCEDURE dbo.GetMotorShowDetail @MotorShowIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CarExtString FROM dbo.RC627_MotorShow WHERE MotorShowIDX=@MotorShowIDX;
END;
GO
CREATE PROCEDURE dbo.GetMotorShowCharacterLog @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ScheduleIDX,MotorShowIDX,CharacterName,CharacterLevel,Gender,CarID,Subject,
           RegisteredAt,RecommendCount,ObjectionCount
    FROM dbo.RC627_MotorShow WHERE CharacterID=@CharacterID ORDER BY ScheduleIDX DESC;
END;
GO
ALTER PROCEDURE dbo.GetMotorShowRankLog @MotorShowScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT E.MotorShowIDX,E.CharacterID,E.CharacterName,E.CharacterLevel,E.Gender,E.CarID,
           R.Rank,E.Subject,E.RegisteredAt,E.RecommendCount,E.ObjectionCount
    FROM dbo.RC627_MotorShowRank AS R JOIN dbo.RC627_MotorShow AS E ON E.MotorShowIDX=R.MotorShowIDX
    WHERE R.ScheduleIDX=@MotorShowScheduleIDX ORDER BY R.Rank;
END;
GO
CREATE PROCEDURE dbo.AddMotorShowRankLog @MotorShowScheduleIDX int,@MotorShowIDX int,
    @Rank tinyint,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @Rank NOT BETWEEN 1 AND 20 OR NOT EXISTS (
        SELECT 1 FROM dbo.RC627_MotorShow WHERE ScheduleIDX=@MotorShowScheduleIDX AND MotorShowIDX=@MotorShowIDX
    ) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetMotorShowRank;
    BEGIN TRY
        IF NOT EXISTS (
            SELECT 1 FROM dbo.RC627_MotorShowRank WITH(UPDLOCK,HOLDLOCK)
            WHERE ScheduleIDX=@MotorShowScheduleIDX AND (Rank=@Rank OR MotorShowIDX=@MotorShowIDX)
        )
            INSERT dbo.RC627_MotorShowRank(ScheduleIDX,MotorShowIDX,Rank)
            VALUES(@MotorShowScheduleIDX,@MotorShowIDX,@Rank);
        IF EXISTS (
            SELECT 1 FROM dbo.RC627_MotorShowRank
            WHERE ScheduleIDX=@MotorShowScheduleIDX AND Rank=@Rank AND MotorShowIDX=@MotorShowIDX
        ) SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetMotorShowRank;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.GetMotorShowRecommendLog @AccountID int,@MotorShowScheduleIDX int,
    @BasePeriod smalldatetime,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=CASE WHEN EXISTS(
        SELECT 1 FROM dbo.RC627_MotorShowVote
        WHERE AccountID=@AccountID AND ScheduleIDX=@MotorShowScheduleIDX AND VotedAt>=@BasePeriod
    ) THEN 1 ELSE 0 END;
END;
GO
CREATE PROCEDURE dbo.AddMotorShowRecommendLog @MotorShowScheduleIDX int,@MotorShowIDX int,@AccountID int,
    @CharacterID int,@CharacterLevel smallint,@CheatState tinyint,@AdjustType tinyint,
    @RecommendCount int OUTPUT,@ObjectionCount int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RecommendCount=0,@ObjectionCount=0,@Result=2;
    IF @CheatState<>0 OR @AdjustType NOT IN(1,2)
       OR NOT EXISTS(SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WHERE AccountID=@AccountID AND CharacterID=@CharacterID) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION VoteMotorShow;
    BEGIN TRY
        DECLARE @Now datetime=GETDATE(),@Today date,@Candidate int;
        SET @Today=CONVERT(date,@Now);
        SET @Result=1;
        SELECT @Candidate=E.CharacterID
        FROM dbo.RC627_MotorShow AS E WITH(UPDLOCK,HOLDLOCK)
        JOIN dbo.RC627_MotorShowSchedule AS S ON S.MotorShowScheduleIDX=E.ScheduleIDX
        WHERE E.MotorShowIDX=@MotorShowIDX AND E.ScheduleIDX=@MotorShowScheduleIDX
         AND @Now>=S.StartsAt AND @Now<DATEADD(minute,1,CONVERT(datetime,S.EndsAt));
        IF @Candidate IS NOT NULL AND @Candidate<>@CharacterID AND NOT EXISTS (
            SELECT 1 FROM dbo.RC627_MotorShowVote WITH(UPDLOCK,HOLDLOCK)
            WHERE ScheduleIDX=@MotorShowScheduleIDX AND AccountID=@AccountID AND VotedOn=@Today
        )
        BEGIN
            INSERT dbo.RC627_MotorShowVote(ScheduleIDX,MotorShowIDX,AccountID,CharacterID,CharacterLevel,AdjustType,VotedAt)
            VALUES(@MotorShowScheduleIDX,@MotorShowIDX,@AccountID,@CharacterID,@CharacterLevel,@AdjustType,@Now);
            DECLARE @Current TABLE(RecommendCount int,ObjectionCount int);
            UPDATE dbo.RC627_MotorShow
            SET RecommendCount=RecommendCount+CASE WHEN @AdjustType=1 THEN 1 ELSE 0 END,
                ObjectionCount=ObjectionCount+CASE WHEN @AdjustType=2 THEN 1 ELSE 0 END
            OUTPUT inserted.RecommendCount,inserted.ObjectionCount INTO @Current
            WHERE MotorShowIDX=@MotorShowIDX;
            SELECT @RecommendCount=RecommendCount,@ObjectionCount=ObjectionCount,@Result=0 FROM @Current;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION VoteMotorShow;
        THROW;
    END CATCH;
END;
