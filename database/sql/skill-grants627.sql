CREATE PROCEDURE dbo.AddSkill
    @CharacterID int,
    @SkillID smallint,
    @SkillType tinyint,
    @SkillLevel smallint
AS
BEGIN
    SET NOCOUNT ON;
    IF @SkillID<=0 OR @SkillLevel<=0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION LearnSkill;
    BEGIN TRY
        IF NOT EXISTS (
            SELECT 1 FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID
        ) THROW 50655, 'The racer does not exist.',1;
        UPDATE dbo.RC_GetSkillListOwner SET unknow1=CASE WHEN unknow1<@SkillLevel THEN @SkillLevel ELSE unknow1 END
        WHERE CharacterID=@CharacterID AND SkillID=@SkillID;
        IF @@ROWCOUNT=0
            INSERT dbo.RC_GetSkillListOwner(SkillID,unknow1,CharacterID) VALUES(@SkillID,@SkillLevel,@CharacterID);
        IF @SkillType=2
        BEGIN
            INSERT dbo.GetSkillImprove(CharacterID,SkillID,SkillType,SkillLeve)
            SELECT @CharacterID,@SkillID,V.ImproveType,@SkillLevel FROM (VALUES(0),(1),(2),(3),(4),(5),(6)) AS V(ImproveType)
            WHERE NOT EXISTS (
                SELECT 1 FROM dbo.GetSkillImprove
                WHERE CharacterID=@CharacterID AND SkillID=@SkillID AND SkillType=V.ImproveType
            );
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION LearnSkill;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetQuestReward_Skill
    @CharacterID int,
    @SkillID smallint,
    @SkillType tinyint,
    @SkillLevel smallint
AS
BEGIN
    SET NOCOUNT ON;
    EXEC dbo.AddSkill @CharacterID,@SkillID,@SkillType,@SkillLevel;
END;
GO
ALTER PROCEDURE dbo.GetSkillList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(smallint,SkillID) AS SkillID,CONVERT(smallint,MAX(SkillLevel)) AS SkillLevel
    FROM (
        SELECT SkillID,unknow1 AS SkillLevel FROM dbo.RC_GetSkillListOwnerallUSER
        UNION ALL
        SELECT SkillID,unknow1 FROM dbo.RC_GetSkillListOwner WHERE CharacterID=@CharacterID
    ) AS Owned
    WHERE SkillID BETWEEN 1 AND 32767
    GROUP BY SkillID ORDER BY SkillID;
END;
