CREATE OR ALTER PROCEDURE dbo.GetCharacterID2GuildIDX
    @CharacterID int,
    @GuildIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @GuildIDX = 0;

    SELECT @GuildIDX = GuildIDX
    FROM GameDB00.dbo.IDX_GuildGroupList_Table
    WHERE CharacterID = @CharacterID;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetGuildIDX2GuildName
    @GuildIDX int,
    @GuildName nvarchar(20) OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @GuildName = NULL;

    SELECT @GuildName = GuildName
    FROM GameDB00.dbo.IDX_GuildInfo_Table
    WHERE GuildIDX = @GuildIDX;

    IF @@ROWCOUNT = 0
        RETURN 1;
    RETURN 0;
END;
