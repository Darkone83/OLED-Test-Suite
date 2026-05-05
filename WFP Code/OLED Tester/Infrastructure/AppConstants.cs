namespace OLED_Tester.Infrastructure;

public static class AppConstants
{
    public const string AppName = "OLED Tester";

    public const string BleDeviceName = "OLED_Test";

    public const string NordicUartServiceUuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
    public const string NordicUartRxCharacteristicUuid = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
    public const string NordicUartTxCharacteristicUuid = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

    public const int DisplayRows = 4;
    public const int DisplayColumns = 20;

    public const string CommandTerminator = "\n";
}