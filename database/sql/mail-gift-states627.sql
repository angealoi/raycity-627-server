CREATE PROCEDURE dbo.SetMailState @MailIDX int,@MailState tinyint,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @MailState NOT IN(0,1,2) RETURN;
    UPDATE dbo.RC627_Mail
    SET MailState=@MailState
    WHERE MailIDX=@MailIDX AND MailState IN(1,2)
      AND (@MailState<>0 OR ((ItemID=0 OR ItemClaimed=1) AND (AttachMoney=0 OR MoneyClaimed=1)));
    IF @@ROWCOUNT=1 SET @Result=0;
END;
GO
CREATE PROCEDURE dbo.SetGiftState @GiftIDX int,@GiftState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- Client values (627 sub_5339F1/sub_533B3B): 3 new, 2 seen in list (sent for a state-3 gift), 1 accepted, 0 hidden.
    -- Transition rules are arbitrary (no original body): a live gift (1,2,3) may move to 0, 1 or 3; 2 only upgrades 3 and
    -- never downgrades an accepted gift (state 1 stays, call succeeds). Hidden gifts (0) and unknown IDs raise 50674.
    IF @GiftState NOT IN(0,1,2,3)
        THROW 50673, 'The requested native gift state is invalid.',1;
    UPDATE dbo.RC627_StockGift
    SET GiftState=CASE WHEN @GiftState=2 AND GiftState=1 THEN 1 ELSE @GiftState END
    WHERE GiftIDX=@GiftIDX AND GiftState IN(1,2,3);
    IF @@ROWCOUNT<>1
        THROW 50674, 'The requested stock gift is unavailable.',1;
END;
