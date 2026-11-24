IF OBJECT_ID(N'dbo.RC_ClassRaceTournamentState', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC_ClassRaceTournamentState (
        CharacterID int NOT NULL CONSTRAINT PK_RC_ClassRaceTournamentState PRIMARY KEY,
        TournamentJoin int NOT NULL CONSTRAINT CK_RC_ClassRaceTournamentState_Join CHECK (TournamentJoin >= 0),
        TournamentWin int NOT NULL CONSTRAINT CK_RC_ClassRaceTournamentState_Win CHECK (TournamentWin >= 0),
        TournamentPoint int NOT NULL CONSTRAINT CK_RC_ClassRaceTournamentState_Point CHECK (TournamentPoint >= 0)
    );
END;
GO
CREATE PROCEDURE dbo.SetClassRaceTournament
    @CharacterID int,
    @TournamentJoin int,
    @TournamentWin int,
    @TournamentPoint int
AS
BEGIN
    SET NOCOUNT ON;

    -- Both callers send deltas. RaceAgent sends a negative point delta on enrollment.
    MERGE dbo.RC_ClassRaceTournamentState WITH (HOLDLOCK) AS Target
    USING (VALUES (@CharacterID, @TournamentJoin, @TournamentWin, @TournamentPoint))
        AS Delta (CharacterID, TournamentJoin, TournamentWin, TournamentPoint)
    ON Target.CharacterID = Delta.CharacterID
    WHEN MATCHED THEN UPDATE
        SET TournamentJoin = Target.TournamentJoin + Delta.TournamentJoin,
            TournamentWin = Target.TournamentWin + Delta.TournamentWin,
            TournamentPoint = Target.TournamentPoint + Delta.TournamentPoint
    WHEN NOT MATCHED THEN INSERT (CharacterID, TournamentJoin, TournamentWin, TournamentPoint)
        VALUES (Delta.CharacterID, Delta.TournamentJoin, Delta.TournamentWin, Delta.TournamentPoint);
END;
GO
ALTER PROCEDURE dbo.GetClassRaceState
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;

    -- The native GameServer consumer reads ordinal 14 into its tournament-point cache.
    -- The original meanings of the other bound ordinals could not be recovered.
    -- The OLE DB date decoder requires a calendar date even for an unused column.
    DECLARE @UnsetDate smalldatetime = CONVERT(smalldatetime, '19000101', 112);
    SELECT CAST(NULL AS int) AS Unknown01, CAST(NULL AS int) AS Unknown02,
           CAST(NULL AS int) AS Unknown03, CAST(NULL AS int) AS Unknown04,
           CAST(NULL AS int) AS Unknown05, CAST(NULL AS int) AS Unknown06,
           CAST(NULL AS int) AS Unknown07, CAST(NULL AS int) AS Unknown08,
           CAST(NULL AS int) AS Unknown09, CAST(NULL AS int) AS Unknown10,
           CAST(NULL AS int) AS Unknown11, CAST(NULL AS int) AS Unknown12,
           CAST(NULL AS int) AS Unknown13, ISNULL(S.TournamentPoint, 0) AS TournamentPoint,
           @UnsetDate AS Unknown15, @UnsetDate AS Unknown16
    FROM (VALUES (@CharacterID)) AS C (CharacterID)
    LEFT JOIN dbo.RC_ClassRaceTournamentState AS S ON S.CharacterID = C.CharacterID;
END;
