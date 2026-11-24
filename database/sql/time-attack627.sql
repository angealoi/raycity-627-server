IF OBJECT_ID(N'dbo.RC627_TimeAttackBest',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_TimeAttackBest (
        MissionID int NOT NULL,
        CharacterID int NOT NULL,
        CarID smallint NOT NULL,
        RecordTime int NOT NULL CHECK (RecordTime>0),
        PRIMARY KEY(MissionID,CharacterID)
    );
    CREATE INDEX IX_RC627_TimeAttack_Rank ON dbo.RC627_TimeAttackBest(MissionID,RecordTime,CharacterID);
END;
GO
CREATE PROCEDURE dbo.SetTimeAttackLog
    @MissionID int,
    @CharacterID int,
    @CarID smallint,
    @RecordTime int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @RecordTime<=0 OR NOT EXISTS (
        SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID
    ) RETURN;
    MERGE dbo.RC627_TimeAttackBest WITH(HOLDLOCK) AS Best
    USING (VALUES(@MissionID,@CharacterID)) AS Entry(MissionID,CharacterID)
        ON Best.MissionID=Entry.MissionID AND Best.CharacterID=Entry.CharacterID
    WHEN MATCHED AND @RecordTime<Best.RecordTime THEN UPDATE SET CarID=@CarID,RecordTime=@RecordTime
    WHEN NOT MATCHED THEN INSERT(MissionID,CharacterID,CarID,RecordTime)
        VALUES (@MissionID,@CharacterID,@CarID,@RecordTime);
    IF @@ROWCOUNT=1 SET @Result=0;
END;
GO
CREATE PROCEDURE dbo.GetTimeAttackLog @MissionID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT TOP(5) B.CharacterID,C.CharacterName,B.CarID,B.RecordTime
    FROM dbo.RC627_TimeAttackBest AS B
    JOIN GameDB00.dbo.RC_CharacterInfo AS C ON C.CharacterID=B.CharacterID
    WHERE B.MissionID=@MissionID AND C.CharacterName IS NOT NULL
    ORDER BY B.RecordTime,B.CharacterID;
END;
