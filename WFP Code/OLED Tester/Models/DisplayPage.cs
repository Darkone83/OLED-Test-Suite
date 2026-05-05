namespace OLED_Tester.Models;

public sealed class DisplayPage
{
    public DisplayPage(string row0, string row1, string row2, string row3)
    {
        Row0 = Fit(row0);
        Row1 = Fit(row1);
        Row2 = Fit(row2);
        Row3 = Fit(row3);

        Rows = new[]
        {
            Row0,
            Row1,
            Row2,
            Row3
        };

        Lines = Rows;
    }

    public string Row0 { get; }

    public string Row1 { get; }

    public string Row2 { get; }

    public string Row3 { get; }

    public IReadOnlyList<string> Rows { get; }

    public IReadOnlyList<string> Lines { get; }

    public string this[int index] => Rows[index];

    private static string Fit(string? value)
    {
        value ??= string.Empty;

        if (value.Length > 20)
            return value[..20];

        return value;
    }
}