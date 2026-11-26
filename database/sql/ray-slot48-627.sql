/* ray-slot48-627.sql - equipment inventory capacity 44 -> 48 (feature 20: equipment cells 42..47 of the 627 client)

   Database: GameDB00. Written 2026-11-25, NOT installed. Install only with the game servers stopped
   (install-ray-slot48-627.py --apply --servers-stopped).

   What it changes
     The restored procedures report the capacity of a car's EQUIPMENT inventory (RC_CarInventoryList.InventoryType = 1)
     as the literal 44: cells 0..41 of the 580 server plus the two KR appearance cells 42 / 43 that
     install-kr-appearance-slots.py added. The 627 client has 48 equipment cells (42 underneon, 43 Emblem, 44 glass2,
     45 driver, 46, 47). Every procedure whose text holds
         InventoryType = 1 THEN 44 ELSE        or        InventoryType WHEN 1 THEN 44 ELSE
     is ALTERed with 48 in that place and nothing else changed. On 2026-11-25 these were (shared instance, read only
     query): GetInventoryItem, GetCarInventoryList (the capacity the server sends to the client in the inventory list
     and in PcUpdateInventory), and AcceptGiftItem, BuyGuildItem, BuyItem, BuyPersonalShopItem,
     RC627_GrantInventoryReward, SetRecoveryItem (capacity checks for an item that is put into an inventory).

   What it does not need
     No table, no column: an equipped part is a row of RC_GetInventoryItem whose InventoryCellNo (tinyint) is the cell,
     and MoveCarInventoryItem / ReplaceCarInventoryItem / OverwriteCarInventoryItem / MergeCarInventoryItem take the
     cell numbers of the request without a range check (read 2026-11-25). Cells 42..47 are stored by the procedures
     that are already installed.

   How
     @Apply = 0: report only (nothing is written; this is what the installer's dry run executes).
     @Apply = 1: one transaction; every ALTER runs with ANSI_NULLS / QUOTED_IDENTIFIER ON (all affected procedures were
     created that way; one that was not stops the script). Any error rolls everything back. Running it again finds
     nothing to change.
     The header is found as the first CREATE that is followed by PROC; a procedure whose leading comment contains such
     text makes its ALTER fail, which rolls the whole transaction back (nothing is half done).

   Undo: the same script with 48 and 44 exchanged, or the definitions the installer saved under
   verify-20261125\pre-install-defs-slot48\.
*/
SET NOCOUNT ON;
SET XACT_ABORT ON;
SET ANSI_NULLS ON;
SET QUOTED_IDENTIFIER ON;
GO
DECLARE @Apply bit = 1;

DECLARE @report TABLE (name sysname NOT NULL, places int NOT NULL, header_at int NOT NULL, settings_ok bit NOT NULL,
                       old_text nvarchar(200) NOT NULL, new_text nvarchar(200) NOT NULL);
DECLARE @name sysname, @def nvarchar(max), @new nvarchar(max), @pos int, @ansi bit, @quoted bit, @at int, @places int;
DECLARE @old1 nvarchar(60) = N'InventoryType = 1 THEN 44 ELSE', @new1 nvarchar(60) = N'InventoryType = 1 THEN 48 ELSE';
DECLARE @old2 nvarchar(60) = N'InventoryType WHEN 1 THEN 44 ELSE', @new2 nvarchar(60) = N'InventoryType WHEN 1 THEN 48 ELSE';

IF DB_NAME() <> N'GameDB00' THROW 50481, 'ray-slot48-627.sql must run in GameDB00.', 1;

DECLARE procs CURSOR LOCAL STATIC FORWARD_ONLY READ_ONLY FOR
    SELECT o.name, m.definition, m.uses_ansi_nulls, m.uses_quoted_identifier
      FROM sys.sql_modules AS m JOIN sys.objects AS o ON o.object_id = m.object_id
     WHERE o.type = 'P' AND o.schema_id = SCHEMA_ID(N'dbo')
       AND (m.definition LIKE N'%' + @old1 + N'%' OR m.definition LIKE N'%' + @old2 + N'%')
     ORDER BY o.name;

IF @Apply = 1 BEGIN TRANSACTION;
OPEN procs;
FETCH NEXT FROM procs INTO @name, @def, @ansi, @quoted;
WHILE @@FETCH_STATUS = 0
BEGIN
    SET @new = REPLACE(REPLACE(@def, @old1, @new1), @old2, @new2);
    SET @places = (DATALENGTH(@def) - DATALENGTH(REPLACE(@def, @old1, N''))) / DATALENGTH(@old1)
                + (DATALENGTH(@def) - DATALENGTH(REPLACE(@def, @old2, N''))) / DATALENGTH(@old2);
    -- the header: the first CREATE whose next word starts with PROC
    SET @pos = 0;
    WHILE 1 = 1
    BEGIN
        SET @pos = CHARINDEX(N'CREATE', @new, @pos + 1);
        IF @pos = 0 BREAK;
        IF LTRIM(REPLACE(REPLACE(REPLACE(SUBSTRING(@new, @pos + 6, 60), NCHAR(9), N' '), NCHAR(13), N' '), NCHAR(10), N' '))
           LIKE N'PROC%' BREAK;
    END;
    SET @at = CHARINDEX(@old1, @def);
    IF @at = 0 SET @at = CHARINDEX(@old2, @def);
    INSERT @report VALUES (@name, @places, @pos, CASE WHEN @ansi = 1 AND @quoted = 1 THEN 1 ELSE 0 END,
                           SUBSTRING(@def, @at, 60), SUBSTRING(@new, @at, 60));
    IF @Apply = 1
    BEGIN
        IF @pos = 0 THROW 50482, 'ray-slot48-627.sql: a procedure header was not found.', 1;
        IF @ansi <> 1 OR @quoted <> 1
            THROW 50483, 'ray-slot48-627.sql: a procedure was not created with ANSI_NULLS and QUOTED_IDENTIFIER ON.', 1;
        SET @new = STUFF(@new, @pos, 6, N'ALTER');
        EXEC sys.sp_executesql @new;
    END;
    FETCH NEXT FROM procs INTO @name, @def, @ansi, @quoted;
END;
CLOSE procs;
DEALLOCATE procs;

IF @Apply = 1
BEGIN
    IF EXISTS (SELECT 1 FROM sys.sql_modules AS m JOIN sys.objects AS o ON o.object_id = m.object_id
                WHERE o.type = 'P' AND (m.definition LIKE N'%' + @old1 + N'%' OR m.definition LIKE N'%' + @old2 + N'%'))
        THROW 50484, 'ray-slot48-627.sql: a procedure still reports 44 equipment cells.', 1;
    COMMIT TRANSACTION;
END;

SELECT name, places, header_at, settings_ok, old_text, new_text FROM @report ORDER BY name;
SELECT COUNT(*) AS procedures_with_48
  FROM sys.sql_modules AS m JOIN sys.objects AS o ON o.object_id = m.object_id
 WHERE o.type = 'P' AND (m.definition LIKE N'%' + @new1 + N'%' OR m.definition LIKE N'%' + @new2 + N'%');
GO
