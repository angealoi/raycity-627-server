IF OBJECT_ID(N'dbo.RC627_GuildPointReservation',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildPointReservation (
        GuildPointDecreaseLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        GuildIDX int NOT NULL,
        DecreasePoint int NOT NULL,
        DecreaseType tinyint NOT NULL,
        CreatedAt datetime2(0) NOT NULL DEFAULT(SYSDATETIME()),
        ClosedAt datetime2(0) NULL
    );
END;
GO
CREATE PROCEDURE dbo.AddGuildPointDecreaseLog @GuildIDX int,@DecreasePoint int,@DecreaseType tinyint,
    @RetGuildPointDecreaseLogIDX int OUTPUT,@RetCurrentGP int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RetGuildPointDecreaseLogIDX=0,@RetCurrentGP=0,@Result=1;
    IF @DecreasePoint IS NULL OR @DecreasePoint>0 OR @DecreaseType IS NULL RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION HoldTournamentGP;
    BEGIN TRY
        DECLARE @Changed TABLE(Balance int);
        UPDATE GameDB00.dbo.IDX_GuildInfo_Table
        SET CurrentGP=ISNULL(CurrentGP,0)+@DecreasePoint OUTPUT inserted.CurrentGP INTO @Changed
        WHERE GuildIDX=@GuildIDX AND ISNULL(CurrentGP,0)+@DecreasePoint>=0;
        IF @@ROWCOUNT>1 THROW 50672, 'The tournament guild identifier is ambiguous.',1;
        IF EXISTS(SELECT 1 FROM @Changed)
        BEGIN
            INSERT dbo.RC627_GuildPointReservation(GuildIDX,DecreasePoint,DecreaseType)
            VALUES(@GuildIDX,@DecreasePoint,@DecreaseType);
            SELECT @RetGuildPointDecreaseLogIDX=CONVERT(int,SCOPE_IDENTITY()),@Result=0;
            SELECT @RetCurrentGP=Balance FROM @Changed;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION HoldTournamentGP;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.DelGuildPointDecreaseLog @GuildIDX int,@GuildPointDecreaseLogIDX int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    -- The native caller reverses GP separately with SetGuildPoint.
    UPDATE dbo.RC627_GuildPointReservation SET ClosedAt=ISNULL(ClosedAt,SYSDATETIME())
    WHERE GuildIDX=@GuildIDX AND GuildPointDecreaseLogIDX=@GuildPointDecreaseLogIDX;
    IF @@ROWCOUNT=1 SET @Result=0;
END;
GO
CREATE PROCEDURE dbo.SetGuildLevelInfo @GuildIDX int,@GuildGroupIDX int,@CharacterID int,
    @GuildLevel smallint,@GuildExp int,@RetGuildLevel smallint OUTPUT,@RetGuildExp int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RetGuildLevel=0,@RetGuildExp=0;
    DECLARE @Updated TABLE(GuildLevel smallint,GuildExp int);
    UPDATE GameDB00.dbo.IDX_GuildInfo_Table
    SET GuildLevel=ISNULL(GuildLevel,0)+@GuildLevel,GuildExp=ISNULL(GuildExp,0)+@GuildExp
    OUTPUT inserted.GuildLevel,inserted.GuildExp INTO @Updated
    WHERE GuildIDX=@GuildIDX
      AND CONVERT(bigint,ISNULL(GuildLevel,0))+@GuildLevel BETWEEN 0 AND 32767
      AND CONVERT(bigint,ISNULL(GuildExp,0))+@GuildExp BETWEEN 0 AND 2147483647
      AND (@CharacterID=0 OR EXISTS(
          SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table
          WHERE GuildIDX=@GuildIDX AND CharacterID=@CharacterID AND GuildGroupIDX=@GuildGroupIDX
      ));
    SELECT @RetGuildLevel=GuildLevel,@RetGuildExp=GuildExp FROM @Updated;
    IF @@ROWCOUNT=0
        SELECT @RetGuildLevel=ISNULL(GuildLevel,0),@RetGuildExp=ISNULL(GuildExp,0)
        FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=@GuildIDX;
END;
