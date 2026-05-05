OLED Tester - BLE Connect Patch

Copy these files into your existing WPF project:

/Models/BleDeviceInfo.cs
/Services/BleUartService.cs
/MainWindow.xaml
/MainWindow.xaml.cs

Important project setting:
Your .csproj needs to target a Windows TFM so the Windows BLE APIs are available.

Recommended TargetFramework:

<TargetFramework>net8.0-windows10.0.19041.0</TargetFramework>

Example .csproj body:

<Project Sdk="Microsoft.NET.Sdk">

  <PropertyGroup>
    <OutputType>WinExe</OutputType>
    <TargetFramework>net8.0-windows10.0.19041.0</TargetFramework>
    <Nullable>enable</Nullable>
    <ImplicitUsings>enable</ImplicitUsings>
    <UseWPF>true</UseWPF>
  </PropertyGroup>

</Project>

Expected flow:
1. Run the ESP32 firmware and make sure it is advertising as OLED_Test.
2. Run OLED Tester.
3. Click Scan.
4. Select OLED_Test.
5. Click Connect.
6. Use Status or Clear to validate BLE writes.
7. Use Raw Mode rows to write to the display.

Notes:
- The app scans by BLE advertisement local name: OLED_Test.
- It connects to the Nordic UART service UUID.
- It writes newline-terminated commands to RX.
- It subscribes to TX notify responses.
