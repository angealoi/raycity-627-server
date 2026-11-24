IF OBJECT_ID(N'dbo.RC627_GuildSkill',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildSkill (
        GuildIDX int NOT NULL,
        SkillID smallint NOT NULL,
        SkillType tinyint NOT NULL,
        SkillLevel smallint NOT NULL,
        CONSTRAINT PK_RC627_GuildSkill PRIMARY KEY(GuildIDX,SkillID)
    );
    CREATE TABLE dbo.RC627_GuildSkillImprove (
        GuildIDX int NOT NULL,
        SkillID smallint NOT NULL,
        ImproveType tinyint NOT NULL,
        ImproveLevel smallint NOT NULL,
        CONSTRAINT PK_RC627_GuildSkillImprove PRIMARY KEY(GuildIDX,SkillID,ImproveType),
        CONSTRAINT FK_RC627_GuildSkillImprove FOREIGN KEY(GuildIDX,SkillID) REFERENCES dbo.RC627_GuildSkill(GuildIDX,SkillID)
    );
    CREATE TABLE dbo.RC627_GuildSkillBonus (
        GuildIDX int NOT NULL PRIMARY KEY,
        BonusPoint int NOT NULL CHECK(BonusPoint>=0)
    );
END;
GO
CREATE PROCEDURE dbo.GetGuildSkillList @GuildIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT SkillID,SkillLevel FROM dbo.RC627_GuildSkill WHERE GuildIDX=@GuildIDX ORDER BY SkillID;
END;
GO
CREATE PROCEDURE dbo.GetSkillImproveList @GuildIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT SkillID,ImproveType,ImproveLevel
    FROM dbo.RC627_GuildSkillImprove WHERE GuildIDX=@GuildIDX
    ORDER BY SkillID,ImproveType;
END;
GO
CREATE PROCEDURE dbo.GetBonusGuildSkillPoint @GuildIDX int,@BonusGuildSkillPoint int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @BonusGuildSkillPoint=0;
    SELECT @BonusGuildSkillPoint=BonusPoint FROM dbo.RC627_GuildSkillBonus WHERE GuildIDX=@GuildIDX;
END;
GO
CREATE PROCEDURE dbo.AddGuildSkill @GuildIDX int,@SkillID smallint,@SkillType tinyint,@SkillLevel smallint
AS
BEGIN
    SET NOCOUNT ON;
    IF @SkillID NOT BETWEEN 801 AND 824 OR @SkillLevel<=0
       OR @SkillType NOT IN(5,6)
       OR NOT EXISTS(SELECT 1 FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillID=@SkillID AND SkillType=@SkillType)
       OR NOT EXISTS(SELECT 1 FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=@GuildIDX
                      AND ISNULL(CurrentGP,0)>=CASE WHEN @SkillType=5 THEN 5000 ELSE 10000 END) RETURN 1;

    -- The native Learn caller debits GP separately through SetGuildPoint.
    INSERT dbo.RC627_GuildSkill(GuildIDX,SkillID,SkillType,SkillLevel)
    SELECT @GuildIDX,@SkillID,@SkillType,@SkillLevel
    WHERE NOT EXISTS(
        SELECT 1 FROM dbo.RC627_GuildSkill WITH(UPDLOCK,HOLDLOCK) WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID
    );
    RETURN CASE WHEN @@ROWCOUNT=1 THEN 0 ELSE 1 END;
END;
GO
CREATE PROCEDURE dbo.SetGuildSkillImprove @GuildIDX int,@SkillID int,@ImproveType tinyint,
    @ImproveLevel smallint,@GuildPoint int,@Result tinyint OUTPUT,@RetGuildPoint int OUTPUT,@RetImproveLevel smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1,@RetGuildPoint=0,@RetImproveLevel=0;
    IF @SkillID NOT BETWEEN 801 AND 824 OR @ImproveType>6 OR @ImproveLevel<>1 OR @GuildPoint<0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ImproveGuildSkill;
    BEGIN TRY
        DECLARE @Balance int,@Before smallint=1,@Existing bit=0,@Cap int;
        SELECT @Balance=ISNULL(CurrentGP,0)
        FROM GameDB00.dbo.IDX_GuildInfo_Table WITH(UPDLOCK,HOLDLOCK) WHERE GuildIDX=@GuildIDX;
        IF @Balance>=@GuildPoint AND EXISTS(
            SELECT 1 FROM dbo.RC627_GuildSkill WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID
        )
        BEGIN
            SELECT @Before=ImproveLevel,@Existing=1 FROM dbo.RC627_GuildSkillImprove WITH(UPDLOCK,HOLDLOCK)
            WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID AND ImproveType=@ImproveType;
            SELECT @Cap=COUNT(*) FROM GameDefinition.dbo.RC_GetSkillInstanceList WHERE SkillID=@SkillID;
            IF @Before<@Cap AND @Before<32767
            BEGIN
                SET @RetImproveLevel=@Before+@ImproveLevel;
                SET @RetGuildPoint=@Balance-@GuildPoint;
                UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=@RetGuildPoint WHERE GuildIDX=@GuildIDX;
                IF @@ROWCOUNT<>1 THROW 50677,'Ambiguous guild wallet.',1;
                IF @Existing=0
                    INSERT dbo.RC627_GuildSkillImprove(GuildIDX,SkillID,ImproveType,ImproveLevel)
                    VALUES(@GuildIDX,@SkillID,@ImproveType,@RetImproveLevel);
                ELSE
                    UPDATE dbo.RC627_GuildSkillImprove SET ImproveLevel=@RetImproveLevel
                    WHERE GuildIDX=@GuildIDX AND SkillID=@SkillID AND ImproveType=@ImproveType;
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ImproveGuildSkill;
        THROW;
    END CATCH;
END;
