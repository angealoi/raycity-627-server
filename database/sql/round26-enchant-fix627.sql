-- Round 26 car enchant fix (2026-11-26; spec specs-20261125/round26-car-enchant.md).  Installer: install-round26-enchant-fix627.py.
-- Re-runnable: the column changes and the index are guarded by checks, every procedure is CREATE OR ALTER.  The installer backs up first, runs everything in
-- ONE transaction, self-tests inside a rolled-back savepoint and commits only if everything passes.
--
--   1  RC_Enchant.BtOverRPM / BtPower  int -> real (the 580 GS binds real; the increments are fractions such as 0.7..0.9 and were truncated).  The default
--                                      constraints are dropped and re-added under the names DF_RC_Enchant_BtOverRPM / DF_RC_Enchant_BtPower (value 0).
--      UX_RC_Enchant_CarIDX            unique index on CarIDX (upsert key).  The batch stops (THROW) when a CarIDX is NULL or occurs twice.
--   2  SetCarEnchant                   GS 0x005B7CC0 has ALREADY taken the cost with SetCharacterMoney(15, -cost) and refunds it itself when this procedure
--                                      fails, so @EnchantCharacterMoney is a log value: the money is not touched.  No result sets (the GS reads only RETURN).
--                                      Upsert on CarIDX (the car of a racer without an RC_Enchant row used to be "saved" as 0 rows).  RETURN 1 on a car that is
--                                      not the racer's or on any error -> the GS refunds and logs the racer out.
--   3  GetCarEnchant                   same contract; existence test and SELECT use the same condition (CarIDX), no row -> level 1 and zeros, RETURN 0.
--   4  SetCharacterMoney               money-types627.sql plus ONE rule: @MoneyType 15 (car upgrade; the GS spends without looking at its own balance) with a
--                                      negative amount that would leave the balance below 0 changes nothing, @RetCharacterMoney = current balance, RETURN 1.
--                                      ARBITRARY (no original text).  The GS then logs "updateMoney Failed ... onPqCarUpgrade" and logs the racer out.
--                                      Every other MoneyType keeps the 0 clamp.  This text supersedes the one in money-types627.sql: do not re-run that file
--                                      after this one.

-- @@DATABASE GameDB00
USE [GameDB00]
GO

DECLARE @cols TABLE (n sysname);
INSERT @cols VALUES (N'BtOverRPM'), (N'BtPower');
DECLARE @col sysname, @df sysname, @sql nvarchar(max);
DECLARE walk CURSOR LOCAL FAST_FORWARD FOR SELECT n FROM @cols;
OPEN walk;
FETCH NEXT FROM walk INTO @col;
WHILE @@FETCH_STATUS = 0
BEGIN
    IF EXISTS (SELECT 1 FROM sys.columns AS k JOIN sys.types AS t ON t.user_type_id = k.user_type_id
                WHERE k.object_id = OBJECT_ID(N'dbo.RC_Enchant') AND k.name = @col AND t.name <> N'real')
    BEGIN
        SET @df = (SELECT d.name FROM sys.default_constraints AS d JOIN sys.columns AS k ON k.object_id = d.parent_object_id AND k.column_id = d.parent_column_id
                    WHERE d.parent_object_id = OBJECT_ID(N'dbo.RC_Enchant') AND k.name = @col);
        IF @df IS NOT NULL
        BEGIN
            SET @sql = N'ALTER TABLE dbo.RC_Enchant DROP CONSTRAINT ' + QUOTENAME(@df);
            EXEC sys.sp_executesql @sql;
        END;
        SET @sql = N'ALTER TABLE dbo.RC_Enchant ALTER COLUMN ' + QUOTENAME(@col) + N' real NULL';
        EXEC sys.sp_executesql @sql;
        SET @sql = N'ALTER TABLE dbo.RC_Enchant ADD CONSTRAINT ' + QUOTENAME(N'DF_RC_Enchant_' + @col) + N' DEFAULT (0) FOR ' + QUOTENAME(@col);
        EXEC sys.sp_executesql @sql;
    END;
    FETCH NEXT FROM walk INTO @col;
END;
CLOSE walk;
DEALLOCATE walk;
GO

IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE object_id = OBJECT_ID(N'dbo.RC_Enchant') AND name = N'UX_RC_Enchant_CarIDX')
BEGIN
    IF EXISTS (SELECT 1 FROM dbo.RC_Enchant WHERE CarIDX IS NULL)
    BEGIN
        THROW 50261, N'RC_Enchant has a row with CarIDX NULL; clean it before the unique index.', 1;
    END;
    IF EXISTS (SELECT CarIDX FROM dbo.RC_Enchant GROUP BY CarIDX HAVING COUNT(*) > 1)
    BEGIN
        THROW 50262, N'RC_Enchant has a CarIDX with more than one row; clean it before the unique index.', 1;
    END;
    CREATE UNIQUE INDEX UX_RC_Enchant_CarIDX ON dbo.RC_Enchant (CarIDX);
END;
GO

CREATE OR ALTER PROCEDURE dbo.SetCarEnchant
    @CharacterID int,
    @CharacterLevel tinyint,
    @CarID smallint,
    @CarIDX int,
    @EnchantCharacterMoney int,
    @CarEnchantLevel tinyint,
    @CarRedRPM smallint,
    @CarMaxRPM smallint,
    @CarBtOverRPM real,
    @CarBtPower real,
    @CarTireMu real,
    @CarSpecial real,
    @CarStPower real,
    @CarTorque smallint,
    @OldCarEnchantLevel tinyint,
    @OldCarRedRPM smallint,
    @OldCarMaxRPM smallint,
    @OldCarBtOverRPM real,
    @OldCarBtPower real,
    @OldCarTireMu real,
    @OldCarSpecial real,
    @OldCarStPower real,
    @OldCarTorque smallint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    -- @EnchantCharacterMoney and the Old* values are log values: the GS has already taken the cost (SetCharacterMoney, MoneyType 15).
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInfo WHERE CarIDX = @CarIDX AND CharacterID = @CharacterID)
        RETURN 1;
    DECLARE @own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    BEGIN TRY
        IF @own = 1
        BEGIN
            BEGIN TRANSACTION;
        END
        ELSE
        BEGIN
            SAVE TRANSACTION SetCarEnchant_sp;
        END;
        UPDATE dbo.RC_Enchant WITH (UPDLOCK, HOLDLOCK)
           SET EnchantLevel = ISNULL(@CarEnchantLevel, 0), RedRPM = ISNULL(@CarRedRPM, 0), MaxRPM = ISNULL(@CarMaxRPM, 0),
               BtOverRPM = ISNULL(@CarBtOverRPM, 0), BtPower = ISNULL(@CarBtPower, 0), TireMu = ISNULL(@CarTireMu, 0),
               Special = ISNULL(@CarSpecial, 0), StPower = ISNULL(@CarStPower, 0), Torque = ISNULL(@CarTorque, 0), CharacterID = @CharacterID
         WHERE CarIDX = @CarIDX;
        IF @@ROWCOUNT = 0
        BEGIN
            INSERT dbo.RC_Enchant (CarIDX, CharacterID, EnchantLevel, RedRPM, MaxRPM, BtOverRPM, BtPower, TireMu, Special, StPower, Torque)
            VALUES (@CarIDX, @CharacterID, ISNULL(@CarEnchantLevel, 0), ISNULL(@CarRedRPM, 0), ISNULL(@CarMaxRPM, 0), ISNULL(@CarBtOverRPM, 0),
                    ISNULL(@CarBtPower, 0), ISNULL(@CarTireMu, 0), ISNULL(@CarSpecial, 0), ISNULL(@CarStPower, 0), ISNULL(@CarTorque, 0));
        END;
        IF @own = 1
        BEGIN
            COMMIT TRANSACTION;
        END;
        SET @Result = 0;
        RETURN 0;
    END TRY
    BEGIN CATCH
        IF @own = 1
        BEGIN
            IF @@TRANCOUNT > 0
                ROLLBACK TRANSACTION;
        END
        ELSE IF XACT_STATE() = 1
        BEGIN
            ROLLBACK TRANSACTION SetCarEnchant_sp;
        END;
        SET @Result = 1;
        RETURN 1;
    END CATCH;
END;
GO

CREATE OR ALTER PROCEDURE dbo.GetCarEnchant
    @CharacterID int,
    @CarIDX int,
    @CarEnchantLevel tinyint OUTPUT,
    @CarRedRPM smallint OUTPUT,
    @CarMaxRPM smallint OUTPUT,
    @CarBtOverRPM real OUTPUT,
    @CarBtPower real OUTPUT,
    @CarTireMu real OUTPUT,
    @CarSpecial real OUTPUT,
    @CarStPower real OUTPUT,
    @CarTorque smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- no row (a car that was never upgraded): level 1 and zeros, as before.  The GS needs RETURN 0 (it runs this through its checked helper).
    SELECT @CarEnchantLevel = 1, @CarRedRPM = 0, @CarMaxRPM = 0, @CarBtOverRPM = 0, @CarBtPower = 0, @CarTireMu = 0, @CarSpecial = 0, @CarStPower = 0, @CarTorque = 0;
    SELECT TOP 1 @CarEnchantLevel = ISNULL(EnchantLevel, 1), @CarRedRPM = ISNULL(RedRPM, 0), @CarMaxRPM = ISNULL(MaxRPM, 0),
           @CarBtOverRPM = ISNULL(BtOverRPM, 0), @CarBtPower = ISNULL(BtPower, 0), @CarTireMu = ISNULL(TireMu, 0),
           @CarSpecial = ISNULL(Special, 0), @CarStPower = ISNULL(StPower, 0), @CarTorque = ISNULL(Torque, 0)
      FROM dbo.RC_Enchant
     WHERE CarIDX = @CarIDX
     ORDER BY EnchantLevel DESC;
    RETURN 0;
END;
GO

CREATE OR ALTER PROCEDURE dbo.SetCharacterMoney
    @CharacterID int,
    @MoneyType tinyint,
    @MoneyAmount int,
    @RetCharacterMoney int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @RetCharacterMoney = 0;
    DECLARE @Updated TABLE (CharacterMoney int);
    -- MoneyType 15 (car upgrade): a spend the balance cannot cover is refused instead of clamped to 0 (the GS does not check its own balance there).
    UPDATE dbo.RC_CharacterInfo
       SET CharacterMoney = CONVERT(int, CASE
               WHEN CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) < 0 THEN 0
               WHEN CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) > 2147483647 THEN 2147483647
               ELSE CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) END)
    OUTPUT inserted.CharacterMoney INTO @Updated
     WHERE CharacterID = @CharacterID
       AND NOT (@MoneyType = 15 AND ISNULL(@MoneyAmount, 0) < 0 AND CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) < 0);
    IF @@ROWCOUNT <> 1
    BEGIN
        IF @MoneyType = 15 AND EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID)
        BEGIN
            SELECT @RetCharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
            RETURN 1;
        END;
        RETURN 0;
    END;
    SELECT @RetCharacterMoney = CharacterMoney FROM @Updated;
    RETURN 0;
END;
GO
