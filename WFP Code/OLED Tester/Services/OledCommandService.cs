using OLED_Tester.Infrastructure;
using OLED_Tester.Models;

namespace OLED_Tester.Services;

public sealed class OledCommandService
{
    public string BuildWriteCommand(DisplayTarget target, int row, int column, string text)
    {
        ValidateRow(row);
        ValidateColumn(column);

        string cleanText = SanitizeCommandText(text);
        return $"{target.ToFirmwareTarget()}:WRITE:{row},{column},{cleanText}";
    }

    public string BuildClearCommand(DisplayTarget target)
    {
        return $"{target.ToFirmwareTarget()}:CLEAR";
    }

    public string BuildStatusCommand()
    {
        return "*:INFO:STATUS";
    }

    public string BuildReadAllCommand(DisplayTarget target)
    {
        if (target == DisplayTarget.Both)
            throw new InvalidOperationException("READ:ALL requires Display 0 or Display 1. It cannot target both displays.");

        return $"{target.ToFirmwareTarget()}:READ:ALL";
    }

    public string BuildTestCommand(DisplayTarget target, TestPattern pattern, string parameter = "")
    {
        if (pattern == TestPattern.Clear)
            return BuildClearCommand(target);

        string patternName = pattern.ToFirmwareName();
        string cleanParameter = SanitizeCommandText(parameter);

        if (string.IsNullOrWhiteSpace(cleanParameter))
            return $"{target.ToFirmwareTarget()}:TEST:{patternName}";

        return $"{target.ToFirmwareTarget()}:TEST:{patternName}:{cleanParameter}";
    }

    public string BuildContrastCommand(DisplayTarget target, int level)
    {
        if (level < 0 || level > 255)
            throw new ArgumentOutOfRangeException(nameof(level), "Contrast must be 0-255.");

        return $"{target.ToFirmwareTarget()}:CONFIG:CONTRAST:{level}";
    }

    public string BuildRowMapCommand(DisplayTarget target, string rowMap)
    {
        string clean = rowMap.Trim().ToUpperInvariant();

        if (clean is not ("SEQ" or "STD" or "ALT"))
            throw new ArgumentException("Row map must be SEQ, STD, or ALT.", nameof(rowMap));

        return $"{target.ToFirmwareTarget()}:CONFIG:ROWMAP:{clean}";
    }

    public string BuildOffsetCommand(DisplayTarget target, int offset)
    {
        return $"{target.ToFirmwareTarget()}:CONFIG:OFFSET:{offset}";
    }

    public IEnumerable<string> BuildDisplayPageCommands(DisplayTarget target, DisplayPage page, bool clearFirst = true)
    {
        if (clearFirst)
            yield return BuildClearCommand(target);

        for (int row = 0; row < AppConstants.DisplayRows; row++)
            yield return BuildWriteCommand(target, row, 0, page[row]);
    }

    public string BuildDisplayCommand(DisplayTarget target, bool on)
    {
        return $"{target.ToFirmwareTarget()}:DISPLAY:{(on ? "ON" : "OFF")}";
    }

    public string BuildInvertCommand(DisplayTarget target, bool invert)
    {
        return $"{target.ToFirmwareTarget()}:CONFIG:INVERT:{(invert ? "ON" : "OFF")}";
    }

    public string BuildFillCommand(DisplayTarget target, string ch)
    {
        return BuildTestCommand(target, TestPattern.Fill, ch);
    }

    public string BuildScrollCommand(DisplayTarget target, string text)
    {
        return BuildTestCommand(target, TestPattern.Scroll, text);
    }

    public string BuildColOffsetCommand(DisplayTarget target, int offset)
    {
        return BuildOffsetCommand(target, offset);
    }

    public string AddTerminator(string command)
    {
        return command + AppConstants.CommandTerminator;
    }

    private static string SanitizeCommandText(string? text)
    {
        text ??= string.Empty;

        return text
            .Replace("\r", " ")
            .Replace("\n", " ")
            .Replace("\t", " ");
    }

    private static void ValidateRow(int row)
    {
        if (row < 0 || row >= AppConstants.DisplayRows)
            throw new ArgumentOutOfRangeException(nameof(row), $"Row must be 0-{AppConstants.DisplayRows - 1}.");
    }

    private static void ValidateColumn(int column)
    {
        if (column < 0 || column >= AppConstants.DisplayColumns)
            throw new ArgumentOutOfRangeException(nameof(column), $"Column must be 0-{AppConstants.DisplayColumns - 1}.");
    }
}