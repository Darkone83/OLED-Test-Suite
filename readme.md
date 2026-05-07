# OLED Test

<div align=center>
  <img src="https://github.com/Darkone83/OLED-Test-Suite/blob/main/img/OLED_Test.png" width=175> <img src="https://github.com/Darkone83/OLED-Test-Suite/blob/main/img/Darkone83.png" width=300>
</div>

Dual US2066 20×4 OLED display tester for the **Waveshare ESP32-S3 Zero**. Exercises two displays simultaneously on independent I2C buses with full BLE and serial control interfaces.

**Team Resurgent** — Xbox Hardware Diagnostics

---

## Hardware

| Item | Detail |
|------|--------|
| MCU | [Waveshare ESP32-S3 Zero](https://www.waveshare.com/esp32-s3-zero.htm) |
| Display 0 | US2066 20×4 OLED — Bus 0 SDA=GPIO6, SCL=GPIO7 |
| Display 1 | US2066 20×4 OLED — Bus 1 SDA=GPIO8, SCL=GPIO9 |
| Status LED | Onboard RGB NeoPixel — GPIO21 |

### Display Addressing

Each display is on its own dedicated I2C bus. On boot both buses are probed at **0x3C then 0x3D** — whichever responds is used. The detected address is reported in `*:INFO:STATUS` and shown on the display at startup.

The standard convention for US2066 modules is ADDR pin low/floating = **0x3C** (primary), ADDR pin pulled high = **0x3D** (secondary). Because the buses are independent, two identical displays at 0x3C work without any address conflict.

---

## Requirements

| Requirement | Detail |
|-------------|--------|
| Arduino IDE | 2.x |
| Board package | **ESP32 Arduino by Espressif 3.x** — select *Waveshare ESP32-S3-Zero* |
| Library | **NimBLE-Arduino** by h2zero — install via Library Manager |

> **Note:** The ESP32 Arduino 3.x Bluedroid BLE stack has a confirmed GATT service discovery bug that prevents Windows and most BLE clients from connecting. This firmware uses NimBLE as a drop-in replacement which resolves the issue completely.

---

## Installation

```
git clone https://github.com/TeamResurgent/OLED_Test.git
```

Open `OLED_Test/OLED_Test.ino` in Arduino IDE, select your board and port, upload.

---

## RGB LED Status

| Color | Meaning |
|-------|---------|
| White — solid | Booting |
| Purple — blinking | Scanning I2C buses |
| Green — solid | Display 0 only found |
| Blue — solid | Display 1 only found |
| Cyan — solid | Both displays found |
| Yellow — blinking | Running test pattern |
| Rainbow — breathing | BLE client connected |
| Red — solid | No displays found |

---

## Serial Interface

**115200 baud.** Non-blocking — LED animation and BLE remain live at all times.

### Serial-Only Commands

| Command | Description |
|---------|-------------|
| `help` | Command reference |
| `help <topic>` | Detailed help for: `serial` `format` `display` `test` `config` `query` |
| `status` | Firmware version, uptime, display state, BLE state |
| `ping` | Returns `PONG v1.1.0` — confirms port is alive |
| `start` | Start auto-test cycle |
| `stop` | Stop auto-test cycle |
| `blank` | Stop auto-test and clear both displays |
| `demo` | Run built-in demo sequence |
| `reboot` | Flush serial and restart device |

### BLE / Serial Command Format

> **Target prefix is required on all commands below.**

```
[target]:[command]:[params]

0  = Display 0 only
1  = Display 1 only
*  = Both displays

e.g.  *:INFO:STATUS    *:CLEAR    0:DISPLAY:OFF    1:TEST:CHECKER
```

Commands are case-sensitive (uppercase). Terminate with `\n` or `\r\n`. Responses: `OK` or `ERROR: <reason>`.

### Display

```
0:WRITE:row,col,text     Write text — row 0-3, col 0-19
*:CLEAR                  Clear all rows
0:READ:ALL               Dump display 0 content
1:READ:ALL               Dump display 1 content
*:DISPLAY:ON             Turn display on
*:DISPLAY:OFF            Turn display off (buffer preserved)
```

### Test Patterns

```
*:TEST:FILL:X            Fill all cells with character X
*:TEST:CHECKER           Checkerboard pattern
*:TEST:CHARSET           ASCII 0x20-0x7E character map
*:TEST:NUMBERS           0-9 repeating fill
*:TEST:ALPHABET          A-Z repeating fill
*:TEST:ALIGN             Column ruler — use to verify row order
*:TEST:ROWTEST           Row label test
*:TEST:SCROLL:text       Scroll text across row 1
*:TEST:CONTRAST          Sweep contrast 0→255→0, restore 127
*:TEST:CURSOR            Hardware cursor blink (5 seconds)
*:TEST:PIXELS            All cells filled — tests all pixel columns
```

### Configuration

```
0:CONFIG:CONTRAST:n      Set contrast 0-255
0:CONFIG:ROWMAP:STD      Standard row mapping  (0x00, 0x40, 0x14, 0x54)
0:CONFIG:ROWMAP:SEQ      Sequential            (0x00, 0x20, 0x40, 0x60)
0:CONFIG:ROWMAP:ALT      Alternative           (0x00, 0x20, 0x14, 0x34)
0:CONFIG:OFFSET:n        Column offset
0:CONFIG:INVERT:ON       Invert pixels (0xA7)
0:CONFIG:INVERT:OFF      Normal pixels (0xA6)
```

### Query

```
*:INFO:STATUS            JSON status — displays, firmware, uptime
*:INFO:VERSION           Firmware version string
```

Example `INFO:STATUS` response:
```json
{
  "display0": {"connected": true,  "addr": "0x3C", "sda": 6, "scl": 7, "rows": 4, "cols": 20},
  "display1": {"connected": false},
  "firmware": "1.1.0",
  "uptime": "00:03:42"
}
```

---

## BLE Interface

| Property | Value |
|----------|-------|
| Device name | `OLED_Test` |
| BLE stack | NimBLE-Arduino by h2zero |
| Service | Nordic UART `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` |
| RX (write) | `6E400002-B5A3-F393-E0A9-E50E24DCCA9E` |
| TX (notify) | `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` |
| Security | Just Works — no PIN, no bonding |
| MTU | 517 bytes |

The BLE command set is identical to serial. On connect, auto-test stops and the display shows a connected message. On disconnect, auto-test resumes after 3 seconds.

---

## Auto-Test Mode

Starts on boot if at least one display is detected. Cycles every 3 seconds:

`FILL → CHECKER → CHARSET → NUMBERS → ALPHABET → ALIGN → ROWTEST`

Pauses on BLE connect, resumes on disconnect. Any serial command stops it — send `start` to resume.

---

## Troubleshooting

**Red LED / no displays detected**
- Check SDA/SCL not swapped
- Both addresses (0x3C and 0x3D) are probed automatically — no config needed unless using an unusual address
- Check display power supply voltage

**Rows in wrong order**
- Send `*:TEST:ALIGN` — all 4 rows should show `0123456789abcdefghij` in order
- If not, cycle through `0:CONFIG:ROWMAP:STD`, `SEQ`, `ALT` until correct

**BLE not found by client**
- Confirm serial output shows `BLE READY - OLED_Test`
- Remove device from Windows Bluetooth settings if listed — stale pairing state causes connection failures
- Confirm NimBLE-Arduino is installed, not the built-in BLE library

**BLE connects then immediately drops**
- Ensure the NimBLE-Arduino library is installed — the built-in Bluedroid stack on ESP32 Arduino 3.x has a GATT discovery bug that causes this exact symptom

**Serial not responding**
- Confirm 115200 baud and CDC enabled in board settings
- Send `ping` — should return `PONG v1.1.0` within 100ms

---

## Project Structure

```
OLED_Test/
├── OLED_Test.ino            Main sketch — setup, loop, serial handler
├── config.h                 Pin definitions, baud rate, firmware version
├── us2066.h / .cpp          US2066 OLED driver
├── display_manager.h / .cpp Dual display orchestration and bus isolation
├── led_stat.h / .cpp        RGB LED state machine with breathing rainbow
├── ble_commands.h / .cpp    NimBLE Nordic UART service
├── test_patterns.h / .cpp   11 test pattern implementations
└── README.md                Local firmware reference
```

---

## Changelog

### v1.2.0
- Added new Animation test mode
- Updated US2066 instruction set
- Patched Flashing Script

### v1.1.0
- Migrated to NimBLE-Arduino — resolves GATT discovery failures on ESP32 Arduino 3.x
- Breathing RGB rainbow LED while BLE client is connected
- Non-blocking serial input — main loop never stalls
- New commands: `ping`, `blank`, `reboot`, `help <topic>`, `DISPLAY:ON/OFF`, `CONFIG:INVERT`, `INFO:VERSION`
- `INFO:STATUS` now includes firmware version and uptime
- Auto-detected I2C address now reported correctly in status JSON
- Auto-test serial output removed — console clean for PC app use

### v1.0.0
- Initial release

---

## License

Team Resurgent — All rights reserved.
