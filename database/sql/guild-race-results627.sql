IF OBJECT_ID(N'dbo.RC627_GuildRaceResult',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildRaceResult (
        ResultIDX bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        GuildIDX int NOT NULL,
        RaceType tinyint NOT NULL,
        RaceResult tinyint NOT NULL,
        RecordedAt datetime2(0) NOT NULL DEFAULT(SYSDATETIME())
    );
    CREATE INDEX IX_RC627_GuildRaceResult_Guild
        ON dbo.RC627_GuildRaceResult(GuildIDX,RaceType,RaceResult);
END;
GO
CREATE PROCEDURE dbo.SetGuildRaceResult @GuildIdx int,@RaceType tinyint,@RaceResult tinyint
AS
BEGIN
    SET NOCOUNT ON;
    IF @RaceType NOT IN(1,2) OR @RaceResult NOT IN(0,1,2) RETURN;
    INSERT dbo.RC627_GuildRaceResult(GuildIDX,RaceType,RaceResult)
    SELECT @GuildIdx,@RaceType,@RaceResult
    WHERE EXISTS(SELECT 1 FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=@GuildIdx);
END;
