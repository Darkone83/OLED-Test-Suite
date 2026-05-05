namespace OLED_Tester.Models;

public enum DisplayTarget
{
    Display0,
    Display1,
    Both
}

public static class DisplayTargetExtensions
{
    public static string ToFirmwareTarget(this DisplayTarget target)
    {
        return target switch
        {
            DisplayTarget.Display0 => "0",
            DisplayTarget.Display1 => "1",
            DisplayTarget.Both => "*",
            _ => "*"
        };
    }

    public static string ToFriendlyName(this DisplayTarget target)
    {
        return target switch
        {
            DisplayTarget.Display0 => "Display 0",
            DisplayTarget.Display1 => "Display 1",
            DisplayTarget.Both => "Both Displays",
            _ => "Both Displays"
        };
    }
}
