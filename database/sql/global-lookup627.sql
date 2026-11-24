CREATE PROCEDURE dbo.GetCharacterID2AccountID
    @CharacterID int,
    @AccountID int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @AccountID = 0;
    SELECT @AccountID=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
END;
GO
CREATE PROCEDURE dbo.GetCharacterID2GuildGroupIDX
    @CharacterID int,
    @GuildGroupIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @GuildGroupIDX = 0;
    SELECT @GuildGroupIDX=ISNULL(GuildGroupIDX,0)
    FROM GameDB00.dbo.IDX_GuildGroupList_Table
    WHERE CharacterID=@CharacterID;
END;
GO
CREATE PROCEDURE dbo.GetGuildMessage
    @GuildIDX int,
    @GuildMessage nvarchar(500) OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @GuildMessage=N'';
    SELECT @GuildMessage=ISNULL(GuildMessage,N'')
    FROM GameDB00.dbo.IDX_GuildInfo_Table
    WHERE GuildIDX=@GuildIDX;
END;
GO
CREATE PROCEDURE dbo.SetGuildMessage
    @GuildIDX int,
    @GuildMessage nvarchar(500)
AS
BEGIN
    SET NOCOUNT ON;
    IF DATALENGTH(@GuildMessage)>500
        THROW 50610, 'The guild message exceeds the supported storage width.', 1;
    UPDATE GameDB00.dbo.IDX_GuildInfo_Table
    SET GuildMessage=@GuildMessage
    WHERE GuildIDX=@GuildIDX;
    IF @@ROWCOUNT=0
        THROW 50611, 'The guild does not exist.', 1;
END;
