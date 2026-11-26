-- Character management procedures of the 580 GameServer: delete a racer, trade (deal) password, warehouse password.
-- The installer runs one database at a time, so the file is split by the "-- @DATABASE" lines below
-- (install-recovery-character-mgmt627.py reads each section separately).
--
-- Contract sources (580 GameServer, static analysis in specs-20261124/character-management.md):
--   DelCharacter                0x005BE730 wrapper, 0x00559570 caller, connection dword_964040 (GlobalAccount, the same
--                               connection that runs GetCharacterList and GetCharacterID2GuildInfo)
--   SetCharacterPassword        0x005DF120 wrapper, 0x005B3DF0 (shard connection through 0x00551270: needs RETURN 0)
--   SetWarehousePassword        0x005D9BA0 wrapper, 0x0059B400 (execution success only)
--   GetCharacterStateRename     0x005BEC20 wrapper (shard connection, RETURN 0 needed). Only called for country cn/th.
--   SetAntiAddictTime           0x00606970 wrapper, 0x00605AB0 (GlobalAccount). Only called for country cn/hk.
--   GetCharacterPassword        0x005DEBA0 wrapper, 0x005B3760 reads the OUT slots, "no password" = @Result<>0
--   SetCharacterPasswordError   0x005DF1D0 wrapper, 0x005B4410 passes absolute ErrorCount / LockState values

-- @DATABASE GlobalAccount
CREATE PROCEDURE dbo.DelCharacter
    @AccountID int, @CharacterID int, @GuildGroupIDX int, @SourceType tinyint, @IsClose tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Soft delete: the racer's AccountID becomes its negative value. GetCharacterList filters by AccountID, so the racer
    -- disappears from the selection list; every other row of the racer is left alone and the delete can be undone.
    -- @Result as the server reads it (0x00559570): 0 deleted, 2 not this account's racer (the client shows "abnormal user"),
    -- 1 refused (the client shows "delete failed"), 3 is never used (there is no creation time to judge the 3 hour rule).
    -- @GuildGroupIDX, @SourceType and @IsClose are accepted but unused: a racer that is in a guild is refused, because the
    -- guild member tables are being redesigned and this procedure must not edit them.
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 2;
    IF @AccountID IS NULL OR @AccountID <= 0 OR @CharacterID IS NULL RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION DelCharacter;
    BEGIN TRY
        IF NOT EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK)
                        WHERE CharacterID = @CharacterID AND AccountID = @AccountID)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN 0;
        END;

        -- A racer with a live auction (listed, or in a purchase that is still settling) would strand the escrowed items.
        IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC627_Auction WITH (UPDLOCK, HOLDLOCK)
                    WHERE (SellerID = @CharacterID AND State IN (1, 4, 5)) OR (BuyerID = @CharacterID AND State IN (4, 5)))
           OR EXISTS (SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table WHERE CharacterID = @CharacterID)
        BEGIN
            SET @Result = 1;
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN 0;
        END;

        UPDATE GameDB00.dbo.RC_CharacterInfo SET AccountID = -AccountID
         WHERE CharacterID = @CharacterID AND AccountID = @AccountID;
        IF @@ROWCOUNT <> 1 THROW 50710, 'The racer row changed while it was being deleted.', 1;

        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION DelCharacter;
        SET @Result = 2;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetAntiAddictTime @AccountID int, @TodayPlayTime int, @TodayOfflineTime int
AS
BEGIN
    -- The anti-addiction timer is only started for country cn/hk and there is no column to keep it in.
    SET NOCOUNT ON;
    RETURN 0;
END;
GO
-- @DATABASE GameDB00
CREATE PROCEDURE dbo.SetCharacterPassword @CharacterID int, @Password nvarchar(200), @Result tinyint OUTPUT
AS
BEGIN
    -- Stores the trade password exactly as the client sends it (32 lowercase hex characters). The server reads the
    -- RETURN value: 0 is success. RC_CharacterPassword has no key, so the row is locked and updated, then inserted.
    -- The password is limited to 40 characters because the server reads it back through a 40 character OUT slot.
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    IF @CharacterID IS NULL OR @Password IS NULL OR LEN(@Password) = 0 OR LEN(@Password) > 40 RETURN 1;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetCharacterPassword;
    BEGIN TRY
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK)
                        WHERE CharacterID = @CharacterID AND AccountID > 0)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN 1;
        END;

        -- Whole seconds only: the server binds the date columns as small date times.
        DECLARE @Now datetime = DATEADD(millisecond, -DATEPART(millisecond, GETDATE()), GETDATE());
        UPDATE dbo.RC_CharacterPassword WITH (UPDLOCK, HOLDLOCK)
           SET Password = @Password, ErrorCount = 0, LockState = 0, LastModifyPwDate = @Now, LastUpdateDate = @Now
         WHERE CharacterID = @CharacterID;
        IF @@ROWCOUNT = 0
            INSERT dbo.RC_CharacterPassword (CharacterID, Password, ErrorCount, LockState, LastModifyPwDate, LastUpdateDate)
            VALUES (@CharacterID, @Password, 0, 0, @Now, @Now);

        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetCharacterPassword;
        SET @Result = 1;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.GetCharacterPassword
(
    @CharacterID int,
    @Password nvarchar(100) output,
    @ErrorCount tinyint output,
    @LockState tinyint output,
    @LastModifyPwDate datetime output,
    @LastUpdateDate datetime output,
    @Result tinyint output
)
AS
BEGIN
    -- A racer without a stored password gets exactly the values the previous stub returned (@Result = 1 means "no
    -- password"), so the server behaves as before for every racer that never set one. With a row the stored values are
    -- returned and @Result is 0. The server does not read a result set.
    SET NOCOUNT ON;
    SET @Password = '';
    SET @ErrorCount = 0;
    SET @LockState = 0;
    SET @LastModifyPwDate = '2020-02-02 22:25:55';
    SET @LastUpdateDate = '2020-02-02 22:25:55';
    SET @Result = 1;

    SELECT TOP (1)
           @Password = Password,
           @ErrorCount = CONVERT(tinyint, CASE WHEN ErrorCount < 0 THEN 0 WHEN ErrorCount > 255 THEN 255 ELSE ErrorCount END),
           @LockState = CONVERT(tinyint, CASE WHEN LockState < 0 THEN 0 WHEN LockState > 255 THEN 255 ELSE LockState END),
           @LastModifyPwDate = LastModifyPwDate,
           @LastUpdateDate = LastUpdateDate,
           @Result = 0
      FROM dbo.RC_CharacterPassword
     WHERE CharacterID = @CharacterID
     ORDER BY LastUpdateDate DESC;
END;
GO
ALTER PROCEDURE dbo.SetCharacterPasswordError
(
    @CharacterID int,
    @ErrorCount tinyint output,
    @LockState tinyint output,
    @Result tinyint output
)
AS
BEGIN
    -- The server sends the absolute counter and lock state (0x005B4180, 0x005B1980, 0x005B3EE0); the previous version
    -- added the counter, so a correct entry never cleared the failures. The parameter list is kept as installed.
    SET NOCOUNT ON;
    SET @Result = 0;
    UPDATE dbo.RC_CharacterPassword
       SET ErrorCount = @ErrorCount, LockState = @LockState,
           LastUpdateDate = DATEADD(millisecond, -DATEPART(millisecond, GETDATE()), GETDATE())
     WHERE CharacterID = @CharacterID;
END;
GO
CREATE PROCEDURE dbo.SetWarehousePassword @CharacterID int, @WarehousePassword nvarchar(200)
AS
BEGIN
    -- There is no column for the warehouse password and the schema is not changed, so nothing is stored: the server
    -- keeps the new password for the current session only and a later login starts without one. The server looks only
    -- at whether the call executed, so a missing racer returns 1 without an error.
    SET NOCOUNT ON;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID) RETURN 1;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.GetCharacterStateRename @CharacterID int, @CharacterState tinyint OUTPUT
AS
BEGIN
    -- 255 would force a rename on selection; the call is only made for country cn/th, so every racer is "normal".
    SET NOCOUNT ON;
    SET @CharacterState = 0;
    RETURN 0;
END;
GO
