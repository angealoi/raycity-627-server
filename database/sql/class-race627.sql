IF OBJECT_ID(N'dbo.RC_ClassRaceResult', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC_ClassRaceResult (
        ResultIDX bigint IDENTITY(1,1) NOT NULL CONSTRAINT PK_RC_ClassRaceResult PRIMARY KEY,
        CharacterID int NOT NULL,
        CharacterLevel tinyint NOT NULL,
        CarIDX bigint NOT NULL,
        RoundID tinyint NOT NULL,
        AlphaJoinCnt tinyint NOT NULL,
        AlphaWinCnt tinyint NOT NULL,
        BetaJoinCnt tinyint NOT NULL,
        BetaWinCnt tinyint NOT NULL,
        GammaJoinCnt tinyint NOT NULL,
        GammaWinCnt tinyint NOT NULL,
        DeltaJoinCnt tinyint NOT NULL,
        DeltaWinCnt tinyint NOT NULL,
        EngineItemID int NOT NULL,
        BoosterItemID int NOT NULL,
        BreakItemID int NOT NULL,
        StereItemID int NOT NULL,
        TireItemID int NOT NULL,
        RecordedAtUtc datetime2(3) NOT NULL CONSTRAINT DF_RC_ClassRaceResult_RecordedAtUtc DEFAULT SYSUTCDATETIME()
    );

    CREATE INDEX IX_RC_ClassRaceResult_Character
        ON dbo.RC_ClassRaceResult (CharacterID, ResultIDX DESC);
END;
GO
CREATE PROCEDURE dbo.SetClassRaceResult
    @CharacterID int,
    @CharacterLevel tinyint,
    @CarIDX bigint,
    @RoundID tinyint,
    @AlphaJoinCnt tinyint,
    @AlphaWinCnt tinyint,
    @BetaJoinCnt tinyint,
    @BetaWinCnt tinyint,
    @GammaJoinCnt tinyint,
    @GammaWinCnt tinyint,
    @DeltaJoinCnt tinyint,
    @DeltaWinCnt tinyint,
    @EngineItemID int,
    @BoosterItemID int,
    @BreakItemID int,
    @StereItemID int,
    @TireItemID int
AS
BEGIN
    SET NOCOUNT ON;

    -- RaceAgent finalizes each character once per event. Round numbers can repeat across events.
    INSERT dbo.RC_ClassRaceResult (
        CharacterID, CharacterLevel, CarIDX, RoundID,
        AlphaJoinCnt, AlphaWinCnt, BetaJoinCnt, BetaWinCnt,
        GammaJoinCnt, GammaWinCnt, DeltaJoinCnt, DeltaWinCnt,
        EngineItemID, BoosterItemID, BreakItemID, StereItemID, TireItemID
    )
    VALUES (
        @CharacterID, @CharacterLevel, @CarIDX, @RoundID,
        @AlphaJoinCnt, @AlphaWinCnt, @BetaJoinCnt, @BetaWinCnt,
        @GammaJoinCnt, @GammaWinCnt, @DeltaJoinCnt, @DeltaWinCnt,
        @EngineItemID, @BoosterItemID, @BreakItemID, @StereItemID, @TireItemID
    );
END;
