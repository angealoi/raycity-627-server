USE GameDB00;
GO
ALTER PROCEDURE dbo.SetCharacterLevelInfo
    @CharacterID int,
    @CharacterLevel int,
    @CharacterExp int,
    @RetCharacterLevel int OUTPUT,
    @RetCharacterExp int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    -- The native wrapper sends signed level and cumulative EXP changes.
    IF @CharacterLevel IS NULL OR @CharacterExp IS NULL OR @CharacterLevel NOT BETWEEN -32767 AND 32767
        THROW 50072, 'Invalid character progression.', 1;

    DECLARE @saved TABLE (Level int, Exp int);
    UPDATE dbo.RC_CharacterInfo
       SET CharacterLevel=CONVERT(bigint, CharacterLevel)+@CharacterLevel,
           CharacterExp=CONVERT(bigint, CharacterExp)+@CharacterExp
       OUTPUT inserted.CharacterLevel, inserted.CharacterExp INTO @saved
     WHERE CharacterID=@CharacterID
       AND CONVERT(bigint, CharacterLevel)+@CharacterLevel BETWEEN 1 AND 32767
       AND CONVERT(bigint, CharacterExp)+@CharacterExp BETWEEN 0 AND 2147483647;
    IF @@ROWCOUNT <> 1
        THROW 50073, 'Character progression target is missing or the resulting values are out of range.', 1;

    SELECT @RetCharacterLevel=Level, @RetCharacterExp=Exp FROM @saved;
END;
GO
ALTER PROCEDURE dbo.SetCarLevelInfo
    @CarIDX int,
    @CharacterID int,
    @CarLevel int,
    @CarExp int,
    @RetCarLevel int OUTPUT,
    @RetCarExp int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    IF @CarLevel IS NULL OR @CarExp IS NULL OR @CarLevel NOT BETWEEN -32767 AND 32767
        THROW 50074, 'Invalid vehicle progression.', 1;

    DECLARE @saved TABLE (Level int, Exp int);
    UPDATE dbo.RC_CarInfo
       SET CarLevel=CONVERT(bigint, CarLevel)+@CarLevel,
           CarExp=CONVERT(bigint, CarExp)+@CarExp
       OUTPUT inserted.CarLevel, inserted.CarExp INTO @saved
     WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID
       AND CONVERT(bigint, CarLevel)+@CarLevel BETWEEN 1 AND 32767
       AND CONVERT(bigint, CarExp)+@CarExp BETWEEN 0 AND 2147483647;
    IF @@ROWCOUNT <> 1
        THROW 50075, 'Vehicle progression target is missing, unowned, or the resulting values are out of range.', 1;

    SELECT @RetCarLevel=Level, @RetCarExp=Exp FROM @saved;
END;
