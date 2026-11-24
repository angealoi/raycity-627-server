IF OBJECT_ID(N'dbo.RC627_RoadFightState',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_RoadFightState (
        CharacterID int NOT NULL,
        RoadFightID int NOT NULL,
        RoadFightType tinyint NOT NULL,
        RoadFightState tinyint NOT NULL,
        UpdatedAt smalldatetime NOT NULL,
        PRIMARY KEY(CharacterID,RoadFightID)
    );
END;
GO
CREATE PROCEDURE dbo.DelRoadFightData @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    DELETE dbo.RC627_RoadFightState WHERE CharacterID=@CharacterID;
END;
GO
CREATE PROCEDURE dbo.SetRoadFight
    @CharacterID int,
    @RoadFightID int,
    @RoadFightType tinyint,
    @RoadFightState int,
    @RoadFightChangeState int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @RoadFightState NOT BETWEEN 0 AND 255 OR @RoadFightChangeState NOT BETWEEN 0 AND 255 RETURN;
    MERGE dbo.RC627_RoadFightState WITH(HOLDLOCK) AS CurrentState
    USING (VALUES(@CharacterID,@RoadFightID)) AS Record(CharacterID,RoadFightID)
        ON CurrentState.CharacterID=Record.CharacterID AND CurrentState.RoadFightID=Record.RoadFightID
    WHEN MATCHED AND (CurrentState.RoadFightState=@RoadFightState OR @RoadFightState=@RoadFightChangeState)
        THEN UPDATE SET RoadFightType=@RoadFightType,RoadFightState=@RoadFightChangeState,UpdatedAt=GETDATE()
    WHEN NOT MATCHED THEN INSERT(CharacterID,RoadFightID,RoadFightType,RoadFightState,UpdatedAt)
        VALUES(@CharacterID,@RoadFightID,@RoadFightType,@RoadFightChangeState,GETDATE());
    IF @@ROWCOUNT=1 SET @Result=0;
END;
GO
ALTER PROCEDURE dbo.GetRoadFight @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT RoadFightID,RoadFightState,UpdatedAt FROM dbo.RC627_RoadFightState
    WHERE CharacterID=@CharacterID ORDER BY RoadFightID;
END;
GO
ALTER PROCEDURE dbo.SetRoadFightEventLog
    @CharacterID int,
    @RoadFightEventType tinyint,
    @RoadFightEventValue int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    MERGE dbo.RoadFightEventLog WITH(HOLDLOCK) AS Logged
    USING(VALUES(@CharacterID,@RoadFightEventType,@RoadFightEventValue)) AS Event(CharacterID,EventType,EventValue)
        ON Logged.CharacterID=Event.CharacterID AND Logged.RoadFightEventType=Event.EventType
    WHEN MATCHED THEN UPDATE SET RoadFightEventValue=Event.EventValue
    WHEN NOT MATCHED THEN INSERT(CharacterID,RoadFightEventType,RoadFightEventValue)
        VALUES(Event.CharacterID,Event.EventType,Event.EventValue);
    SET @Result=0;
END;
GO
CREATE PROCEDURE dbo.DelRoadFightEventLogData @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    DELETE dbo.RoadFightEventLog WHERE CharacterID=@CharacterID;
END;
