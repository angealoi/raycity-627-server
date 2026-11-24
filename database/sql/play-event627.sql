IF OBJECT_ID(N'dbo.RC627_PlayEventVisit', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_PlayEventVisit (
        VisitID uniqueidentifier NOT NULL,
        EventID int NOT NULL,
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        RecordedAtUtc datetime2(3) NOT NULL CONSTRAINT DF_RC627_PlayEventVisit_RecordedAtUtc DEFAULT SYSUTCDATETIME(),
        CONSTRAINT PK_RC627_PlayEventVisit PRIMARY KEY (VisitID, EventID)
    );
END;
IF NOT EXISTS (
    SELECT 1 FROM sys.indexes WHERE object_id = OBJECT_ID(N'dbo.RC627_PlayEventVisit') AND name = N'IX_RC627_PlayEventVisit_Character'
)
    CREATE INDEX IX_RC627_PlayEventVisit_Character ON dbo.RC627_PlayEventVisit (CharacterID, AccountID, EventID);
GO

CREATE OR ALTER PROCEDURE dbo.RC627_RecordPlayEvent
    @VisitID uniqueidentifier, @EventID int, @AccountID int, @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;

    IF @VisitID IS NULL OR @EventID IS NULL OR @EventID <> 1 OR NOT EXISTS (
        SELECT 1 FROM dbo.RC_CharacterInfo WHERE AccountID = @AccountID AND CharacterID = @CharacterID
    )
    BEGIN
        SELECT CAST(0 AS bit) AS Accepted, CAST(0 AS bit) AS Inserted;
        RETURN;
    END;

    DECLARE @ExistingAccount int, @ExistingCharacter int;
    BEGIN TRANSACTION;
    SELECT @ExistingAccount = AccountID, @ExistingCharacter = CharacterID
      FROM dbo.RC627_PlayEventVisit WITH (UPDLOCK, HOLDLOCK)
     WHERE VisitID = @VisitID AND EventID = @EventID;

    IF @ExistingAccount IS NOT NULL
    BEGIN
        COMMIT;
        SELECT CAST(CASE WHEN @ExistingAccount = @AccountID AND @ExistingCharacter = @CharacterID THEN 1 ELSE 0 END AS bit)
                 AS Accepted,
               CAST(0 AS bit) AS Inserted;
        RETURN;
    END;

    INSERT dbo.RC627_PlayEventVisit (VisitID, EventID, AccountID, CharacterID)
    VALUES (@VisitID, @EventID, @AccountID, @CharacterID);
    COMMIT;
    SELECT CAST(1 AS bit) AS Accepted, CAST(1 AS bit) AS Inserted;
END;
