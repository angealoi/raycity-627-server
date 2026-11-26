-- Round 29 (2026-11-26): GetMailList column 11 and the list rule for fully claimed mails.  Installer: install-round29-mail-fix627.py (dry run by default).
-- Spec: specs-20261125/round29-defects.md section 2 (N3 mail).
--
--  GameDB00.dbo.GetMailList @CharacterID int   (580 contract: one result set, 11 columns int,int,nvarchar,nvarchar,nvarchar,smalldatetime,tinyint,tinyint,tinyint,int,tinyint; RETURN 0)
--    - column 11 was MoneyType (always 0).  In the 627 client it is MailInfo +44 ("keep in the list" flag): 0 makes the client delete the mail from its list
--      the moment any mail changes state (CL627 0x0082A2DF).  It is now the constant 1 (tinyint) for every row that is returned.
--      Columns 1..10 are unchanged (the live definition already matches the spec: AttachmentType / AttachmentMoney are computed from the *Claimed flags).
--    - ARBITRARY rule (spec 2.4): a mail that had an attachment and has all of it claimed is not returned.  The 627 client sets +44 to 0 when the attachment
--      is claimed and thereby removes the mail from its list (CL627 0x00532F9E); the rule makes a re-login show the same state.
--      Remove only the NOT(...) line to keep claimed mails in the list.
--    Not changed: SetMailState, SendMail, GetAttachmentItem(ID), MoveAttachItem2CarInventory, MoveAttachMoney2CharacterMoney, GetRecentIDX.
--    NOTE: a mail hidden by the rule cannot be deleted from the client any more (it is not listed); it stays in the table with its state.
--    The installer extracts the single SELECT of this procedure (between "SET NOCOUNT ON;" and "END;") for its read-only dry-run check: keep it one statement.
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.GetMailList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT MailIDX,FromCharacterID,SenderName,Subject,Content,ReceiveDate,MailType,MailState,
           CONVERT(tinyint,CASE WHEN AttachMoney>0 AND MoneyClaimed=0 THEN 1 ELSE 0 END
                         +CASE WHEN ItemID>0 AND ItemClaimed=0 THEN 2 ELSE 0 END) AS AttachmentType,
           CASE WHEN MoneyClaimed=0 THEN AttachMoney ELSE 0 END AS AttachmentMoney,
           CONVERT(tinyint,1) AS KeepFlag
    FROM dbo.RC627_Mail WHERE CharacterID=@CharacterID AND MailState IN(1,2)
      AND NOT ((ItemID>0 OR AttachMoney>0) AND (ItemID=0 OR ItemClaimed=1) AND (AttachMoney=0 OR MoneyClaimed=1))
    ORDER BY MailIDX DESC;
END;
GO
