using System.IO.Ports;
using System.Management;
using System.Text;
using System.Text.RegularExpressions;
using OLED_Tester.Models;

namespace OLED_Tester.Services;

public sealed class SerialMonitorService : IDisposable
{
    private readonly object _lock = new();

    private SerialPort? _serialPort;
    private bool _disposed;

    public event EventHandler<string>? DataReceived;
    public event EventHandler<string>? LogMessage;
    public event EventHandler<bool>? ConnectionChanged;

    public bool IsConnected
    {
        get
        {
            lock (_lock)
            {
                return _serialPort?.IsOpen == true;
            }
        }
    }

    public static IReadOnlyList<SerialPortInfo> GetAvailablePortInfos()
    {
        string[] portNames = SerialPort.GetPortNames()
            .OrderBy(port => port, StringComparer.OrdinalIgnoreCase)
            .ToArray();

        Dictionary<string, string> friendlyNames = GetFriendlyPortNames();

        List<SerialPortInfo> results = new();

        foreach (string portName in portNames)
        {
            friendlyNames.TryGetValue(portName, out string? friendlyName);

            string label = string.IsNullOrWhiteSpace(friendlyName)
                ? portName
                : $"{portName} - {friendlyName}";

            bool likelyEsp32 = IsLikelyEsp32Port(portName, friendlyName ?? "");

            results.Add(new SerialPortInfo(portName, label, likelyEsp32));
        }

        return results;
    }

    public static SerialPortInfo? AutoDetectEsp32Port()
    {
        IReadOnlyList<SerialPortInfo> ports = GetAvailablePortInfos();

        SerialPortInfo? likely = ports.FirstOrDefault(port => port.IsLikelyEsp32);

        if (likely is not null)
            return likely;

        if (ports.Count == 1)
            return ports[0];

        return null;
    }

    private static Dictionary<string, string> GetFriendlyPortNames()
    {
        Dictionary<string, string> result = new(StringComparer.OrdinalIgnoreCase);

        try
        {
            using ManagementObjectSearcher searcher = new(
                "SELECT Name FROM Win32_PnPEntity WHERE Name LIKE '%(COM%'");

            foreach (ManagementObject obj in searcher.Get())
            {
                string? name = obj["Name"]?.ToString();

                if (string.IsNullOrWhiteSpace(name))
                    continue;

                Match match = Regex.Match(name, @"\((COM\d+)\)", RegexOptions.IgnoreCase);

                if (!match.Success)
                    continue;

                string port = match.Groups[1].Value;
                result[port] = name;
            }
        }
        catch
        {
            // WMI can fail on some systems. Plain COM port enumeration still works.
        }

        return result;
    }

    private static bool IsLikelyEsp32Port(string portName, string friendlyName)
    {
        string haystack = $"{portName} {friendlyName}".ToLowerInvariant();

        string[] markers =
        {
            "esp32",
            "esp32-s3",
            "cp210",
            "cp210x",
            "silicon labs",
            "ch340",
            "ch910",
            "wch",
            "usb-serial",
            "usb serial",
            "usb jtag",
            "usb enhanced serial",
            "uart"
        };

        return markers.Any(haystack.Contains);
    }

    public void Connect(string portName, int baudRate)
    {
        if (_disposed)
            throw new ObjectDisposedException(nameof(SerialMonitorService));

        Disconnect();

        lock (_lock)
        {
            _serialPort = new SerialPort(portName, baudRate)
            {
                Encoding = Encoding.UTF8,
                NewLine = "\n",
                ReadTimeout = 500,
                WriteTimeout = 1000,

                // Keep these false so opening the monitor does not unnecessarily
                // reset some ESP32 boards.
                DtrEnable = false,
                RtsEnable = false
            };

            _serialPort.DataReceived += SerialPort_DataReceived;
            _serialPort.ErrorReceived += SerialPort_ErrorReceived;
            _serialPort.Open();
        }

        Log($"Serial connected: {portName} @ {baudRate}");
        ConnectionChanged?.Invoke(this, true);
    }

    public void Disconnect()
    {
        SerialPort? portToClose = null;

        lock (_lock)
        {
            if (_serialPort is null)
                return;

            portToClose = _serialPort;
            _serialPort = null;
        }

        try
        {
            portToClose.DataReceived -= SerialPort_DataReceived;
            portToClose.ErrorReceived -= SerialPort_ErrorReceived;

            if (portToClose.IsOpen)
                portToClose.Close();

            portToClose.Dispose();
        }
        catch (Exception ex)
        {
            Log($"Serial disconnect warning: {ex.Message}");
        }

        Log("Serial disconnected.");
        ConnectionChanged?.Invoke(this, false);
    }

    public void Send(string text)
    {
        if (_disposed)
            throw new ObjectDisposedException(nameof(SerialMonitorService));

        lock (_lock)
        {
            if (_serialPort is null || !_serialPort.IsOpen)
                throw new InvalidOperationException("Serial port is not connected.");

            _serialPort.Write(text);
        }

        string printable = text
            .Replace("\r", "\\r")
            .Replace("\n", "\\n");

        Log($">>> {printable}");
    }

    private void SerialPort_DataReceived(object sender, SerialDataReceivedEventArgs e)
    {
        try
        {
            SerialPort? port;

            lock (_lock)
            {
                port = _serialPort;
            }

            if (port is null || !port.IsOpen)
                return;

            string data = port.ReadExisting();

            if (!string.IsNullOrEmpty(data))
                DataReceived?.Invoke(this, data);
        }
        catch (Exception ex)
        {
            Log($"Serial read error: {ex.Message}");
        }
    }

    private void SerialPort_ErrorReceived(object sender, SerialErrorReceivedEventArgs e)
    {
        Log($"Serial error: {e.EventType}");
    }

    private void Log(string message)
    {
        LogMessage?.Invoke(this, $"[{DateTime.Now:HH:mm:ss}] {message}");
    }

    public void Dispose()
    {
        _disposed = true;
        Disconnect();
    }
}