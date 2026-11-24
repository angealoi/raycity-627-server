IF OBJECT_ID(N'dbo.RC627_FreeItemLog',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_FreeItemLog (
        FreeItemLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        StockID int NOT NULL,
        ClaimedOn date NOT NULL,
        ClaimedAt smalldatetime NOT NULL,
        CONSTRAINT UQ_RC627_FreeItemLog_Daily UNIQUE(CharacterID,StockID,ClaimedOn)
    );
    CREATE INDEX IX_RC627_FreeItemLog_Range ON dbo.RC627_FreeItemLog(CharacterID,StockID,ClaimedAt);
END;
GO
CREATE PROCEDURE dbo.ChkExistFreeItem @CharacterID int,@StockID int,
    @StartDate smalldatetime,@EndDate smalldatetime,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=CASE WHEN EXISTS(
        SELECT 1 FROM dbo.RC627_FreeItemLog
        WHERE CharacterID=@CharacterID AND StockID=@StockID
          AND ClaimedAt>=@StartDate AND ClaimedAt<=@EndDate
    ) THEN 1 ELSE 0 END;
END;
GO
CREATE PROCEDURE dbo.AddFreeItemLog @CharacterID int,@StockID int,@FreeItemLogIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @FreeItemLogIDX=0;
    IF @CharacterID<=0 OR @StockID<=0 RETURN;
    DECLARE @Now datetime=GETDATE(),@Day date;
    SET @Day=CONVERT(date,@Now);
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION LogFreeItem;
    BEGIN TRY
        SELECT @FreeItemLogIDX=FreeItemLogIDX
        FROM dbo.RC627_FreeItemLog WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@CharacterID AND StockID=@StockID AND ClaimedOn=@Day;
        IF @FreeItemLogIDX=0
        BEGIN
            INSERT dbo.RC627_FreeItemLog(CharacterID,StockID,ClaimedOn,ClaimedAt)
            VALUES(@CharacterID,@StockID,@Day,CONVERT(smalldatetime,CONVERT(char(16),@Now,120)));
            SET @FreeItemLogIDX=CONVERT(int,SCOPE_IDENTITY());
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION LogFreeItem;
        THROW;
    END CATCH;
END;
