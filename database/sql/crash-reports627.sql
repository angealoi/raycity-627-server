IF OBJECT_ID(N'dbo.RC627_ClientCrash',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_ClientCrash (
        ClientCrashDumpIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        ClientVersion int NOT NULL,
        CharacterID int NOT NULL,
        CrashAddress int NOT NULL,
        CrashDetail nvarchar(max) NOT NULL,
        CrashMessage nvarchar(4000) NOT NULL DEFAULT(N''),
        ReportedAt smalldatetime NOT NULL DEFAULT(GETDATE())
    );
    CREATE INDEX IX_RC627_ClientCrash_VersionAddress
        ON dbo.RC627_ClientCrash(ClientVersion,CrashAddress,ClientCrashDumpIDX);
END;
GO
ALTER PROCEDURE dbo.AddCrashDump @ClientVersion int,@CharacterID int,
    @CrashAddress int,@CrashDetail nvarchar(max),@ClientCrashDumpIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @ClientCrashDumpIDX=0;
    IF @ClientVersion IS NULL OR @CharacterID IS NULL OR @CrashAddress IS NULL RETURN;
    INSERT dbo.RC627_ClientCrash(ClientVersion,CharacterID,CrashAddress,CrashDetail)
    VALUES(@ClientVersion,@CharacterID,@CrashAddress,ISNULL(@CrashDetail,N''));
    SET @ClientCrashDumpIDX=CONVERT(int,SCOPE_IDENTITY());
END;
GO
CREATE PROCEDURE dbo.SetCrashDump @ClientCrashDumpIDX int,@CrashMessage nvarchar(4000)
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_ClientCrash SET CrashMessage=ISNULL(@CrashMessage,N'')
    WHERE ClientCrashDumpIDX=@ClientCrashDumpIDX;
END;
GO
CREATE PROCEDURE dbo.GetCrashDump
AS
BEGIN
    SET NOCOUNT ON;
    WITH CrashGroups AS (
        SELECT ClientVersion,CrashAddress,COUNT(*) AS Occurrences,MIN(ReportedAt) AS FirstReported,
               MAX(ReportedAt) AS LastReported
        FROM dbo.RC627_ClientCrash
        WHERE ClientVersion=(SELECT MAX(ClientVersion) FROM dbo.RC627_ClientCrash)
        GROUP BY ClientVersion,CrashAddress
    )
    SELECT G.ClientVersion,G.CrashAddress,
           CONVERT(nvarchar(4000),COALESCE(NULLIF(E.CrashMessage,N''),E.CrashDetail,N'')) AS CrashMessage,
           G.Occurrences,G.FirstReported,G.LastReported
    FROM CrashGroups AS G
    CROSS APPLY (
        SELECT TOP(1) C.CrashMessage,C.CrashDetail
        FROM dbo.RC627_ClientCrash AS C
        WHERE C.ClientVersion=G.ClientVersion AND C.CrashAddress=G.CrashAddress
        ORDER BY CASE WHEN C.CrashMessage=N'' THEN 1 ELSE 0 END,C.ClientCrashDumpIDX DESC
    ) AS E
    ORDER BY G.Occurrences DESC,G.CrashAddress;
END;
