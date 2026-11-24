IF OBJECT_ID(N'dbo.RC627_SkillUsingSequence',N'SO') IS NULL
BEGIN
    DECLARE @NextID int;
    SELECT @NextID=ISNULL(MAX(SkillUsingIDX),0)+1 FROM dbo.SkillUsingInfo WITH(UPDLOCK,HOLDLOCK);
    DECLARE @CreateSequence nvarchar(200)=N'CREATE SEQUENCE dbo.RC627_SkillUsingSequence AS int START WITH '
        +CONVERT(nvarchar(12),@NextID)+N' INCREMENT BY 1';
    EXEC(@CreateSequence);
END;
GO
ALTER PROCEDURE dbo.AddSkillUsing
    @CharacterID int,
    @SkillID int,
    @SpentSP int,
    @WaitTime int,
    @AffectTime int,
    @Param0 real,
    @Param1 real,
    @Param2 real,
    @Param3 real,
    @WaitRemainTick int,
    @AffectRemainTick int,
    @SkillUsingIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION NewSkillUsing;
    BEGIN TRY
        IF NOT EXISTS (
            SELECT 1 FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID
        ) THROW 50630, 'The character for the active skill does not exist.', 1;
        SET @SkillUsingIDX=NEXT VALUE FOR dbo.RC627_SkillUsingSequence;
        DELETE dbo.SkillUsingInfo WHERE CharacterID=@CharacterID AND SkillID=@SkillID;
        INSERT dbo.SkillUsingInfo (
            CharacterID,SkillID,SkillUsingIDX,SpentSP,WaitTime,AffectTime,Param0,Param1,Param2,Param3,
            WaitRemainTick,AffectRemainTick
        ) VALUES (
            @CharacterID,@SkillID,@SkillUsingIDX,@SpentSP,@WaitTime,@AffectTime,@Param0,@Param1,@Param2,@Param3,
            @WaitRemainTick,@AffectRemainTick
        );
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NewSkillUsing;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.AddSkillUsingWithItem
    @CharacterID int,
    @CarInventoryItemIDX bigint,
    @SkillID int,
    @SpentSP int,
    @WaitTime int,
    @AffectTime int,
    @Param0 real,
    @Param1 real,
    @Param2 real,
    @Param3 real,
    @WaitRemainTick int,
    @AffectRemainTick int,
    @Result tinyint OUTPUT,
    @SkillUsingIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    SET @SkillUsingIDX=0;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ItemSkillUsing;
    BEGIN TRY
        -- Serialize activation and inventory consumption in the same order as BuyItem.
        IF NOT EXISTS (
            SELECT 1 FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID
        ) THROW 50630, 'The character for the active skill does not exist.', 1;
        DELETE dbo.RC_GetInventoryItem
        WHERE CharacterID=@CharacterID AND InventoryItemIDX=@CarInventoryItemIDX;
        IF @@ROWCOUNT<>1
        BEGIN
            IF @OwnTransaction=1 ROLLBACK TRANSACTION;
            ELSE ROLLBACK TRANSACTION ItemSkillUsing;
            RETURN;
        END;
        EXEC dbo.AddSkillUsing @CharacterID,@SkillID,@SpentSP,@WaitTime,@AffectTime,@Param0,@Param1,@Param2,@Param3,
            @WaitRemainTick,@AffectRemainTick,@SkillUsingIDX OUTPUT;
        SET @Result=0;
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ItemSkillUsing;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.SetSkillUsingRemainTick
    @CharacterID int,
    @SkillUsingIDX int,
    @UsedTick int,
    @WaitRemainTick int OUTPUT,
    @AffectRemainTick int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @WaitRemainTick=0;
    SET @AffectRemainTick=0;
    IF @UsedTick<0 THROW 50631, 'A negative elapsed skill tick is invalid.', 1;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AdvanceSkillUsing;
    BEGIN TRY
        UPDATE dbo.SkillUsingInfo SET
            @WaitRemainTick=WaitRemainTick=CASE WHEN WaitRemainTick>@UsedTick THEN WaitRemainTick-@UsedTick ELSE 0 END,
            @AffectRemainTick=AffectRemainTick=CASE WHEN AffectRemainTick>@UsedTick THEN AffectRemainTick-@UsedTick ELSE 0 END
        WHERE CharacterID=@CharacterID AND SkillUsingIDX=@SkillUsingIDX;
        DELETE dbo.SkillUsingInfo
        WHERE CharacterID=@CharacterID AND SkillUsingIDX=@SkillUsingIDX AND WaitRemainTick=0 AND AffectRemainTick=0;
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AdvanceSkillUsing;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.SetSkillUsingCancel
    @CharacterID int,
    @SkillUsingIDX int,
    @AffectRemainTick int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @AffectRemainTick<0 RETURN;
    UPDATE dbo.SkillUsingInfo
    SET AffectRemainTick=CASE WHEN AffectRemainTick>@AffectRemainTick THEN @AffectRemainTick ELSE AffectRemainTick END
    WHERE CharacterID=@CharacterID AND SkillUsingIDX=@SkillUsingIDX;
    IF @@ROWCOUNT=1 SET @Result=0;
END;
