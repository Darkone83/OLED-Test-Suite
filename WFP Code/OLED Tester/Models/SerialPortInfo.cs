namespace OLED_Tester.Models;

public sealed class SerialPortInfo
{
    public SerialPortInfo(string portName, string displayName, bool isLikelyEsp32)
    {
        PortName = portName;
        DisplayName = displayName;
        IsLikelyEsp32 = isLikelyEsp32;
    }

    public string PortName { get; }

    public string DisplayName { get; }

    public bool IsLikelyEsp32 { get; }

    public override string ToString()
    {
        return DisplayName;
    }
}