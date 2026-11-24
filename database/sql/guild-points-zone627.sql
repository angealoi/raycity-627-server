IF OBJECT_ID(N'dbo.RC627_GuildPointChange',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildPointChange (
        ChangeIDX bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        GuildIDX int NOT NULL,
        CharacterID int NOT NULL,
        UpdateSource tinyint NOT NULL,
        GPAmount int NOT NULL,
        RecordedAt datetime2(0) NOT NULL DEFAULT(SYSDATETIME())
    );
END;
GO
CREATE PROCEDURE dbo.SetGuildPoint
    @GuildIDX int,
    @CharacterID int,
    @UpdateSource tinyint,
    @GPAmount int,
    @RetAccumulateGP int OUTPUT,
    @RetCurrentGP int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    SET @RetAccumulateGP=0;
    SET @RetCurrentGP=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AddGuildPoint;
    BEGIN TRY
        DECLARE @Rows TABLE(Lifetime int,CurrentGP int);
        UPDATE GameDB00.dbo.IDX_GuildInfo_Table
        SET AccumulateGP=ISNULL(AccumulateGP,0)+CASE WHEN @GPAmount>0 THEN @GPAmount ELSE 0 END,
            CurrentGP=ISNULL(CurrentGP,0)+@GPAmount
        OUTPUT inserted.AccumulateGP,inserted.CurrentGP INTO @Rows
        WHERE GuildIDX=@GuildIDX
          AND CONVERT(bigint,ISNULL(CurrentGP,0))+@GPAmount BETWEEN 0 AND 2147483647
          AND ( @GPAmount<=0 OR CONVERT(bigint,ISNULL(AccumulateGP,0))+@GPAmount<=2147483647 );
        IF (SELECT COUNT(*) FROM @Rows)>1 THROW 50654, 'The guild identifier is ambiguous.',1;
        IF EXISTS (SELECT 1 FROM @Rows)
        BEGIN
            INSERT dbo.RC627_GuildPointChange(GuildIDX,CharacterID,UpdateSource,GPAmount)
            VALUES(@GuildIDX,@CharacterID,@UpdateSource,@GPAmount);
            SELECT @RetAccumulateGP=Lifetime,@RetCurrentGP=CurrentGP,@Result=0 FROM @Rows;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AddGuildPoint;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetZoneInfo @ZoneID tinyint,@ZoneMasterGuildIDX int
AS
BEGIN
    SET NOCOUNT ON;
    MERGE GameDB00.dbo.ZoneInfo WITH(HOLDLOCK) AS Z
    USING(VALUES(@ZoneID,@ZoneMasterGuildIDX)) AS S(ZoneID,GuildIDX) ON Z.ZoneID=S.ZoneID
    WHEN MATCHED THEN UPDATE SET ZoneMasterGuildIDX=S.GuildIDX
    WHEN NOT MATCHED THEN INSERT(ZoneID,ZoneMasterGuildIDX) VALUES(S.ZoneID,S.GuildIDX);
END;
