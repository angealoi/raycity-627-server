CREATE PROCEDURE dbo.SetCharacterNameForGame @AccountID int,@CharacterID int,
    @CharacterName nvarchar(50),@Result smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=-1;
    IF @CharacterName IS NULL OR NULLIF(LTRIM(RTRIM(@CharacterName)),N'') IS NULL RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION RenameGameCharacter;
    BEGIN TRY
        DECLARE @Current nvarchar(50);
        SELECT @Current=CharacterName
        FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@CharacterID AND AccountID=@AccountID;
        IF @@ROWCOUNT=1
        BEGIN
            IF EXISTS (
                SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
                WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID
            )
                SET @Result=0;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName
                WHERE CharacterID=@CharacterID AND AccountID=@AccountID;
                IF @@ROWCOUNT=1 SET @Result=1;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION RenameGameCharacter;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.GM_SetZoneInfo
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE GameDB00.dbo.ZoneInfo SET ZoneMasterGuildIDX=0 WHERE ISNULL(ZoneMasterGuildIDX,0)<>0;
END;
