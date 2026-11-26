-- SetSkillUsingCancel: delete the row (580 GS 0x53CE80 erases the in-memory element before calling; @AffectRemainTick is informational).
-- Spec specs-20261125/round18-crash-and-buff-cancel.md 2.4.  Same body as active-skills627.sql.
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.SetSkillUsingCancel
    @CharacterID int,
    @SkillUsingIDX int,
    @AffectRemainTick int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=0;
    DELETE dbo.SkillUsingInfo
    WHERE CharacterID=@CharacterID AND SkillUsingIDX=@SkillUsingIDX;
END;
GO
