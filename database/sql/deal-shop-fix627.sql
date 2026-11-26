-- Deal (trade) shop procedures (2026-11-26; spec specs-20261125/sql-deal-shop-fix.md).  Installer: install-deal-shop-fix627.py (dry-run by default).
-- Re-runnable: CREATE OR ALTER, IF NOT EXISTS / WHERE ... IS NULL guards.  NOT installed when this file was written (servers were running).
--
-- Contract sources (analysis-v2/10-server580/GameServer/db/contracts-part*.md, GS pseudocode re-read 2026-11-26):
--   GetDealShopList  (GameDefinition, GS 0x006D9AB0 l.345-415)  col4/col5 = grid cell + 104: FLOOR((x+512000)/512) - 768
--   GetDealShopPolList(@DealShopID)                              "x y z" corners (blank separated), grid keys computed from them
--   GetDealItemList  (GameDefinition, row ctor 0x006DCC70)       cols 2..5 real, col6 nvarchar "x y z" -> item origin [5..7], col7 int -> [8] base price,
--                                                                 col8 int -> [9] price per km.  GS 0x006DB970(dealer, item) = [8] + [9] * distance_km(dealer, origin)
--   BuyDealItem      (GS 0x006E5300 / ctor 0x006E75A0)           @Result 0 = bought, 2 = ForcedLogOut GameSystem.cpp(1347) (NEVER use 2),
--                                                                 any other value = answer 1 (the server turns it into 20 when money < price). RETURN 0 required.
--   SellDealItem     (GS 0x006E60A0 / ctor 0x006E7740)           @Result 0 = sold; others = answer 1.  @BuyDealClientID must name a real shop: the server
--                                                                 dereferences GS 0x006DB830(@BuyDealClientID) for the profit distance (0 would crash it).
--   SetDealReward_Item (GS 0x0056FD10), SetQuestReward_DealItem (GS 0x00569B90 case 5), AddDealItem/DelDealItem/AddDealClient/DelDealClient (cheat 0x0058E2A0).
--   GetDealInventory (GS 0x0055B3A0 l.1043-1075): rows (ItemID int, DealShopID int, date smalldatetime): col0 is pushed to the per-shop item list (col1 = shop
--                    key) and the buy path (0x006E5300) subtracts the entries of shop+item inside the last 5 days from the 20 per-5-days limit.
--   GetDealItemList (GameDB00): col1 ignored, col2 = contracted deal item id.
-- Arbitrary decisions (no original data) are marked ARBITRARY in the spec.
USE [GameDefinition]
GO
IF COL_LENGTH(N'dbo.RC627_DealItem', N'OriginPos') IS NULL ALTER TABLE dbo.RC627_DealItem ADD OriginPos nvarchar(64) NULL;
IF COL_LENGTH(N'dbo.RC627_DealItem', N'BasePrice') IS NULL ALTER TABLE dbo.RC627_DealItem ADD BasePrice int NULL;
IF COL_LENGTH(N'dbo.RC627_DealItem', N'PricePerKm') IS NULL ALTER TABLE dbo.RC627_DealItem ADD PricePerKm int NULL;
GO
-- the nine goods the shops sell but the table lacked (ARBITRARY: names from the item definition, factors copied from the three existing rows)
INSERT dbo.RC627_DealItem (DealItemID, SellPriceMin, SellPriceMax, BuyPriceMin, BuyPriceMax, DealItemName, ItemID, DealKind)
SELECT S.DealSellItem, CONVERT(real, 0.8), CONVERT(real, 1.2), CONVERT(real, 0.5), CONVERT(real, 0.9), ISNULL(D.name, N''), S.DealSellItem, 1
  FROM (SELECT DISTINCT DealSellItem FROM dbo.RC_GetDealSellItemList) AS S
  LEFT JOIN dbo.RC_GetItemList AS D ON D.id = S.DealSellItem
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_DealItem AS X WHERE X.DealItemID = S.DealSellItem);
GO
-- origin = position of the lowest-numbered shop that sells the good; base price = item definition BuyPrice; 20 per km (all ARBITRARY)
UPDATE T
   SET OriginPos = ISNULL(T.OriginPos, (SELECT TOP 1 P.Position FROM dbo.RC_GetDealSellItemList AS S
                                          JOIN dbo.RC_GetDealShopPolList AS P ON P.DealShopID = S.DealShopID
                                         WHERE S.DealSellItem = T.DealItemID ORDER BY S.DealShopID)),
       BasePrice = ISNULL(T.BasePrice, (SELECT D.BuyPrice FROM dbo.RC_GetItemList AS D WHERE D.id = T.DealItemID)),
       PricePerKm = ISNULL(T.PricePerKm, 20)
  FROM dbo.RC627_DealItem AS T
 WHERE T.OriginPos IS NULL OR T.BasePrice IS NULL OR T.PricePerKm IS NULL;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealItemList
AS
BEGIN
    SET NOCOUNT ON;
    -- cols: id, 4 real factors (GS indexes [2],[1],[4],[3]: sell exp flat/per km, car exp flat/per km), origin "x y z", base price, price per km
    SELECT DealItemID, SellPriceMin, SellPriceMax, BuyPriceMin, BuyPriceMax,
           CONVERT(nvarchar(255), ISNULL(OriginPos, N'0 0 0')), CONVERT(int, ISNULL(BasePrice, 0)), CONVERT(int, ISNULL(PricePerKm, 0))
      FROM dbo.RC627_DealItem ORDER BY DealItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealShopList
AS
BEGIN
    SET NOCOUNT ON;
    -- 3 RegionID (0: the client cache DealClientDef has 0 for all 72), 4/5 grid cell + 104 of the shop position, 6 "x y z", 7 name, 8 empty (meaning unknown)
    SELECT CONVERT(int, S.DealShopID), CONVERT(nvarchar(255), S.DealShopName), CONVERT(smallint, ISNULL(P.RegionCode, 0)),
           CONVERT(int, ISNULL(FLOOR((G.X + 512000.0) / 512.0) - 768, 0)), CONVERT(int, ISNULL(FLOOR((G.Y + 512000.0) / 512.0) - 768, 0)),
           CONVERT(nvarchar(255), ISNULL(P.Position, N'')), CONVERT(nvarchar(255), S.DealShopName), CONVERT(nvarchar(255), N'')
      FROM dbo.RC_GetDealShopList AS S
      LEFT JOIN dbo.RC_GetDealShopPolList AS P ON P.DealShopID = S.DealShopID
      OUTER APPLY (SELECT CHARINDEX(N' ', P.Position) AS A) AS I1
      OUTER APPLY (SELECT CASE WHEN I1.A > 0 THEN SUBSTRING(P.Position, I1.A + 1, 100) END AS Rest) AS R
      OUTER APPLY (SELECT CASE WHEN I1.A > 1 THEN CONVERT(float, LEFT(P.Position, I1.A - 1)) END AS X,
                          CASE WHEN CHARINDEX(N' ', R.Rest) > 1 THEN CONVERT(float, LEFT(R.Rest, CHARINDEX(N' ', R.Rest) - 1)) END AS Y) AS G
     ORDER BY S.DealShopID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealShopPolList
    @DealShopID int
AS
BEGIN
    SET NOCOUNT ON;
    -- the shop point plus the four corners of a 300 m square around it (ARBITRARY 150 m; the original polygon is unknown).  Format "x y z" blank separated.
    SELECT CONVERT(nvarchar(255), Pt) FROM (
        SELECT 0 AS Ord, Position AS Pt FROM dbo.RC_GetDealShopPolList WHERE DealShopID = @DealShopID
        UNION ALL
        SELECT C.Ord, CONVERT(nvarchar(64), CONVERT(decimal(18, 6), G.X + C.DX)) + N' ' + CONVERT(nvarchar(64), CONVERT(decimal(18, 6), G.Y + C.DY)) + N' ' + CONVERT(nvarchar(64), CONVERT(decimal(18, 6), ISNULL(G.Z, 0)))
          FROM dbo.RC_GetDealShopPolList AS P
          CROSS APPLY (SELECT CHARINDEX(N' ', P.Position) AS A) AS I1
          CROSS APPLY (SELECT SUBSTRING(P.Position, I1.A + 1, 100) AS Rest) AS R
          CROSS APPLY (SELECT CHARINDEX(N' ', R.Rest) AS B) AS I2
          CROSS APPLY (SELECT CONVERT(float, LEFT(P.Position, I1.A - 1)) AS X, CONVERT(float, LEFT(R.Rest, I2.B - 1)) AS Y, CONVERT(float, SUBSTRING(R.Rest, I2.B + 1, 50)) AS Z) AS G
          CROSS JOIN (VALUES (1, -150.0, -150.0), (2, 150.0, -150.0), (3, 150.0, 150.0), (4, -150.0, 150.0)) AS C(Ord, DX, DY)
         WHERE P.DealShopID = @DealShopID AND I1.A > 1 AND I2.B > 1 AND G.X IS NOT NULL AND G.Y IS NOT NULL
    ) AS Q ORDER BY Ord;
    RETURN 0;
END;
GO
USE [GameDB00]
GO
IF OBJECT_ID(N'dbo.RC627_DealPurchase', N'U') IS NULL
    CREATE TABLE dbo.RC627_DealPurchase (
        PurchaseID bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        DealShopID int NOT NULL,
        ItemID int NOT NULL,
        InventoryItemIDX bigint NOT NULL,
        Price int NOT NULL,
        PurchasedAt smalldatetime NOT NULL DEFAULT (GETDATE()),
        SoldAt smalldatetime NULL
    );
GO
IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = N'IX_RC627_DealPurchase_Char' AND object_id = OBJECT_ID(N'dbo.RC627_DealPurchase'))
    CREATE INDEX IX_RC627_DealPurchase_Char ON dbo.RC627_DealPurchase (CharacterID, PurchasedAt);
IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE name = N'IX_RC627_DealPurchase_Row' AND object_id = OBJECT_ID(N'dbo.RC627_DealPurchase'))
    CREATE INDEX IX_RC627_DealPurchase_Row ON dbo.RC627_DealPurchase (InventoryItemIDX);
GO
CREATE OR ALTER PROCEDURE dbo.GetDealItemList
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- contracted deal goods: col1 (ignored by the server) running number, col2 deal item id
    SELECT CONVERT(int, ROW_NUMBER() OVER (ORDER BY DealItemID)), CONVERT(int, DealItemID) FROM dbo.RC627_DealInventory WHERE CharacterID = @CharacterID ORDER BY DealItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetDealInventory
    @CharacterID int,
    @BasicDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    -- purchase history since @BasicDate (= now - 5 days): ItemID, DealShopID, date.  The server counts them against the 20 per 5 days limit.
    SELECT CONVERT(int, ItemID), CONVERT(int, DealShopID), PurchasedAt FROM dbo.RC627_DealPurchase
     WHERE CharacterID = @CharacterID AND PurchasedAt >= @BasicDate ORDER BY PurchaseID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.BuyDealItem
    @CharacterID int, @BuyDealClientID int, @CarInventoryIDX int, @InventoryCellNo tinyint, @Stacking tinyint,
    @Price int, @ItemID int, @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- @Result: 0 bought; 1 refused (never 2: the server logs the character out).  RETURN is always 0.
    SELECT @CharacterMoney = CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
    SELECT @CharacterMoney = ISNULL(@CharacterMoney, 0), @Result = 1;
    DECLARE @size int, @stack int = CASE WHEN @Stacking = 0 THEN 1 ELSE @Stacking END, @n int, @other int, @idx bigint;
    SELECT @size = V.CarInventorySize
      FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @CarInventoryIDX AND L.InventoryType = 2 AND L.CharacterID = @CharacterID;
    IF @size IS NULL OR @InventoryCellNo >= @size OR @Price <= 0
        RETURN 0;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id = @ItemID AND type = 3)
        RETURN 0;   -- the trunk may only hold deal goods (GS 0x00531D90 stops on any other type)
    DECLARE @own bit = 0;
    BEGIN TRY
        IF @@TRANCOUNT = 0 BEGIN SET @own = 1; BEGIN TRAN; END ELSE SAVE TRANSACTION dealbuy;
        SELECT @n = COUNT(*), @other = SUM(CASE WHEN ItemID <> @ItemID THEN 1 ELSE 0 END)
          FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK) WHERE CarInventoryIDX = @CarInventoryIDX AND InventoryCellNo = @InventoryCellNo;
        IF ISNULL(@other, 0) > 0 OR @n >= @stack
        BEGIN
            IF @own = 1 ROLLBACK; ELSE ROLLBACK TRANSACTION dealbuy;
            RETURN 0;
        END;
        UPDATE dbo.RC_CharacterInfo SET CharacterMoney = CharacterMoney - @Price WHERE CharacterID = @CharacterID AND CharacterMoney >= @Price;
        IF @@ROWCOUNT = 0
        BEGIN
            IF @own = 1 ROLLBACK; ELSE ROLLBACK TRANSACTION dealbuy;
            RETURN 0;
        END;
        INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration)
        VALUES (@CharacterID, @CarInventoryIDX, @InventoryCellNo, 0, @ItemID, 0, 0, 0, 0, 0, 0, '20790606', NULL);
        SET @idx = SCOPE_IDENTITY();
        INSERT dbo.RC627_DealPurchase (CharacterID, DealShopID, ItemID, InventoryItemIDX, Price) VALUES (@CharacterID, @BuyDealClientID, @ItemID, @idx, @Price);
        IF @own = 1 COMMIT;
        SELECT @CharacterMoney = CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
        SET @Result = 0;
    END TRY
    BEGIN CATCH
        IF @own = 1 AND @@TRANCOUNT > 0 ROLLBACK; ELSE IF @own = 0 AND XACT_STATE() = 1 ROLLBACK TRANSACTION dealbuy;
        SELECT @CharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
        SET @Result = 1;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SellDealItem
    @CharacterID int, @SellDealClientID int, @DealInventoryItemIDX bigint, @CarInventoryIDX int,
    @InventoryCellNo tinyint, @Price int, @ItemID int,
    @BuyDealClientID int OUTPUT, @BuyPrice int OUTPUT, @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- @Result: 0 sold; 1 refused.  BuyDealClientID/BuyPrice = where and for what the row was bought (profit/distance exp); a row without a purchase record
    -- (reward, cheat) answers the selling shop and the selling price (distance 0, profit 0; ARBITRARY) because the server needs a real shop id.
    SELECT @CharacterMoney = CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
    SELECT @CharacterMoney = ISNULL(@CharacterMoney, 0), @BuyDealClientID = @SellDealClientID, @BuyPrice = @Price, @Result = 1;
    IF @Price <= 0
        RETURN 0;
    DECLARE @own bit = 0;
    BEGIN TRY
        IF @@TRANCOUNT = 0 BEGIN SET @own = 1; BEGIN TRAN; END ELSE SAVE TRANSACTION dealsell;
        DELETE G FROM dbo.RC_GetInventoryItem AS G
          JOIN dbo.RC_CarInventoryList AS L ON L.InventoryItemIDX = G.CarInventoryIDX AND L.InventoryType = 2 AND L.CharacterID = @CharacterID
         WHERE G.InventoryItemIDX = @DealInventoryItemIDX AND G.CarInventoryIDX = @CarInventoryIDX AND G.InventoryCellNo = @InventoryCellNo AND G.ItemID = @ItemID;
        IF @@ROWCOUNT = 0
        BEGIN
            IF @own = 1 ROLLBACK; ELSE ROLLBACK TRANSACTION dealsell;
            RETURN 0;
        END;
        UPDATE dbo.RC_CharacterInfo SET CharacterMoney = CharacterMoney + @Price WHERE CharacterID = @CharacterID AND CONVERT(bigint, CharacterMoney) + @Price <= 2147483647;
        IF @@ROWCOUNT = 0
        BEGIN
            IF @own = 1 ROLLBACK; ELSE ROLLBACK TRANSACTION dealsell;
            RETURN 0;
        END;
        UPDATE dbo.RC627_DealPurchase SET SoldAt = GETDATE() WHERE InventoryItemIDX = @DealInventoryItemIDX AND SoldAt IS NULL;
        SELECT TOP 1 @BuyDealClientID = DealShopID, @BuyPrice = Price FROM dbo.RC627_DealPurchase
         WHERE InventoryItemIDX = @DealInventoryItemIDX ORDER BY PurchaseID DESC;
        IF @own = 1 COMMIT;
        SELECT @CharacterMoney = CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
        SET @Result = 0;
    END TRY
    BEGIN CATCH
        IF @own = 1 AND @@TRANCOUNT > 0 ROLLBACK; ELSE IF @own = 0 AND XACT_STATE() = 1 ROLLBACK TRANSACTION dealsell;
        SELECT @BuyDealClientID = @SellDealClientID, @BuyPrice = @Price, @Result = 1;
        SELECT @CharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetDealReward_Item
    @CharacterID int, @DealItemID int, @CarInventoryIDX int, @InventoryCellNo tinyint, @MaxStackCnt tinyint,
    @ItemID int, @Bonding tinyint, @Endurance smallint, @Duration smallint,
    @ItemOption1 int, @ItemOption2 int, @ItemOption3 int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Grants one deal good into trunk cell @InventoryCellNo (same stacking rule as BuyDealItem).  @Result 0 = granted, 1 = refused.
    -- @Duration is ignored (ARBITRARY: the unit is unknown; expiry stays 2079-06-06 like the other rows).
    SET @Result = 1;
    DECLARE @size int, @stack int = CASE WHEN @MaxStackCnt = 0 THEN 1 ELSE @MaxStackCnt END, @n int, @other int;
    SELECT @size = V.CarInventorySize
      FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @CarInventoryIDX AND L.InventoryType = 2 AND L.CharacterID = @CharacterID;
    IF @size IS NULL OR @InventoryCellNo >= @size
        RETURN 0;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id = @ItemID AND type = 3)
        RETURN 0;
    DECLARE @own bit = 0;
    BEGIN TRY
        IF @@TRANCOUNT = 0 BEGIN SET @own = 1; BEGIN TRAN; END ELSE SAVE TRANSACTION dealreward;
        SELECT @n = COUNT(*), @other = SUM(CASE WHEN ItemID <> @ItemID THEN 1 ELSE 0 END)
          FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK) WHERE CarInventoryIDX = @CarInventoryIDX AND InventoryCellNo = @InventoryCellNo;
        IF ISNULL(@other, 0) > 0 OR @n >= @stack
        BEGIN
            IF @own = 1 ROLLBACK; ELSE ROLLBACK TRANSACTION dealreward;
            RETURN 0;
        END;
        INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration)
        VALUES (@CharacterID, @CarInventoryIDX, @InventoryCellNo, 0, @ItemID, @Endurance, @Endurance, @ItemOption1, @ItemOption2, @ItemOption3, @Bonding, '20790606', NULL);
        IF @own = 1 COMMIT;
        SET @Result = 0;
    END TRY
    BEGIN CATCH
        IF @own = 1 AND @@TRANCOUNT > 0 ROLLBACK; ELSE IF @own = 0 AND XACT_STATE() = 1 ROLLBACK TRANSACTION dealreward;
        SET @Result = 1;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestReward_DealItem @CharacterID int, @ItemID int, @DealItemIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Contracts the deal good for the character (idempotent).  Unknown goods are refused with RETURN 1 (the server then reports a failed reward).
    SET @DealItemIDX = 0;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_DealItem WHERE DealItemID = @ItemID)
        RETURN 1;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC627_DealInventory WHERE CharacterID = @CharacterID AND DealItemID = @ItemID)
        INSERT dbo.RC627_DealInventory (CharacterID, DealItemID, Amount) VALUES (@CharacterID, @ItemID, 1);
    SET @DealItemIDX = @ItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddDealItem @CharacterID int, @ItemID int, @DealItemIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- cheat path (GM): same as the quest reward
    SET @DealItemIDX = 0;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_DealItem WHERE DealItemID = @ItemID)
        RETURN 1;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC627_DealInventory WHERE CharacterID = @CharacterID AND DealItemID = @ItemID)
        INSERT dbo.RC627_DealInventory (CharacterID, DealItemID, Amount) VALUES (@CharacterID, @ItemID, 1);
    SET @DealItemIDX = @ItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.DelDealItem @CharacterID int, @ItemID int
AS
BEGIN
    SET NOCOUNT ON;
    DELETE dbo.RC627_DealInventory WHERE CharacterID = @CharacterID AND DealItemID = @ItemID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.AddDealClient @CharacterID int, @DealClientID int, @DealClientIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- same as SetQuestReward_DealClient (idempotent)
    SET @DealClientIDX = NULL;   -- the server's initial OUTPUT value is not known
    SELECT @DealClientIDX = DealClientIDX FROM dbo.RC627_DealClient WHERE CharacterID = @CharacterID AND DealClientID = @DealClientID;
    IF @DealClientIDX IS NULL
    BEGIN
        INSERT dbo.RC627_DealClient (CharacterID, DealClientID) VALUES (@CharacterID, @DealClientID);
        SET @DealClientIDX = CONVERT(int, SCOPE_IDENTITY());
    END;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestReward_DealClient
    @CharacterID int, @DealClientID int, @DealClientIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Quest reward kind 5 (GS 0x00569B90): contracts the dealer (idempotent).  The OUT value the caller passes in is never read: the server sends no
    -- initial value and a harness may send 0 (round 21: with 0 no row was inserted).  RETURN 1 for a dealer that has no definition (the server logs
    -- "SetQuestReward_DealClient failed" and sends no contract packet).
    SET @DealClientIDX = NULL;
    IF @CharacterID IS NULL OR @DealClientID IS NULL
       OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetDealShopList WHERE DealShopID = @DealClientID)
    BEGIN
        SET @DealClientIDX = 0;
        RETURN 1;
    END;
    SELECT @DealClientIDX = DealClientIDX FROM dbo.RC627_DealClient WHERE CharacterID = @CharacterID AND DealClientID = @DealClientID;
    IF @DealClientIDX IS NULL
    BEGIN
        INSERT dbo.RC627_DealClient (CharacterID, DealClientID) VALUES (@CharacterID, @DealClientID);
        SET @DealClientIDX = CONVERT(int, SCOPE_IDENTITY());
    END;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.DelDealClient @CharacterID int, @DealClientID int
AS
BEGIN
    SET NOCOUNT ON;
    DELETE dbo.RC627_DealClient WHERE CharacterID = @CharacterID AND DealClientID = @DealClientID;
    RETURN 0;
END;
GO
