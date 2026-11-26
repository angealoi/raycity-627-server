-- Skill cancel ticket refund fix (2026-11-26; spec specs-20261125/round20-skill-remaining.md section 4, R1..R6).  Installer: install-skill-refund-fix627.py.
-- Re-runnable: the table is guarded, the procedure is CREATE OR ALTER.  The installer ALSO applies BuyAPSkill / BuyLegendAPSkill / SetSkillImprove
-- from skill-fix627.sql (they write the ledger; that file stays their only source) and refuses to run when the table text here and there differ.
--
-- Why: 12029 / 12028 gave back whatever GS computed.  GS 0x004A8850 / 0x004A8870 take 2^(n-1) with n = every non-legend car skill in the racer's
-- map, and the all-racer table puts the free skills 501..510 into n, so the refund (+256 / +511) exceeded what was ever paid.  The server also
-- compares the client's numbers with its own at request time (ForcedLogOut 302 / 362), so the REQUEST values cannot change; but after the DB call
-- GS stores the three OUTPUT values as the racer's points (GS 0x0053B820 AP / 0x0053BA40 improve / 0x0053B930 legend: session +164 / +166 / +168,
-- then PcUpdateSkillPoint).  The procedure therefore decides the real refund and returns the new balances.
--
-- RC627_RefundSkill: the @AcquirePoint / @LegendAcquirePoint / @ImprovePoint arguments are only checked to be >= 0 (the server's formula values are
-- ignored); the refund is the sum of the ledger rows of what is undone, and those rows are deleted with the undo.
--   Mode 0 (UndoAllSkill, ticket 12028)   every ledger row of the racer's car skills (GameDefinition SkillType 2) that the racer still owns personally
--   Mode 1 (UndoSkill)                    the ledger rows of that skill, improvements only when @IncludeImprove = 1
--   Mode 2 (UndoLegendSkill)              the same for a legend skill 700..799
--   Mode 3 (UndoSkillImprove)             the one ledger row of (skill, slot, the stage the slot is at now); the slot goes one stage down
-- No ledger row (a skill learned before this fix, or granted by hand) = refund 0 for it (ARBITRARY: conservative; no data to prove a payment).
-- Mode 0 and the improvement rows only touch car skills: the user skills 150..160 bought with money are NOT deleted any more (before, a full cancel
-- removed every personal skill row of the racer).  Mode 1 on a user skill (PqUndoUserSkill, GS 0x00654720) keeps working as before and refunds 0.
-- Values the old procedure returned for the same request are no longer reproduced: the outputs are balance + ledger sum, not balance + request.
USE [GameDB00]
GO
-- Ledger of the points a racer really spent on car skills.  Same guarded statements as skill-fix627.sql (the installer compares them).
-- ImproveType 255 = acquisition (Stage 1); 0..6 = improvement slot (Stage = the stage reached).  PointKind 0 AP, 1 legend AP, 2 improve points.
IF OBJECT_ID(N'dbo.RC627_SkillPointSpend', N'U') IS NULL
    CREATE TABLE dbo.RC627_SkillPointSpend(
        SpendIDX bigint IDENTITY(1,1) NOT NULL CONSTRAINT PK_RC627_SkillPointSpend PRIMARY KEY,
        CharacterID int NOT NULL,
        SkillID smallint NOT NULL,
        ImproveType tinyint NOT NULL,
        Stage smallint NOT NULL,
        PointKind tinyint NOT NULL,
        Amount int NOT NULL,
        SpentAt datetime2(0) NOT NULL CONSTRAINT DF_RC627_SkillPointSpend_SpentAt DEFAULT SYSDATETIME()
    );
GO
IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE object_id = OBJECT_ID(N'dbo.RC627_SkillPointSpend') AND name = N'IX_RC627_SkillPointSpend_Char')
    CREATE INDEX IX_RC627_SkillPointSpend_Char ON dbo.RC627_SkillPointSpend(CharacterID, SkillID, PointKind);
GO
CREATE OR ALTER PROCEDURE dbo.RC627_RefundSkill
    @CharacterID int,@CarInventoryItemIDX bigint,@Mode tinyint,@SkillID smallint,@ImproveType tinyint,
    @IncludeImprove bit,@AcquirePoint smallint,@LegendAcquirePoint smallint,@ImprovePoint smallint,
    @SourceItemIDX bigint,@SourceItemID int,@Result tinyint OUTPUT,@RetSkillLevel smallint OUTPUT,
    @RetAcquirePoint smallint OUTPUT,@RetLegendAcquirePoint smallint OUTPUT,@RetImprovePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1,@RetSkillLevel=0,@RetAcquirePoint=0,@RetLegendAcquirePoint=0,@RetImprovePoint=0;
    IF @Mode NOT IN(0,1,2,3) OR @AcquirePoint<0 OR @LegendAcquirePoint<0 OR @ImprovePoint<0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION RefundCarSkills;
    BEGIN TRY
        DECLARE @Acquire int,@Legend int,@Improve int,@Garage int,@Level smallint;
        DECLARE @Paid TABLE(SpendIDX bigint PRIMARY KEY,PointKind tinyint NOT NULL,Amount int NOT NULL);
        SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        SELECT @Acquire=AcquirePoint,@Legend=LegendAcquirePoint,@Improve=ImprovePoint
        FROM dbo.RC_CharacterState WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @Mode=3
            SELECT @Level=SkillLeve FROM dbo.GetSkillImprove WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@CharacterID AND SkillID=@SkillID AND SkillType=@ImproveType;

        -- What this undo pays back: the ledger rows it covers (nothing is deleted before the ticket is taken).
        IF @Mode=0
            INSERT @Paid(SpendIDX,PointKind,Amount)
            SELECT S.SpendIDX,S.PointKind,S.Amount FROM dbo.RC627_SkillPointSpend AS S WITH(UPDLOCK,HOLDLOCK)
             WHERE S.CharacterID=@CharacterID
               AND S.SkillID IN (SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2)
               AND EXISTS(SELECT 1 FROM dbo.RC_GetSkillListOwner AS O WHERE O.CharacterID=@CharacterID AND O.SkillID=S.SkillID AND O.unknow1>0);
        ELSE IF @Mode IN(1,2)
            INSERT @Paid(SpendIDX,PointKind,Amount)
            SELECT S.SpendIDX,S.PointKind,S.Amount FROM dbo.RC627_SkillPointSpend AS S WITH(UPDLOCK,HOLDLOCK)
             WHERE S.CharacterID=@CharacterID AND S.SkillID=@SkillID AND (@IncludeImprove=1 OR S.PointKind<>2);
        ELSE
            INSERT @Paid(SpendIDX,PointKind,Amount)
            SELECT TOP (1) S.SpendIDX,S.PointKind,S.Amount FROM dbo.RC627_SkillPointSpend AS S WITH(UPDLOCK,HOLDLOCK)
             WHERE S.CharacterID=@CharacterID AND S.SkillID=@SkillID AND S.PointKind=2 AND S.ImproveType=@ImproveType AND S.Stage=@Level
             ORDER BY S.SpendIDX DESC;
        SELECT @Acquire=@Acquire+ISNULL(SUM(CASE WHEN PointKind=0 THEN CONVERT(bigint,Amount) END),0),
               @Legend=@Legend+ISNULL(SUM(CASE WHEN PointKind=1 THEN CONVERT(bigint,Amount) END),0),
               @Improve=@Improve+ISNULL(SUM(CASE WHEN PointKind=2 THEN CONVERT(bigint,Amount) END),0)
          FROM @Paid;

        IF @Garage IS NOT NULL AND @Acquire BETWEEN 0 AND 32767 AND @Legend BETWEEN 0 AND 32767
           AND @Improve BETWEEN 0 AND 32767 AND (
            (@Mode=0 AND EXISTS(
                SELECT 1 FROM dbo.RC_GetSkillListOwner AS O
                WHERE O.CharacterID=@CharacterID AND O.unknow1>0
                  AND O.SkillID IN (SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2)
            ))
            OR (@Mode IN(1,2) AND EXISTS(
                SELECT 1 FROM dbo.RC_GetSkillListOwner WHERE CharacterID=@CharacterID AND SkillID=@SkillID AND unknow1>0
            ))
            OR (@Mode=3 AND @ImproveType BETWEEN 0 AND 6 AND @Level>1)
           )
        BEGIN
            DELETE I FROM dbo.RC_GetInventoryItem AS I
            WHERE I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Garage
              AND I.InventoryItemIDX=@CarInventoryItemIDX
              AND (@SourceItemIDX=0 OR I.ItemIDX=@SourceItemIDX)
              AND (@SourceItemID=0 OR I.ItemID=@SourceItemID)
              AND (I.ExpireDate IS NULL OR I.ExpireDate>GETDATE())
              AND EXISTS(SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id=I.ItemID AND Type=18);
            IF @@ROWCOUNT=1
            BEGIN
                IF @Mode=3
                BEGIN
                    UPDATE dbo.GetSkillImprove SET SkillLeve=SkillLeve-1
                    WHERE CharacterID=@CharacterID AND SkillID=@SkillID AND SkillType=@ImproveType;
                    IF @@ROWCOUNT<>1 THROW 50675,'The skill improvement slot is ambiguous.',1;
                    SET @RetSkillLevel=@Level-1;
                END
                ELSE IF @Mode=0
                BEGIN
                    -- Only the car skills: the user skills 150..160 (SkillType 1) were bought with money and stay.
                    DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=@CharacterID
                       AND SkillID IN (SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2);
                    DELETE dbo.GetSkillImprove WHERE CharacterID=@CharacterID
                       AND SkillID IN (SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2);
                END
                ELSE
                BEGIN
                    DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=@CharacterID AND SkillID=@SkillID;
                    IF @IncludeImprove=1
                        DELETE dbo.GetSkillImprove WHERE CharacterID=@CharacterID AND SkillID=@SkillID;
                END;
                DELETE S FROM dbo.RC627_SkillPointSpend AS S JOIN @Paid AS P ON P.SpendIDX=S.SpendIDX;
                UPDATE dbo.RC_CharacterState
                SET AcquirePoint=@Acquire,LegendAcquirePoint=@Legend,ImprovePoint=@Improve
                WHERE CharacterID=@CharacterID;
                IF @@ROWCOUNT<>1 THROW 50676,'The racer skill point storage is ambiguous.',1;
                SELECT @Result=0,@RetAcquirePoint=@Acquire,@RetLegendAcquirePoint=@Legend,@RetImprovePoint=@Improve;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION RefundCarSkills;
        THROW;
    END CATCH;
END;
GO
