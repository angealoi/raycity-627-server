-- Wave 3, file 1 (written 2026-11-25, NOT INSTALLED): money and mileage deltas for every MoneyType, plus the three
-- save procedures whose argument types are narrower than what GameServer sends.
--
-- Why: the installed GameDB00.dbo.SetCharacterMoney (same text as the 590 backup) changes the balance only for
-- @MoneyType = 12 and for every other type just returns the current balance. GameServer's UserInfo::updateMoney
-- (GS 0x00533B80 -> 0x0052E9B0) calls it for every money change of the racer: the reasons seen in the handlers are
-- 3 (bingo reward, +), 4 (flush of the pending balance kept in memory: PqLeaveField, +/-), 5 (fuel station, -),
-- 8 (storage withdrawal fee, -), 9 (PqRelaxGaugeBuy-style spend, -), 12 (extreme mode), 15, 142 (match fee, -) and the
-- 627 additions 143 (match fee refund, +; features\05-match-refund.md) and 161. The type is only a reason code for the
-- log; the contract (contracts-part1.md section 74) says @MoneyAmount is the signed change and @RetCharacterMoney is the
-- balance the server stores back into its session (CharacterInfo+48). So every type applies the change.
--
-- Arbitrary rules (nothing in the 590 backup defines them):
--   * the balance is kept inside 0 .. 2147483647 (the column is int); a result below 0 stores 0, above stores the cap.
--     The server checks the balance in memory before it spends, so the clamp only matters when memory and database
--     disagree; it never raises an error (RETURN 0 is required: any other value logs out the racer, ForcedLogOut 4188).
--   * a racer that does not exist gives @RetCharacterMoney = 0 and RETURN 0 (the installed text also answered 0 there).
-- Other Set* procedures were checked for the same "only some types are handled" shape (scan of all Set*/Add* definitions
-- for "@...Type = <number>" branches): none has it. SetCharacterRP, SetCharacterLevelInfo, SetCarLevelInfo apply their
-- delta for every source value. The mileage and start position procedures below only get their argument types fixed.
--
-- Contract rows: GS#74 SetCharacterMoney, GS#69 SetCharacterMileage, GS#77 SetCarMileage, GS#71 SetCharacterStartPos
-- (contracts-gs-merged.csv). Installed by install-recovery-wave3.py (--file money-types627).

-- @@DATABASE GameDB00
USE [GameDB00]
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
    UPDATE dbo.RC_CharacterInfo
       SET CharacterMoney = CONVERT(int, CASE
               WHEN CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) < 0 THEN 0
               WHEN CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) > 2147483647 THEN 2147483647
               ELSE CONVERT(bigint, ISNULL(CharacterMoney, 0)) + ISNULL(@MoneyAmount, 0) END)
    OUTPUT inserted.CharacterMoney INTO @Updated
     WHERE CharacterID = @CharacterID;
    IF @@ROWCOUNT <> 1
        RETURN 0;
    SELECT @RetCharacterMoney = CharacterMoney FROM @Updated;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetCharacterMileage
    @CharacterID int,
    @CharacterMileage bigint,
    @RetCharacterMileage bigint OUTPUT
AS
BEGIN
    -- Contract: delta (bigint) in, new total (bigint) out. The installed text used int and overflowed on a large delta.
    SET NOCOUNT ON;
    SET @RetCharacterMileage = 0;
    DECLARE @Updated TABLE (CharacterMileage bigint);
    UPDATE dbo.RC_CharacterInfo
       SET CharacterMileage = CASE WHEN CharacterMileage + ISNULL(@CharacterMileage, 0) < 0 THEN 0
                                   ELSE CharacterMileage + ISNULL(@CharacterMileage, 0) END
    OUTPUT inserted.CharacterMileage INTO @Updated
     WHERE CharacterID = @CharacterID;
    IF @@ROWCOUNT <> 1
        RETURN 0;
    SELECT @RetCharacterMileage = CharacterMileage FROM @Updated;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetCarMileage
    @CarIDX int,
    @CarMileage bigint,
    @RetCarMileage bigint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @RetCarMileage = 0;
    DECLARE @Updated TABLE (CarMileage bigint);
    UPDATE dbo.RC_CarInfo
       SET CarMileage = CASE WHEN CarMileage + ISNULL(@CarMileage, 0) < 0 THEN 0
                             ELSE CarMileage + ISNULL(@CarMileage, 0) END
    OUTPUT inserted.CarMileage INTO @Updated
     WHERE CarIDX = @CarIDX;
    IF @@ROWCOUNT <> 1
        RETURN 0;
    SELECT @RetCarMileage = CarMileage FROM @Updated;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetCharacterStartPos
    @CharacterID int,
    @StartPos_FieldCode int,
    @StartPos_X real,
    @StartPos_Y real,
    @StartPos_Z real
AS
BEGIN
    -- The installed text declared the coordinates int, so a position like 1234.56 was stored as 1235 (the columns are
    -- decimal(18,6)). The server sends real values (GS#71).
    SET NOCOUNT ON;
    UPDATE dbo.RC_CharacterInfo
       SET StartPos_FieldCode = @StartPos_FieldCode,
           StartPos_X = CONVERT(decimal(18,6), @StartPos_X),
           StartPos_Y = CONVERT(decimal(18,6), @StartPos_Y),
           StartPos_Z = CONVERT(decimal(18,6), @StartPos_Z)
     WHERE CharacterID = @CharacterID;
    RETURN 0;
END;
GO
