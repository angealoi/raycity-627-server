-- Warehouse (storage) password kept across logins (written and installed 2026-11-25).
-- The 580 server holds the password in memory and compares what the client types against it (PqChangeStoragePwd,
-- GameServer 0x0059B400 -> SetWarehousePassword 0x005D9BA0, key = CharacterID). It loads it at character load through
-- the OUTPUT slot @WarehousePassword of GetCharacterInfo (GS 0x0052F0E0, contracts-gs-merged.csv idx 58 argument 7).
-- RC_CharacterInfo has no such column, so the value lives in RC627_WarehousePassword (one row per racer, no row = no
-- password). The value is kept as the server sends it because the server compares plain text; nvarchar(40) is the OUTPUT
-- length of the reader. SetWarehousePassword keeps its signature, rowset-less shape and return values (0 = executed,
-- 1 = no such racer); an empty password removes the row. Longer than 40 characters is stored cut to 40, what a later
-- login would read back anyway. The table is created by install-recovery-warehouse-password627.py.

-- @@DATABASE GameDB00
USE [GameDB00]
GO
ALTER PROCEDURE dbo.SetWarehousePassword @CharacterID int, @WarehousePassword nvarchar(200)
AS
BEGIN
    SET NOCOUNT ON;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID) RETURN 1;
    DECLARE @Value nvarchar(40) = LEFT(@WarehousePassword, 40);
    IF @Value IS NULL OR LEN(@Value) = 0
        DELETE dbo.RC627_WarehousePassword WHERE CharacterID = @CharacterID;
    ELSE
    BEGIN
        UPDATE dbo.RC627_WarehousePassword SET WarehousePassword = @Value, UpdatedAt = GETDATE() WHERE CharacterID = @CharacterID;
        IF @@ROWCOUNT = 0
            INSERT dbo.RC627_WarehousePassword (CharacterID, WarehousePassword, UpdatedAt) VALUES (@CharacterID, @Value, GETDATE());
    END;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.GetCharacterInfo
(
@CharacterID			int,
@AccountID				int output,
@CharacterName			nvarchar(40) output,
@LastUseCarIDX			int output,
@GarageIDX				int output,
@WarehousePassword		nvarchar(40) output,
@ResidentialDistrict	nvarchar(20) output,
@SelfIntroduce			nvarchar(500) output,
@PersonalHomeURL		nvarchar(100) output,
@CharacterLevel			smallint output,
@CharacterExp			int output,
@CharacterMoney			int output,
@CharacterMileage		bigint output,
@MaxSP					smallint output,
@MaxCombo				smallint output,
@CurrentRP				int output,
@AccumulatedRP			int output,
@RelaxGauge				int output,
@StartPos_TownCode		smallint output,
@StartPos_FieldCode		int output,
@StartPos_X				real output,
@StartPos_Y				real output,
@StartPos_Z				real output,
@AcquirePoint			smallint output,
@ImprovePoint			smallint output,
@LegendAcquirePoint		smallint output,
@FieldSoloRaceWin		int output,
@FieldSoloRaceLose		int output,
@FieldSoloRaceRetire	int output,
@FieldTeamRaceWin		int output,
@FieldTeamRaceLose		int output,
@SoloRaceWin			int output,
@SoloRaceLose			int output,
@SoloRaceRetire			int output,
@TeamRaceWin			int output,
@TeamRaceLose			int output,
@ItemSoloRaceWin		int output,
@ItemSoloRaceLose		int output,
@ItemSoloRaceRetire		int output,
@ItemTeamRaceWin		int output,
@ItemTeamRaceLose		int output,
@Result					tinyint output
)
AS
begin
	-- Declaration order, types and lengths are the server's (contracts-part1 58): AcquirePoint, ImprovePoint and
	-- LegendAcquirePoint come before the field race counters. The values assigned are the installed ones; the columns that
	-- now feed a smallint are clamped to its range so that a large value cannot fail the whole call. @Result stays 1
	-- when the racer does not exist (the server loads no character for a non-zero value; before it stayed NULL).
	set nocount on;
	set @Result = 1;
	select @AccountID = t.AccountID,
		   @CharacterName = t.CharacterName,
		   @LastUseCarIDX = t.LastUseCarIDX,
		   @GarageIDX = t.GarageIDX,
		   @WarehousePassword = COALESCE((SELECT W.WarehousePassword FROM dbo.RC627_WarehousePassword AS W WHERE W.CharacterID=t.CharacterID),N''),
		   @ResidentialDistrict = t.ResidentialDistrict,
		   @SelfIntroduce = t.SelfIntroduce,
		   @PersonalHomeURL = t.PersonalHomeURL,
		   @CharacterLevel = CONVERT(smallint, CASE WHEN t.CharacterLevel > 32767 THEN 32767 WHEN t.CharacterLevel < -32768 THEN -32768 ELSE t.CharacterLevel END),
		   @CharacterExp = t.CharacterExp,
		   @CharacterMoney = t.CharacterMoney,
		   @CharacterMileage = t.CharacterMileage,
		   @MaxSP = CONVERT(smallint, CASE WHEN t.MaxSP > 32767 THEN 32767 WHEN t.MaxSP < -32768 THEN -32768 ELSE t.MaxSP END),
		   @MaxCombo = CONVERT(smallint, CASE WHEN t.MaxCombo > 32767 THEN 32767 WHEN t.MaxCombo < -32768 THEN -32768 ELSE t.MaxCombo END),
		   @CurrentRP = t.CurrentRP,
		   @AccumulatedRP = t.AccumulatedRP,
		   @RelaxGauge = COALESCE((SELECT G.RelaxGauge FROM dbo.RC627_CharacterRelax AS G WHERE G.CharacterID=t.CharacterID),0),
		   @StartPos_TownCode = CONVERT(smallint, CASE WHEN t.StartPos_TownCode > 32767 THEN 32767 WHEN t.StartPos_TownCode < -32768 THEN -32768 ELSE t.StartPos_TownCode END),
		   @StartPos_FieldCode = t.StartPos_FieldCode,
		   @StartPos_X = t.StartPos_X,
		   @StartPos_Y = t.StartPos_Y,
		   @StartPos_Z = t.StartPos_Z,
		   @Result = 0
      from dbo.RC_CharacterInfo as t
     where t.CharacterID = @CharacterID;

	select
		   @FieldSoloRaceWin = t.FieldSoloRaceWin,
		   @FieldSoloRaceLose = t.FieldSoloRaceLose,
		   @FieldSoloRaceRetire = t.FieldSoloRaceRetire,
		   @FieldTeamRaceWin = t.FieldTeamRaceWin,
		   @FieldTeamRaceLose = t.FieldTeamRaceLose,
		   @AcquirePoint = CONVERT(smallint, CASE WHEN t.AcquirePoint > 32767 THEN 32767 WHEN t.AcquirePoint < -32768 THEN -32768 ELSE t.AcquirePoint END),
		   @ImprovePoint = CONVERT(smallint, CASE WHEN t.ImprovePoint > 32767 THEN 32767 WHEN t.ImprovePoint < -32768 THEN -32768 ELSE t.ImprovePoint END),
		   @LegendAcquirePoint = CONVERT(smallint, CASE WHEN t.LegendAcquirePoint > 32767 THEN 32767 WHEN t.LegendAcquirePoint < -32768 THEN -32768 ELSE t.LegendAcquirePoint END),
		   @SoloRaceWin = t.SoloRaceWin,
		   @SoloRaceLose = t.SoloRaceLose,
		   @SoloRaceRetire = t.SoloRaceRetire,
		   @TeamRaceWin = t.TeamRaceWin,
		   @TeamRaceLose = t.TeamRaceLose,
		   @ItemSoloRaceWin = t.ItemSoloRaceWin,
		   @ItemSoloRaceLose = t.ItemSoloRaceLose,
		   @ItemSoloRaceRetire = t.ItemSoloRaceRetire,
		   @ItemTeamRaceWin = t.ItemTeamRaceWin,
		   @ItemTeamRaceLose = t.ItemTeamRaceLose
			from dbo.RC_CharacterState as t
     where t.CharacterID = @CharacterID;
	return 0;
end;
GO
