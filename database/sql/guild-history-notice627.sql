IF OBJECT_ID(N'dbo.RC627_GuildHistory',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildHistory (
        HistoryIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        GuildIDX int NOT NULL,
        HistoryType smallint NOT NULL,
        HistoryDesc nvarchar(500) NOT NULL,
        HistoryValue int NOT NULL,
        UpdateSource tinyint NOT NULL,
        RecordedAt smalldatetime NOT NULL DEFAULT (CONVERT(smalldatetime,GETDATE()))
    );
    CREATE INDEX IX_RC627_GuildHistory_Guild
        ON dbo.RC627_GuildHistory (GuildIDX,UpdateSource,HistoryIDX DESC);
END;
IF OBJECT_ID(N'dbo.RC627_Notice',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_Notice (
        NoticeIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        StartsAt smalldatetime NOT NULL,
        EndsAt smalldatetime NOT NULL,
        IntervalSeconds smallint NOT NULL CHECK (IntervalSeconds>0),
        RepeatCount smallint NOT NULL CHECK (RepeatCount>0),
        NoticeMessage nvarchar(500) NOT NULL,
        NoticeState tinyint NOT NULL DEFAULT (1),
        CHECK (StartsAt<EndsAt)
    );
END;
GO
CREATE PROCEDURE dbo.AddGuildHistory
    @GuildIDX int,
    @HistoryType smallint,
    @HistoryDesc nvarchar(500),
    @HistoryValue int,
    @UpdateSource tinyint,
    @HistoryIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_GuildHistory (GuildIDX,HistoryType,HistoryDesc,HistoryValue,UpdateSource)
    VALUES (@GuildIDX,@HistoryType,COALESCE(@HistoryDesc,N''),@HistoryValue,@UpdateSource);
    SET @HistoryIDX=CONVERT(int,SCOPE_IDENTITY());
END;
GO
CREATE PROCEDURE dbo.GetGuildHistory
    @GuildIDX int,
    @UpdateSource tinyint
AS
BEGIN
    SET NOCOUNT ON;
    SELECT HistoryIDX,HistoryType,HistoryDesc,HistoryValue,RecordedAt
    FROM dbo.RC627_GuildHistory
    WHERE GuildIDX=@GuildIDX AND UpdateSource=@UpdateSource
    ORDER BY HistoryIDX DESC;
END;
GO
CREATE PROCEDURE dbo.GetNoticeList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT NoticeIDX,StartsAt,EndsAt,IntervalSeconds,RepeatCount,NoticeMessage
    FROM dbo.RC627_Notice WHERE NoticeState<>0
    ORDER BY StartsAt,NoticeIDX;
END;
GO
CREATE PROCEDURE dbo.SetNoticeState
    @NoticeIDX int,
    @NoticeState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_Notice SET NoticeState=@NoticeState WHERE NoticeIDX=@NoticeIDX;
END;
