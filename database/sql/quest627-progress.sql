USE GameDB00;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50080, 'Expected the isolated local game database.', 1;

IF OBJECT_ID('dbo.RC627_QuestLog', 'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_QuestLog (
        QuestLogIDX int IDENTITY(1,1) PRIMARY KEY,
        QuestID int NOT NULL,
        CarIDX int NOT NULL,
        QuestState tinyint NOT NULL,
        ReceiveDate smalldatetime NOT NULL,
        LimitDate smalldatetime NOT NULL,
        RewardDate smalldatetime NOT NULL,
        MarkState tinyint NOT NULL DEFAULT 0
    );
    CREATE INDEX IX_RC627_QuestLog_Car ON dbo.RC627_QuestLog (CarIDX,QuestState,QuestID);
END;
IF OBJECT_ID('dbo.RC627_QuestObjectiveLog', 'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_QuestObjectiveLog (
        QuestOJTLogIDX int IDENTITY(1,1) PRIMARY KEY,
        QuestLogIDX int NOT NULL REFERENCES dbo.RC627_QuestLog (QuestLogIDX),
        QuestOJTIdx int NOT NULL,
        ExecuteCount smallint NOT NULL DEFAULT 0,
        TaskValue int NOT NULL,
        UpdateDate smalldatetime NOT NULL,
        UNIQUE (QuestLogIDX,QuestOJTIdx)
    );
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetQuestList @CarIdx int, @QuestState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    SELECT QuestLogIDX,QuestID,ReceiveDate,LimitDate,RewardDate,MarkState
      FROM dbo.RC627_QuestLog
     WHERE CarIDX=@CarIdx AND QuestState=@QuestState ORDER BY QuestLogIDX;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetQuestOJTList @CarIdx int, @QuestState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    SELECT O.QuestLogIDX,O.QuestOJTLogIDX,O.QuestOJTIdx,O.TaskValue,O.ExecuteCount,
           CONVERT(tinyint,0) AS ObjectiveFlags,O.UpdateDate
      FROM dbo.RC627_QuestLog AS Q JOIN dbo.RC627_QuestObjectiveLog AS O ON O.QuestLogIDX=Q.QuestLogIDX
     WHERE Q.CarIDX=@CarIdx AND Q.QuestState=@QuestState ORDER BY O.QuestOJTLogIDX;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddQuest
    @QuestID int, @CarIdx int, @QuestState tinyint, @LimitDate smalldatetime, @QuestLogIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @QuestLogIDX=NULL;
    IF @CarIdx IS NULL OR @CarIdx<=0
        THROW 50102, 'The quest owner key must be positive.', 1;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetQuestList WHERE Int1=@QuestID)
        THROW 50081, 'Unknown quest definition.', 1;

    BEGIN TRANSACTION;
    IF @QuestState=1
        SELECT @QuestLogIDX=QuestLogIDX FROM dbo.RC627_QuestLog WITH (UPDLOCK,HOLDLOCK)
         WHERE CarIDX=@CarIdx AND QuestID=@QuestID AND QuestState=1;
    IF @QuestLogIDX IS NULL
    BEGIN
        INSERT dbo.RC627_QuestLog (QuestID,CarIDX,QuestState,ReceiveDate,LimitDate,RewardDate)
        VALUES (@QuestID,@CarIdx,@QuestState,GETDATE(),COALESCE(@LimitDate,'19000101'),
                CASE WHEN @QuestState=2 THEN GETDATE() ELSE '19000101' END);
        SET @QuestLogIDX=CONVERT(int,SCOPE_IDENTITY());
    END;
    COMMIT TRANSACTION;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddQuestOJT
    @QuestLogIDX int, @QuestOJTIdx int, @TaskValue int, @QuestOJTLogIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @QuestOJTLogIDX=NULL;
    BEGIN TRANSACTION;
    IF NOT EXISTS (
        SELECT 1 FROM dbo.RC627_QuestLog AS Q WITH (UPDLOCK,HOLDLOCK)
          JOIN GameDefinition.dbo.QuestOJTList AS O ON O.QuestID=Q.QuestID
         WHERE Q.QuestLogIDX=@QuestLogIDX AND Q.QuestState=1 AND O.int1=@QuestOJTIdx
    )
        THROW 50082, 'Objective does not belong to an active quest.', 1;

    SELECT @QuestOJTLogIDX=QuestOJTLogIDX FROM dbo.RC627_QuestObjectiveLog WITH (UPDLOCK,HOLDLOCK)
     WHERE QuestLogIDX=@QuestLogIDX AND QuestOJTIdx=@QuestOJTIdx;
    IF @QuestOJTLogIDX IS NULL
    BEGIN
        INSERT dbo.RC627_QuestObjectiveLog (QuestLogIDX,QuestOJTIdx,TaskValue,UpdateDate)
        VALUES (@QuestLogIDX,@QuestOJTIdx,@TaskValue,GETDATE());
        SET @QuestOJTLogIDX=CONVERT(int,SCOPE_IDENTITY());
    END;
    COMMIT TRANSACTION;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestOJT @QuestOJTLogIDX int, @ExecuteCount smallint, @TaskValue int
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE O SET ExecuteCount=@ExecuteCount,TaskValue=@TaskValue,UpdateDate=GETDATE()
      FROM dbo.RC627_QuestObjectiveLog AS O JOIN dbo.RC627_QuestLog AS Q ON Q.QuestLogIDX=O.QuestLogIDX
     WHERE O.QuestOJTLogIDX=@QuestOJTLogIDX AND Q.QuestState=1;
    IF @@ROWCOUNT<>1
        THROW 50083, 'No active objective matches the update.', 1;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestState @QuestLogIDX int, @QuestState int
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_QuestLog
       SET RewardDate=CASE WHEN @QuestState=2 AND QuestState<>2 THEN GETDATE() ELSE RewardDate END,
           QuestState=@QuestState
     WHERE QuestLogIDX=@QuestLogIDX
       AND (QuestState IN (1,@QuestState) OR (@QuestState=0 AND QuestState=2));
    IF @@ROWCOUNT<>1
        THROW 50084, 'No quest matches the state change.', 1;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestMarkState @QuestLogIDX int, @QuestMarkState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_QuestLog SET MarkState=@QuestMarkState WHERE QuestLogIDX=@QuestLogIDX;
    IF @@ROWCOUNT<>1
        THROW 50085, 'No quest matches the mark change.', 1;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetQuestCount
    @CarIDX int, @QuestID int, @ReceiveDate smalldatetime, @Result int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=COUNT(*) FROM dbo.RC627_QuestLog
     WHERE CarIDX=@CarIDX AND QuestID=@QuestID AND ReceiveDate>=@ReceiveDate;
END;
GO
USE GameDefinition;
GO
IF COL_LENGTH('dbo.RC_GetQuestList','StartDate627') IS NULL
    ALTER TABLE dbo.RC_GetQuestList ADD StartDate627 smalldatetime NULL;
IF COL_LENGTH('dbo.RC_GetQuestList','EndDate627') IS NULL
    ALTER TABLE dbo.RC_GetQuestList ADD EndDate627 smalldatetime NULL;
GO
ALTER PROCEDURE dbo.GetQuestList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Int1,Nvarchar1,Tinyint1,Nvarchar2,Nvarchar3,Nvarchar4,Nvarchar5,Tinyint8,
           Smallint1,Smallint2,Smallint3,Tinyint2,Tinyint3,Tinyint4,Tinyint5,Tinyint6,Tinyint7,
           COALESCE(StartDate627,CONVERT(smalldatetime,DATEADD(day,smallint4,CONVERT(datetime,'19000101',112)))),
           COALESCE(EndDate627,CONVERT(smalldatetime,DATEADD(day,smallint5,CONVERT(datetime,'19000101',112))))
      FROM dbo.RC_GetQuestList ORDER BY Int1;
END;
