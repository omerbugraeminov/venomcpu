"""Venom Studio: build, upload and talk to programs on Venom32 from one window.

Run:  double-click sw/VenomStudio.bat
      or:  python sw/tools/venomstudio.py

What it does:
  - builds a .c file (with sw/build.py), or uploads a ready .bin file
  - sends the program to the bootloader over UART and runs it
  - has a built-in terminal: shows what Venom prints, sends what you type
    (no PuTTY needed)

Needs: Python 3 + pyserial (pip install pyserial), and LLVM for building.
"""
import json
import os
import queue
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    serial = None

BAUD = 115200
MAX_PROGRAM = 0xE000  # largest program the bootloader accepts (56 KB)
BANNER = b"bootloader hazir"
HERE = os.path.dirname(os.path.abspath(__file__))
SW = os.path.dirname(HERE)
BUILD_PY = os.path.join(SW, "build.py")
SETTINGS = os.path.join(os.path.expanduser("~"), ".venomstudio.json")

BG, FG, DIM = "#16161a", "#e6e6e6", "#8a8a93"
OK, ERR, INFO = "#5fd068", "#ff6b6b", "#7aa2f7"


class Link:
    """Serial port: reads in the background; the reader pauses during an upload."""

    def __init__(self, on_data):
        self.port = None
        self.on_data = on_data
        self.paused = threading.Event()
        self.idle = threading.Event()
        self.alive = False

    def open(self, name):
        self.port = serial.Serial(name, BAUD, timeout=0.05)
        self.alive = True
        threading.Thread(target=self._reader, daemon=True).start()

    def close(self):
        self.alive = False
        if self.port:
            try:
                self.port.close()
            except Exception:
                pass
        self.port = None

    def _reader(self):
        while self.alive:
            if self.paused.is_set():
                self.idle.set()
                time.sleep(0.01)
                continue
            self.idle.clear()
            try:
                d = self.port.read(self.port.in_waiting or 1)
            except Exception:
                self.alive = False
                self.on_data(None)
                return
            if d:
                self.on_data(d)

    def write(self, data):
        if self.port:
            self.port.write(data)

    def upload(self, data, progress):
        """Bootloader protocol: 'V' + length + data -> 'K' + checksum. Returns (ok, message)."""
        self.paused.set()
        self.idle.clear()
        self.idle.wait(1)          # let the reader finish its current read and stop
        p = self.port
        try:
            p.reset_input_buffer()
            p.write(b"V" + len(data).to_bytes(4, "little"))
            step = 512
            for i in range(0, len(data), step):
                p.write(data[i:i + step])
                progress(min(i + step, len(data)), len(data))
            p.flush()
            deadline = time.time() + 3
            while time.time() < deadline:
                b = p.read(1)
                if b == b"K":
                    got = int.from_bytes(p.read(4), "little")
                    want = sum(data) & 0xFFFFFFFF
                    if got == want:
                        return True, "Upload done, program is running."
                    return False, f"Checksum mismatch (got {got}, expected {want}). Try again."
                if b == b"E":
                    return False, "Program too large (56 KB max)."
            return False, "No answer from Venom. Press S1 on the board and try again."
        finally:
            self.paused.clear()


class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Venom Studio")
        self.geometry("900x620")
        self.minsize(640, 420)
        self.configure(bg=BG)
        self.settings = self._load_settings()
        self.inbox = queue.Queue()
        self.ui = queue.Queue()      # UI updates requested by background threads
        self.link = Link(self.inbox.put)
        self.tail = b""              # last received bytes (to spot the banner)
        self.at_boot = False         # is the bootloader waiting for a command?
        self.pending = None          # job to do once S1 is pressed: ("upload", bytes) / ("run",)
        self.busy = False
        self._build_ui()
        self._refresh_ports()
        self.after(30, self._poll)
        self.protocol("WM_DELETE_WINDOW", self._quit)
        if serial is None:
            self.after(100, self._no_pyserial)

    # ---------- UI ----------
    def _build_ui(self):
        st = ttk.Style(self)
        try:
            st.theme_use("clam")
        except tk.TclError:
            pass
        st.configure(".", background=BG, foreground=FG, fieldbackground="#23232a")
        st.configure("TButton", padding=(10, 5))
        st.configure("Accent.TButton", background="#8b1e2f", foreground="white")
        st.map("Accent.TButton", background=[("active", "#a8253a")])
        st.configure("TLabel", background=BG, foreground=FG)
        st.map("TCombobox", fieldbackground=[("readonly", "#23232a")], foreground=[("readonly", FG)],
               selectbackground=[("readonly", "#23232a")], selectforeground=[("readonly", FG)])
        self.option_add("*TCombobox*Listbox.background", "#23232a")
        self.option_add("*TCombobox*Listbox.foreground", FG)
        st.configure("Dim.TLabel", background=BG, foreground=DIM)

        top = ttk.Frame(self, padding=(10, 10, 10, 4))
        top.pack(fill="x")
        ttk.Label(top, text="Port:").pack(side="left")
        self.port_var = tk.StringVar()
        self.port_box = ttk.Combobox(top, textvariable=self.port_var, width=34, state="readonly")
        self.port_box.pack(side="left", padx=(6, 4))
        ttk.Button(top, text="Refresh", command=self._refresh_ports).pack(side="left")
        self.conn_btn = ttk.Button(top, text="Connect", command=self._toggle_conn)
        self.conn_btn.pack(side="left", padx=(8, 0))
        self.conn_lbl = ttk.Label(top, text="● not connected", style="Dim.TLabel")
        self.conn_lbl.pack(side="left", padx=10)

        row = ttk.Frame(self, padding=(10, 4))
        row.pack(fill="x")
        ttk.Label(row, text="Program:").pack(side="left")
        self.file_var = tk.StringVar(value=self.settings.get("file", ""))
        ttk.Entry(row, textvariable=self.file_var).pack(side="left", fill="x", expand=True, padx=6)
        ttk.Button(row, text="Browse…", command=self._pick_file).pack(side="left")

        btns = ttk.Frame(self, padding=(10, 4, 10, 8))
        btns.pack(fill="x")
        ttk.Button(btns, text="▶  Build & Upload  (F5)", style="Accent.TButton",
                   command=self.build_and_upload).pack(side="left")
        ttk.Button(btns, text="Build only  (F7)", command=self.build_only).pack(side="left", padx=6)
        ttk.Button(btns, text="Run again", command=self.rerun).pack(side="left")
        ttk.Button(btns, text="Clear", command=self.clear).pack(side="right")

        self.term = tk.Text(self, bg="#0d0d10", fg=FG, insertbackground=FG, wrap="char",
                            font=("Consolas", 11) if sys.platform == "win32" else ("Monospace", 11),
                            borderwidth=0, padx=10, pady=8)
        self.term.pack(fill="both", expand=True, padx=10)
        for tag, col in (("ok", OK), ("err", ERR), ("info", INFO), ("dim", DIM)):
            self.term.tag_configure(tag, foreground=col)
        self.term.bind("<Key>", self._on_key)
        self.term.bind("<Control-v>", self._on_paste)

        self.status = ttk.Label(self, text="Ready. Pick the port and press Connect.", style="Dim.TLabel",
                                padding=(10, 6))
        self.status.pack(fill="x")
        self.bind("<F5>", lambda e: self.build_and_upload())
        self.bind("<F7>", lambda e: self.build_only())

    def say(self, text, tag="info"):
        self.term.insert("end", text if text.endswith("\n") else text + "\n", tag)
        self.term.see("end")

    def set_status(self, text):
        self.status.config(text=text)

    def clear(self):
        self.term.delete("1.0", "end")

    # ---------- settings ----------
    def _load_settings(self):
        try:
            with open(SETTINGS, encoding="utf-8") as f:
                return json.load(f)
        except Exception:
            return {}

    def _save_settings(self):
        self.settings["file"] = self.file_var.get()
        self.settings["port"] = self.port_var.get().split(" ")[0]
        try:
            with open(SETTINGS, "w", encoding="utf-8") as f:
                json.dump(self.settings, f)
        except Exception:
            pass

    # ---------- port ----------
    def _refresh_ports(self):
        if serial is None:
            return
        items = []
        for p in serial.tools.list_ports.comports():
            items.append(f"{p.device}  ({p.description})" if p.description else p.device)
        self.port_box["values"] = items
        last = self.settings.get("port", "")
        pick = next((i for i in items if i.split(" ")[0] == last), None)
        if pick is None and items:
            pick = items[0]
        if pick:
            self.port_var.set(pick)

    def _toggle_conn(self):
        if self.link.alive:
            self._disconnect()
        else:
            self._connect()

    def _connect(self):
        if serial is None:
            self._no_pyserial()
            return False
        name = self.port_var.get().split(" ")[0]
        if not name:
            messagebox.showwarning("Venom Studio", "Pick a port first.")
            return False
        try:
            self.link.open(name)
        except Exception as e:
            messagebox.showerror("Venom Studio",
                                 f"Could not open {name}.\n\nClose PuTTY or any other program using the port.\n\n{e}")
            return False
        self.conn_btn.config(text="Disconnect")
        self.conn_lbl.config(text=f"● {name} connected", foreground=OK)
        self.at_boot = False
        self._save_settings()
        self.say(f"[connected to {name}, {BAUD} baud]", "dim")
        self.set_status("Connected. Press S1 on the board to see the bootloader prompt.")
        return True

    def _disconnect(self):
        self.link.close()
        self.conn_btn.config(text="Connect")
        self.conn_lbl.config(text="● not connected", foreground=DIM)
        self.pending = None
        self.say("[disconnected]", "dim")
        self.set_status("Not connected.")

    # ---------- incoming data ----------
    def post(self, fn):
        """Update the window safely from a background thread (Tk runs only on the main thread)."""
        self.ui.put(fn)

    def _poll(self):
        try:
            while True:
                self.ui.get_nowait()()
        except queue.Empty:
            pass
        try:
            while True:
                d = self.inbox.get_nowait()
                if d is None:
                    self._disconnect()
                    self.say("[port closed: was the board unplugged?]", "err")
                    continue
                self._show(d)
                self.tail = (self.tail + d)[-64:]
                if BANNER in self.tail:
                    self.tail = b""
                    self.at_boot = True
                    if self.pending:
                        job, self.pending = self.pending, None
                        self.after(50, lambda j=job: self._do(j))
        except queue.Empty:
            pass
        self.after(30, self._poll)

    def _show(self, data):
        for ch in data.decode("latin-1"):
            if ch == "\r":
                continue
            if ch in "\b\x7f":
                self.term.delete("end-2c")
                continue
            self.term.insert("end", ch)
        self.term.see("end")

    # ---------- keyboard ----------
    def _on_key(self, e):
        if e.state & 0x4 and e.keysym.lower() in ("c", "a"):   # Ctrl+C / Ctrl+A: copy / select
            return None
        if not self.link.alive or self.busy:
            return "break"
        if e.keysym in ("Return", "KP_Enter"):
            ch = "\r"
        elif e.keysym == "BackSpace":
            ch = "\b"
        elif e.char and (e.char.isprintable() or e.char == "\t"):
            ch = e.char
        else:
            return "break"
        self.at_boot = False
        self.link.write(ch.encode("latin-1", "replace"))
        return "break"

    def _on_paste(self, e):
        if self.link.alive and not self.busy:
            try:
                text = self.clipboard_get()
            except tk.TclError:
                return "break"
            # Venom's receiver holds one byte: send slowly so nothing is lost
            data = text.replace("\n", "\r").encode("latin-1", "replace")
            threading.Thread(target=self._slow_send, args=(data,), daemon=True).start()
        return "break"

    def _slow_send(self, data):
        for i in range(len(data)):
            self.link.write(data[i:i + 1])
            time.sleep(0.003)

    # ---------- build ----------
    def _pick_file(self):
        start = os.path.dirname(self.file_var.get()) or os.path.join(SW, "examples")
        p = filedialog.askopenfilename(initialdir=start, title="Choose a program",
                                       filetypes=[("C or bin", "*.c *.bin"), ("All files", "*.*")])
        if p:
            self.file_var.set(p)
            self._save_settings()

    def _compile(self, path):
        """Builds a .c file or reads a .bin as is. Returns bytes or None."""
        if not path or not os.path.exists(path):
            messagebox.showwarning("Venom Studio", "Choose a .c or .bin file first.")
            return None
        if path.lower().endswith(".bin"):
            return open(path, "rb").read()
        name = os.path.splitext(os.path.basename(path))[0]
        self.say(f"Building {os.path.basename(path)}", "info")
        self.set_status("Building…")
        self.update_idletasks()
        flags = subprocess.CREATE_NO_WINDOW if sys.platform == "win32" else 0
        r = subprocess.run([sys.executable, BUILD_PY, path], capture_output=True, text=True,
                           cwd=os.path.dirname(SW), creationflags=flags)
        out = (r.stdout + r.stderr).strip()
        if r.returncode:
            self.say(out or "Build failed.", "err")
            self.set_status("Build failed, see above.")
            return None
        binpath = os.path.join(SW, "build", name + ".bin")
        data = open(binpath, "rb").read()
        self.say(f"Built: {len(data)} bytes", "ok")
        return data

    def build_only(self):
        if not self.busy and self._compile(self.file_var.get()) is not None:
            self.set_status("Build done.")

    # ---------- upload ----------
    def build_and_upload(self):
        if self.busy:
            return
        self._save_settings()
        data = self._compile(self.file_var.get())
        if data is None:
            return
        if len(data) > MAX_PROGRAM:
            self.say(f"Program too large: {len(data)} bytes ({MAX_PROGRAM} max).", "err")
            return
        if not self.link.alive and not self._connect():
            return
        self._request(("upload", data))

    def rerun(self):
        if self.busy:
            return
        if not self.link.alive and not self._connect():
            return
        self._request(("run",))

    def _request(self, job):
        if self.at_boot:
            self._do(job)
        else:
            self.pending = job
            self.say("Press S1 (reset) on the board so Venom returns to the bootloader…", "info")
            self.set_status("Waiting for S1…")

    def _do(self, job):
        self.at_boot = False
        if job[0] == "run":
            self.link.write(b"R")
            self.set_status("Program restarted.")
            return
        data = job[1]
        self.busy = True
        self.set_status(f"Sending: 0 / {len(data)} bytes")

        def progress(n, total):
            self.post(lambda: self.set_status(f"Sending: {n} / {total} bytes"))

        def work():
            t0 = time.time()
            ok, msg = self.link.upload(data, progress)
            dt = time.time() - t0

            def done():
                self.busy = False
                self.say(msg + (f"  ({dt:.1f} s)" if ok else ""), "ok" if ok else "err")
                self.set_status(msg)
                self.term.focus_set()
            self.post(done)

        threading.Thread(target=work, daemon=True).start()

    # ---------- other ----------
    def _no_pyserial(self):
        if messagebox.askyesno("Venom Studio",
                               "pyserial is not installed (needed for the serial port).\n\nInstall it now?\n"
                               "(pip install pyserial)"):
            r = subprocess.run([sys.executable, "-m", "pip", "install", "pyserial"],
                               capture_output=True, text=True)
            if r.returncode == 0:
                messagebox.showinfo("Venom Studio", "Installed. Close and reopen Venom Studio.")
            else:
                messagebox.showerror("Venom Studio", "Install failed:\n\n" + (r.stderr or r.stdout)[-800:])

    def _quit(self):
        self._save_settings()
        self.link.close()
        self.destroy()


if __name__ == "__main__":
    App().mainloop()
