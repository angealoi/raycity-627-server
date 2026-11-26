-- kr-definition-sync627-items.sql  (2026-11-25)  target database: GameDefinition
--
-- Aligns the item definitions (cache 04), the item transformation recipes (cache 12) and the shop items' availability
-- (cache 08 purchasability) with the 627 KR client cache (analysis-v2/20-client627/data-cache/cache-rows).
--
-- WRITTEN, NOT RUN against the shared instance.  This file is the LOGIC only.  The KR data arrives in session temp tables
-- that install-kr-definition-sync627.py fills from the cache CSV dumps (about 15,000 items; far too large to inline):
--
--   #KrItem        id, cls, native, name, type, BuyPrice .. CharmType   (NULL = column not carried by the cache class;
--                                                                       an existing row keeps it, a new row gets 0 / '')
--   #KrItemOpt     ItemID, Slot(1..3), Ordinal(0.. per item, slot-major), OptionID
--   #KrLimit       ItemID, U1..U4  (GetItemLimitLevel columns; signed 16 bit, 65535 -> -1)
--   #KrRecipe      RecipeID, Kind, Param          (GetItemTransform: c0 key, c1 kind, c2)
--   #KrRecipeStep  RecipeID, Ordinal, ProcessKind (1 input, 3 output), ItemID, Quantity, Weight
--   #KrSyncOptions UnlockUnhandledTypes bit, NormalizeBaseText bit
--   #KrSyncLog     Step, Rows                     (this file appends one line per step)
--
-- Additive/updating only: nothing the KR cache lacks is deleted (590 only items stay).  Rows that are replaced are the
-- rows of the same key (equipment option rows of an item, steps of a recipe); the installer saves the old table
-- contents to CSV files first.  Re-running changes nothing.  Table and column structures are not touched.
--
-- Arbitrary values (the KR cache has no such column): EnduranceDecRate 0 for new items (every existing row is 0 and
-- GS does not read it), IconID 0 for new equipment, IconName '' for new non-equipment items, transform output weight
-- 10000 (every existing KR recipe uses 10000 per output), RC627_BindEquipOptionOrder ordinal = KR list order.

SET NOCOUNT ON;
SET XACT_ABORT ON;
GO

IF OBJECT_ID('tempdb..#KrItem') IS NULL OR OBJECT_ID('tempdb..#KrItemOpt') IS NULL OR OBJECT_ID('tempdb..#KrLimit') IS NULL
   OR OBJECT_ID('tempdb..#KrRecipe') IS NULL OR OBJECT_ID('tempdb..#KrRecipeStep') IS NULL
   OR OBJECT_ID('tempdb..#KrSyncOptions') IS NULL OR OBJECT_ID('tempdb..#KrSyncLog') IS NULL
    THROW 51000, N'The KR staging tables are missing: run install-kr-definition-sync627.py', 1;
GO

-- 0. arbitrary definitions that must win over the KR cache (itemdef-override627.sql; spec charm-use-failures.md 4.2): the staging rows take the
--    override values first, so steps 1 and 2 neither insert nor "repair" them back (19534 would return to SkillID 0 / CharmType 0).
IF OBJECT_ID(N'dbo.RC627_ItemDefOverride', N'U') IS NULL
    CREATE TABLE dbo.RC627_ItemDefOverride (id int NOT NULL PRIMARY KEY, SkillID smallint NULL, CharmType smallint NULL, Reason nvarchar(200) NULL);
INSERT dbo.RC627_ItemDefOverride (id, SkillID, CharmType, Reason)
SELECT 19534, 1001, 1, N'ARBITRARY: bound jewel charm linked to skill 1001 level type 1 (same as 11339), 2026-11-25'
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_ItemDefOverride WHERE id = 19534);
UPDATE K
   SET SkillID = ISNULL(O.SkillID, K.SkillID), CharmType = ISNULL(O.CharmType, K.CharmType)
  FROM #KrItem AS K
  JOIN dbo.RC627_ItemDefOverride AS O ON O.id = K.id;
INSERT #KrSyncLog VALUES (N'items: staging rows overridden by RC627_ItemDefOverride', @@ROWCOUNT);
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 1. items (cache 04): add the KR items the server does not have
-- ---------------------------------------------------------------------------------------------------------------
INSERT dbo.RC_GetItemList (id, name, type, BuyPrice, SellPrice, MaxStackCnt, Bonding, Descc, unknow6, IconID, ItemGrade,
                           IconName, ReqUserLevel, ReqCarLevel, ReqCarClass, CanUse2, EnduranceMax, EnduranceDecRate,
                           IsRepairable, CarID, EquipID, BingoID, QuestID, SkillID, CharmType)
SELECT K.id, K.name, K.type, ISNULL(K.BuyPrice,0), ISNULL(K.SellPrice,0), ISNULL(K.MaxStackCnt,0), ISNULL(K.Bonding,0),
       ISNULL(K.Descc,N''), ISNULL(K.unknow6,0), ISNULL(K.IconID,0), ISNULL(K.ItemGrade,0), ISNULL(K.IconName,N''),
       ISNULL(K.ReqUserLevel,0), ISNULL(K.ReqCarLevel,0), ISNULL(K.ReqCarClass,0), ISNULL(K.CanUse2,0),
       ISNULL(K.EnduranceMax,0), ISNULL(K.EnduranceDecRate,0), ISNULL(K.IsRepairable,0), ISNULL(K.CarID,0),
       ISNULL(K.EquipID,0), ISNULL(K.BingoID,0), ISNULL(K.QuestID,0), ISNULL(K.SkillID,0), ISNULL(K.CharmType,0)
  FROM #KrItem AS K
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_GetItemList AS E WHERE E.id = K.id)
 ORDER BY K.id;
INSERT #KrSyncLog VALUES (N'items inserted', @@ROWCOUNT);
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 2. items: bring the cache-carried columns of existing rows to the KR values.  Columns the cache class does not
--    carry (K.col IS NULL) are left alone.  Text compares are binary and length-exact (the collation ignores case,
--    accents and trailing blanks).  IsRepairable is a boolean in the cache (GS: value <> 0).
-- ---------------------------------------------------------------------------------------------------------------
SELECT K.id,
       CASE WHEN S.[type] <> K.[type]
              OR (K.IconName IS NOT NULL AND (ISNULL(S.IconName,N'') COLLATE Latin1_General_BIN2 <> K.IconName
                                              OR DATALENGTH(ISNULL(S.IconName,N'')) <> DATALENGTH(K.IconName)))
              OR (K.BuyPrice IS NOT NULL AND S.BuyPrice <> K.BuyPrice)
              OR (K.SellPrice IS NOT NULL AND S.SellPrice <> K.SellPrice)
              OR (K.MaxStackCnt IS NOT NULL AND S.MaxStackCnt <> K.MaxStackCnt)
              OR (K.Bonding IS NOT NULL AND S.Bonding <> K.Bonding)
              OR (K.unknow6 IS NOT NULL AND S.unknow6 <> K.unknow6)
              OR (K.IconID IS NOT NULL AND S.IconID <> K.IconID)
              OR (K.ItemGrade IS NOT NULL AND S.ItemGrade <> K.ItemGrade)
              OR (K.ReqUserLevel IS NOT NULL AND S.ReqUserLevel <> K.ReqUserLevel)
              OR (K.ReqCarLevel IS NOT NULL AND S.ReqCarLevel <> K.ReqCarLevel)
              OR (K.ReqCarClass IS NOT NULL AND S.ReqCarClass <> K.ReqCarClass)
              OR (K.CanUse2 IS NOT NULL AND S.CanUse2 <> K.CanUse2)
              OR (K.EnduranceMax IS NOT NULL AND S.EnduranceMax <> K.EnduranceMax)
              OR (K.IsRepairable IS NOT NULL AND (CASE WHEN S.IsRepairable <> 0 THEN 1 ELSE 0 END) <> K.IsRepairable)
              OR (K.CarID IS NOT NULL AND S.CarID <> K.CarID)
              OR (K.EquipID IS NOT NULL AND ISNULL(S.EquipID,-1) <> K.EquipID)
              OR (K.BingoID IS NOT NULL AND S.BingoID <> K.BingoID)
              OR (K.QuestID IS NOT NULL AND S.QuestID <> K.QuestID)
              OR (K.SkillID IS NOT NULL AND S.SkillID <> K.SkillID)
              OR (K.CharmType IS NOT NULL AND S.CharmType <> K.CharmType)
            THEN 1 ELSE 0 END AS NumberDiff,
       -- base table text (RC_GetItemList.name / Descc)
       CASE WHEN ISNULL(S.name,N'') COLLATE Latin1_General_BIN2 <> K.name OR DATALENGTH(ISNULL(S.name,N'')) <> DATALENGTH(K.name)
              OR ISNULL(S.Descc,N'') COLLATE Latin1_General_BIN2 <> K.Descc OR DATALENGTH(ISNULL(S.Descc,N'')) <> DATALENGTH(K.Descc)
            THEN 1 ELSE 0 END AS BaseTextDiff,
       -- text GetItemList returns: the Korean override wins over the base table
       CASE WHEN COALESCE(T.KoreanName, ISNULL(S.name,N'')) COLLATE Latin1_General_BIN2 <> K.name
              OR DATALENGTH(COALESCE(T.KoreanName, ISNULL(S.name,N''))) <> DATALENGTH(K.name)
              OR COALESCE(T.KoreanDescription, ISNULL(S.Descc,N'')) COLLATE Latin1_General_BIN2 <> K.Descc
              OR DATALENGTH(COALESCE(T.KoreanDescription, ISNULL(S.Descc,N''))) <> DATALENGTH(K.Descc)
            THEN 1 ELSE 0 END AS ServedTextDiff
  INTO #ItemChanged
  FROM #KrItem AS K
  JOIN dbo.RC_GetItemList AS S ON S.id = K.id
  LEFT JOIN dbo.RC627_KoreanItemText AS T ON T.SourceID = S.id AND T.SourceType = S.[type];

DELETE FROM #ItemChanged WHERE NumberDiff = 0 AND ServedTextDiff = 0
   AND (BaseTextDiff = 0 OR (SELECT TOP (1) NormalizeBaseText FROM #KrSyncOptions) = 0);
INSERT #KrSyncLog SELECT N'items: GetItemList result differs from KR (will be updated)', COUNT(*) FROM #ItemChanged
 WHERE NumberDiff = 1 OR ServedTextDiff = 1;
INSERT #KrSyncLog SELECT N'items: base-table text only differs (hidden by the Korean override; normalized)', COUNT(*)
  FROM #ItemChanged WHERE NumberDiff = 0 AND ServedTextDiff = 0;

UPDATE S
   SET name = K.name, [type] = K.[type], Descc = K.Descc,
       BuyPrice = ISNULL(K.BuyPrice, S.BuyPrice), SellPrice = ISNULL(K.SellPrice, S.SellPrice),
       MaxStackCnt = ISNULL(K.MaxStackCnt, S.MaxStackCnt), Bonding = ISNULL(K.Bonding, S.Bonding),
       unknow6 = ISNULL(K.unknow6, S.unknow6), IconID = ISNULL(K.IconID, S.IconID),
       ItemGrade = ISNULL(K.ItemGrade, S.ItemGrade), IconName = ISNULL(K.IconName, S.IconName),
       ReqUserLevel = ISNULL(K.ReqUserLevel, S.ReqUserLevel), ReqCarLevel = ISNULL(K.ReqCarLevel, S.ReqCarLevel),
       ReqCarClass = ISNULL(K.ReqCarClass, S.ReqCarClass), CanUse2 = ISNULL(K.CanUse2, S.CanUse2),
       EnduranceMax = ISNULL(K.EnduranceMax, S.EnduranceMax),
       IsRepairable = CASE WHEN K.IsRepairable IS NULL OR (CASE WHEN S.IsRepairable <> 0 THEN 1 ELSE 0 END) = K.IsRepairable
                           THEN S.IsRepairable ELSE K.IsRepairable END,
       CarID = ISNULL(K.CarID, S.CarID), EquipID = ISNULL(K.EquipID, S.EquipID), BingoID = ISNULL(K.BingoID, S.BingoID),
       QuestID = ISNULL(K.QuestID, S.QuestID), SkillID = ISNULL(K.SkillID, S.SkillID),
       CharmType = ISNULL(K.CharmType, S.CharmType)
  FROM dbo.RC_GetItemList AS S
  JOIN #KrItem AS K ON K.id = S.id
  JOIN #ItemChanged AS C ON C.id = S.id;
INSERT #KrSyncLog VALUES (N'items rows written (both kinds)', @@ROWCOUNT);
GO

-- GetItemList shows COALESCE(RC627_KoreanItemText, RC_GetItemList): an older Korean override of the same (id, type)
-- would hide the KR text just written, so those rows follow the KR cache too.
UPDATE T
   SET KoreanName = K.name, KoreanDescription = K.Descc
  FROM dbo.RC627_KoreanItemText AS T
  JOIN #KrItem AS K ON K.id = T.SourceID AND K.[type] = T.SourceType
 WHERE T.KoreanName COLLATE Latin1_General_BIN2 <> K.name OR DATALENGTH(T.KoreanName) <> DATALENGTH(K.name)
    OR T.KoreanDescription COLLATE Latin1_General_BIN2 <> K.Descc OR DATALENGTH(T.KoreanDescription) <> DATALENGTH(K.Descc);
INSERT #KrSyncLog VALUES (N'korean text overrides updated', @@ROWCOUNT);
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 3. equipment option lists (cache 04 l80/l92/l104 = GetItemEquipOptionList slots 1..3, row order inside a slot)
--    The server result is the base table minus items listed in RC627_BindEquipOptionOrder, plus that table (explicit
--    order).  Items whose lists differ get both tables rewritten (base rows for the other readers, ordered rows so the
--    list order does not depend on heap scan order).
-- ---------------------------------------------------------------------------------------------------------------
SELECT A.ItemID, A.OptionSlot AS Slot, A.OptionID,
       ROW_NUMBER() OVER (PARTITION BY A.ItemID, A.OptionSlot ORDER BY A.Ordinal) AS Rk
  INTO #CurOptRk
  FROM (SELECT O.ItemID, O.optionIDX AS OptionID, O.[option] AS OptionSlot,
               ROW_NUMBER() OVER (PARTITION BY O.ItemID ORDER BY (SELECT NULL)) AS Ordinal
          FROM dbo.RC_GetItemEquipOptionList AS O
         WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_BindEquipOptionOrder AS B WHERE B.ItemID = O.ItemID)
        UNION ALL
        SELECT ItemID, OptionID, OptionSlot, Ordinal FROM dbo.RC627_BindEquipOptionOrder) AS A;

SELECT ItemID, Slot, OptionID, ROW_NUMBER() OVER (PARTITION BY ItemID, Slot ORDER BY Ordinal) AS Rk
  INTO #KrOptRk
  FROM #KrItemOpt;

SELECT DISTINCT X.ItemID
  INTO #OptChanged
  FROM (SELECT K.ItemID
          FROM #KrOptRk AS K
          LEFT JOIN #CurOptRk AS C ON C.ItemID = K.ItemID AND C.Slot = K.Slot AND C.Rk = K.Rk AND C.OptionID = K.OptionID
         WHERE C.ItemID IS NULL
        UNION ALL
        SELECT C.ItemID
          FROM #CurOptRk AS C
          JOIN #KrItem AS I ON I.id = C.ItemID AND I.cls = N'ItemDefEquip'
          LEFT JOIN #KrOptRk AS K ON K.ItemID = C.ItemID AND K.Slot = C.Slot AND K.Rk = C.Rk AND K.OptionID = C.OptionID
         WHERE K.ItemID IS NULL) AS X;

DELETE O FROM dbo.RC_GetItemEquipOptionList AS O JOIN #OptChanged AS C ON C.ItemID = O.ItemID;
INSERT #KrSyncLog VALUES (N'option rows removed (base)', @@ROWCOUNT);
INSERT dbo.RC_GetItemEquipOptionList (ItemID, optionIDX, [option])
SELECT K.ItemID, K.OptionID, K.Slot
  FROM #KrItemOpt AS K JOIN #OptChanged AS C ON C.ItemID = K.ItemID
 ORDER BY K.ItemID, K.Slot, K.Ordinal;
INSERT #KrSyncLog VALUES (N'option rows written (base)', @@ROWCOUNT);
DELETE B FROM dbo.RC627_BindEquipOptionOrder AS B JOIN #OptChanged AS C ON C.ItemID = B.ItemID;
INSERT dbo.RC627_BindEquipOptionOrder (ItemID, Ordinal, OptionID, OptionSlot)
SELECT K.ItemID, ROW_NUMBER() OVER (PARTITION BY K.ItemID ORDER BY K.Slot, K.Ordinal) - 1, K.OptionID, K.Slot
  FROM #KrItemOpt AS K JOIN #OptChanged AS C ON C.ItemID = K.ItemID;
INSERT #KrSyncLog VALUES (N'option rows written (ordered)', @@ROWCOUNT);
INSERT #KrSyncLog SELECT N'items with option lists rewritten', COUNT(*) FROM #OptChanged;
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 4. level ranges (GetItemLimitLevel = RC_ItemLimitLevelList; KR lists the 39 items with a non default range)
-- ---------------------------------------------------------------------------------------------------------------
UPDATE L SET Unknow1 = K.U1, Unknow2 = K.U2, Unknow3 = K.U3, Unknow4 = K.U4
  FROM dbo.RC_ItemLimitLevelList AS L JOIN #KrLimit AS K ON K.ItemID = L.ItemId
 WHERE L.Unknow1 <> K.U1 OR L.Unknow2 <> K.U2 OR L.Unknow3 <> K.U3 OR L.Unknow4 <> K.U4;
INSERT #KrSyncLog VALUES (N'level ranges updated', @@ROWCOUNT);
INSERT dbo.RC_ItemLimitLevelList (ItemId, Unknow1, Unknow2, Unknow3, Unknow4)
SELECT K.ItemID, K.U1, K.U2, K.U3, K.U4
  FROM #KrLimit AS K
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_ItemLimitLevelList AS L WHERE L.ItemId = K.ItemID)
 ORDER BY K.ItemID;
INSERT #KrSyncLog VALUES (N'level ranges inserted', @@ROWCOUNT);
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 5. item transformation recipes (cache 12; GetItemTransform = RC_ItemTransform, GetTransformProcess = steps).
--    Recipes 6615 and 6616 (bonus capsules) belong to bonus-capsule-luckyspot627.sql and are not staged.
--    Weight is not in the cache: outputs 10000, inputs 0 (what every existing KR recipe has).
-- ---------------------------------------------------------------------------------------------------------------
SELECT DISTINCT X.RecipeID
  INTO #RecipeChanged
  FROM (SELECT R.RecipeID
          FROM #KrRecipe AS R
          LEFT JOIN dbo.RC_ItemTransform AS T ON T.ItemId = R.RecipeID AND T.Unknow1 = R.Kind AND T.Unknow2 = R.Param
         WHERE T.ItemId IS NULL
        UNION ALL
        SELECT S.RecipeID
          FROM #KrRecipeStep AS S
          LEFT JOIN dbo.RC627_TransformSteps AS T
                 ON T.RecipeID = S.RecipeID AND T.Ordinal = S.Ordinal AND T.ProcessKind = S.ProcessKind
                AND T.ItemID = S.ItemID AND T.Quantity = S.Quantity
         WHERE T.RecipeID IS NULL
        UNION ALL
        SELECT T.RecipeID
          FROM dbo.RC627_TransformSteps AS T
          JOIN #KrRecipe AS R ON R.RecipeID = T.RecipeID
          LEFT JOIN #KrRecipeStep AS S ON S.RecipeID = T.RecipeID AND S.Ordinal = T.Ordinal
         WHERE S.RecipeID IS NULL) AS X;

UPDATE T SET Unknow1 = R.Kind, Unknow2 = R.Param
  FROM dbo.RC_ItemTransform AS T
  JOIN #KrRecipe AS R ON R.RecipeID = T.ItemId
  JOIN #RecipeChanged AS C ON C.RecipeID = R.RecipeID
 WHERE T.Unknow1 <> R.Kind OR T.Unknow2 <> R.Param;
INSERT #KrSyncLog VALUES (N'recipe headers updated', @@ROWCOUNT);
INSERT dbo.RC_ItemTransform (ItemId, Unknow1, Unknow2)
SELECT R.RecipeID, R.Kind, R.Param
  FROM #KrRecipe AS R
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_ItemTransform AS T WHERE T.ItemId = R.RecipeID)
 ORDER BY R.RecipeID;
INSERT #KrSyncLog VALUES (N'recipe headers inserted', @@ROWCOUNT);
DELETE T FROM dbo.RC627_TransformSteps AS T JOIN #RecipeChanged AS C ON C.RecipeID = T.RecipeID;
INSERT #KrSyncLog VALUES (N'recipe steps removed (rewritten recipes)', @@ROWCOUNT);
INSERT dbo.RC627_TransformSteps (RecipeID, Ordinal, ProcessKind, ItemID, Quantity, Weight)
SELECT S.RecipeID, S.Ordinal, S.ProcessKind, S.ItemID, S.Quantity, S.Weight
  FROM #KrRecipeStep AS S JOIN #RecipeChanged AS C ON C.RecipeID = S.RecipeID
 ORDER BY S.RecipeID, S.Ordinal;
INSERT #KrSyncLog VALUES (N'recipe steps written', @@ROWCOUNT);
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 6. shop availability (cache 08): RC627_StockPurchasable hides a product while one of its items has
--    HasDefinition = 0.  Flag the items that now exist with the KR type AND that the native loader accepts
--    (types 126/127 count: the appearance loader reads them).  Types 39 / 128-130 stay blocked until the
--    server accepts them (UnlockUnhandledTypes = 1 only after that EXE patch).  Nothing is switched back to 0.
-- ---------------------------------------------------------------------------------------------------------------
IF OBJECT_ID('dbo.RC627_StockStageItem', 'U') IS NOT NULL
BEGIN
    DECLARE @unlock bit = (SELECT TOP (1) UnlockUnhandledTypes FROM #KrSyncOptions);
    UPDATE SI SET HasDefinition = 1
      FROM dbo.RC627_StockStageItem AS SI
      JOIN dbo.RC_GetItemList AS I ON I.id = SI.ItemID
      JOIN #KrItem AS K ON K.id = I.id AND K.[type] = I.[type]
     WHERE SI.HasDefinition = 0
       AND (K.native = 1 OR K.[type] IN (126, 127) OR @unlock = 1);
    INSERT #KrSyncLog VALUES (N'stock item rows now defined', @@ROWCOUNT);
END;
GO
