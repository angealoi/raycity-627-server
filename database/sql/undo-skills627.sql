IF OBJECT_ID(N'dbo.RC627_RefundSkill',N'P') IS NULL
EXEC(N'
CREATE PROCEDURE dbo.RC627_RefundSkill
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
        SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        SELECT @Acquire=AcquirePoint,@Legend=LegendAcquirePoint,@Improve=ImprovePoint
        FROM dbo.RC_CharacterState WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @Mode=3
            SELECT @Level=SkillLeve FROM dbo.GetSkillImprove WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@CharacterID AND SkillID=@SkillID AND SkillType=@ImproveType;
        SET @Acquire=@Acquire+@AcquirePoint;
        SET @Legend=@Legend+@LegendAcquirePoint;
        SET @Improve=@Improve+@ImprovePoint;
        IF @Garage IS NOT NULL AND @Acquire BETWEEN 0 AND 32767 AND @Legend BETWEEN 0 AND 32767
           AND @Improve BETWEEN 0 AND 32767 AND (
            (@Mode=0 AND EXISTS(SELECT 1 FROM dbo.RC_GetSkillListOwner WHERE CharacterID=@CharacterID AND unknow1>0))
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
                    IF @@ROWCOUNT<>1 THROW 50675,''The skill improvement slot is ambiguous.'',1;
                    SET @RetSkillLevel=@Level-1;
                END
                ELSE
                BEGIN
                    DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=@CharacterID AND (@Mode=0 OR SkillID=@SkillID);
                    IF @IncludeImprove=1
                        DELETE dbo.GetSkillImprove WHERE CharacterID=@CharacterID AND (@Mode=0 OR SkillID=@SkillID);
                END;
                UPDATE dbo.RC_CharacterState
                SET AcquirePoint=@Acquire,LegendAcquirePoint=@Legend,ImprovePoint=@Improve
                WHERE CharacterID=@CharacterID;
                IF @@ROWCOUNT<>1 THROW 50676,''The racer skill point storage is ambiguous.'',1;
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
');
GO
CREATE PROCEDURE dbo.UndoAllSkill @CharacterID int,@CarInventoryItemIDX bigint,@SkillType tinyint,
    @AcquirePoint smallint,@LegendAcquirePoint smallint,@ImprovePoint smallint,@SourceItemIDX bigint,
    @SourceItemID int,@Result tinyint OUTPUT,@RetAcquirePoint smallint OUTPUT,
    @RetLegendAcquirePoint smallint OUTPUT,@RetImprovePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Level smallint;
    SELECT @Result=1,@RetAcquirePoint=0,@RetLegendAcquirePoint=0,@RetImprovePoint=0;
    IF @SkillType<>2 OR @SourceItemIDX<=0 OR @SourceItemID<=0 RETURN;
    EXEC dbo.RC627_RefundSkill @CharacterID,@CarInventoryItemIDX,0,0,0,1,
        @AcquirePoint,@LegendAcquirePoint,@ImprovePoint,@SourceItemIDX,@SourceItemID,
        @Result OUTPUT,@Level OUTPUT,@RetAcquirePoint OUTPUT,@RetLegendAcquirePoint OUTPUT,@RetImprovePoint OUTPUT;
END;
GO
ALTER PROCEDURE dbo.UndoSkill @CharacterID int,@CarInventoryItemIDX bigint,@SkillId smallint,
    @AcquirePoint smallint,@ImprovePoint smallint,@IncludeSkillImprove tinyint,@Result tinyint OUTPUT,
    @RetSkillLevel smallint OUTPUT,@RetAcquirePoint smallint OUTPUT,@RetImprovePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Legend smallint;
    SELECT @Result=1,@RetSkillLevel=0,@RetAcquirePoint=0,@RetImprovePoint=0;
    IF @SkillId<=0 OR @SkillId BETWEEN 700 AND 799 RETURN;
    EXEC dbo.RC627_RefundSkill @CharacterID,@CarInventoryItemIDX,1,@SkillId,0,@IncludeSkillImprove,
        @AcquirePoint,0,@ImprovePoint,0,0,@Result OUTPUT,@RetSkillLevel OUTPUT,@RetAcquirePoint OUTPUT,
        @Legend OUTPUT,@RetImprovePoint OUTPUT;
END;
GO
CREATE PROCEDURE dbo.UndoLegendSkill @CharacterID int,@CarInventoryItemIDX bigint,@SkillId smallint,
    @LegendAcquirePoint smallint,@ImprovePoint smallint,@IncludeSkillImprove tinyint,@Result tinyint OUTPUT,
    @RetSkillLevel smallint OUTPUT,@RetLegendAcquirePoint smallint OUTPUT,@RetImprovePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Acquire smallint;
    SELECT @Result=1,@RetSkillLevel=0,@RetLegendAcquirePoint=0,@RetImprovePoint=0;
    IF @SkillId NOT BETWEEN 700 AND 799 RETURN;
    EXEC dbo.RC627_RefundSkill @CharacterID,@CarInventoryItemIDX,2,@SkillId,0,@IncludeSkillImprove,
        0,@LegendAcquirePoint,@ImprovePoint,0,0,@Result OUTPUT,@RetSkillLevel OUTPUT,@Acquire OUTPUT,
        @RetLegendAcquirePoint OUTPUT,@RetImprovePoint OUTPUT;
END;
GO
CREATE PROCEDURE dbo.UndoSkillImprove @CharacterID int,@CarInventoryItemIDX bigint,@SkillId smallint,
    @ImproveType tinyint,@ImprovePoint smallint,@Result tinyint OUTPUT,@RetImproveLevel smallint OUTPUT,
    @RetImprovePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Acquire smallint,@Legend smallint;
    EXEC dbo.RC627_RefundSkill @CharacterID,@CarInventoryItemIDX,3,@SkillId,@ImproveType,0,
        0,0,@ImprovePoint,0,0,@Result OUTPUT,@RetImproveLevel OUTPUT,@Acquire OUTPUT,@Legend OUTPUT,@RetImprovePoint OUTPUT;
END;
