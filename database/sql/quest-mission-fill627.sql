-- Objectives for the six empty 590 missions 2..7 (written 2026-11-25 by tools-quest/gen_fill.py, GENERATED FILE). ALL VALUES ARE ARBITRARY.
-- Why: the mission NPCs offer them but MissionOJTList has no row for them, so the client gives up at once (specs-20261125/sql-mission-time2.md).
-- Data only, no DELETE: MERGE / guarded UPDATE, so running the file again changes nothing. Tables written (GameDefinition): DestList
-- DestShapeList RC_GetDestAreaList DestGroupList MissionOJTList MissionList (Smallint1 / Tinyint4 / Int3 of the six rows only).
-- Needs DestShapeList.Seq (quest-mission-extra627.sql / install-dest-shape627.py).
-- @@DATABASE GameDefinition
USE [GameDefinition]
GO
MERGE dbo.DestList AS t USING (VALUES
  (0,627200060,N'도착 지점 60',0,1,627200060,N'0',0,N'444.85 157.90 19.89',N'0.93 0.36 0.00'),
  (0,627200061,N'도착 지점 61',0,1,627200061,N'0',0,N'297.15 -383.06 20.85',N'-0.92 -0.38 0.00'),
  (0,627200062,N'도착 지점 62',0,1,627200062,N'0',0,N'-1463.24 -548.07 30.24',N'-0.93 -0.36 0.00'),
  (0,627200063,N'도착 지점 63',0,1,627200063,N'0',0,N'256.42 -671.05 19.60',N'-0.35 0.94 0.00'),
  (0,627200064,N'도착 지점 64',0,1,627200064,N'0',0,N'217.80 1331.53 41.30',N'0.39 -0.92 0.00'),
  (0,627200065,N'도착 지점 65',0,1,627200065,N'0',0,N'-345.58 -780.61 33.06',N'0.35 -0.94 0.00')
) AS s(AdultLevel,DestID,DestName,smallint1,smallint2,int3,nvarchar4,smallint5,center,normal) ON t.DestID=s.DestID
WHEN MATCHED AND EXISTS (SELECT s.AdultLevel,s.DestName,s.smallint1,s.smallint2,s.int3,s.nvarchar4,s.smallint5,s.center,s.normal EXCEPT SELECT t.AdultLevel,t.DestName,t.smallint1,t.smallint2,t.int3,t.nvarchar4,t.smallint5,t.center,t.normal) THEN UPDATE SET t.AdultLevel=s.AdultLevel,t.DestName=s.DestName,t.smallint1=s.smallint1,t.smallint2=s.smallint2,t.int3=s.int3,t.nvarchar4=s.nvarchar4,t.smallint5=s.smallint5,t.center=s.center,t.normal=s.normal
WHEN NOT MATCHED BY TARGET THEN INSERT (AdultLevel,DestID,DestName,smallint1,smallint2,int3,nvarchar4,smallint5,center,normal) VALUES (s.AdultLevel,s.DestID,s.DestName,s.smallint1,s.smallint2,s.int3,s.nvarchar4,s.smallint5,s.center,s.normal);
GO
MERGE dbo.DestShapeList AS t USING (VALUES
  (627200060,1,1,N'451.32 168.96 19.89',1),
  (627200060,1,1,N'457.05 154.02 19.89',2),
  (627200060,1,1,N'438.38 146.85 19.89',3),
  (627200060,1,1,N'432.65 161.79 19.89',4),
  (627200061,1,1,N'290.96 -394.28 20.85',1),
  (627200061,1,1,N'284.85 -379.49 20.85',2),
  (627200061,1,1,N'303.34 -371.85 20.85',3),
  (627200061,1,1,N'309.45 -386.64 20.85',4),
  (627200062,1,1,N'-1469.65 -559.16 30.24',1),
  (627200062,1,1,N'-1475.47 -544.26 30.24',2),
  (627200062,1,1,N'-1456.84 -536.98 30.24',3),
  (627200062,1,1,N'-1451.02 -551.89 30.24',4),
  (627200063,1,1,N'245.40 -664.53 19.60',1),
  (627200063,1,1,N'260.36 -658.87 19.60',2),
  (627200063,1,1,N'267.44 -677.57 19.60',3),
  (627200063,1,1,N'252.48 -683.24 19.60',4),
  (627200064,1,1,N'229.07 1325.46 41.30',1),
  (627200064,1,1,N'214.34 1319.20 41.30',2),
  (627200064,1,1,N'206.53 1337.61 41.30',3),
  (627200064,1,1,N'221.26 1343.87 41.30',4),
  (627200065,1,1,N'-334.61 -787.21 33.06',1),
  (627200065,1,1,N'-349.62 -792.76 33.06',2),
  (627200065,1,1,N'-356.55 -774.01 33.06',3),
  (627200065,1,1,N'-341.55 -768.46 33.06',4)
) AS s(Int1,Int2,Int3,Nvarchar4,Seq) ON t.Int1=s.Int1 AND t.Seq=s.Seq
WHEN MATCHED AND EXISTS (SELECT s.Int2,s.Int3,s.Nvarchar4 EXCEPT SELECT t.Int2,t.Int3,t.Nvarchar4) THEN UPDATE SET t.Int2=s.Int2,t.Int3=s.Int3,t.Nvarchar4=s.Nvarchar4
WHEN NOT MATCHED BY TARGET THEN INSERT (Int1,Int2,Int3,Nvarchar4,Seq) VALUES (s.Int1,s.Int2,s.Int3,s.Nvarchar4,s.Seq);
GO
MERGE dbo.RC_GetDestAreaList AS t USING (VALUES
  (627200060,1),
  (627200061,1),
  (627200062,1),
  (627200063,1),
  (627200064,1),
  (627200065,1)
) AS s(Int1,Int2) ON t.Int1=s.Int1
WHEN MATCHED AND EXISTS (SELECT s.Int2 EXCEPT SELECT t.Int2) THEN UPDATE SET t.Int2=s.Int2
WHEN NOT MATCHED BY TARGET THEN INSERT (Int1,Int2) VALUES (s.Int1,s.Int2);
GO
MERGE dbo.DestGroupList AS t USING (VALUES
  (0,627200060,627200060,1),
  (0,627200061,627200061,1),
  (0,627200062,627200062,1),
  (0,627200063,627200063,1),
  (0,627200064,627200064,1),
  (0,627200065,627200065,1)
) AS s(AdultLevel,Int1,Int2,Int3) ON t.Int1=s.Int1 AND t.Int2=s.Int2
WHEN MATCHED AND EXISTS (SELECT s.AdultLevel,s.Int3 EXCEPT SELECT t.AdultLevel,t.Int3) THEN UPDATE SET t.AdultLevel=s.AdultLevel,t.Int3=s.Int3
WHEN NOT MATCHED BY TARGET THEN INSERT (AdultLevel,Int1,Int2,Int3) VALUES (s.AdultLevel,s.Int1,s.Int2,s.Int3);
GO
MERGE dbo.MissionOJTList AS t USING (VALUES
  (2,0,1,1,627200060,5,0,CONVERT(float,0),1530,0,0,627200060,1),
  (3,0,1,1,627200061,5,0,CONVERT(float,0),1530,0,0,627200061,1),
  (4,0,1,1,627200062,5,0,CONVERT(float,0),1530,0,0,627200062,1),
  (5,0,1,1,627200063,5,0,CONVERT(float,0),1530,0,0,627200063,1),
  (6,0,1,1,627200064,5,0,CONVERT(float,0),1530,0,0,627200064,1),
  (7,0,1,1,627200065,5,0,CONVERT(float,0),1860,0,0,627200065,1)
) AS s(MissionID,seq,taskId,param1,param2,param3,param4,rewardGauage,rewardMoney,rewardTime,rewardSp,DestList,DestShapeList) ON t.MissionID=s.MissionID AND t.seq=s.seq
WHEN MATCHED AND EXISTS (SELECT s.taskId,s.param1,s.param2,s.param3,s.param4,s.rewardGauage,s.rewardMoney,s.rewardTime,s.rewardSp,s.DestList,s.DestShapeList EXCEPT SELECT t.taskId,t.param1,t.param2,t.param3,t.param4,t.rewardGauage,t.rewardMoney,t.rewardTime,t.rewardSp,t.DestList,t.DestShapeList) THEN UPDATE SET t.taskId=s.taskId,t.param1=s.param1,t.param2=s.param2,t.param3=s.param3,t.param4=s.param4,t.rewardGauage=s.rewardGauage,t.rewardMoney=s.rewardMoney,t.rewardTime=s.rewardTime,t.rewardSp=s.rewardSp,t.DestList=s.DestList,t.DestShapeList=s.DestShapeList
WHEN NOT MATCHED BY TARGET THEN INSERT (MissionID,seq,taskId,param1,param2,param3,param4,rewardGauage,rewardMoney,rewardTime,rewardSp,DestList,DestShapeList) VALUES (s.MissionID,s.seq,s.taskId,s.param1,s.param2,s.param3,s.param4,s.rewardGauage,s.rewardMoney,s.rewardTime,s.rewardSp,s.DestList,s.DestShapeList);
GO
UPDATE t SET t.Smallint1 = 2, t.Tinyint4 = 2, t.Int3 = v.limit_s
  FROM dbo.MissionList AS t JOIN (VALUES (2,120),(3,120),(4,120),(5,120),(6,120),(7,120)) AS v(mission, limit_s) ON t.MissionID = v.mission
 WHERE t.Smallint1 <> 2 OR t.Tinyint4 <> 2 OR t.Int3 <> v.limit_s;
GO
