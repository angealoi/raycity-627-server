IF OBJECT_ID(N'dbo.RC627_CarFuelSkill',N'U') IS NULL
    CREATE TABLE dbo.RC627_CarFuelSkill (
        CharacterID int NOT NULL,
        CarIDX int NOT NULL,
        RedRPM int NOT NULL,
        MaxRPM int NOT NULL,
        Torque int NOT NULL,
        Buo int NOT NULL,
        Buji int NOT NULL,
        ClearMind int NOT NULL,
        MissionEXP int NOT NULL,
        RP int NOT NULL,
        Jewelry int NOT NULL,
        GLPrayer int NOT NULL,
        FueledAt datetime2(0) NOT NULL,
        CONSTRAINT PK_RC627_CarFuelSkill PRIMARY KEY(CharacterID,CarIDX)
    );
GO
CREATE PROCEDURE dbo.AddOilSkill @CharacterID int,@CarIDX int,@RedRPM int,@MaxRPM int,
    @Torque int,@Buo int,@Buji int,@ClearMind int,@MissionEXP int,@RP int,@Jewelry int,@GLPrayer int
AS
BEGIN
    SET NOCOUNT ON;
    IF NOT EXISTS(SELECT 1 FROM dbo.RC_CarInfo WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID) RETURN;
    MERGE dbo.RC627_CarFuelSkill WITH(HOLDLOCK) AS F
    USING(VALUES(@CharacterID,@CarIDX)) AS C(CharacterID,CarIDX)
    ON C.CharacterID=F.CharacterID AND C.CarIDX=F.CarIDX
    WHEN MATCHED THEN UPDATE SET RedRPM=@RedRPM,MaxRPM=@MaxRPM,Torque=@Torque,Buo=@Buo,Buji=@Buji,
        ClearMind=@ClearMind,MissionEXP=@MissionEXP,RP=@RP,Jewelry=@Jewelry,GLPrayer=@GLPrayer,FueledAt=SYSDATETIME()
    WHEN NOT MATCHED THEN INSERT(
        CharacterID,CarIDX,RedRPM,MaxRPM,Torque,Buo,Buji,ClearMind,MissionEXP,RP,Jewelry,GLPrayer,FueledAt
    ) VALUES(@CharacterID,@CarIDX,@RedRPM,@MaxRPM,@Torque,@Buo,@Buji,@ClearMind,@MissionEXP,@RP,@Jewelry,@GLPrayer,SYSDATETIME());
END;
