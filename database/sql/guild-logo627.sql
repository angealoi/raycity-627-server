IF OBJECT_ID(N'dbo.RC627_GuildLogo',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildLogo (
        GuildLogoIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        GuildIDX int NOT NULL,
        GuildName nvarchar(50) NOT NULL,
        GuildLogo binary(4000) NOT NULL,
        CharacterID int NOT NULL,
        CharacterName nvarchar(50) NOT NULL,
        SubmittedAt smalldatetime NOT NULL,
        State tinyint NOT NULL DEFAULT(1),
        ModeratedBy int NULL,
        ModeratedAt smalldatetime NULL
    );
    CREATE UNIQUE INDEX UX_RC627_GuildLogo_Pending
        ON dbo.RC627_GuildLogo(GuildIDX) WHERE State=1;
    CREATE UNIQUE INDEX UX_RC627_GuildLogo_Approved
        ON dbo.RC627_GuildLogo(GuildIDX) WHERE State=2;
END;
GO
CREATE PROCEDURE dbo.GetGuildLogo @GuildIDX int,@GuildLogo binary(4000) OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @GuildLogo=0x,@Result=1;
    SELECT @GuildLogo=L.GuildLogo,@Result=0
    FROM dbo.RC627_GuildLogo AS L
    JOIN GameDB00.dbo.IDX_GuildInfo_Table AS G ON G.GuildIDX=L.GuildIDX
    WHERE L.GuildIDX=@GuildIDX AND L.State=2;
END;
GO
CREATE PROCEDURE dbo.SetGuildLogo
    @GuildIDX int,@GuildName nvarchar(50),@GuildLogo binary(4000),
    @CharacterID int,@CharacterName nvarchar(50),@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @GuildLogo IS NULL OR @GuildLogo=0x OR @CharacterName IS NULL RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SubmitGuildLogo;
    BEGIN TRY
        DECLARE @GuildExists bit;
        SELECT @GuildExists=1 FROM GameDB00.dbo.IDX_GuildInfo_Table WITH(UPDLOCK,HOLDLOCK)
        WHERE GuildIDX=@GuildIDX AND GuildName=@GuildName;
        IF @GuildExists=1 AND EXISTS (
            SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table
            WHERE CharacterID=@CharacterID AND GuildIDX=@GuildIDX
        )
        BEGIN
            IF EXISTS (SELECT 1 FROM dbo.RC627_GuildLogo WHERE GuildIDX=@GuildIDX AND State=1)
                SET @Result=2;
            ELSE
            BEGIN
                INSERT dbo.RC627_GuildLogo(GuildIDX,GuildName,GuildLogo,CharacterID,CharacterName,SubmittedAt)
                VALUES(@GuildIDX,@GuildName,@GuildLogo,@CharacterID,@CharacterName,GETDATE());
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SubmitGuildLogo;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.GM_GetGuildLogo @ViewType tinyint,@StartDate smalldatetime,
    @EndDate smalldatetime,@GuildName nvarchar(50)
AS
BEGIN
    SET NOCOUNT ON;
    SELECT GuildLogoIDX,GuildIDX,GuildName,CharacterID,CharacterName,SubmittedAt
    FROM dbo.RC627_GuildLogo
    WHERE (@ViewType=0 OR State=@ViewType)
      AND (@StartDate IS NULL OR @StartDate<='19000101' OR SubmittedAt>=@StartDate)
      AND (@EndDate IS NULL OR @EndDate<='19000101' OR SubmittedAt<=@EndDate)
      AND (ISNULL(@GuildName,N'')=N'' OR GuildName=@GuildName)
    ORDER BY GuildLogoIDX;
END;
GO
CREATE PROCEDURE dbo.GM_SetGuildLogo @GuildLogoIDX int,@ApproveType tinyint,@CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    IF @ApproveType NOT IN(1,2,3) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ModerateGuildLogo;
    BEGIN TRY
        DECLARE @GuildIDX int,@LockedGuild int;
        SELECT @GuildIDX=GuildIDX FROM dbo.RC627_GuildLogo WHERE GuildLogoIDX=@GuildLogoIDX;
        SELECT @LockedGuild=GuildIDX FROM GameDB00.dbo.IDX_GuildInfo_Table WITH(UPDLOCK,HOLDLOCK)
        WHERE GuildIDX=@GuildIDX;
        IF @LockedGuild IS NOT NULL AND EXISTS (
            SELECT 1 FROM dbo.RC627_GuildLogo WHERE GuildLogoIDX=@GuildLogoIDX AND State=1
        )
        BEGIN
            IF @ApproveType=1
                UPDATE dbo.RC627_GuildLogo SET State=4,ModeratedAt=GETDATE()
                WHERE GuildIDX=@GuildIDX AND State=2;
            UPDATE dbo.RC627_GuildLogo
               SET State=CASE WHEN @ApproveType=1 THEN 2 ELSE 3 END,
                   ModeratedBy=CASE WHEN @CharacterID>0 THEN @CharacterID END,ModeratedAt=GETDATE()
            WHERE GuildLogoIDX=@GuildLogoIDX;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ModerateGuildLogo;
        THROW;
    END CATCH;
END;
