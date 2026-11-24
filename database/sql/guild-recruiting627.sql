IF OBJECT_ID(N'dbo.RC627_GuildRecruitment',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_GuildRecruitment (
        GuildJoinPRIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        GuildIDX int NOT NULL,
        PRMessage nvarchar(100) NOT NULL,
        PostedAt smalldatetime NOT NULL,
        RemainMinutes tinyint NOT NULL
    );
    CREATE UNIQUE INDEX UX_RC627_GuildRecruitment_ActiveGuild
        ON dbo.RC627_GuildRecruitment(GuildIDX) WHERE RemainMinutes>0;
END;
GO
CREATE PROCEDURE dbo.GetGuildJoinPR
AS
BEGIN
    SET NOCOUNT ON;
    SELECT P.GuildJoinPRIDX,P.GuildIDX,CONVERT(nvarchar(50),ISNULL(G.GuildName,N'')) AS GuildName,
           ISNULL(G.GuildLevel,0) AS GuildLevel,ISNULL(G.CurGuildMember,0) AS CurGuildMember,
           P.PRMessage,P.RemainMinutes,P.PostedAt
    FROM dbo.RC627_GuildRecruitment AS P
    JOIN GameDB00.dbo.IDX_GuildInfo_Table AS G ON G.GuildIDX=P.GuildIDX
    WHERE P.RemainMinutes>0
    ORDER BY P.GuildJoinPRIDX;
END;
GO
CREATE PROCEDURE dbo.AddGuildJoinPR
    @GuildIDX int,@PRMessage nvarchar(100),@PRGP int,
    @GuildJoinPRIDX int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @GuildJoinPRIDX=0,@Result=2;
    IF @PRGP<>100 OR @PRMessage IS NULL OR LEN(@PRMessage)=0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AddGuildRecruitment;
    BEGIN TRY
        DECLARE @Balance int;
        SELECT @Balance=ISNULL(CurrentGP,0)
        FROM GameDB00.dbo.IDX_GuildInfo_Table WITH(UPDLOCK,HOLDLOCK)
        WHERE GuildIDX=@GuildIDX;

        IF EXISTS (SELECT 1 FROM dbo.RC627_GuildRecruitment WITH(UPDLOCK,HOLDLOCK)
                   WHERE GuildIDX=@GuildIDX AND RemainMinutes>0)
            SET @Result=1;
        ELSE IF @Balance>=@PRGP
        BEGIN
            UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=CurrentGP-@PRGP
            WHERE GuildIDX=@GuildIDX;
            IF @@ROWCOUNT<>1 THROW 50655, 'The recruitment guild identifier is ambiguous.',1;
            INSERT dbo.RC627_GuildRecruitment(GuildIDX,PRMessage,PostedAt,RemainMinutes)
            VALUES(@GuildIDX,@PRMessage,GETDATE(),180);
            SELECT @GuildJoinPRIDX=CONVERT(int,SCOPE_IDENTITY()),@Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AddGuildRecruitment;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetGuildJoinPR
    @GuildJoinPRIDX int,@GuildIDX int,@DecreaseTime tinyint,
    @Result tinyint OUTPUT,@RemainTime tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1,@RemainTime=0;
    DECLARE @Updated TABLE(RemainMinutes tinyint);
    UPDATE dbo.RC627_GuildRecruitment
       SET RemainMinutes=CASE WHEN RemainMinutes<@DecreaseTime THEN 0 ELSE RemainMinutes-@DecreaseTime END
    OUTPUT inserted.RemainMinutes INTO @Updated
    WHERE GuildJoinPRIDX=@GuildJoinPRIDX AND GuildIDX=@GuildIDX AND RemainMinutes>0;
    SELECT @RemainTime=RemainMinutes,@Result=0 FROM @Updated;
END;
