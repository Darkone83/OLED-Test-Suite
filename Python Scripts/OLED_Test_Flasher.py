#!/usr/bin/env python3
"""
OLED_Test Flasher - GUI Version
Auto-installs dependencies and provides GUI for flashing ESP32
"""

import sys
import subprocess
import os
import threading
from pathlib import Path

# ============================================================================
# Dependency Auto-Installer
# ============================================================================

def check_and_install_dependencies():
    """Check for required packages and install if missing"""
    required = {
        'esptool': 'esptool',
        'serial': 'pyserial'
    }
    
    missing = []
    
    for module, package in required.items():
        try:
            __import__(module)
        except ImportError:
            missing.append(package)
    
    if missing:
        print(f"Installing missing dependencies: {', '.join(missing)}")
        for package in missing:
            try:
                subprocess.check_call([sys.executable, '-m', 'pip', 'install', package, '--quiet'])
                print(f"✓ {package} installed")
            except subprocess.CalledProcessError:
                print(f"✗ Failed to install {package}")
                print(f"  Please run: pip install {package}")
                return False
    
    return True

# Install dependencies before importing GUI
if not check_and_install_dependencies():
    input("\nPress Enter to exit...")
    sys.exit(1)

# Now safe to import
import esptool
import serial.tools.list_ports as list_ports
import tkinter as tk
from tkinter import ttk, filedialog, messagebox, scrolledtext

# ============================================================================
# ESP32 Flasher GUI
# ============================================================================

class FlasherGUI:
    def __init__(self, root):
        self.root = root
        self.root.title("OLED_Test ESP32 Flasher")
        self.root.geometry("600x500")
        self.root.resizable(False, False)
        
        self.bin_file = None
        self.selected_port = tk.StringVar()
        
        self.create_widgets()
        self.refresh_ports()
        self.auto_find_bin()
    
    def create_widgets(self):
        # Header
        header = tk.Frame(self.root, bg="#2c3e50", height=60)
        header.pack(fill=tk.X)
        header.pack_propagate(False)
        
        title = tk.Label(header, text="OLED_Test ESP32 Flasher", 
                        font=("Arial", 16, "bold"), bg="#2c3e50", fg="white")
        title.pack(pady=15)
        
        subtitle = tk.Label(header, text="Team Resurgent - Xbox Hardware", 
                           font=("Arial", 9), bg="#2c3e50", fg="#bdc3c7")
        subtitle.place(x=10, y=40)
        
        # Main content
        content = tk.Frame(self.root, padx=20, pady=20)
        content.pack(fill=tk.BOTH, expand=True)
        
        # Firmware file selection
        file_frame = tk.LabelFrame(content, text="Firmware File (.bin)", 
                                  font=("Arial", 10, "bold"), padx=10, pady=10)
        file_frame.pack(fill=tk.X, pady=(0, 15))
        
        self.file_label = tk.Label(file_frame, text="No file selected", 
                                   fg="#7f8c8d", anchor="w")
        self.file_label.pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 10))
        
        browse_btn = tk.Button(file_frame, text="Browse...", 
                              command=self.browse_file, width=12)
        browse_btn.pack(side=tk.RIGHT)
        
        # COM Port selection
        port_frame = tk.LabelFrame(content, text="ESP32 Serial Port", 
                                  font=("Arial", 10, "bold"), padx=10, pady=10)
        port_frame.pack(fill=tk.X, pady=(0, 15))
        
        self.port_combo = ttk.Combobox(port_frame, textvariable=self.selected_port, 
                                       state="readonly", width=40)
        self.port_combo.pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 10))
        
        refresh_btn = tk.Button(port_frame, text="Refresh", 
                               command=self.refresh_ports, width=12)
        refresh_btn.pack(side=tk.RIGHT)
        
        # Flash button
        self.flash_btn = tk.Button(content, text="Flash ESP32", 
                                  command=self.start_flash,
                                  bg="#27ae60", fg="white", 
                                  font=("Arial", 12, "bold"),
                                  height=2, cursor="hand2")
        self.flash_btn.pack(fill=tk.X, pady=(0, 15))
        
        # Status/Log output
        log_frame = tk.LabelFrame(content, text="Status", 
                                 font=("Arial", 10, "bold"), padx=10, pady=10)
        log_frame.pack(fill=tk.BOTH, expand=True)
        
        self.log_text = scrolledtext.ScrolledText(log_frame, height=10, 
                                                  wrap=tk.WORD, state='disabled',
                                                  font=("Consolas", 9))
        self.log_text.pack(fill=tk.BOTH, expand=True)
        
        self.log("Ready. Select firmware and port, then click Flash.")
    
    def log(self, message):
        """Add message to log window"""
        self.log_text.config(state='normal')
        self.log_text.insert(tk.END, message + "\n")
        self.log_text.see(tk.END)
        self.log_text.config(state='disabled')
        self.root.update()
    
    def auto_find_bin(self):
        """Automatically find .bin file in current directory"""
        bin_files = list(Path('.').glob('*.bin'))
        if len(bin_files) == 1:
            self.bin_file = bin_files[0]
            self.file_label.config(text=str(self.bin_file), fg="black")
            self.log(f"✓ Auto-detected: {self.bin_file.name}")
    
    def browse_file(self):
        """Open file browser to select .bin file"""
        filename = filedialog.askopenfilename(
            title="Select Firmware Binary",
            filetypes=[("Binary files", "*.bin"), ("All files", "*.*")]
        )
        if filename:
            self.bin_file = Path(filename)
            self.file_label.config(text=str(self.bin_file), fg="black")
            self.log(f"✓ Selected: {self.bin_file.name}")
    
    def refresh_ports(self):
        """Scan for available serial ports"""
        ports = list(list_ports.comports())
        
        if not ports:
            self.port_combo['values'] = ["No ports found"]
            self.port_combo.current(0)
            self.log("⚠ No serial ports detected. Connect your ESP32.")
            return
        
        # ESP32 VID:PID detection
        esp32_ids = [
            (0x10C4, 0xEA60),  # CP210x
            (0x1A86, 0x7523),  # CH340
            (0x0403, 0x6001),  # FTDI
            (0x1A86, 0x55D4),  # CH9102
        ]
        
        port_list = []
        auto_selected = None
        
        for port in ports:
            desc = f"{port.device} - {port.description}"
            port_list.append(desc)
            
            # Auto-select ESP32 if found
            if port.vid and port.pid and (port.vid, port.pid) in esp32_ids:
                auto_selected = desc
        
        self.port_combo['values'] = port_list
        
        if auto_selected:
            self.port_combo.set(auto_selected)
            self.log(f"✓ ESP32 detected: {auto_selected}")
        else:
            self.port_combo.current(0)
            self.log(f"Found {len(port_list)} serial port(s)")
    
    def start_flash(self):
        """Start flashing in a separate thread"""
        # Validation
        if not self.bin_file or not self.bin_file.exists():
            messagebox.showerror("Error", "Please select a valid .bin file")
            return
        
        if not self.selected_port.get() or "No ports" in self.selected_port.get():
            messagebox.showerror("Error", "Please select a COM port")
            return
        
        # Extract port name (COM3 from "COM3 - Silicon Labs...")
        port = self.selected_port.get().split(' - ')[0]
        
        # Disable button during flash
        self.flash_btn.config(state='disabled', bg="#95a5a6")
        self.log("\n" + "=" * 60)
        self.log(f"Starting flash: {self.bin_file.name} → {port}")
        self.log("=" * 60)
        
        # Run flash in thread to keep GUI responsive
        thread = threading.Thread(target=self.flash_esp32, args=(port,))
        thread.daemon = True
        thread.start()
    
    def flash_esp32(self, port):
        """Flash the ESP32 (runs in separate thread)"""
        try:
            # Prepare esptool arguments
            args = [
                '--chip', 'esp32',
                '--port', port,
                '--baud', '921600',
                '--before', 'default_reset',
                '--after', 'hard_reset',
                'write_flash',
                '-z',
                '--flash_mode', 'dio',
                '--flash_freq', '80m',
                '--flash_size', 'detect',
                '0x0', str(self.bin_file)
            ]
            
            self.log(f"Connecting to {port}...")
            
            # Run esptool
            original_stdout = sys.stdout
            original_stderr = sys.stderr
            
            class LogRedirector:
                def __init__(self, log_func):
                    self.log_func = log_func
                def write(self, text):
                    if text.strip():
                        self.log_func(text.rstrip())
                def flush(self):
                    pass
            
            sys.stdout = LogRedirector(self.log)
            sys.stderr = LogRedirector(self.log)
            
            try:
                esptool.main(args)
            finally:
                sys.stdout = original_stdout
                sys.stderr = original_stderr
            
            self.log("=" * 60)
            self.log("✅ FLASH COMPLETE!")
            self.log("Device should restart automatically.")
            self.log("If not, press the RST button on your ESP32.")
            self.log("=" * 60)
            
            self.root.after(0, lambda: messagebox.showinfo("Success", 
                "Flash complete!\n\nYour ESP32 should restart automatically."))
            
        except Exception as e:
            self.log(f"\n✗ ERROR: {str(e)}")
            self.log("\nTroubleshooting:")
            self.log("- Close Arduino IDE Serial Monitor")
            self.log("- Try a different USB cable")
            self.log("- Press and hold BOOT button during flash")
            
            self.root.after(0, lambda: messagebox.showerror("Flash Failed", 
                f"Error: {str(e)}\n\nCheck the log for details."))
        
        finally:
            # Re-enable button
            self.root.after(0, lambda: self.flash_btn.config(
                state='normal', bg="#27ae60"))

# ============================================================================
# Main
# ============================================================================

def main():
    root = tk.Tk()
    app = FlasherGUI(root)
    root.mainloop()

if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        print("\nCancelled by user")
        sys.exit(0)