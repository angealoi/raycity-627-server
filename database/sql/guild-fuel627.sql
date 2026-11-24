IF COL_LENGTH(N'GameDB00.dbo.GuildOilSkill',N'GuildIDX') IS NULL
BEGIN
    IF EXISTS(SELECT 1 FROM GameDB00.dbo.GuildOilSkill)
        THROW 50671, 'Legacy guild fuel rows have no independently identified guild key.',1;
    ALTER TABLE GameDB00.dbo.GuildOilSkill ADD GuildIDX int NULL;
END;
GO
IF NOT EXISTS(
    SELECT 1 FROM GameDB00.sys.indexes
    WHERE object_id=OBJECT_ID(N'GameDB00.dbo.GuildOilSkill') AND name=N'UX_RC627_GuildOilSkill_Guild'
)
    CREATE UNIQUE INDEX UX_RC627_GuildOilSkill_Guild ON GameDB00.dbo.GuildOilSkill(GuildIDX) WHERE GuildIDX IS NOT NULL;
GO
ALTER PROCEDURE dbo.GetGuildOilSkill @GuildIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Smallint1 AS OilPrice,Smallint2 AS OilSetPrice,int3 AS FuelTax,
           int4 AS RedRPM,int5 AS MaxRPM,int6 AS Torque,int7 AS Buo,int8 AS Buji,
           int9 AS ClearMind,int10 AS MissionEXP,int11 AS RP,int12 AS Jewelry,int13 AS GLPrayer,
           smalldatetime14 AS ExpiresAt,Tinyint15 AS UpdateSource,smalldatetime16 AS CreatedAt,smalldatetime17 AS UpdatedAt
    FROM GameDB00.dbo.GuildOilSkill WHERE GuildIDX=@GuildIDX;
END;
GO
CREATE PROCEDURE dbo.AddGuildOilSkill @GuildIDX int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF NOT EXISTS(SELECT 1 FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=@GuildIDX) RETURN;
    INSERT GameDB00.dbo.GuildOilSkill(
        GuildIDX,Smallint1,Smallint2,int3,int4,int5,int6,int7,int8,int9,int10,int11,int12,int13,
        smalldatetime14,Tinyint15,smalldatetime16,smalldatetime17
    )
    SELECT @GuildIDX,0,0,0,0,0,0,0,0,0,0,0,0,0,'19000101',0,GETDATE(),GETDATE()
    WHERE NOT EXISTS(
        SELECT 1 FROM GameDB00.dbo.GuildOilSkill WITH(UPDLOCK,HOLDLOCK) WHERE GuildIDX=@GuildIDX
    );
    SET @Result=0;
END;
GO
CREATE PROCEDURE dbo.SetGuildOilSkill @GuildIDX int,@OilPrice smallint,
    @RedRPM int,@MaxRPM int,@Torque int,@Buo int,@Buji int,@ClearMind int,
    @MissionEXP int,@RP int,@Jewelry int,@GLPrayer int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    EXEC dbo.AddGuildOilSkill @GuildIDX,@Result OUTPUT;
    IF @Result<>0 RETURN;
    UPDATE GameDB00.dbo.GuildOilSkill
    SET Smallint1=@OilPrice,int4=@RedRPM,int5=@MaxRPM,int6=@Torque,int7=@Buo,int8=@Buji,
        int9=@ClearMind,int10=@MissionEXP,int11=@RP,int12=@Jewelry,int13=@GLPrayer,smalldatetime17=GETDATE()
    WHERE GuildIDX=@GuildIDX AND @OilPrice>=0
      AND @RedRPM BETWEEN 0 AND 65535 AND @MaxRPM BETWEEN 0 AND 65535 AND @Torque BETWEEN 0 AND 65535
      AND @Buo BETWEEN 0 AND 65535 AND @Buji BETWEEN 0 AND 65535 AND @ClearMind BETWEEN 0 AND 65535
      AND @MissionEXP BETWEEN 0 AND 65535 AND @RP BETWEEN 0 AND 65535
      AND @Jewelry BETWEEN 0 AND 65535 AND @GLPrayer BETWEEN 0 AND 65535;
    SET @Result=CASE WHEN @@ROWCOUNT=1 THEN 0 ELSE 1 END;
END;
GO
CREATE PROCEDURE dbo.SetGuildOilSkillExpireDate @GuildIDX int,@UpdateSource tinyint,
    @ExprieDate smalldatetime,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @ExprieDate IS NULL OR @UpdateSource IS NULL RETURN;
    EXEC dbo.AddGuildOilSkill @GuildIDX,@Result OUTPUT;
    IF @Result<>0 RETURN;
    UPDATE GameDB00.dbo.GuildOilSkill
    SET smalldatetime14=@ExprieDate,Tinyint15=@UpdateSource,smalldatetime17=GETDATE()
    WHERE GuildIDX=@GuildIDX;
    SET @Result=CASE WHEN @@ROWCOUNT=1 THEN 0 ELSE 1 END;
END;
GO
CREATE PROCEDURE dbo.SetGuildOilPrice @GuildIDX int,@OilSetPrice int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @OilSetPrice IS NULL OR @OilSetPrice NOT BETWEEN 0 AND 32767 RETURN;
    EXEC dbo.AddGuildOilSkill @GuildIDX,@Result OUTPUT;
    IF @Result<>0 RETURN;
    UPDATE GameDB00.dbo.GuildOilSkill SET Smallint2=CONVERT(smallint,@OilSetPrice),smalldatetime17=GETDATE()
    WHERE GuildIDX=@GuildIDX;
    SET @Result=CASE WHEN @@ROWCOUNT=1 THEN 0 ELSE 1 END;
END;
GO
CREATE PROCEDURE dbo.SetGuildOilTax @GuildIDX int,@OilTax int,@UpdateSource tinyint,
    @RefOilTax int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RefOilTax=0,@Result=1;
    IF @OilTax IS NULL OR @UpdateSource NOT IN(151,152)
        OR (@UpdateSource=151 AND @OilTax>0) OR (@UpdateSource=152 AND @OilTax<0) RETURN;
    EXEC dbo.AddGuildOilSkill @GuildIDX,@Result OUTPUT;
    IF @Result<>0 RETURN;
    SET @Result=1;
    DECLARE @Updated TABLE(CollectedTax int);
    UPDATE GameDB00.dbo.GuildOilSkill
    SET int3=int3-@OilTax,smalldatetime17=GETDATE()
    OUTPUT inserted.int3 INTO @Updated
    WHERE GuildIDX=@GuildIDX AND CONVERT(bigint,int3)-@OilTax BETWEEN 0 AND 2147483647;
    SELECT @RefOilTax=CollectedTax,@Result=0 FROM @Updated;
END;
