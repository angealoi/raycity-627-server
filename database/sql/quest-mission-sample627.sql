-- Wave 3, file 6 (written 2026-11-25, NOT INSTALLED): SAMPLE quest and mission definitions, one full turn each.
-- Decision D10 (analysis-v2\60-server627-spec\decisions.md): the content is ARBITRARY. The IDs, NPCs and mission slots come
-- from the 627 client cache (analysis-v2\20-client627\data-cache\cache-rows\data16.a/.b = quest NPCs and the quest ids the client
-- has bound to each NPC, data21 = mission slots); names, texts, objectives and rewards are invented here.
--
-- DATA ONLY, delete-free: every row is inserted with WHERE NOT EXISTS; rows that already exist are left alone. The rows
-- this file owns (the only ones a later version of this file may update) are:
--   quests   720039 720040 12001 12011 12021 12031 12002 12012 12022 12032 (NPC 2, 7, 28 of cache 16.b)
--   missions 240 241 242 243 288 (cache 21 keys with group 1)
--   quest NPC rows 2 7 28 (RC_QuestNpcList / RC_QuestNPCSlotList / RC_QuestNPCJobList), only added when absent.
-- Tables written (GameDefinition): RC_GetQuestList, QuestOJTList, QuestRewardList, MissionList, MissionOJTList,
-- MissionItemReward, MissionNpcSlotList, RC_QuestNpcList, RC_QuestNPCSlotList, RC_QuestNPCJobList. No schema change.
--
-- Also fixes the four definition procedures whose result column types differ from the contract in a way that makes the
-- server read the wrong bytes (db-gap\worklist.md P0 "column-mismatch/blocking"): GetNpcResList (GS#6, RA#52),
-- GetQuestNPCSlotList (GS#368), GetMissionOJTList (GS#346), GetAreaList (GS#353). They only convert the types of the
-- values the tables already hold; no row of the tables is changed.
--
-- Arbitrary rules (to be listed in features\arbitrary-rules.csv by the caller):
--  * quest name "<NPC name>의 부탁 <n>", dialog texts in GetQuestList columns 4-7 (start / in progress / done / empty),
--    racer level range 1..255 and car level range 1..255 (columns 13-16, as the installed test quest 627042 has),
--    validity 2000-01-01 .. 2079-06-01 (always valid, inside smalldatetime);
--  * objective: one per quest, type 5 (talk to the NPC slot of the quest giver, the "talk again" objective of
--    features\35 section 4.1), target = the cache NPC key, count 1;
--  * rewards: type 1 (RAIN, value x multiplier) = 300 x the quest number, type 2 (experience) = 150 x the quest number,
--    odd quests also type 4 (item id) = one of the plain materials 3099 / 3125 (checked in RC_GetItemList);
--  * no ChainQuestList rows (the meaning of its two columns is unknown, the chain would only be a guess);
--  * missions: MissionList columns copied from the 590 placeholder row 2 except name, dialog, level and column 11
--    (180 seconds); one objective per mission (taskId 1, params 1/0/5/0 like the XML comment kept in GetMissionOJTList,
--    destination 1 / shape 1 which exist in DestList / DestShapeList), money reward 3000 + 100 x n; item reward rows use
--    the item ids and rates of the cache 21 row (item, amount 1, rate); mission slot row = (slot number, mission id,
--    model of the placeholder missions 25/7/17/6/6, group number of cache 21).
-- Unverified: how the 627 client displays these (QuestInfo / MrMakeMission wire), and whether objective type 5 with a cache
-- NPC key as target completes in the real client. Server-side the accept, objective and reward procedures were run on the
-- scratch clone (wave3_verify_quest_mission_sample627.py).

-- @@DATABASE GameDefinition
USE [GameDefinition]
GO

-- quest NPC rows from cache 16.a (only when absent)
INSERT dbo.RC_QuestNpcList (QuestNpcId,QuestNPCName,QuestModelId,QuestRegenPosId,QuestNPCIllust,Unknow2)
SELECT V.id,V.name,V.model,V.pos,V.illust,N'0' FROM (VALUES
  (7,N'머슴이',50,7,N'oil-musum'),
  (28,N'빨간모자아가씨',50,28,N'redcap'),
  (2,N'무치',50,2,N'team-muchi')
) AS V(id,name,model,pos,illust) WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_QuestNpcList WHERE QuestNpcId=V.id);
INSERT dbo.RC_QuestNPCSlotList (QuestNPCId,Unknow,Id)
SELECT V.id,N'0',V.id FROM (VALUES (7),(28),(2)) AS V(id) WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_QuestNPCSlotList WHERE QuestNPCId=V.id);
INSERT dbo.RC_QuestNPCJobList (QuestNpcId,JobId,Param1,Param2,Id)
SELECT V.n,V.j,V.p1,V.p2,V.n FROM (VALUES (7,2,75,0),(28,2,75,0)) AS V(n,j,p1,p2)
WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_QuestNPCJobList WHERE QuestNpcId=V.n);
GO
-- quests
INSERT dbo.RC_GetQuestList (Int1,Nvarchar1,Tinyint1,Nvarchar2,Nvarchar3,Nvarchar4,Nvarchar5,Tinyint8,Smallint1,Smallint2,Smallint3,Tinyint2,Tinyint3,Tinyint4,Tinyint5,Tinyint6,Tinyint7,smallint4,smallint5,StartDate627,EndDate627)
SELECT V.id,V.name,1,V.d1,V.d2,V.d3,N'',0,1,1,0,0,V.lv,255,1,255,0,0,0,'20000101','20790601' FROM (VALUES
  (12001,N'머슴이의 부탁 1',1,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12011,N'머슴이의 부탁 2',3,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12021,N'머슴이의 부탁 3',5,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12031,N'머슴이의 부탁 4',7,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12002,N'빨간모자아가씨의 부탁 1',1,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12012,N'빨간모자아가씨의 부탁 2',3,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12022,N'빨간모자아가씨의 부탁 3',5,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (12032,N'빨간모자아가씨의 부탁 4',7,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (720039,N'무치의 부탁 1',1,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.'),
  (720040,N'무치의 부탁 2',3,N'부탁이 있어요. 도와줄 수 있나요?',N'아직 다 못 하셨네요. 조금만 더 부탁해요.',N'고마워요! 약소하지만 받아 주세요.')
) AS V(id,name,lv,d1,d2,d3) WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_GetQuestList WHERE Int1=V.id);
INSERT dbo.QuestOJTList (QuestID,int1,int2,tinyint3,tinyint4,int5,int6,int7,int8,smallint9)
SELECT V.id,1,1,1,5,V.npc,0,0,0,1 FROM (VALUES (12001,7),(12011,7),(12021,7),(12031,7),(12002,28),(12012,28),(12022,28),(12032,28),(720039,2),(720040,2)) AS V(id,npc)
WHERE NOT EXISTS (SELECT 1 FROM dbo.QuestOJTList WHERE QuestID=V.id);
INSERT dbo.QuestRewardList (QuestID,int1,tinyint2,int3,int4,tinyint5)
SELECT V.id,V.i,V.t,V.v,V.a,V.b FROM (VALUES
  (12001,1,1,300,0,0),
  (12001,2,2,150,0,0),
  (12001,3,4,3125,0,0),
  (12011,1,1,600,0,0),
  (12011,2,2,300,0,0),
  (12021,1,1,900,0,0),
  (12021,2,2,450,0,0),
  (12021,3,4,3125,0,0),
  (12031,1,1,1200,0,0),
  (12031,2,2,600,0,0),
  (12002,1,1,300,0,0),
  (12002,2,2,150,0,0),
  (12002,3,4,3099,0,0),
  (12012,1,1,600,0,0),
  (12012,2,2,300,0,0),
  (12022,1,1,900,0,0),
  (12022,2,2,450,0,0),
  (12022,3,4,3099,0,0),
  (12032,1,1,1200,0,0),
  (12032,2,2,600,0,0),
  (720039,1,1,300,0,0),
  (720039,2,2,150,0,0),
  (720039,3,4,3099,0,0),
  (720040,1,1,600,0,0),
  (720040,2,2,300,0,0)
) AS V(id,i,t,v,a,b) WHERE NOT EXISTS (SELECT 1 FROM dbo.QuestRewardList WHERE QuestID=V.id AND int1=V.i);
GO
-- missions
INSERT dbo.MissionList (MissionID,MissionName,MissionDialog,MissionType,Tinyint2,Smallint1,Tinyint3,MissionLevel,Int2,Tinyint4,Int3,Int4,Int5,Int6)
SELECT V.id,V.name,V.dialog,1,3,2,3,V.n,750,2,120,CASE V.n WHEN 1 THEN 3 WHEN 2 THEN 5 WHEN 3 THEN 6 WHEN 4 THEN 8 WHEN 5 THEN 9 END,CASE V.n WHEN 1 THEN 2 WHEN 2 THEN 3 WHEN 3 THEN 4 WHEN 4 THEN 5 WHEN 5 THEN 5 END,20 FROM (VALUES
  (240,N'골목길 질주',N'목적지까지 정해진 시간 안에 도착하세요.\n\n준비가 되면 출발!',1),
  (241,N'새벽 배달 레이스',N'목적지까지 정해진 시간 안에 도착하세요.\n\n준비가 되면 출발!',2),
  (242,N'한강변 드라이브',N'목적지까지 정해진 시간 안에 도착하세요.\n\n준비가 되면 출발!',3),
  (243,N'교차로 돌파',N'목적지까지 정해진 시간 안에 도착하세요.\n\n준비가 되면 출발!',4),
  (288,N'주유소 앞 대결',N'목적지까지 정해진 시간 안에 도착하세요.\n\n준비가 되면 출발!',5)
) AS V(id,name,dialog,n) WHERE NOT EXISTS (SELECT 1 FROM dbo.MissionList WHERE MissionID=V.id);
INSERT dbo.MissionOJTList (MissionID,seq,taskId,param1,param2,param3,param4,rewardGauage,rewardMoney,rewardTime,rewardSp,DestList,DestShapeList)
SELECT V.id,0,1,1,0,5,0,0,3000+100*V.n,0,0,1,1 FROM (VALUES (240,1),(241,2),(242,3),(243,4),(288,5)) AS V(id,n)
WHERE NOT EXISTS (SELECT 1 FROM dbo.MissionOJTList WHERE MissionID=V.id);
INSERT dbo.MissionItemReward (int1,int2,int3,MissionID)
SELECT V.item,V.amount,V.rate,V.id FROM (VALUES (240,14742,1,200),(241,14742,1,200),(242,14744,1,200),(243,14744,1,200),(288,15274,1,10000)) AS V(id,item,amount,rate)
WHERE EXISTS (SELECT 1 FROM dbo.RC_GetItemList WHERE id=V.item) AND NOT EXISTS (SELECT 1 FROM dbo.MissionItemReward WHERE MissionID=V.id AND int1=V.item);
INSERT dbo.MissionNpcSlotList (MissionRegenPort,MissionID,MissionModel,Smallint)
SELECT V.port,V.id,V.model,V.grp FROM (VALUES (1,240,25,1),(2,241,7,1),(3,242,17,1),(4,243,6,1),(100,288,6,1)) AS V(port,id,model,grp)
WHERE NOT EXISTS (SELECT 1 FROM dbo.MissionNpcSlotList WHERE MissionID=V.id);
GO
-- the four blocking column-type mismatches
CREATE OR ALTER PROCEDURE dbo.GetNpcResList
AS
BEGIN
    SET NOCOUNT ON;
    -- Contract GS#6/RA#52: int, nvarchar, tinyint, tinyint. The resource name is the nvarchar column; the two numbers keep
    -- the table's id and region (region 12288 does not fit tinyint and becomes 0; ids are 1..179).
    SELECT ResIdx,
           CONVERT(nvarchar(255), ResQuestNpcName),
           CONVERT(tinyint, CASE WHEN ResQuestNpcId BETWEEN 0 AND 255 THEN ResQuestNpcId ELSE 0 END),
           CONVERT(tinyint, CASE WHEN ResRegion BETWEEN 0 AND 255 THEN ResRegion ELSE 0 END)
      FROM dbo.RC_NpcResList ORDER BY ResIdx;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetQuestNPCSlotList @CountryCode nvarchar(16)
AS
BEGIN
    SET NOCOUNT ON;
    -- Contract GS#368: int, int. The second column of the table is text ('0'); a non numeric text becomes 0.
    SELECT QuestNPCId, CONVERT(int, CASE WHEN Unknow<>'' AND LEN(Unknow)<=9 AND Unknow NOT LIKE '%[^0-9]%' THEN Unknow ELSE 0 END) FROM dbo.RC_QuestNPCSlotList ORDER BY QuestNPCId;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetMissionOJTList @MissionID int
AS
BEGIN
    SET NOCOUNT ON;
    -- Contract GS#346: int, tinyint, tinyint, int, int, int, int(rewardGauage), int, int, int, int, tinyint.
    -- The table holds rewardGauage as float; it is rounded to int.
    SELECT seq,
           CONVERT(tinyint, CASE WHEN taskId BETWEEN 0 AND 255 THEN taskId ELSE 0 END),
           CONVERT(tinyint, CASE WHEN param1 BETWEEN 0 AND 255 THEN param1 ELSE 0 END),
           param2, param3, param4,
           CONVERT(int, CASE WHEN rewardGauage BETWEEN -2000000000 AND 2000000000 THEN ROUND(rewardGauage, 0) ELSE 0 END),
           rewardMoney, rewardTime, rewardSp, DestList,
           CONVERT(tinyint, CASE WHEN DestShapeList BETWEEN 0 AND 255 THEN DestShapeList ELSE 0 END)
      FROM dbo.MissionOJTList WHERE MissionID = @MissionID ORDER BY seq;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetAreaList
AS
BEGIN
    SET NOCOUNT ON;
    -- Contract GS#353: int, tinyint, nvarchar, smallint, nvarchar, tinyint, nvarchar. node0 and AreaLabelType are text in
    -- the table (empty / '0' / '1'); node0 becomes smallint (0 when empty), the label type tinyint.
    SELECT AreaID,
           CONVERT(tinyint, CASE WHEN AreaType BETWEEN 0 AND 255 THEN AreaType ELSE 0 END),
           AreaName,
           CONVERT(smallint, CASE WHEN node0<>'' AND LEN(node0)<=4 AND node0 NOT LIKE '%[^0-9]%' THEN node0 ELSE 0 END),
           node1,
           CONVERT(tinyint, CASE WHEN AreaLabelType<>'' AND LEN(AreaLabelType)<=3 AND AreaLabelType NOT LIKE '%[^0-9]%' AND CONVERT(int, AreaLabelType)<=255 THEN AreaLabelType ELSE 0 END),
           AreaCenter
      FROM dbo.RC_GetAreaList ORDER BY AreaID;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetBlockKeywordList @CountryCode nvarchar(16), @BlockKeywordType tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- Contract GS#116 (GS 0x005BA360) / ChatAgent: 2 nvarchar columns. Column 1 = forbidden word. Column 2 = the string the
    -- server read for type 1 only (inferred: replacement). ChatAgent builds its own '*' string from the length of column 1,
    -- so column 2 is '*' repeated for the length of column 1 (arbitrary: the table has no replacement column). The installed
    -- 590 body returned column 1 only (1395 rows, the same for both types); both types still return the same list.
    SELECT KeyWord, CONVERT(nvarchar(255), REPLICATE(N'*', LEN(KeyWord)))
      FROM dbo.RC_BlockKeyword;
    RETURN 0;
END;
GO
