CREATE OR ALTER PROCEDURE dbo.GetContentRelease
    @CountryCode nvarchar(2)
AS
BEGIN
    SET NOCOUNT ON;

    -- Column 1 = client setting key, column 2 = value (the CS folds map[col1] = col2, column 3 is dropped; CS 0x00449AE0).
    -- The 627 client reads newUserLevelTable at 0x005B4A65 (true: character level cap 50, otherwise 45) and newCarLevelTable at
    -- 0x005B4AC0 (true: car level cap 200, otherwise 150); the GS caps are already 50 / 200 (GetCountryRelease).  2026-11-25.
    -- newCarSkill (701..708 legend skills and the car skill UI), newUserSkill (racer skills 201..207) and hasSkillCancel (the
    -- PqUnuseSkill button) were absent and therefore false (skill spec D1).  2026-11-25.
    -- Saver / EquipEmblem / TurboCharger create car-info performance-tab cells 41 / 43 / 46 (CL 0x007FA602); TPart, Exterior2Open,
    -- Exterior2Key, boosterPaint, coatingPaint and Underneon create the exterior / exterior2 / colour tab cells; VIPSystem lets the
    -- client send PqUseCharmItem for VIP cards 20071 / 20072 (CL 0x007F5525).  Absent = false / hidden.  2026-11-26.
    -- hasNewGuild2010 / hasNewGuild2011 turn on the 2010 / 2011 guild systems: guild NP (login bonus GP +20 / EXP +100 through ChkGuildDailyLog, hourly bonus),
    -- guild skills 801..824 (MA PqUseSkill), the guild fuel station list and PqChargeGuildFuel with additives 901..910 (GS), the client's guild windows.  Absent = false.
    -- exteriorJewel lets the item conversion window take two same exteriors, drills and jewels (CL 0x004DE596); absent = false.  2026-11-26.
    -- Round 28 (2026-11-26, specs-20261125/content-keys-full.md 4.1 bundle A, 29 keys, ord 20..48; all values 'true'):
    --   A1 DealPw, hasCashShop, hasAuction, hasDealSystem, hasUserShop, hasArenaTrack, hasBusanTrack, hasCarSkill, SellTaxinOpenMarket,
    --      transformWideWheel, zonetonerment: the client default is already 1 at every lookup, made explicit (no change in behaviour).
    --   A2 grade, lampEffect, tournamentPoint, InformYouNeedToTakeARest, seasonShop, NWPcBang, hasRentacarSystem, helpBeginnerSystem:
    --      true in the KR Raycity.0m (windows, buttons, labels).
    --   A3 QuestAutoComplete, newMatchReward, chkStoragePwd, reportRUNBug, BullsShop, metalicPaint, noPolish, auction2Menu,
    --      f1GuildTagEnable, showResidentalDistrict: the server side is ready, or display only.
    -- Bundle B (Race.*, ord 49..54) is added only by install-round28-fix627.py --with-race-keys; that installer keeps them on a reinstall,
    -- and install-kr-time-change.py / install-skill-fix627.py / install-content-release627.py leave a procedure that already has them alone.
    -- The list is kept in round28-fix627.sql (the same 49 keys).
    -- The NP request only arrives with the MA / GS DLL items of specs-20261125/sql-guild-keys-refund.md.  2026-11-26.
    SELECT CAST(Entries.ContentName AS nvarchar(64)) AS ContentName,
           CAST(N'true' AS nvarchar(64)) AS ContentValue,
           CAST(N'' AS nvarchar(64)) AS Description
      FROM (VALUES (N'timeChange', 0), (N'hasLegendSystem', 1), (N'newUserLevelTable', 2), (N'newCarLevelTable', 3),
                   (N'newCarSkill', 4), (N'newUserSkill', 5), (N'hasSkillCancel', 6),
                   (N'Saver', 7), (N'EquipEmblem', 8), (N'TurboCharger', 9), (N'TPart', 10), (N'Exterior2Open', 11),
                   (N'Exterior2Key', 12), (N'boosterPaint', 13), (N'coatingPaint', 14), (N'Underneon', 15),
                   (N'VIPSystem', 16), (N'hasNewGuild2010', 17), (N'hasNewGuild2011', 18), (N'exteriorJewel', 19),
                   (N'DealPw', 20), (N'hasCashShop', 21), (N'hasAuction', 22), (N'hasDealSystem', 23), (N'hasUserShop', 24),
                   (N'hasArenaTrack', 25), (N'hasBusanTrack', 26), (N'hasCarSkill', 27), (N'SellTaxinOpenMarket', 28),
                   (N'transformWideWheel', 29), (N'zonetonerment', 30),
                   (N'grade', 31), (N'lampEffect', 32), (N'tournamentPoint', 33), (N'InformYouNeedToTakeARest', 34),
                   (N'seasonShop', 35), (N'NWPcBang', 36), (N'hasRentacarSystem', 37), (N'helpBeginnerSystem', 38),
                   (N'QuestAutoComplete', 39), (N'newMatchReward', 40), (N'chkStoragePwd', 41), (N'reportRUNBug', 42),
                   (N'BullsShop', 43), (N'metalicPaint', 44), (N'noPolish', 45), (N'auction2Menu', 46),
                   (N'f1GuildTagEnable', 47), (N'showResidentalDistrict', 48)
                   ) AS Entries(ContentName, Ord)
     ORDER BY Entries.Ord;
END;
