IF OBJECT_ID(N'dbo.RC627_EventApplication',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_EventApplication (
        ApplicationIDX bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        EventID int NOT NULL,
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        EventApplyType tinyint NOT NULL,
        AppliedAt datetime NOT NULL,
        ItemID int NOT NULL DEFAULT(0),
        Price int NOT NULL DEFAULT(0)
    );
    CREATE INDEX IX_RC627_EventApplication_Character
        ON dbo.RC627_EventApplication(EventID,EventApplyType,CharacterID,AppliedAt);
    CREATE INDEX IX_RC627_EventApplication_Account
        ON dbo.RC627_EventApplication(EventID,EventApplyType,AccountID,AppliedAt);
END;
GO
CREATE PROCEDURE dbo.ChkApplyEvent @AccountID int,@CharacterID int,@EventID int,
    @EventApplyType tinyint,@ChkAccount tinyint,@ChkCharacter tinyint,@ChkEventTime tinyint,
    @ApplyStartTime smalldatetime,@ApplyEndTime smalldatetime,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=0;
    IF @ChkAccount<>0 AND EXISTS (
        SELECT 1 FROM dbo.RC627_EventApplication
        WHERE EventID=@EventID AND EventApplyType=@EventApplyType AND AccountID=@AccountID
    )
        SET @Result=2;
    ELSE IF @ChkCharacter<>0 AND EXISTS (
        SELECT 1 FROM dbo.RC627_EventApplication
        WHERE EventID=@EventID AND EventApplyType=@EventApplyType AND CharacterID=@CharacterID
    )
        SET @Result=3;
    ELSE IF @ChkEventTime<>0
    BEGIN
        DECLARE @Now datetime=GETDATE();
        IF @ApplyStartTime IS NULL OR @ApplyEndTime IS NULL
           OR @Now<@ApplyStartTime OR @Now>=DATEADD(minute,1,CONVERT(datetime,@ApplyEndTime))
            SET @Result=6;
        ELSE IF EXISTS (
            SELECT 1 FROM dbo.RC627_EventApplication
            WHERE EventID=@EventID AND EventApplyType=@EventApplyType AND CharacterID=@CharacterID
              AND AppliedAt>=@ApplyStartTime AND AppliedAt<DATEADD(minute,1,CONVERT(datetime,@ApplyEndTime))
        )
            SET @Result=4;
    END;
END;
GO
CREATE PROCEDURE dbo.GetCharacterEventApplyCount @EventID int,@CharacterID int,
    @TotalApplyCount int OUTPUT,@CharacterApplyCount int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @TotalApplyCount=COUNT(*),
           @CharacterApplyCount=ISNULL(SUM(CASE WHEN CharacterID=@CharacterID THEN 1 ELSE 0 END),0)
    FROM dbo.RC627_EventApplication WHERE EventID=@EventID;
END;
