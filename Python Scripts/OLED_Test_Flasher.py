#!/usr/bin/env python3
"""
OLED_Test Flasher
Team Resurgent - Xbox Hardware
"""

import sys
import os
import threading
import subprocess
import tkinter as tk
from tkinter import ttk, filedialog, messagebox, scrolledtext
from pathlib import Path
from typing import Optional, Tuple

try:
    from serial.tools import list_ports
except ImportError:
    list_ports = None

APP_NAME    = "OLED_Test ESP32 Flasher"
ICON_PATH   = "dc.ico"
DEFAULT_BAUD = "921600"
FLASH_OFFSET = "0x0"

# ============================================================================
# Port Detection
# ============================================================================

def detect_first_esp32() -> Optional[Tuple[str, str]]:
    """
    Score available serial ports and return (port, description) for the best
    candidate. Uses description/hwid substring scoring — no VID:PID hardcoding.
    """
    if list_ports is None:
        return None

    ports = list(list_ports.comports())
    if not ports:
        return None

    prefer = ("usb", "uart", "wch", "silab", "cp210", "ch34", "ftdi", "ch9102")
    ranked = []
    for p in ports:
        score = 0
        desc = f"{p.description or ''} {p.hwid or ''}".lower()
        for sub in prefer:
            if sub in desc:
                score += 1
        ranked.append((score, p))
    ranked.sort(key=lambda x: (-x[0], x[1].device))

    for _, p in ranked:
        return (p.device, p.description or "ESP32-family")
    return None


def get_all_ports():
    """Return list of (device, description) for all serial ports."""
    if list_ports is None:
        return []
    return [(p.device, p.description or p.device) for p in list_ports.comports()]

# ============================================================================
# GUI
# ============================================================================

class FlasherGUI:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title(APP_NAME)
        self.root.geometry("700x540")
        self.root.minsize(600, 440)
        self.root.resizable(True, True)

        if os.path.exists(ICON_PATH):
            try:
                self.root.iconbitmap(ICON_PATH)
            except Exception:
                pass

        self.selected_file: Optional[Path] = None
        self.selected_port = tk.StringVar()

        self._build_ui()
        self._detect_and_show()
        self._auto_find_bin()

    def _build_ui(self):
        # ---- Header ----
        header = tk.Frame(self.root, bg="#2c3e50", height=62)
        header.pack(fill=tk.X)
        header.pack_propagate(False)

        tk.Label(header, text=APP_NAME,
                 font=("Arial", 16, "bold"), bg="#2c3e50", fg="white").pack(pady=(12, 0))
        tk.Label(header, text="Team Resurgent — Darkone83",
                 font=("Arial", 9), bg="#2c3e50", fg="#bdc3c7").pack()

        # ---- Content ----
        content = tk.Frame(self.root, padx=18, pady=16)
        content.pack(fill=tk.BOTH, expand=True)
        content.columnconfigure(0, weight=1)

        # Detected device label
        detect_row = tk.Frame(content)
        detect_row.pack(fill=tk.X, pady=(0, 10))
        tk.Label(detect_row, text="Detected:", width=10, anchor="w").pack(side=tk.LEFT)
        self.detect_label = tk.Label(detect_row, text="(scanning...)", fg="#7f8c8d")
        self.detect_label.pack(side=tk.LEFT)

        # Firmware file
        file_frame = tk.LabelFrame(content, text="Firmware File (.bin)",
                                   font=("Arial", 10, "bold"), padx=10, pady=10)
        file_frame.pack(fill=tk.X, pady=(0, 12))
        self.file_label = tk.Label(file_frame, text="No file selected",
                                   fg="#7f8c8d", anchor="w")
        self.file_label.pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 10))
        tk.Button(file_frame, text="Browse…",
                  command=self._browse, width=12).pack(side=tk.RIGHT)

        # COM port
        port_frame = tk.LabelFrame(content, text="Serial Port",
                                   font=("Arial", 10, "bold"), padx=10, pady=10)
        port_frame.pack(fill=tk.X, pady=(0, 12))
        self.port_combo = ttk.Combobox(port_frame, textvariable=self.selected_port,
                                       state="readonly")
        self.port_combo.pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 8))
        tk.Button(port_frame, text="Rescan",
                  command=self._rescan, width=10).pack(side=tk.LEFT, padx=(0, 6))
        tk.Button(port_frame, text="Auto-Detect",
                  command=self._detect_and_show, width=12).pack(side=tk.RIGHT)

        # Flash button
        self.flash_btn = tk.Button(content, text="Flash ESP32",
                                   command=self._on_flash,
                                   bg="#27ae60", fg="white",
                                   font=("Arial", 13, "bold"),
                                   height=2, cursor="hand2")
        self.flash_btn.pack(fill=tk.X, pady=(0, 12))

        # Log
        log_frame = tk.LabelFrame(content, text="Log",
                                  font=("Arial", 10, "bold"), padx=8, pady=8)
        log_frame.pack(fill=tk.BOTH, expand=True)
        self.log_text = scrolledtext.ScrolledText(
            log_frame, height=10, wrap=tk.WORD, state="disabled",
            font=("Consolas", 9), bg="#1e1e1e", fg="#d4d4d4",
            insertbackground="white"
        )
        self.log_text.pack(fill=tk.BOTH, expand=True)

        # Footer
        tk.Label(self.root, text="© Darkone Customs / Team Resurgent 2025",
                 fg="#aaa", font=("Arial", 8)).pack(pady=(0, 6))

    # ----------------------------------------------------------------
    # Port helpers
    # ----------------------------------------------------------------

    def _populate_ports(self):
        ports = get_all_ports()
        entries = [f"{dev} — {desc}" for dev, desc in ports]
        self.port_combo["values"] = entries if entries else ["No ports found"]
        return entries

    def _rescan(self):
        entries = self._populate_ports()
        if entries:
            self.port_combo.current(0)
            self._log(f"Found {len(entries)} port(s).")
        else:
            self._log("⚠ No serial ports found.")

    def _detect_and_show(self):
        self._populate_ports()
        result = detect_first_esp32()
        if result:
            port, desc = result
            self.detect_label.config(text=f"{desc} @ {port}", fg="#27ae60")
            self._log(f"✓ Auto-detected: {desc} on {port}")
            # Select matching entry in combo
            values = self.port_combo["values"]
            for i, v in enumerate(values):
                if v.startswith(port):
                    self.port_combo.current(i)
                    break
        else:
            self.detect_label.config(text="No ESP32 found — connect and Rescan", fg="#c0392b")
            self._log("⚠ No ESP32 detected. Connect device and click Auto-Detect.")

    def _auto_find_bin(self):
        bins = list(Path(".").glob("*.bin"))
        if len(bins) == 1:
            self._set_file(bins[0])
            self._log(f"✓ Auto-detected firmware: {bins[0].name}")

    def _browse(self):
        fname = filedialog.askopenfilename(
            title="Select ESP32 firmware (.bin)",
            filetypes=[("BIN files", "*.bin"), ("All files", "*.*")]
        )
        if fname:
            self._set_file(Path(fname))

    def _set_file(self, path: Path):
        self.selected_file = path
        self.file_label.config(text=str(path), fg="black")

    # ----------------------------------------------------------------
    # Logging
    # ----------------------------------------------------------------

    def _log(self, message: str):
        self.log_text.config(state="normal")
        self.log_text.insert(tk.END, message + "\n")
        self.log_text.see(tk.END)
        self.log_text.config(state="disabled")
        self.root.update_idletasks()

    # ----------------------------------------------------------------
    # Flashing
    # ----------------------------------------------------------------

    def _on_flash(self):
        if not self.selected_file or not self.selected_file.exists():
            messagebox.showerror(APP_NAME, "Select a valid .bin file first.")
            return

        port_entry = self.selected_port.get()
        if not port_entry or "No ports" in port_entry:
            messagebox.showerror(APP_NAME, "Select a serial port first.")
            return

        port = port_entry.split(" — ")[0].strip()

        self._set_ui_enabled(False)
        self._log("\n" + "=" * 62)
        self._log(f"Flashing: {self.selected_file.name}  →  {port}")
        self._log("=" * 62)

        thread = threading.Thread(
            target=self._flash_worker,
            args=(port, str(self.selected_file)),
            daemon=True
        )
        thread.start()

    def _flash_worker(self, port: str, bin_path: str):
        """
        Run esptool as a subprocess for real-time output streaming.
        No --chip flag: esptool auto-detects (works for ESP32, S3, S2, C3 etc.)
        No --flash_mode/--flash_freq: correct for merged .bin files.
        """
        cmd = [
            sys.executable, "-m", "esptool",
            "--port", port,
            "--baud", DEFAULT_BAUD,
            "write_flash",
            FLASH_OFFSET, bin_path
        ]

        self._log("Running: " + " ".join(cmd))

        try:
            proc = subprocess.Popen(
                cmd,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                bufsize=1,
                universal_newlines=True,
            )
        except FileNotFoundError:
            self._finish_error("Python not found. Run this script with Python.")
            return
        except Exception as e:
            self._finish_error(f"Failed to start esptool: {e}")
            return

        try:
            for line in proc.stdout:
                self.root.after(0, self._log, line.rstrip())
        except Exception as e:
            self.root.after(0, self._log, f"[Reader error] {e}")
        finally:
            proc.wait()

        if proc.returncode == 0:
            self.root.after(0, self._finish_ok)
        else:
            self.root.after(0, self._finish_error,
                            f"esptool exited with code {proc.returncode}")

    def _finish_ok(self):
        self._log("=" * 62)
        self._log("✅ FLASH COMPLETE — device is resetting.")
        self._log("=" * 62)
        self._set_ui_enabled(True)
        try:
            self.root.bell()
        except Exception:
            pass
        messagebox.showinfo(APP_NAME,
                            "Flash complete!\nYour ESP32-S3 should restart automatically.")

    def _finish_error(self, msg: str):
        self._log(f"\n✗ ERROR: {msg}")
        self._log("\nTroubleshooting:")
        self._log("  • Close Arduino IDE Serial Monitor")
        self._log("  • Try a different USB cable")
        self._log("  • Hold BOOT button on ESP32 then click Flash")
        self._log("  • Run:  pip install esptool pyserial")
        self._set_ui_enabled(True)
        messagebox.showerror(APP_NAME, msg)

    def _set_ui_enabled(self, enabled: bool):
        state = "normal" if enabled else "disabled"
        self.flash_btn.config(
            state=state,
            bg="#27ae60" if enabled else "#95a5a6"
        )
        self.port_combo.config(state="readonly" if enabled else "disabled")

# ============================================================================
# Entry point
# ============================================================================

def main():
    if list_ports is None:
        print("pyserial not installed — run:  pip install pyserial esptool")
        input("Press Enter to exit...")
        sys.exit(1)

    root = tk.Tk()
    FlasherGUI(root)
    root.mainloop()

if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)