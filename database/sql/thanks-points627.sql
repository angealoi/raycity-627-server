IF OBJECT_ID(N'dbo.RC627_ThanksPoint',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_ThanksPoint (
        ThanksPointIDX bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        CharacterLevel tinyint NOT NULL,
        BeginnerCharacterID int NOT NULL,
        BeginnerCharacterLevel tinyint NOT NULL,
        Point int NOT NULL,
        PointType tinyint NOT NULL,
        RecordedAt datetime2(0) NOT NULL DEFAULT(SYSDATETIME())
    );
    CREATE INDEX IX_RC627_ThanksPoint_Character ON dbo.RC627_ThanksPoint(CharacterID,PointType);
END;
GO
CREATE PROCEDURE dbo.SetThanksPoint @CharacterID int,@CharacterLevel tinyint,
    @BeginnerCharacterID int,@BeginnerCharacterLevel tinyint,@Point int,@PointType tinyint
AS
BEGIN
    SET NOCOUNT ON;
    IF @CharacterID<=0 OR @BeginnerCharacterID<=0 OR @CharacterID=@BeginnerCharacterID
       OR @Point IS NULL OR @Point=0 RETURN;
    INSERT dbo.RC627_ThanksPoint(CharacterID,CharacterLevel,BeginnerCharacterID,
                                BeginnerCharacterLevel,Point,PointType)
    SELECT @CharacterID,@CharacterLevel,@BeginnerCharacterID,@BeginnerCharacterLevel,@Point,@PointType
    WHERE EXISTS(SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID)
      AND EXISTS(SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@BeginnerCharacterID);
END;
