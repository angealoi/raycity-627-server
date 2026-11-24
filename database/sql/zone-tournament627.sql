IF OBJECT_ID(N'dbo.RC627_ZoneTournamentRound',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_ZoneTournamentRound (
        RoundIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ScheduleIDX int NOT NULL,
        RoundID tinyint NOT NULL,
        MatchDate smalldatetime NOT NULL,
        GuildA int NOT NULL,
        GuildB int NOT NULL,
        WinnerGuild int NOT NULL DEFAULT(0),
        RoundDuration int NOT NULL DEFAULT(0),
        GuildAMembers tinyint NOT NULL DEFAULT(0),
        GuildAPasses smallint NOT NULL DEFAULT(0),
        GuildARewardGP smallint NOT NULL DEFAULT(0),
        GuildBMembers tinyint NOT NULL DEFAULT(0),
        GuildBPasses smallint NOT NULL DEFAULT(0),
        GuildBRewardGP smallint NOT NULL DEFAULT(0),
        RecordedAt smalldatetime NOT NULL DEFAULT(GETDATE()),
        CompletedAt smalldatetime NOT NULL DEFAULT('19000101')
    );
    CREATE INDEX IX_RC627_ZoneTournamentRound_Schedule
        ON dbo.RC627_ZoneTournamentRound(ScheduleIDX,RoundID,RoundIDX);
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentSchedule
    @ZoneID tinyint,
    @ChannelID tinyint,
    @PrepareDate smalldatetime,
    @MatchDate smalldatetime,
    @MaxMembers tinyint,
    @MemberCount tinyint,
    @RoundTime int,
    @PrepareTime int,
    @PreStartTime int,
    @PlayTime int,
    @DestCount smallint,
    @DestPassCoolTime smallint,
    @ZPLimit tinyint,
    @ZoneTournamentScheduleState tinyint,
    @ZoneTournamentScheduleIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION NewZoneSchedule;
    BEGIN TRY
        SELECT @ZoneTournamentScheduleIDX=ISNULL(MAX(Int1),0)+1
        FROM dbo.ZoneTournamentSchedule WITH(TABLOCKX,HOLDLOCK);
        INSERT dbo.ZoneTournamentSchedule (
            Int1,Tinyint2,Tinyint3,Smalldatetime4,Smalldatetime5,Tinyint6,Tinyint7,Int8,Int9,Int10,Int11,
            Smallint12,Smallint13,Tinyint14,Tinyint15
        ) VALUES (
            @ZoneTournamentScheduleIDX,@ZoneID,@ChannelID,@PrepareDate,@MatchDate,@MaxMembers,@MemberCount,
            @RoundTime,@PrepareTime,@PreStartTime,@PlayTime,@DestCount,@DestPassCoolTime,@ZPLimit,@ZoneTournamentScheduleState
        );
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NewZoneSchedule;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentScheduleState
    @ZoneTournamentScheduleIDX int,
    @MatchDate smalldatetime,
    @ZoneTournamentScheduleState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.ZoneTournamentSchedule SET Smalldatetime5=@MatchDate,Tinyint15=@ZoneTournamentScheduleState
    WHERE Int1=@ZoneTournamentScheduleIDX;
    IF @@ROWCOUNT<>1
        THROW 50641, 'The zone tournament schedule is missing or ambiguous.', 1;
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentRound
    @ZoneTournamentScheduleIDX int,
    @RoundID tinyint,
    @MatchDate smalldatetime,
    @MatchGuildIDX_A int,
    @MatchGuildIDX_B int,
    @ZoneTournamentRoundIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_ZoneTournamentRound(ScheduleIDX,RoundID,MatchDate,GuildA,GuildB)
    SELECT @ZoneTournamentScheduleIDX,@RoundID,@MatchDate,@MatchGuildIDX_A,@MatchGuildIDX_B
    WHERE EXISTS (SELECT 1 FROM dbo.ZoneTournamentSchedule WHERE Int1=@ZoneTournamentScheduleIDX);
    IF @@ROWCOUNT<>1
        THROW 50642, 'The schedule for the zone tournament round does not exist.', 1;
    SET @ZoneTournamentRoundIDX=CONVERT(int,SCOPE_IDENTITY());
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentRoundResult
    @ZoneTournamentRoundIDX int,
    @RoundDuration int,
    @WinnerGuildIDX int,
    @MatchGuildIDX_A int,
    @MatchGuildIDX_A_Member tinyint,
    @MatchGuildIDX_A_DestPass smallint,
    @MatchGuildIDX_A_RewardGP smallint,
    @MatchGuildIDX_B int,
    @MatchGuildIDX_B_Member tinyint,
    @MatchGuildIDX_B_DestPass smallint,
    @MatchGuildIDX_B_RewardGP smallint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_ZoneTournamentRound
    SET RoundDuration=@RoundDuration,WinnerGuild=@WinnerGuildIDX,
        GuildAMembers=@MatchGuildIDX_A_Member,GuildAPasses=@MatchGuildIDX_A_DestPass,GuildARewardGP=@MatchGuildIDX_A_RewardGP,
        GuildBMembers=@MatchGuildIDX_B_Member,GuildBPasses=@MatchGuildIDX_B_DestPass,GuildBRewardGP=@MatchGuildIDX_B_RewardGP,
        CompletedAt=GETDATE()
    WHERE RoundIDX=@ZoneTournamentRoundIDX AND GuildA=@MatchGuildIDX_A AND GuildB=@MatchGuildIDX_B;
    IF @@ROWCOUNT<>1
        THROW 50643, 'The result does not match the zone tournament round.', 1;
END;
GO
ALTER PROCEDURE dbo.GetZoneTournamentRound @ZoneTournamentScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT RoundIDX,RoundID,MatchDate,GuildA,GuildB,WinnerGuild,RecordedAt,CompletedAt
    FROM dbo.RC627_ZoneTournamentRound WHERE ScheduleIDX=@ZoneTournamentScheduleIDX ORDER BY RoundID,RoundIDX;
END;
