IF OBJECT_ID(N'dbo.RC627_CharacterTrack',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_CharacterTrack (
        CharacterID int NOT NULL,
        TrackID int NOT NULL,
        Duration int NOT NULL,
        MaxSpeed int NOT NULL,
        AvgSpeed int NOT NULL,
        PRIMARY KEY (CharacterID,TrackID)
    );
END;
GO
CREATE PROCEDURE dbo.SetCharacterTrack
    @CharacterID int,
    @TrackID int,
    @Duration int,
    @MaxSpeed int,
    @AvgSpeed int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @Duration<0 OR @MaxSpeed<0 OR @AvgSpeed<0 RETURN;
    MERGE dbo.RC627_CharacterTrack WITH(HOLDLOCK) AS Track
    USING (VALUES(@CharacterID,@TrackID)) AS Receiver(CharacterID,TrackID)
        ON Track.CharacterID=Receiver.CharacterID AND Track.TrackID=Receiver.TrackID
    WHEN MATCHED THEN UPDATE SET
        Duration=CASE WHEN @Duration>0 AND (Track.Duration=0 OR @Duration<Track.Duration) THEN @Duration ELSE Track.Duration END,
        MaxSpeed=CASE WHEN @MaxSpeed>Track.MaxSpeed THEN @MaxSpeed ELSE Track.MaxSpeed END,
        AvgSpeed=CASE WHEN @AvgSpeed>Track.AvgSpeed THEN @AvgSpeed ELSE Track.AvgSpeed END
    WHEN NOT MATCHED THEN INSERT (CharacterID,TrackID,Duration,MaxSpeed,AvgSpeed)
        VALUES (@CharacterID,@TrackID,@Duration,@MaxSpeed,@AvgSpeed);
    SET @Result=0;
END;
GO
ALTER PROCEDURE dbo.GetCharacterTrackInfo @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT TrackID,Duration,MaxSpeed,AvgSpeed FROM dbo.RC627_CharacterTrack
    WHERE CharacterID=@CharacterID ORDER BY TrackID;
END;
