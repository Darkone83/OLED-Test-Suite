using Windows.Devices.Bluetooth;

namespace OLED_Tester.Models;

public sealed class BleDeviceInfo
{
    public BleDeviceInfo(
        string name,
        ulong bluetoothAddress,
        BluetoothAddressType addressType,
        short rssi)
    {
        Name = string.IsNullOrWhiteSpace(name) ? "Unknown BLE Device" : name;
        BluetoothAddress = bluetoothAddress;
        AddressType = addressType;
        Rssi = rssi;
    }

    public string Name { get; }

    public ulong BluetoothAddress { get; }

    public BluetoothAddressType AddressType { get; }

    public short Rssi { get; }

    public string AddressText => FormatBluetoothAddress(BluetoothAddress);

    public override string ToString()
    {
        return $"{Name} [{AddressText}] RSSI={Rssi}";
    }

    private static string FormatBluetoothAddress(ulong address)
    {
        string hex = address.ToString("X12");

        return string.Join(":",
            hex[..2],
            hex.Substring(2, 2),
            hex.Substring(4, 2),
            hex.Substring(6, 2),
            hex.Substring(8, 2),
            hex.Substring(10, 2));
    }
}