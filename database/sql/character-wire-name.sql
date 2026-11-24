CREATE OR ALTER FUNCTION dbo.RC627_TrimWireName (@Value nvarchar(50)) RETURNS nvarchar(50)
AS
BEGIN
    WHILE UNICODE(RIGHT(@Value COLLATE Latin1_General_100_BIN2, 1)) = 0
        SET @Value = LEFT(@Value COLLATE Latin1_General_100_BIN2, DATALENGTH(@Value) / 2 - 1);
    RETURN @Value;
END;
