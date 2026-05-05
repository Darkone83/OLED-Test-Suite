using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Net.Http;
using System.Net.NetworkInformation;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;
using OLED_Tester.Models;
using OLED_Tester.Services;

namespace OLED_Tester;

public partial class MainWindow : Window
{
    private readonly OledCommandService _commands = new();
    private readonly BleUartService _ble = new();
    private readonly SerialMonitorService _serial = new();

    private readonly ObservableCollection<BleDeviceInfo> _devices = new();
    private readonly ObservableCollection<SerialPortInfo> _serialPorts = new();

    private readonly DispatcherTimer _widgetTimer = new();
    private readonly HttpClient _http = new();

    private readonly string[] _quotes =
    {
        "Make it work, then make it clean.",
        "Small steps still move forward.",
        "Debug the layer, not the symptom.",
        "Build it like you mean it.",
        "Stable first. Fancy second."
    };

    private int _currentWidgetIndex;
    private bool _widgetSendInProgress;

    private CpuSample? _lastCpuSample;
    private NetworkSample? _lastNetworkSample;

    private AppSettings _appSettings = new();
    private WeatherSnapshot? _cachedWeather;

    private static readonly SolidColorBrush GreenBrush = new(Color.FromRgb(39, 174, 96));
    private static readonly SolidColorBrush GreyBrush = new(Color.FromRgb(170, 170, 170));
    private static readonly SolidColorBrush RedBrush = new(Color.FromRgb(192, 57, 43));

    public MainWindow()
    {
        InitializeComponent();

        DevicesComboBox.ItemsSource = _devices;
        SerialPortsComboBox.ItemsSource = _serialPorts;

        _ble.DeviceDiscovered += Ble_DeviceDiscovered;
        _ble.LogMessage += Ble_LogMessage;
        _ble.ResponseReceived += Ble_ResponseReceived;
        _ble.ConnectionChanged += Ble_ConnectionChanged;

        _serial.DataReceived += Serial_DataReceived;
        _serial.LogMessage += Serial_LogMessage;
        _serial.ConnectionChanged += Serial_ConnectionChanged;

        _widgetTimer.Tick += WidgetTimer_Tick;
        _widgetTimer.Interval = TimeSpan.FromSeconds(5);

        LoadAppSettingsToUi();
        RefreshSerialPorts(autoSelect: true);
    }

    // ================================================================
    // Target helpers
    // ================================================================

    private DisplayTarget SelectedTarget => TargetComboBox.SelectedIndex switch
    {
        0 => DisplayTarget.Display0,
        1 => DisplayTarget.Display1,
        _ => DisplayTarget.Both
    };

    private DisplayTarget SelectedTestTarget => TestTargetComboBox.SelectedIndex switch
    {
        0 => DisplayTarget.Display0,
        1 => DisplayTarget.Display1,
        _ => DisplayTarget.Both
    };

    // ================================================================
    // BLE / Header
    // ================================================================

    private void Scan_Click(object sender, RoutedEventArgs e)
    {
        _devices.Clear();
        DevicesComboBox.SelectedItem = null;
        _ble.StartScan();
    }

    private async void Connect_Click(object sender, RoutedEventArgs e)
    {
        if (DevicesComboBox.SelectedItem is not BleDeviceInfo device)
        {
            AppendLog("Select a BLE device first. Click Scan and wait for OLED_Test.");
            return;
        }

        try
        {
            ConnectionStatusTextBlock.Text = "Connecting...";
            await _ble.ConnectAsync(device);
        }
        catch (Exception ex)
        {
            AppendLog($"CONNECT ERROR: {ex.Message}");
            ConnectionStatusTextBlock.Text = "Connection failed";
        }
    }

    private async void Disconnect_Click(object sender, RoutedEventArgs e)
    {
        StopWidgets();
        await _ble.DisconnectAsync();
    }

    private void Ble_ConnectionChanged(object? sender, bool connected)
    {
        Dispatcher.InvokeAsync(async () =>
        {
            StatusDot.Fill = connected ? GreenBrush : GreyBrush;
            ConnectionStatusTextBlock.Text = connected ? "Connected" : "Not connected";

            if (connected)
            {
                FirmwareBadge.Visibility = Visibility.Visible;
                FirmwareVersionTextBlock.Text = "querying...";
                Display0StatusTextBlock.Text = "?";
                Display1StatusTextBlock.Text = "?";

                // Give connection a moment to settle then query status
                await Task.Delay(600);
                await _ble.SendCommandAsync(_commands.BuildStatusCommand());
            }
            else
            {
                FirmwareBadge.Visibility = Visibility.Collapsed;
            }
        });
    }

    private void Ble_ResponseReceived(object? sender, string e)
    {
        Dispatcher.Invoke(() =>
        {
            AppendLog(e);

            // Parse INFO:STATUS JSON to populate firmware badge
            string trimmed = e.Trim();
            if (trimmed.StartsWith("{") && trimmed.Contains("display0"))
            {
                try
                {
                    using JsonDocument doc = JsonDocument.Parse(trimmed);
                    JsonElement root = doc.RootElement;

                    if (root.TryGetProperty("firmware", out JsonElement fw))
                        FirmwareVersionTextBlock.Text = fw.GetString() ?? "";

                    bool d0 = root.GetProperty("display0").GetProperty("connected").GetBoolean();
                    bool d1 = root.GetProperty("display1").GetProperty("connected").GetBoolean();

                    Display0StatusTextBlock.Text = d0 ? "OK" : "---";
                    Display1StatusTextBlock.Text = d1 ? "OK" : "---";
                    Display0StatusTextBlock.Foreground = d0 ? GreenBrush : GreyBrush;
                    Display1StatusTextBlock.Foreground = d1 ? GreenBrush : GreyBrush;
                }
                catch { }
            }
        });
    }

    private void Ble_DeviceDiscovered(object? sender, BleDeviceInfo e)
    {
        Dispatcher.Invoke(() =>
        {
            _devices.Add(e);
            if (DevicesComboBox.SelectedItem is null)
                DevicesComboBox.SelectedItem = e;
        });
    }

    private void Ble_LogMessage(object? sender, string e)
    {
        Dispatcher.Invoke(() => AppendLog(e));
    }

    // ================================================================
    // Display Tab
    // ================================================================

    private void PreviewRow0_Click(object sender, RoutedEventArgs e) => PreviewRow(0, Row0TextBox.Text);
    private void PreviewRow1_Click(object sender, RoutedEventArgs e) => PreviewRow(1, Row1TextBox.Text);
    private void PreviewRow2_Click(object sender, RoutedEventArgs e) => PreviewRow(2, Row2TextBox.Text);
    private void PreviewRow3_Click(object sender, RoutedEventArgs e) => PreviewRow(3, Row3TextBox.Text);

    private async void SendRow0_Click(object sender, RoutedEventArgs e) => await SendRowAsync(0, Row0TextBox.Text);
    private async void SendRow1_Click(object sender, RoutedEventArgs e) => await SendRowAsync(1, Row1TextBox.Text);
    private async void SendRow2_Click(object sender, RoutedEventArgs e) => await SendRowAsync(2, Row2TextBox.Text);
    private async void SendRow3_Click(object sender, RoutedEventArgs e) => await SendRowAsync(3, Row3TextBox.Text);

    private void PreviewAllRows_Click(object sender, RoutedEventArgs e)
    {
        DisplayPage page = BuildPageFromTextBoxes();
        foreach (string cmd in _commands.BuildDisplayPageCommands(SelectedTarget, page))
            AppendCommandPreview(cmd);
    }

    private async void SendAllRows_Click(object sender, RoutedEventArgs e)
    {
        DisplayPage page = BuildPageFromTextBoxes();
        foreach (string cmd in _commands.BuildDisplayPageCommands(SelectedTarget, page))
            await SendCommandAsync(cmd);
    }

    private async void SendClear_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildClearCommand(SelectedTarget));

    private async void SendStatus_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildStatusCommand());

    private void ClearLog_Click(object sender, RoutedEventArgs e)
        => LogTextBox.Clear();

    private void LogTextBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (AutoScrollCheckBox.IsChecked == true)
            LogTextBox.ScrollToEnd();
    }

    private async void DisplayOn_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildDisplayCommand(SelectedTarget, true));

    private async void DisplayOff_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildDisplayCommand(SelectedTarget, false));

    private async void InvertOn_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildInvertCommand(SelectedTarget, true));

    private async void InvertOff_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildInvertCommand(SelectedTarget, false));

    private void PreviewRow(int row, string text)
        => AppendCommandPreview(_commands.BuildWriteCommand(SelectedTarget, row, 0, text));

    private async Task SendRowAsync(int row, string text)
        => await SendCommandAsync(_commands.BuildWriteCommand(SelectedTarget, row, 0, text));

    private DisplayPage BuildPageFromTextBoxes()
        => new(Row0TextBox.Text, Row1TextBox.Text, Row2TextBox.Text, Row3TextBox.Text);

    // ================================================================
    // Test Patterns Tab
    // ================================================================

    private async void SendChecker_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Checker));

    private async void SendAlign_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Align));

    private async void SendNumbers_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Numbers));

    private async void SendAlphabet_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Alphabet));

    private async void SendRowTest_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.RowTest));

    private async void SendCharset_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Charset));

    private async void SendPixels_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Pixels));

    private async void SendFill_Click(object sender, RoutedEventArgs e)
    {
        string ch = FillCharTextBox.Text.Length > 0 ? FillCharTextBox.Text[..1] : "#";
        await SendCommandAsync(_commands.BuildFillCommand(SelectedTestTarget, ch));
    }

    private async void SendContrast_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Contrast));

    private async void SendCursor_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildTestCommand(SelectedTestTarget, TestPattern.Cursor));

    private async void SendScroll_Click(object sender, RoutedEventArgs e)
        => await SendCommandAsync(_commands.BuildScrollCommand(SelectedTestTarget, ScrollTextTextBox.Text));

    private async void SetContrast_Click(object sender, RoutedEventArgs e)
    {
        if (int.TryParse(ContrastTextBox.Text.Trim(), out int level))
            await SendCommandAsync(_commands.BuildContrastCommand(SelectedTestTarget, level));
    }

    private async void SetRowMap_Click(object sender, RoutedEventArgs e)
    {
        string[] maps = { "STD", "SEQ", "ALT" };
        string map = maps[Math.Clamp(RowMapComboBox.SelectedIndex, 0, 2)];
        await SendCommandAsync(_commands.BuildRowMapCommand(SelectedTestTarget, map));
    }

    private async void SetColOffset_Click(object sender, RoutedEventArgs e)
    {
        if (int.TryParse(ColOffsetTextBox.Text.Trim(), out int offset))
            await SendCommandAsync(_commands.BuildColOffsetCommand(SelectedTestTarget, offset));
    }

    private void AutoTestStart_Click(object sender, RoutedEventArgs e)
    {
        _serial.Send("start\n");
        AutoTestStatusTextBlock.Text = "Auto-test started";
    }

    private void AutoTestStop_Click(object sender, RoutedEventArgs e)
    {
        _serial.Send("stop\n");
        AutoTestStatusTextBlock.Text = "Auto-test stopped";
    }

    private void AutoTestBlank_Click(object sender, RoutedEventArgs e)
    {
        _serial.Send("blank\n");
        AutoTestStatusTextBlock.Text = "Displays blanked";
    }

    private void RebootDevice_Click(object sender, RoutedEventArgs e)
    {
        var result = MessageBox.Show(
            "Reboot the OLED_Test device?",
            "Confirm Reboot",
            MessageBoxButton.YesNo,
            MessageBoxImage.Question);

        if (result == MessageBoxResult.Yes)
            _serial.Send("reboot\n");
    }

    // ================================================================
    // Widget Mode
    // ================================================================

    private async void StartWidgets_Click(object sender, RoutedEventArgs e)
    {
        List<WidgetKind> widgets = GetEnabledWidgets();

        if (widgets.Count == 0)
        {
            WidgetStatusTextBlock.Text = "Select at least one widget.";
            return;
        }

        if (!_ble.IsConnected)
        {
            WidgetStatusTextBlock.Text = "Connect to OLED_Test first.";
            AppendLog("Widget mode requires BLE connection.");
            return;
        }

        int seconds = GetWidgetIntervalSeconds();
        _widgetTimer.Interval = TimeSpan.FromSeconds(seconds);
        _currentWidgetIndex = 0;
        _lastCpuSample = CaptureCpuSample();
        _lastNetworkSample = CaptureNetworkSample();

        WidgetStatusTextBlock.Text = $"Widgets running. Interval: {seconds}s";
        _widgetTimer.Start();
        await SendNextWidgetPageAsync();
    }

    private void StopWidgets_Click(object sender, RoutedEventArgs e) => StopWidgets();

    private async void SendCurrentWidget_Click(object sender, RoutedEventArgs e)
    {
        if (!_ble.IsConnected)
        {
            WidgetStatusTextBlock.Text = "Connect to OLED_Test first.";
            return;
        }
        await SendNextWidgetPageAsync();
    }

    private async void WidgetTimer_Tick(object? sender, EventArgs e)
        => await SendNextWidgetPageAsync();

    private void StopWidgets()
    {
        _widgetTimer.Stop();
        WidgetStatusTextBlock.Text = "Widgets stopped.";
    }

    private async Task SendNextWidgetPageAsync()
    {
        if (_widgetSendInProgress) return;
        _widgetSendInProgress = true;

        try
        {
            List<WidgetKind> widgets = GetEnabledWidgets();

            if (widgets.Count == 0) { StopWidgets(); return; }

            if (_currentWidgetIndex >= widgets.Count) _currentWidgetIndex = 0;

            WidgetKind widget = widgets[_currentWidgetIndex];
            DisplayPage page = await BuildWidgetPageAsync(widget);

            UpdateWidgetPreview(page);
            WidgetStatusTextBlock.Text = $"Showing {GetWidgetName(widget)} ({_currentWidgetIndex + 1}/{widgets.Count})";

            await SendDisplayPageWithSelectedTransitionAsync(page);

            _currentWidgetIndex++;
            if (_currentWidgetIndex >= widgets.Count) _currentWidgetIndex = 0;
        }
        catch (Exception ex)
        {
            AppendLog($"WIDGET ERROR: {ex.Message}");
            WidgetStatusTextBlock.Text = $"Widget error: {ex.Message}";
        }
        finally
        {
            _widgetSendInProgress = false;
        }
    }

    private async Task SendDisplayPageWithSelectedTransitionAsync(DisplayPage page)
    {
        if (WidgetTransitionComboBox.SelectedIndex == 1)
            await SendDisplayPageWithRowWipeAsync(page);
        else
            await SendDisplayPageWithBlankRedrawAsync(page);
    }

    private async Task SendDisplayPageWithBlankRedrawAsync(DisplayPage page)
    {
        await SendCommandAsync(_commands.BuildClearCommand(SelectedTarget));
        await Task.Delay(75);
        foreach (string cmd in _commands.BuildDisplayPageCommands(SelectedTarget, page))
        {
            await SendCommandAsync(cmd);
            await Task.Delay(40);
        }
    }

    private async Task SendDisplayPageWithRowWipeAsync(DisplayPage page)
    {
        for (int row = 0; row < 4; row++)
        {
            await SendCommandAsync(_commands.BuildWriteCommand(SelectedTarget, row, 0, new string(' ', 20)));
            await Task.Delay(45);
        }
        await Task.Delay(70);
        foreach (string cmd in _commands.BuildDisplayPageCommands(SelectedTarget, page))
        {
            await SendCommandAsync(cmd);
            await Task.Delay(45);
        }
    }

    private List<WidgetKind> GetEnabledWidgets()
    {
        List<WidgetKind> widgets = new();
        if (ClockWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Clock);
        if (CpuRamWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.CpuRam);
        if (DiskWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Disk);
        if (UptimeWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Uptime);
        if (NetworkWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Network);
        if (WeatherWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Weather);
        if (QuoteWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Quote);
        if (CustomWidgetCheckBox.IsChecked == true) widgets.Add(WidgetKind.Custom);
        return widgets;
    }

    private int GetWidgetIntervalSeconds()
    {
        if (!int.TryParse(WidgetIntervalTextBox.Text.Trim(), out int seconds)) return 5;
        return Math.Clamp(seconds, 2, 120);
    }

    private async Task<DisplayPage> BuildWidgetPageAsync(WidgetKind widget) => widget switch
    {
        WidgetKind.Clock => BuildClockWidget(),
        WidgetKind.CpuRam => BuildCpuRamWidget(),
        WidgetKind.Disk => BuildDiskWidget(),
        WidgetKind.Uptime => BuildUptimeWidget(),
        WidgetKind.Network => BuildNetworkWidget(),
        WidgetKind.Weather => await BuildWeatherWidgetAsync(),
        WidgetKind.Quote => BuildQuoteWidget(),
        WidgetKind.Custom => BuildCustomWidget(),
        _ => new DisplayPage("Widget", "Unknown", "", "")
    };

    private DisplayPage BuildClockWidget()
    {
        DateTime now = DateTime.Now;
        return new DisplayPage(
            CenterLine("Clock"),
            CenterLine(now.ToString("hh:mm:ss tt")),
            CenterLine(now.ToString("ddd MMM dd")),
            CenterLine(now.ToString("yyyy")));
    }

    private DisplayPage BuildCpuRamWidget()
    {
        double cpu = GetCpuPercent();
        MemoryStatus mem = GetMemoryStatus();
        return new DisplayPage(
            "PC Status",
            $"CPU {cpu,5:0.0}%",
            $"RAM {mem.MemoryLoad,5:0}%",
            $"Free {mem.AvailPhys / 1024 / 1024 / 1024,4} GB");
    }

    private DisplayPage BuildDiskWidget()
    {
        DriveInfo drive = new("C");
        if (!drive.IsReady) return new DisplayPage("Disk C:", "Not ready", "", "");
        long totalGb = drive.TotalSize / 1024 / 1024 / 1024;
        long freeGb = drive.AvailableFreeSpace / 1024 / 1024 / 1024;
        double usedPct = 100.0 - ((double)drive.AvailableFreeSpace / drive.TotalSize * 100.0);
        return new DisplayPage(
            "Disk C:",
            $"Free {freeGb,5} GB",
            $"Used {usedPct,5:0.0}%",
            $"Total {totalGb,4} GB");
    }

    private DisplayPage BuildUptimeWidget()
    {
        TimeSpan up = TimeSpan.FromMilliseconds(Environment.TickCount64);
        return new DisplayPage(
            "System Uptime",
            $"{up.Days}d {up.Hours:D2}h {up.Minutes:D2}m",
            "Boot approx:",
            DateTime.Now.Subtract(up).ToString("MMM dd hh:mm tt"));
    }

    private DisplayPage BuildNetworkWidget()
    {
        NetworkSample current = CaptureNetworkSample();
        NetworkSample? prev = _lastNetworkSample;
        _lastNetworkSample = current;
        if (prev is null) return new DisplayPage("Network", "Sampling...", "", "");
        double sec = Math.Max(0.1, (current.Timestamp - prev.Timestamp).TotalSeconds);
        double rxKb = (current.BytesReceived - prev.BytesReceived) / 1024.0 / sec;
        double txKb = (current.BytesSent - prev.BytesSent) / 1024.0 / sec;
        return new DisplayPage(
            "Network",
            FitLine(current.ActiveInterfaceName),
            $"Down {rxKb,6:0.0} KB/s",
            $"Up   {txKb,6:0.0} KB/s");
    }

    private async Task<DisplayPage> BuildWeatherWidgetAsync()
    {
        if (!_appSettings.HasWeatherLocation)
            return new DisplayPage("Weather", "Set ZIP/city in", "Widget Mode", "");

        try
        {
            if (_cachedWeather is null || DateTime.Now - _cachedWeather.Timestamp > TimeSpan.FromMinutes(10))
            {
                WeatherLocation loc = new(_appSettings.WeatherName, _appSettings.WeatherLatitude, _appSettings.WeatherLongitude);
                _cachedWeather = await FetchWeatherAsync(loc);
            }
            return new DisplayPage(
                "Weather",
                FitLine(_cachedWeather.DisplayName),
                $"{_cachedWeather.TemperatureF:0}F {_cachedWeather.Condition}",
                $"Wind {_cachedWeather.WindMph:0} mph");
        }
        catch
        {
            return new DisplayPage("Weather", "Update failed", "Check connection", "");
        }
    }

    private DisplayPage BuildQuoteWidget()
    {
        string quote = _quotes[DateTime.Now.Second % _quotes.Length];
        string[] lines = SplitIntoLines(quote, 3);
        return new DisplayPage("Quote",
            lines.ElementAtOrDefault(0) ?? "",
            lines.ElementAtOrDefault(1) ?? "",
            lines.ElementAtOrDefault(2) ?? "");
    }

    private DisplayPage BuildCustomWidget() => new(
        CustomWidgetRow0TextBox.Text,
        CustomWidgetRow1TextBox.Text,
        CustomWidgetRow2TextBox.Text,
        CustomWidgetRow3TextBox.Text);

    private void UpdateWidgetPreview(DisplayPage page)
    {
        WidgetPreviewRow0TextBox.Text = FitLine(page.Row0);
        WidgetPreviewRow1TextBox.Text = FitLine(page.Row1);
        WidgetPreviewRow2TextBox.Text = FitLine(page.Row2);
        WidgetPreviewRow3TextBox.Text = FitLine(page.Row3);
    }

    private string GetWidgetName(WidgetKind widget) => widget switch
    {
        WidgetKind.Clock => "Clock",
        WidgetKind.CpuRam => "CPU/RAM",
        WidgetKind.Disk => "Disk C:",
        WidgetKind.Uptime => "Uptime",
        WidgetKind.Network => "Network",
        WidgetKind.Weather => "Weather",
        WidgetKind.Quote => "Quote",
        WidgetKind.Custom => "Custom",
        _ => "Widget"
    };

    // ================================================================
    // Weather
    // ================================================================

    private async void SaveWeatherLocation_Click(object sender, RoutedEventArgs e)
    {
        string input = WeatherLocationTextBox.Text.Trim();
        if (string.IsNullOrWhiteSpace(input)) { WeatherStatusTextBlock.Text = "Enter a ZIP or city first."; return; }

        try
        {
            WeatherStatusTextBlock.Text = "Resolving weather location...";
            WeatherLocation loc = await ResolveWeatherLocationAsync(input);
            WeatherSnapshot snap = await FetchWeatherAsync(loc);

            _appSettings.WeatherLocationInput = input;
            _appSettings.WeatherName = loc.DisplayName;
            _appSettings.WeatherLatitude = loc.Latitude;
            _appSettings.WeatherLongitude = loc.Longitude;
            SaveAppSettings();
            _cachedWeather = snap;
            WeatherStatusTextBlock.Text = $"Saved: {loc.DisplayName} / {snap.TemperatureF:0}F {snap.Condition}";
        }
        catch (Exception ex)
        {
            WeatherStatusTextBlock.Text = $"Weather setup failed: {ex.Message}";
        }
    }

    private Task<WeatherLocation> ResolveWeatherLocationAsync(string input)
        => input.Length == 5 && input.All(char.IsDigit)
            ? ResolveUsZipAsync(input)
            : ResolveCityAsync(input);

    private async Task<WeatherLocation> ResolveUsZipAsync(string zip)
    {
        using Stream stream = await _http.GetStreamAsync($"https://api.zippopotam.us/us/{Uri.EscapeDataString(zip)}");
        using JsonDocument doc = await JsonDocument.ParseAsync(stream);
        JsonElement place = doc.RootElement.GetProperty("places")[0];
        string city = place.GetProperty("place name").GetString() ?? zip;
        string state = place.GetProperty("state abbreviation").GetString() ?? "";
        double lat = double.Parse(place.GetProperty("latitude").GetString() ?? "0", CultureInfo.InvariantCulture);
        double lon = double.Parse(place.GetProperty("longitude").GetString() ?? "0", CultureInfo.InvariantCulture);
        return new WeatherLocation($"{city}, {state}", lat, lon);
    }

    private async Task<WeatherLocation> ResolveCityAsync(string query)
    {
        string url = $"https://geocoding-api.open-meteo.com/v1/search?name={Uri.EscapeDataString(query)}&count=1&language=en&format=json";
        using Stream stream = await _http.GetStreamAsync(url);
        using JsonDocument doc = await JsonDocument.ParseAsync(stream);
        JsonElement root = doc.RootElement;
        if (!root.TryGetProperty("results", out JsonElement results) || results.GetArrayLength() == 0)
            throw new InvalidOperationException("Location not found.");
        JsonElement first = results[0];
        string name = first.GetProperty("name").GetString() ?? query;
        string admin = first.TryGetProperty("admin1", out JsonElement a) ? a.GetString() ?? "" : "";
        double lat = first.GetProperty("latitude").GetDouble();
        double lon = first.GetProperty("longitude").GetDouble();
        return new WeatherLocation(string.IsNullOrWhiteSpace(admin) ? name : $"{name}, {admin}", lat, lon);
    }

    private async Task<WeatherSnapshot> FetchWeatherAsync(WeatherLocation loc)
    {
        string lat = loc.Latitude.ToString(CultureInfo.InvariantCulture);
        string lon = loc.Longitude.ToString(CultureInfo.InvariantCulture);
        string url = $"https://api.open-meteo.com/v1/forecast?latitude={lat}&longitude={lon}&current=temperature_2m,weather_code,wind_speed_10m&temperature_unit=fahrenheit&wind_speed_unit=mph";
        using Stream stream = await _http.GetStreamAsync(url);
        using JsonDocument doc = await JsonDocument.ParseAsync(stream);
        JsonElement cur = doc.RootElement.GetProperty("current");
        return new WeatherSnapshot(
            loc.DisplayName,
            cur.GetProperty("temperature_2m").GetDouble(),
            cur.GetProperty("wind_speed_10m").GetDouble(),
            WeatherCodeToText(cur.GetProperty("weather_code").GetInt32()),
            DateTime.Now);
    }

    private static string WeatherCodeToText(int code) => code switch
    {
        0 => "Clear",
        1 or 2 => "Part Cloud",
        3 => "Cloudy",
        45 or 48 => "Fog",
        51 or 53 or 55 => "Drizzle",
        56 or 57 => "Frz Driz",
        61 or 63 or 65 => "Rain",
        66 or 67 => "Frz Rain",
        71 or 73 or 75 => "Snow",
        77 => "Snow Grn",
        80 or 81 or 82 => "Showers",
        85 or 86 => "Snow Shwr",
        95 => "Storm",
        96 or 99 => "Hailstorm",
        _ => $"Code {code}"
    };

    private void LoadAppSettingsToUi()
    {
        _appSettings = LoadAppSettings();
        WeatherLocationTextBox.Text = _appSettings.WeatherLocationInput;
        WeatherStatusTextBlock.Text = _appSettings.HasWeatherLocation
            ? $"Saved: {_appSettings.WeatherName}"
            : "Weather location not set.";
    }

    private static AppSettings LoadAppSettings()
    {
        try
        {
            string path = GetSettingsPath();
            if (!File.Exists(path)) return new AppSettings();
            return JsonSerializer.Deserialize<AppSettings>(File.ReadAllText(path)) ?? new AppSettings();
        }
        catch { return new AppSettings(); }
    }

    private void SaveAppSettings()
    {
        string path = GetSettingsPath();
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, JsonSerializer.Serialize(_appSettings, new JsonSerializerOptions { WriteIndented = true }));
    }

    private static string GetSettingsPath()
        => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "OLED Tester", "settings.json");

    // ================================================================
    // Serial Monitor
    // ================================================================

    private void RefreshSerialPorts(bool autoSelect)
    {
        _serialPorts.Clear();
        foreach (SerialPortInfo p in SerialMonitorService.GetAvailablePortInfos())
            _serialPorts.Add(p);

        if (_serialPorts.Count == 0) { SerialStatusTextBlock.Text = "No serial ports found."; return; }

        if (autoSelect)
        {
            SerialPortInfo? likely = _serialPorts.FirstOrDefault(p => p.IsLikelyEsp32);
            if (likely is not null)
            {
                SerialPortsComboBox.SelectedItem = likely;
                SerialStatusTextBlock.Text = $"Auto-selected: {likely.PortName}";
                return;
            }
        }

        if (SerialPortsComboBox.SelectedItem is null) SerialPortsComboBox.SelectedIndex = 0;
        SerialStatusTextBlock.Text = $"Found {_serialPorts.Count} port(s).";
    }

    private void SerialRefresh_Click(object sender, RoutedEventArgs e) => RefreshSerialPorts(autoSelect: true);

    private void SerialAutoDetect_Click(object sender, RoutedEventArgs e)
    {
        RefreshSerialPorts(autoSelect: true);
        SerialPortInfo? detected = SerialMonitorService.AutoDetectEsp32Port();
        if (detected is null) { AppendSerialLog("AUTO DETECT: No likely ESP32 port found."); return; }
        SerialPortInfo? match = _serialPorts.FirstOrDefault(p => p.PortName.Equals(detected.PortName, StringComparison.OrdinalIgnoreCase));
        if (match is not null) { SerialPortsComboBox.SelectedItem = match; AppendSerialLog($"AUTO DETECT: Selected {match.DisplayName}"); }
    }

    private void SerialConnect_Click(object sender, RoutedEventArgs e)
    {
        if (SerialPortsComboBox.SelectedItem is not SerialPortInfo port) { AppendSerialLog("Select a COM port first."); return; }
        try { _serial.Connect(port.PortName, GetSelectedSerialBaudRate()); }
        catch (Exception ex) { AppendSerialLog($"SERIAL CONNECT ERROR: {ex.Message}"); }
    }

    private void SerialDisconnect_Click(object sender, RoutedEventArgs e) => _serial.Disconnect();

    private void SerialSend_Click(object sender, RoutedEventArgs e) => SendSerialCommandFromTextBox();
    private void SerialClear_Click(object sender, RoutedEventArgs e) => SerialOutputTextBox.Clear();

    private void SerialCommandTextBox_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter) { SendSerialCommandFromTextBox(); e.Handled = true; }
    }

    private void SendSerialCommandFromTextBox()
    {
        string command = SerialCommandTextBox.Text;
        if (string.IsNullOrEmpty(command)) return;
        try { _serial.Send(command + GetSelectedSerialLineEnding()); SerialCommandTextBox.Clear(); }
        catch (Exception ex) { AppendSerialLog($"SERIAL SEND ERROR: {ex.Message}"); }
    }

    // ---- Quick commands ----
    private void SerialPing_Click(object sender, RoutedEventArgs e) => _serial.Send("ping\n");
    private void SerialStatus_Click(object sender, RoutedEventArgs e) => _serial.Send("status\n");
    private void SerialStartTest_Click(object sender, RoutedEventArgs e) => _serial.Send("start\n");
    private void SerialStopTest_Click(object sender, RoutedEventArgs e) => _serial.Send("stop\n");
    private void SerialBlank_Click(object sender, RoutedEventArgs e) => _serial.Send("blank\n");
    private void SerialHelp_Click(object sender, RoutedEventArgs e) => _serial.Send("help\n");

    private void SerialReboot_Click(object sender, RoutedEventArgs e)
    {
        var result = MessageBox.Show("Send reboot command over serial?", "Confirm Reboot",
            MessageBoxButton.YesNo, MessageBoxImage.Question);
        if (result == MessageBoxResult.Yes) _serial.Send("reboot\n");
    }

    private int GetSelectedSerialBaudRate()
    {
        if (SerialBaudComboBox.SelectedItem is ComboBoxItem item &&
            item.Content is string text && int.TryParse(text, out int baud))
            return baud;
        return 115200;
    }

    private string GetSelectedSerialLineEnding()
    {
        if (SerialLineEndingComboBox.SelectedItem is not ComboBoxItem item) return "\n";
        return item.Content?.ToString() switch { "None" => "", "CRLF" => "\r\n", _ => "\n" };
    }

    private void SerialOutputTextBox_TextChanged(object sender, TextChangedEventArgs e)
    {
        if (SerialAutoScrollCheckBox.IsChecked == true) SerialOutputTextBox.ScrollToEnd();
    }

    private void Serial_DataReceived(object? sender, string e)
        => Dispatcher.Invoke(() => SerialOutputTextBox.AppendText(e));

    private void Serial_LogMessage(object? sender, string e)
        => Dispatcher.Invoke(() => AppendSerialLog(e));

    private void Serial_ConnectionChanged(object? sender, bool connected)
        => Dispatcher.Invoke(() => SerialStatusTextBlock.Text = connected ? "Connected" : "Not connected");

    private void AppendSerialLog(string message)
        => SerialOutputTextBox.AppendText($"[{DateTime.Now:HH:mm:ss}] {message}{Environment.NewLine}");

    // ================================================================
    // BLE send helper
    // ================================================================

    private async Task SendCommandAsync(string command)
    {
        try
        {
            if (!_ble.IsConnected) { AppendLog("Not connected. Scan → select OLED_Test → Connect."); return; }
            await _ble.SendCommandAsync(command);
        }
        catch (Exception ex) { AppendLog($"SEND ERROR: {ex.Message}"); }
    }

    private void AppendCommandPreview(string command)
        => LogTextBox.AppendText(_commands.AddTerminator(command));

    private void AppendLog(string message)
        => LogTextBox.AppendText($"[{DateTime.Now:HH:mm:ss}] {message}{Environment.NewLine}");

    // ================================================================
    // System info helpers
    // ================================================================

    private double GetCpuPercent()
    {
        CpuSample current = CaptureCpuSample();
        CpuSample? prev = _lastCpuSample;
        _lastCpuSample = current;
        if (prev is null) return 0.0;
        ulong idleDiff = current.Idle - prev.Idle;
        ulong totalDiff = current.Total - prev.Total;
        if (totalDiff == 0) return 0.0;
        return Math.Clamp(100.0 - idleDiff * 100.0 / totalDiff, 0.0, 100.0);
    }

    private static CpuSample CaptureCpuSample()
    {
        if (!GetSystemTimes(out FileTime idle, out FileTime kernel, out FileTime user))
            return new CpuSample(0, 0);
        return new CpuSample(idle.ToUInt64(), kernel.ToUInt64() + user.ToUInt64());
    }

    private static MemoryStatus GetMemoryStatus()
    {
        MemoryStatus s = new() { Length = (uint)Marshal.SizeOf<MemoryStatus>() };
        GlobalMemoryStatusEx(ref s);
        return s;
    }

    private static NetworkSample CaptureNetworkSample()
    {
        long rx = 0, tx = 0;
        string name = "No active link";
        foreach (NetworkInterface ni in NetworkInterface.GetAllNetworkInterfaces())
        {
            if (ni.OperationalStatus != OperationalStatus.Up) continue;
            if (ni.NetworkInterfaceType == NetworkInterfaceType.Loopback) continue;
            var stats = ni.GetIPv4Statistics();
            rx += stats.BytesReceived;
            tx += stats.BytesSent;
            if (name == "No active link") name = ni.Name;
        }
        return new NetworkSample(rx, tx, name, DateTime.Now);
    }

    private static string FitLine(string? text)
    {
        text ??= "";
        return text.Length > 20 ? text[..20] : text;
    }

    private static string CenterLine(string text)
    {
        text = FitLine(text);
        int pad = Math.Max(0, (20 - text.Length) / 2);
        return new string(' ', pad) + text;
    }

    private static string[] SplitIntoLines(string text, int maxLines)
    {
        List<string> lines = new();
        Queue<string> words = new((text ?? "").Split(' ', StringSplitOptions.RemoveEmptyEntries));
        while (words.Count > 0 && lines.Count < maxLines)
        {
            string line = "";
            while (words.Count > 0)
            {
                string word = words.Peek();
                string candidate = string.IsNullOrEmpty(line) ? word : $"{line} {word}";
                if (candidate.Length > 20) break;
                line = candidate;
                words.Dequeue();
            }
            if (string.IsNullOrEmpty(line)) line = FitLine(words.Dequeue());
            lines.Add(line);
        }
        while (lines.Count < maxLines) lines.Add("");
        return lines.ToArray();
    }

    // ================================================================
    // Closing
    // ================================================================

    private async void Window_Closing(object? sender, System.ComponentModel.CancelEventArgs e)
    {
        StopWidgets();
        _serial.Dispose();
        await _ble.DisconnectAsync();
        _ble.Dispose();
        _http.Dispose();
    }

    // ================================================================
    // Types
    // ================================================================

    private enum WidgetKind { Clock, CpuRam, Disk, Uptime, Network, Weather, Quote, Custom }

    private sealed record CpuSample(ulong Idle, ulong Total);

    private sealed record NetworkSample(long BytesReceived, long BytesSent, string ActiveInterfaceName, DateTime Timestamp);

    private sealed record WeatherLocation(string DisplayName, double Latitude, double Longitude);

    private sealed record WeatherSnapshot(string DisplayName, double TemperatureF, double WindMph, string Condition, DateTime Timestamp);

    private sealed class AppSettings
    {
        public string WeatherLocationInput { get; set; } = "";
        public string WeatherName { get; set; } = "";
        public double WeatherLatitude { get; set; }
        public double WeatherLongitude { get; set; }
        public bool HasWeatherLocation =>
            !string.IsNullOrWhiteSpace(WeatherName) &&
            Math.Abs(WeatherLatitude) > 0.0001 &&
            Math.Abs(WeatherLongitude) > 0.0001;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct FileTime
    {
        public uint LowDateTime, HighDateTime;
        public ulong ToUInt64() => ((ulong)HighDateTime << 32) | LowDateTime;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct MemoryStatus
    {
        public uint Length, MemoryLoad;
        public ulong TotalPhys, AvailPhys, TotalPageFile, AvailPageFile, TotalVirtual, AvailVirtual, AvailExtendedVirtual;
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetSystemTimes(out FileTime idle, out FileTime kernel, out FileTime user);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GlobalMemoryStatusEx(ref MemoryStatus lpBuffer);
}