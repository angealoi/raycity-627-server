IF OBJECT_ID(N'dbo.RC627_ZoneTournamentApply',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_ZoneTournamentApply (
        ScheduleIDX int NOT NULL,
        GuildIDX int NOT NULL,
        GPAmount int NOT NULL CHECK(GPAmount>0),
        ApplyState tinyint NOT NULL,
        AppliedAt datetime2(0) NOT NULL,
        PRIMARY KEY(ScheduleIDX,GuildIDX)
    );
    CREATE INDEX IX_RC627_ZoneTournamentApply_Guild
        ON dbo.RC627_ZoneTournamentApply(GuildIDX,ApplyState,ScheduleIDX);
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentApply
    @GuildIDX int,@ZoneTournamentScheduleIDX int,@GPAmount int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @GPAmount NOT BETWEEN 1 AND 10000 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ApplyZoneTournament;
    BEGIN TRY
        DECLARE @State tinyint;
        SELECT @State=ApplyState FROM dbo.RC627_ZoneTournamentApply WITH(UPDLOCK,HOLDLOCK)
        WHERE ScheduleIDX=@ZoneTournamentScheduleIDX AND GuildIDX=@GuildIDX;
        IF @State IS NOT NULL AND @State<>0
            SET @Result=2;
        ELSE IF EXISTS (SELECT 1 FROM dbo.ZoneTournamentSchedule WHERE Int1=@ZoneTournamentScheduleIDX)
        BEGIN
            UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=CurrentGP-@GPAmount
            WHERE GuildIDX=@GuildIDX AND CurrentGP>=@GPAmount;
            DECLARE @Debited int=@@ROWCOUNT;
            IF @Debited>1 THROW 50660,'The guild identifier is ambiguous.',1;
            IF @Debited=1
            BEGIN
                IF @State=0
                    UPDATE dbo.RC627_ZoneTournamentApply SET GPAmount=@GPAmount,ApplyState=1,AppliedAt=SYSDATETIME()
                    WHERE ScheduleIDX=@ZoneTournamentScheduleIDX AND GuildIDX=@GuildIDX;
                ELSE
                    INSERT dbo.RC627_ZoneTournamentApply(ScheduleIDX,GuildIDX,GPAmount,ApplyState,AppliedAt)
                    VALUES(@ZoneTournamentScheduleIDX,@GuildIDX,@GPAmount,1,SYSDATETIME());
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ApplyZoneTournament;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.GetZoneTournamentApplyList @ZoneTournamentScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT GuildIDX,GPAmount FROM dbo.RC627_ZoneTournamentApply
    WHERE ScheduleIDX=@ZoneTournamentScheduleIDX AND ApplyState=1
    ORDER BY GPAmount DESC,AppliedAt,GuildIDX;
END;
GO
CREATE PROCEDURE dbo.GetZoneTournamentApplyGuild @GuildIDX int,@ZoneTournamentApplyState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    SELECT ScheduleIDX,GPAmount FROM dbo.RC627_ZoneTournamentApply
    WHERE GuildIDX=@GuildIDX AND ApplyState=@ZoneTournamentApplyState ORDER BY ScheduleIDX;
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentApplyConfirm @GuildIDX int,@ZoneTournamentScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC627_ZoneTournamentApply SET ApplyState=2
    WHERE ScheduleIDX=@ZoneTournamentScheduleIDX AND GuildIDX=@GuildIDX AND ApplyState=1;
END;
GO
CREATE PROCEDURE dbo.SetZoneTournamentApplyDropout @GuildIDX int,@ZoneTournamentScheduleIDX int
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION LeaveZoneTournament;
    BEGIN TRY
        DECLARE @Released TABLE (Amount int);
        UPDATE dbo.RC627_ZoneTournamentApply SET ApplyState=0
        OUTPUT deleted.GPAmount INTO @Released
        WHERE ScheduleIDX=@ZoneTournamentScheduleIDX AND GuildIDX=@GuildIDX AND ApplyState=1;
        DECLARE @Refund int;
        SELECT @Refund=Amount FROM @Released;
        IF @Refund IS NOT NULL
        BEGIN
            UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=CurrentGP+@Refund
            WHERE GuildIDX=@GuildIDX AND CurrentGP<=2147483647-@Refund;
            IF @@ROWCOUNT<>1 THROW 50659,'The tournament application refund could not be stored.',1;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION LeaveZoneTournament;
        THROW;
    END CATCH;
END;
