IF OBJECT_ID('dbo.RC627_CharacterWarehouse', 'U') IS NULL
    CREATE TABLE dbo.RC627_CharacterWarehouse (
        CharacterID int PRIMARY KEY,
        InventoryIDX int NOT NULL UNIQUE
    );
