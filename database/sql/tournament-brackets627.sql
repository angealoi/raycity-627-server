IF OBJECT_ID(N'dbo.RC627_TournamentSchedule', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_TournamentSchedule (
        CRTSIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        MatchID tinyint NOT NULL,
        ScheduleID int NOT NULL,
        MatchDate smalldatetime NOT NULL,
        LastRoundID tinyint NOT NULL,
        CRTSState tinyint NOT NULL
    );
    CREATE INDEX IX_RC627_TournamentSchedule_Date
        ON dbo.RC627_TournamentSchedule (CRTSState, MatchDate, CRTSIDX);
END;
IF OBJECT_ID(N'dbo.RC627_TournamentTeam', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_TournamentTeam (
        CRTTIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CRTSIDX int NOT NULL REFERENCES dbo.RC627_TournamentSchedule (CRTSIDX),
        CharacterID1 int NOT NULL,
        CharacterID2 int NOT NULL,
        CharacterID3 int NOT NULL,
        CharacterName1 nvarchar(50) NOT NULL,
        CharacterName2 nvarchar(50) NOT NULL,
        CharacterName3 nvarchar(50) NOT NULL
    );
    CREATE INDEX IX_RC627_TournamentTeam_Schedule
        ON dbo.RC627_TournamentTeam (CRTSIDX, CRTTIDX);
END;
IF OBJECT_ID(N'dbo.RC627_TournamentRoundResult', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_TournamentRoundResult (
        CRTRIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CRTSIDX int NOT NULL REFERENCES dbo.RC627_TournamentSchedule (CRTSIDX),
        RoundID tinyint NOT NULL,
        TeamIDX1 int NOT NULL,
        TeamIDX2 int NOT NULL,
        TeamIDX3 int NOT NULL,
        TeamIDX4 int NOT NULL,
        ResultState tinyint NOT NULL
    );
    CREATE INDEX IX_RC627_TournamentRoundResult_Schedule
        ON dbo.RC627_TournamentRoundResult (CRTSIDX, ResultState, RoundID, CRTRIDX);
END;
GO
CREATE PROCEDURE dbo.AddClassRaceTournamentSchedule
    @MatchID int,
    @ScheduleID int,
    @MatchDate smalldatetime,
    @LastRoundID tinyint,
    @CRTSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_TournamentSchedule (MatchID, ScheduleID, MatchDate, LastRoundID, CRTSState)
    VALUES (@MatchID, @ScheduleID, @MatchDate, @LastRoundID, 1);
    SET @CRTSIDX = CONVERT(int, SCOPE_IDENTITY());
    SET @Result = 0;
END;
GO
CREATE PROCEDURE dbo.SetClassRaceTournamentSchedule
    @CRTSIDX int,
    @LastRoundID int,
    @CRTSState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_TournamentSchedule
    SET LastRoundID=@LastRoundID, CRTSState=@CRTSState
    WHERE CRTSIDX=@CRTSIDX;
    IF @@ROWCOUNT=0
        THROW 50601, 'The class race tournament schedule does not exist.', 1;
END;
GO
CREATE PROCEDURE dbo.GetClassRaceTournamentSchedule
    @MatchDate smalldatetime,
    @CRTSState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Day smalldatetime = CONVERT(date, @MatchDate);
    SELECT CRTSIDX, MatchID, ScheduleID, MatchDate, LastRoundID
    FROM dbo.RC627_TournamentSchedule
    WHERE CRTSState=@CRTSState AND MatchDate>=@Day AND DATEDIFF(day,@Day,MatchDate)=0
    ORDER BY MatchDate, CRTSIDX;
END;
GO
CREATE PROCEDURE dbo.AddClassRaceTournamentTeam
    @CRTSIDX int,
    @CharacterID1 int,
    @CharacterID2 int,
    @CharacterID3 int,
    @CharacterName1 nvarchar(50),
    @CharacterName2 nvarchar(50),
    @CharacterName3 nvarchar(50),
    @CRTTIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_TournamentTeam (
        CRTSIDX, CharacterID1, CharacterID2, CharacterID3, CharacterName1, CharacterName2, CharacterName3
    )
    VALUES (
        @CRTSIDX, @CharacterID1, @CharacterID2, @CharacterID3,
        COALESCE(@CharacterName1,N''), COALESCE(@CharacterName2,N''), COALESCE(@CharacterName3,N'')
    );
    SET @CRTTIDX = CONVERT(int,SCOPE_IDENTITY());
    SET @Result = 0;
END;
GO
CREATE PROCEDURE dbo.GetClassRaceTournamentTeam
    @CRTSIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CRTTIDX, CharacterID1, CharacterID2, CharacterID3, CharacterName1, CharacterName2, CharacterName3
    FROM dbo.RC627_TournamentTeam
    WHERE CRTSIDX=@CRTSIDX
    ORDER BY CRTTIDX;
END;
GO
CREATE PROCEDURE dbo.AddClassRaceTournamentResult
    @CRTSIDX int,
    @RoundID tinyint,
    @TeamIDX1 int,
    @TeamIDX2 int,
    @TeamIDX3 int,
    @TeamIDX4 int,
    @ResultState tinyint,
    @CRTRIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_TournamentRoundResult (CRTSIDX, RoundID, TeamIDX1, TeamIDX2, TeamIDX3, TeamIDX4, ResultState)
    VALUES (@CRTSIDX, @RoundID, @TeamIDX1, @TeamIDX2, @TeamIDX3, @TeamIDX4, @ResultState);
    SET @CRTRIDX = CONVERT(int,SCOPE_IDENTITY());
    SET @Result = 0;
END;
GO
CREATE PROCEDURE dbo.SetClassRaceTournamentResult
    @CRTRIDX int,
    @TeamIDX1 int,
    @TeamIDX2 int,
    @TeamIDX3 int,
    @TeamIDX4 int,
    @ResultState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_TournamentRoundResult
    SET TeamIDX1=@TeamIDX1, TeamIDX2=@TeamIDX2, TeamIDX3=@TeamIDX3, TeamIDX4=@TeamIDX4, ResultState=@ResultState
    WHERE CRTRIDX=@CRTRIDX;
    IF @@ROWCOUNT=0
        THROW 50602, 'The class race tournament result does not exist.', 1;
END;
GO
CREATE PROCEDURE dbo.GetClassRaceTournamentResult
    @CRTSIDX int,
    @ResultState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CRTRIDX, RoundID, TeamIDX1, TeamIDX2, TeamIDX3, TeamIDX4
    FROM dbo.RC627_TournamentRoundResult
    WHERE CRTSIDX=@CRTSIDX AND ResultState=@ResultState
    ORDER BY RoundID, CRTRIDX;
END;
