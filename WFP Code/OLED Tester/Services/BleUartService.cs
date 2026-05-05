using System.Runtime.InteropServices;
using System.Text;
using OLED_Tester.Infrastructure;
using OLED_Tester.Models;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Storage.Streams;

namespace OLED_Tester.Services;

public sealed class BleUartService : IDisposable
{
    private readonly Guid _serviceUuid = Guid.Parse(AppConstants.NordicUartServiceUuid);
    private readonly Guid _rxUuid = Guid.Parse(AppConstants.NordicUartRxCharacteristicUuid);
    private readonly Guid _txUuid = Guid.Parse(AppConstants.NordicUartTxCharacteristicUuid);

    private readonly HashSet<ulong> _seenAddresses = new();
    private readonly SemaphoreSlim _bleLock = new(1, 1);

    private BluetoothLEAdvertisementWatcher? _watcher;
    private BluetoothLEDevice? _device;
    private GattDeviceService? _service;
    private GattCharacteristic? _rxCharacteristic;
    private GattCharacteristic? _txCharacteristic;

    private BleDeviceInfo? _lastGoodDevice;

    private bool _connectInProgress;
    private bool _manualDisconnectRequested = true;
    private bool _reconnectInProgress;
    private bool _isReconnecting;
    private bool _disposed;

    public event EventHandler<BleDeviceInfo>? DeviceDiscovered;
    public event EventHandler<string>? LogMessage;
    public event EventHandler<string>? ResponseReceived;
    public event EventHandler<bool>? ConnectionChanged;

    public bool AutoReconnectEnabled { get; set; } = true;

    public bool IsScanning => _watcher?.Status == BluetoothLEAdvertisementWatcherStatus.Started;

    public bool IsConnected =>
        !_disposed &&
        !_isReconnecting &&
        _device is not null &&
        _service is not null &&
        _rxCharacteristic is not null &&
        _txCharacteristic is not null;

    public void StartScan()
    {
        StopScan();

        _seenAddresses.Clear();

        _watcher = new BluetoothLEAdvertisementWatcher
        {
            ScanningMode = BluetoothLEScanningMode.Active
        };

        _watcher.Received += Watcher_Received;
        _watcher.Stopped += Watcher_Stopped;
        _watcher.Start();

        Log($"Scanning for {AppConstants.BleDeviceName}...");
    }

    public void StopScan()
    {
        if (_watcher is null)
            return;

        try
        {
            _watcher.Received -= Watcher_Received;
            _watcher.Stopped -= Watcher_Stopped;

            if (_watcher.Status == BluetoothLEAdvertisementWatcherStatus.Started)
                _watcher.Stop();
        }
        catch (Exception ex)
        {
            Log($"Scan stop warning: {FormatException(ex)}");
        }
        finally
        {
            _watcher = null;
        }
    }

    public async Task ConnectAsync(BleDeviceInfo deviceInfo)
    {
        _manualDisconnectRequested = false;
        await ConnectCoreAsync(deviceInfo, isReconnect: false);
    }

    private async Task ConnectCoreAsync(BleDeviceInfo deviceInfo, bool isReconnect)
    {
        if (_disposed)
            return;

        if (_connectInProgress)
        {
            Log("Connect already in progress.");
            return;
        }

        _connectInProgress = true;

        await _bleLock.WaitAsync();

        try
        {
            await CleanupConnectionUnlockedAsync(logDisconnected: false);

            StopScan();

            Log(isReconnect ? "BLE auto-reconnect start" : "BLE connect start");
            Log($"Opening {deviceInfo.Name} [{deviceInfo.AddressText}]...");

            _device = await BluetoothLEDevice.FromBluetoothAddressAsync(deviceInfo.BluetoothAddress);

            if (_device is null)
                throw new InvalidOperationException("Windows could not open the BLE device.");

            _device.ConnectionStatusChanged += Device_ConnectionStatusChanged;

            Log($"Device opened: {_device.Name}, status={_device.ConnectionStatus}");

            _service = await FindNordicUartServiceAsync();

            Log($"Nordic UART service found: {_service.Uuid}");

            _rxCharacteristic = await FindCharacteristicAsync(_service, _rxUuid, "RX/write");
            _txCharacteristic = await FindCharacteristicAsync(_service, _txUuid, "TX/notify");

            Log($"RX props: {_rxCharacteristic.CharacteristicProperties}");
            Log($"TX props: {_txCharacteristic.CharacteristicProperties}");

            _txCharacteristic.ValueChanged += TxCharacteristic_ValueChanged;

            GattCommunicationStatus notifyStatus =
                await _txCharacteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                    GattClientCharacteristicConfigurationDescriptorValue.Notify);

            Log($"TX notify subscribe: {notifyStatus}");

            if (notifyStatus != GattCommunicationStatus.Success)
                throw new InvalidOperationException($"TX notify subscribe failed: {notifyStatus}");

            _lastGoodDevice = deviceInfo;

            Log(isReconnect ? "BLE auto-reconnect complete." : "BLE connected and ready.");
            ConnectionChanged?.Invoke(this, true);
        }
        catch (Exception ex)
        {
            Log(isReconnect
                ? $"AUTO-RECONNECT FAILED: {FormatException(ex)}"
                : $"CONNECT ERROR DETAIL: {FormatException(ex)}");

            await CleanupConnectionUnlockedAsync(logDisconnected: true);

            if (!isReconnect)
                throw;
        }
        finally
        {
            _bleLock.Release();
            _connectInProgress = false;
        }
    }

    private async Task<GattDeviceService> FindNordicUartServiceAsync()
    {
        if (_device is null)
            throw new InvalidOperationException("BLE device is not open.");

        Log("Waiting briefly before GATT service enumeration...");
        await Task.Delay(750);

        Exception? lastException = null;

        for (int attempt = 1; attempt <= 5; attempt++)
        {
            try
            {
                Log($"Enumerating GATT services attempt {attempt}/5...");

                GattDeviceServicesResult result =
                    await _device.GetGattServicesAsync(BluetoothCacheMode.Uncached);

                Log($"GetGattServicesAsync attempt {attempt}: {result.Status}, count={result.Services.Count}");

                if (result.Status == GattCommunicationStatus.Success)
                {
                    foreach (GattDeviceService service in result.Services)
                    {
                        Log($"Service: {service.Uuid}");

                        if (service.Uuid.Equals(_serviceUuid))
                            return service;
                    }

                    Log($"Nordic UART service not found in all-services list on attempt {attempt}.");
                }
                else
                {
                    Log($"All-services lookup did not succeed on attempt {attempt}: {result.Status}");
                }

                GattDeviceServicesResult direct =
                    await _device.GetGattServicesForUuidAsync(_serviceUuid, BluetoothCacheMode.Uncached);

                Log($"Direct Nordic UART lookup attempt {attempt}: {direct.Status}, count={direct.Services.Count}");

                if (direct.Status == GattCommunicationStatus.Success && direct.Services.Count > 0)
                    return direct.Services[0];
            }
            catch (Exception ex)
            {
                lastException = ex;
                Log($"Service enumeration attempt {attempt} exception: {FormatException(ex)}");
            }

            await Task.Delay(500);
        }

        try
        {
            Log("Trying cached Nordic UART service lookup...");

            GattDeviceServicesResult cached =
                await _device.GetGattServicesForUuidAsync(_serviceUuid, BluetoothCacheMode.Cached);

            Log($"Cached Nordic UART lookup: {cached.Status}, count={cached.Services.Count}");

            if (cached.Status == GattCommunicationStatus.Success && cached.Services.Count > 0)
                return cached.Services[0];
        }
        catch (Exception ex)
        {
            lastException = ex;
            Log($"Cached service lookup exception: {FormatException(ex)}");
        }

        if (lastException is not null)
        {
            throw new InvalidOperationException(
                $"Nordic UART service lookup failed after retries. Last exception: {FormatException(lastException)}",
                lastException);
        }

        throw new InvalidOperationException("Nordic UART service was not found after retries.");
    }

    private static async Task<GattCharacteristic> FindCharacteristicAsync(
        GattDeviceService service,
        Guid uuid,
        string friendlyName)
    {
        GattCharacteristicsResult result =
            await service.GetCharacteristicsForUuidAsync(uuid, BluetoothCacheMode.Uncached);

        if (result.Status == GattCommunicationStatus.Success &&
            result.Characteristics.Count > 0)
        {
            return result.Characteristics[0];
        }

        GattCharacteristicsResult cached =
            await service.GetCharacteristicsForUuidAsync(uuid, BluetoothCacheMode.Cached);

        if (cached.Status == GattCommunicationStatus.Success &&
            cached.Characteristics.Count > 0)
        {
            return cached.Characteristics[0];
        }

        throw new InvalidOperationException(
            $"{friendlyName} characteristic not found. Uncached={result.Status}/{result.Characteristics.Count}, Cached={cached.Status}/{cached.Characteristics.Count}");
    }

    public async Task DisconnectAsync()
    {
        _manualDisconnectRequested = true;

        await _bleLock.WaitAsync();

        try
        {
            await CleanupConnectionUnlockedAsync(logDisconnected: true);
        }
        finally
        {
            _bleLock.Release();
        }
    }

    private async Task CleanupConnectionUnlockedAsync(bool logDisconnected)
    {
        StopScan();

        if (_txCharacteristic is not null)
        {
            try
            {
                _txCharacteristic.ValueChanged -= TxCharacteristic_ValueChanged;

                await _txCharacteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                    GattClientCharacteristicConfigurationDescriptorValue.None);
            }
            catch
            {
                // Ignore cleanup errors.
            }
        }

        if (_device is not null)
        {
            try
            {
                _device.ConnectionStatusChanged -= Device_ConnectionStatusChanged;
            }
            catch
            {
                // Ignore cleanup errors.
            }
        }

        _txCharacteristic = null;
        _rxCharacteristic = null;

        try
        {
            _service?.Dispose();
        }
        catch
        {
            // Ignore cleanup errors.
        }

        _service = null;

        try
        {
            _device?.Dispose();
        }
        catch
        {
            // Ignore cleanup errors.
        }

        _device = null;

        if (logDisconnected)
            Log("Disconnected.");

        ConnectionChanged?.Invoke(this, false);
    }

    public async Task SendCommandAsync(string command)
    {
        if (_disposed)
            throw new InvalidOperationException("BLE service has been disposed.");

        if (_isReconnecting || _reconnectInProgress)
            throw new InvalidOperationException("BLE reconnect in progress.");

        await _bleLock.WaitAsync();

        try
        {
            if (_isReconnecting || _reconnectInProgress)
                throw new InvalidOperationException("BLE reconnect in progress.");

            if (_rxCharacteristic is null)
                throw new InvalidOperationException("Not connected to RX characteristic.");

            string fullCommand = command.EndsWith(AppConstants.CommandTerminator, StringComparison.Ordinal)
                ? command
                : command + AppConstants.CommandTerminator;

            byte[] bytes = Encoding.UTF8.GetBytes(fullCommand);

            using DataWriter writer = new();
            writer.WriteBytes(bytes);
            IBuffer buffer = writer.DetachBuffer();

            GattWriteOption writeOption =
                _rxCharacteristic.CharacteristicProperties.HasFlag(GattCharacteristicProperties.WriteWithoutResponse)
                    ? GattWriteOption.WriteWithoutResponse
                    : GattWriteOption.WriteWithResponse;

            GattCommunicationStatus status =
                await _rxCharacteristic.WriteValueAsync(buffer, writeOption);

            if (status != GattCommunicationStatus.Success)
            {
                Log($"BLE write failed: {status}");

                if (!_manualDisconnectRequested)
                    _ = ScheduleReconnectAsync("write failure");

                throw new InvalidOperationException($"BLE write failed: {status}");
            }

            Log($"> {command.TrimEnd()}");
        }
        catch (ObjectDisposedException)
        {
            if (!_manualDisconnectRequested)
                _ = ScheduleReconnectAsync("disposed BLE object during write");

            throw new InvalidOperationException("BLE connection was lost during send.");
        }
        finally
        {
            _bleLock.Release();
        }
    }

    private void Watcher_Received(
        BluetoothLEAdvertisementWatcher sender,
        BluetoothLEAdvertisementReceivedEventArgs args)
    {
        string localName = args.Advertisement.LocalName;

        bool nameMatches =
            !string.IsNullOrWhiteSpace(localName) &&
            localName.Contains(AppConstants.BleDeviceName, StringComparison.OrdinalIgnoreCase);

        bool serviceMatches =
            args.Advertisement.ServiceUuids.Any(uuid => uuid.Equals(_serviceUuid));

        if (!nameMatches && !serviceMatches)
            return;

        lock (_seenAddresses)
        {
            if (!_seenAddresses.Add(args.BluetoothAddress))
                return;
        }

        string displayName = string.IsNullOrWhiteSpace(localName)
            ? AppConstants.BleDeviceName
            : localName;

        BleDeviceInfo info = new(
            displayName,
            args.BluetoothAddress,
            args.BluetoothAddressType,
            args.RawSignalStrengthInDBm);

        Log($"Found {info}");
        DeviceDiscovered?.Invoke(this, info);
    }

    private void Watcher_Stopped(
        BluetoothLEAdvertisementWatcher sender,
        BluetoothLEAdvertisementWatcherStoppedEventArgs args)
    {
        Log($"Scan stopped: {args.Error}");
    }

    private void TxCharacteristic_ValueChanged(
        GattCharacteristic sender,
        GattValueChangedEventArgs args)
    {
        byte[] data = new byte[args.CharacteristicValue.Length];

        using DataReader reader = DataReader.FromBuffer(args.CharacteristicValue);
        reader.ReadBytes(data);

        string text = Encoding.UTF8.GetString(data);

        ResponseReceived?.Invoke(this, text);
        Log($"< {text.TrimEnd()}");
    }

    private void Device_ConnectionStatusChanged(BluetoothLEDevice sender, object args)
    {
        Log($"Connection status: {sender.ConnectionStatus}");

        bool connected = sender.ConnectionStatus == BluetoothConnectionStatus.Connected;
        ConnectionChanged?.Invoke(this, connected);

        if (!connected && !_manualDisconnectRequested && !_disposed && AutoReconnectEnabled)
        {
            _ = ScheduleReconnectAsync("connection status changed to disconnected");
        }
    }

    private async Task ScheduleReconnectAsync(string reason)
    {
        if (_reconnectInProgress)
            return;

        if (_lastGoodDevice is null)
        {
            Log("Auto-reconnect skipped: no last known good device.");
            return;
        }

        if (_manualDisconnectRequested || _disposed || !AutoReconnectEnabled)
            return;

        _reconnectInProgress = true;
        _isReconnecting = true;

        try
        {
            Log($"Unexpected disconnect detected ({reason}). Auto-reconnect in 2 seconds...");
            ConnectionChanged?.Invoke(this, false);

            await Task.Delay(2000);

            if (_manualDisconnectRequested || _disposed || !AutoReconnectEnabled)
            {
                Log("Auto-reconnect cancelled.");
                return;
            }

            await ConnectCoreAsync(_lastGoodDevice, isReconnect: true);
        }
        finally
        {
            _isReconnecting = false;
            _reconnectInProgress = false;
        }
    }

    private void Log(string message)
    {
        LogMessage?.Invoke(this, $"[{DateTime.Now:HH:mm:ss}] {message}");
    }

    private static string FormatException(Exception ex)
    {
        string message = string.IsNullOrWhiteSpace(ex.Message)
            ? "<empty message>"
            : ex.Message;

        if (ex is COMException comEx)
            return $"{ex.GetType().Name}: {message} HRESULT=0x{comEx.HResult:X8}";

        return $"{ex.GetType().Name}: {message} HResult=0x{ex.HResult:X8}";
    }

    public void Dispose()
    {
        _disposed = true;
        _manualDisconnectRequested = true;
        _ = Task.Run(async () =>
        {
            await _bleLock.WaitAsync();

            try
            {
                await CleanupConnectionUnlockedAsync(logDisconnected: false);
            }
            finally
            {
                _bleLock.Release();
                _bleLock.Dispose();
            }
        });
    }
}