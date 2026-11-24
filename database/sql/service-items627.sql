IF COL_LENGTH('dbo.RC_GetServiceItem','CharacterID') IS NULL
BEGIN
    ALTER TABLE dbo.RC_GetServiceItem ADD CharacterID int NULL;

END;
GO
IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE object_id=OBJECT_ID(N'dbo.RC_GetServiceItem')
               AND name=N'UX_RC627_ServiceItem_ID')
    CREATE UNIQUE INDEX UX_RC627_ServiceItem_ID ON dbo.RC_GetServiceItem(test1) WHERE CharacterID IS NOT NULL;
GO
ALTER PROCEDURE dbo.GetServiceItem @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT test1 AS ServiceItemIDX,ItemID,CONVERT(smallint,duration) AS Duration,
           CONVERT(smalldatetime,createDate) AS CreatedAt
    FROM dbo.RC_GetServiceItem WHERE CharacterID=@CharacterID AND createDate IS NOT NULL
    ORDER BY test1;
END;
GO
CREATE PROCEDURE dbo.DelServiceItem
    @ServiceItemIDX int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DELETE dbo.RC_GetServiceItem WHERE test1=@ServiceItemIDX AND CharacterID IS NOT NULL;
    SET @Result=CASE WHEN @@ROWCOUNT=1 THEN 0 ELSE 1 END;
END;
