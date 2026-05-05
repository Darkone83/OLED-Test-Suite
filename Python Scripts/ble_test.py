#!/usr/bin/env python3
"""
OLED_Test BLE Python Client
"""

import asyncio
import sys

try:
    from bleak import BleakClient, BleakScanner
except ImportError:
    import subprocess
    subprocess.check_call([sys.executable, "-m", "pip", "install", "bleak"])
    from bleak import BleakClient, BleakScanner

SERVICE_UUID = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
RX_UUID      = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
TX_UUID      = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"
DEVICE_NAME  = "OLED_Test"

async def scan(timeout=15):
    """Scan and show ALL devices, auto-select OLED_Test"""
    print(f"\nScanning {timeout}s - showing ALL devices...\n")

    found = {}

    def callback(device, adv):
        if device.address not in found:
            found[device.address] = device
            name = device.name or "Unknown"
            marker = " <-- TARGET" if DEVICE_NAME.lower() in name.lower() else ""
            print(f"  [{len(found):2d}] {device.address}  {name}{marker}")

    scanner = BleakScanner(detection_callback=callback)
    await scanner.start()
    await asyncio.sleep(timeout)
    await scanner.stop()

    if not found:
        print("No devices found at all - is Bluetooth on?")
        return None

    # Auto-select target if found
    for addr, dev in found.items():
        if dev.name and DEVICE_NAME.lower() in (dev.name or "").lower():
            print(f"\nAuto-selected: {dev.name} [{addr}]")
            return addr

    # Manual selection
    print(f"\n{DEVICE_NAME} not found by name.")
    print("Enter device number to connect anyway, or address directly:")
    devices = list(found.values())
    choice = input("> ").strip()

    try:
        idx = int(choice) - 1
        if 0 <= idx < len(devices):
            return devices[idx].address
    except ValueError:
        if ":" in choice:
            return choice.upper()

    return None


async def connect_and_run(address):
    print(f"\nConnecting to {address}...")

    def notification_handler(sender, data):
        print(f"\n<<< {data.decode('utf-8', errors='replace').rstrip()}")

    try:
        print("  Opening BleakClient...")
        async with BleakClient(address, timeout=20) as client:
            print(f"  Connected: {client.is_connected}")
            print("\nServices found:")
            for svc in client.services:
                print(f"  {svc.uuid}")
                for ch in svc.characteristics:
                    print(f"    {ch.uuid}  [{', '.join(ch.properties)}]")

            try:
                await client.start_notify(TX_UUID, notification_handler)
                print("\nSubscribed to TX notifications")
            except Exception as e:
                print(f"\nCould not subscribe to TX: {type(e).__name__}: {e}")

            print("\nReady - type commands (e.g. 0:WRITE:0,0,Hello) or 'quit'")
            loop = asyncio.get_event_loop()

            def input_thread():
                while True:
                    try:
                        cmd = input("OLED> ")
                        if cmd.lower() == "quit":
                            asyncio.run_coroutine_threadsafe(client.disconnect(), loop)
                            break
                        asyncio.run_coroutine_threadsafe(
                            client.write_gatt_char(RX_UUID, (cmd + "\n").encode()),
                            loop
                        )
                        print(f">>> {cmd}")
                    except (EOFError, KeyboardInterrupt):
                        break

            import threading
            t = threading.Thread(target=input_thread, daemon=True)
            t.start()

            while client.is_connected and t.is_alive():
                await asyncio.sleep(0.2)

            print("\nDisconnected")

    except Exception as e:
        import traceback
        print(f"\nConnection failed: {type(e).__name__}: {e}")
        print("Full traceback:")
        traceback.print_exc()


async def main():
    print("=" * 50)
    print("OLED_Test BLE Client")
    print("=" * 50)

    address = await scan()
    if not address:
        return

    try:
        await connect_and_run(address)
    except Exception as e:
        import traceback
        print(f"\nError: {type(e).__name__}: {e}")
        print("\nFull traceback:")
        traceback.print_exc()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nCancelled")