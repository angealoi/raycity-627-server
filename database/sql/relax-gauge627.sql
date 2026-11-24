IF OBJECT_ID(N'dbo.RC627_CharacterRelax',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_CharacterRelax (
        CharacterID int NOT NULL PRIMARY KEY,
        RelaxGauge int NOT NULL CHECK(RelaxGauge>=0)
    );
END;
GO
CREATE PROCEDURE dbo.SetRelaxGauge
    @CharacterID int,
    @RelaxAmount int,
    @MaxRelaxGauge int,
    @RetRelaxGauge int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @RetRelaxGauge=0;
    IF @MaxRelaxGauge<0 RETURN;
    DECLARE @Gauge TABLE(RelaxGauge int);
    MERGE dbo.RC627_CharacterRelax WITH(HOLDLOCK) AS G
    USING(VALUES(@CharacterID)) AS C(CharacterID) ON G.CharacterID=C.CharacterID
    WHEN MATCHED THEN UPDATE SET RelaxGauge=CASE
        WHEN CONVERT(bigint,G.RelaxGauge)+@RelaxAmount<=0 THEN 0
        WHEN CONVERT(bigint,G.RelaxGauge)+@RelaxAmount>=@MaxRelaxGauge THEN @MaxRelaxGauge
        ELSE G.RelaxGauge+@RelaxAmount END
    WHEN NOT MATCHED THEN INSERT(CharacterID,RelaxGauge) VALUES(C.CharacterID,
        CASE WHEN @RelaxAmount<=0 THEN 0 WHEN @RelaxAmount>=@MaxRelaxGauge THEN @MaxRelaxGauge ELSE @RelaxAmount END)
    OUTPUT inserted.RelaxGauge INTO @Gauge;
    SELECT @RetRelaxGauge=RelaxGauge FROM @Gauge;
END;
