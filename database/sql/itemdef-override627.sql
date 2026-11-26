-- Item definition overrides that must survive kr-definition-sync627-items.sql (2026-11-26; spec specs-20261125/charm-use-failures.md section 4.2).
-- Installer: install-itemdef-override627.py.  Re-runnable (table created if missing, seed row inserted if missing, nothing overwritten).
--
-- The KR cache carries 19534 (jewel charm, bound) as SkillID 0 / CharmType 0 (an unusable item).  item-fix627.sql D6b links it to SkillID 1001 / CharmType 1
-- like 11339 (ARBITRARY: no original rule).  kr-definition-sync627-items.sql step 2 compared and rewrote SkillID / CharmType from the cache
-- and put 19534 back to 0/0.  The sync now applies this table to its staging rows (#KrItem) first, so the override wins on insert and on update.
-- NULL in a column = no override for that column.  Later arbitrary definition changes belong in this table too.
USE [GameDefinition]
GO
IF OBJECT_ID(N'dbo.RC627_ItemDefOverride', N'U') IS NULL
    CREATE TABLE dbo.RC627_ItemDefOverride (
        id        int           NOT NULL PRIMARY KEY,   -- RC_GetItemList.id
        SkillID   smallint      NULL,
        CharmType smallint      NULL,
        Reason    nvarchar(200) NULL
    )
GO
INSERT dbo.RC627_ItemDefOverride (id, SkillID, CharmType, Reason)
SELECT 19534, 1001, 1, N'ARBITRARY: bound jewel charm linked to skill 1001 level type 1 (same as 11339), 2026-11-25'
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_ItemDefOverride WHERE id = 19534)
GO
