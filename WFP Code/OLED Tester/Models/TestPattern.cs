namespace OLED_Tester.Models;

public enum TestPattern
{
    Fill,
    Checker,
    Charset,
    Scroll,
    Contrast,
    RowTest,
    Align,
    Cursor,
    Pixels,
    Numbers,
    Alphabet,
    Clear
}

public static class TestPatternExtensions
{
    public static string ToFirmwareName(this TestPattern pattern)
    {
        return pattern switch
        {
            TestPattern.Fill => "FILL",
            TestPattern.Checker => "CHECKER",
            TestPattern.Charset => "CHARSET",
            TestPattern.Scroll => "SCROLL",
            TestPattern.Contrast => "CONTRAST",
            TestPattern.RowTest => "ROWTEST",
            TestPattern.Align => "ALIGN",
            TestPattern.Cursor => "CURSOR",
            TestPattern.Pixels => "PIXELS",
            TestPattern.Numbers => "NUMBERS",
            TestPattern.Alphabet => "ALPHABET",
            TestPattern.Clear => "CLEAR",
            _ => "UNKNOWN"
        };
    }
}
