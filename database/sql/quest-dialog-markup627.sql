-- Quest dialog markup for the 627 KR client (specs-20261125/dealer-quest-menu-hang.md).  Installed by install-quest-dialog-markup627.py.
--
-- The client parses GetQuestList.Nvarchar3 (offer dialog, QuestInfo.s1) and Nvarchar5 (reward dialog) as  <d><p><t>text</t></p></d>  and makes one page per <p>.
-- Plain text gives 0 pages, the accept button never appears.  Only these two columns are touched.
--   * Nvarchar3 / Nvarchar5 are widened to nvarchar(400) (the markup adds 21 characters).  Not nvarchar(max): GS reads the columns with DbNvarcharCol,
--     the buffer is sized from the SQL type, and LOB result columns are not allowed.  dbo.GetQuestList is "SELECT <columns>" and needs no change.
--   * Nvarchar3 := markup of the text; a row with an empty Nvarchar3 (627042) takes its name Nvarchar1 (ARBITRARY).
--   * Nvarchar5 := markup of Nvarchar4 (the completion sentence); an empty Nvarchar4 gives N'보상을 받으세요.' (ARBITRARY).
--   * & < > are escaped (expat); rows that already start with <d> are skipped, so a second run changes nothing.
--   * One page per row.  Every source text is at most 50 characters (old column width), below the 60-character page size of quest_dialog_markup627.py,
--     so no row needs a second <p>.  Generators (tools-quest/gen_quests.py, gen_extra.py, install-dealquest-fix627.py) call quest_dialog_markup627.to_markup.
-- @@DATABASE GameDefinition
USE [GameDefinition]
GO
IF EXISTS (SELECT 1 FROM sys.columns WHERE object_id = OBJECT_ID(N'dbo.RC_GetQuestList') AND name = N'Nvarchar3' AND max_length < 800)
    ALTER TABLE dbo.RC_GetQuestList ALTER COLUMN Nvarchar3 nvarchar(400) NULL;
IF EXISTS (SELECT 1 FROM sys.columns WHERE object_id = OBJECT_ID(N'dbo.RC_GetQuestList') AND name = N'Nvarchar5' AND max_length < 800)
    ALTER TABLE dbo.RC_GetQuestList ALTER COLUMN Nvarchar5 nvarchar(400) NULL;
GO
-- offer dialog
UPDATE dbo.RC_GetQuestList
   SET Nvarchar3 = N'<d><p><t>' + REPLACE(REPLACE(REPLACE(COALESCE(NULLIF(Nvarchar3, N''), Nvarchar1), N'&', N'&amp;'), N'<', N'&lt;'), N'>', N'&gt;') + N'</t></p></d>'
 WHERE ISNULL(Nvarchar3, N'') NOT LIKE N'<d>%' AND COALESCE(NULLIF(Nvarchar3, N''), Nvarchar1, N'') <> N'';
GO
-- reward dialog
UPDATE dbo.RC_GetQuestList
   SET Nvarchar5 = N'<d><p><t>' + REPLACE(REPLACE(REPLACE(COALESCE(NULLIF(Nvarchar4, N''), N'보상을 받으세요.'), N'&', N'&amp;'), N'<', N'&lt;'), N'>', N'&gt;') + N'</t></p></d>'
 WHERE ISNULL(Nvarchar5, N'') = N'';
GO
