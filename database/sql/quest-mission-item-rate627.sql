IF OBJECT_ID(N'dbo.RC627_QuestMissionItemRate',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_QuestMissionItemRate (
        QuestID int NOT NULL,
        MissionID int NOT NULL,
        ItemID int NOT NULL,
        ItemRate smallint NOT NULL,
        CONSTRAINT PK_RC627_QuestMissionItemRate PRIMARY KEY(QuestID,MissionID,ItemID),
        CONSTRAINT CK_RC627_QuestMissionItemRate CHECK(QuestID>0 AND MissionID>0 AND ItemID>0 AND ItemRate>=0)
    );
END;
GO
CREATE PROCEDURE dbo.GetQuestMissionRewardItemRate @QuestID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT R.MissionID,R.ItemID,R.ItemRate
    FROM dbo.RC627_QuestMissionItemRate AS R
    WHERE R.QuestID=@QuestID
      AND EXISTS(SELECT 1 FROM dbo.RC_GetQuestList WHERE Int1=R.QuestID)
    ORDER BY R.MissionID,R.ItemID;
END;
