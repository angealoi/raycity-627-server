-- ItemIDX 0 rows of GameDB00.RC_GetInventoryItem (2026-11-26; spec specs-20261125/charm-use-failures.md section 1).  Installer: install-itemidx-fix627.py.
-- Re-runnable: the UPDATE only touches rows that are still 0 / NULL, the trigger is CREATE OR ALTER.
--
-- Why: GetInventoryItem returns ItemIDX as column 3 and the GameServer keeps it at item +16.  The ownership check 0x005AD530 (used by
-- PqUseCharmItem, lottery, quest start items, ...) stops at the first item whose +16 is 0 and answers "not owned" for every other item,
-- so charms stay without any response.  Every ItemIDX in the table that is not 0 equals InventoryItemIDX (the identity primary key;
-- 400 of 400 on 2026-11-26), so the rule is  ItemIDX = InventoryItemIDX.
--
--  I1  UPDATE rows with ItemIDX 0 or NULL (310 on 2026-11-26) -> ItemIDX = InventoryItemIDX.  InventoryItemIDX is unique, so no ItemIDX repeats.
--  I2  AFTER INSERT trigger dbo.RC627_InventoryItemIDXFill: a new row that arrives with 0 / NULL gets ItemIDX = InventoryItemIDX.
--      Chosen over editing the insert procedures because 22 procedures (and several test scripts) insert into this table and each one
--      already updates ItemIDX after its own INSERT; the trigger leaves a row alone that already has a value, so those procedures keep
--      working unchanged, and a future procedure or a seeding script cannot forget it.  Checked before writing it: every OUTPUT INSERTED
--      clause in GameDB00 modules that name this table uses INTO @table (an OUTPUT clause without INTO is error 334 on a table with a
--      trigger); SCOPE_IDENTITY() and @@ROWCOUNT of the insert are not changed by an AFTER trigger.  Not recursion-prone: it only UPDATEs
--      rows with ItemIDX 0/NULL and the update sets a non-zero value (RECURSIVE_TRIGGERS is off by default anyway).
USE [GameDB00]
GO
UPDATE dbo.RC_GetInventoryItem
   SET ItemIDX = InventoryItemIDX
 WHERE ItemIDX = 0 OR ItemIDX IS NULL
GO
CREATE OR ALTER TRIGGER dbo.RC627_InventoryItemIDXFill ON dbo.RC_GetInventoryItem AFTER INSERT AS
BEGIN
   SET NOCOUNT ON;
   UPDATE T
      SET ItemIDX = T.InventoryItemIDX
     FROM dbo.RC_GetInventoryItem AS T
     JOIN inserted AS I ON I.InventoryItemIDX = T.InventoryItemIDX
    WHERE T.ItemIDX = 0 OR T.ItemIDX IS NULL;
END
GO
