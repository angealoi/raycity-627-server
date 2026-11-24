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
    IF @GiftState NOT IN(0,1,3)
        THROW 50673, 'The requested native gift state is invalid.',1;
    UPDATE dbo.RC627_StockGift
    SET GiftState=@GiftState
    WHERE GiftIDX=@GiftIDX AND GiftState IN(1,3);
    IF @@ROWCOUNT<>1
        THROW 50674, 'The requested stock gift is unavailable.',1;
END;
