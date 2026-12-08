"""HMI PC: grafik real-time, kirim perintah, uji paket rusak, log CSV.
Jalankan: python hmi.py   (butuh: pyserial, matplotlib)"""
import csv, os, queue, struct, threading, time, tkinter as tk
from collections import deque
from tkinter import ttk, messagebox

import serial, serial.tools.list_ports
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure

import protocol as P

N = 300  # jumlah titik grafik (30 s @10 Hz)


class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("HMI Pengendali Cahaya LDR")
        self.ser, self.parser, self.rxq = None, P.Parser(), queue.Queue()
        self.last_rx, self.csv_f, self.csv_w = 0.0, None, None
        self.t, self.adc, self.sp, self.lux, self.duty = (deque(maxlen=N) for _ in range(5))
        self.last_tlm, self.acks = {}, deque(maxlen=5)
        self._build_ui()
        self.after(100, self._tick)

    # ---------------------------------------------------------------- UI
    def _build_ui(self):
        top = ttk.Frame(self); top.pack(fill="x", padx=6, pady=4)
        self.port = ttk.Combobox(top, width=12, values=[p.device for p in serial.tools.list_ports.comports()])
        self.port.pack(side="left"); ttk.Button(top, text="Connect", command=self.connect).pack(side="left", padx=4)
        self.status = ttk.Label(top, text="Terputus", foreground="red"); self.status.pack(side="left", padx=8)
        self.logvar = tk.BooleanVar()
        ttk.Checkbutton(top, text="Log CSV", variable=self.logvar, command=self.toggle_log).pack(side="right")

        fig = Figure(figsize=(7, 4.5), dpi=100)
        self.ax1, self.ax2 = fig.add_subplot(211), fig.add_subplot(212)
        self.l_adc, = self.ax1.plot([], [], label="LDR (ADC)")
        self.l_sp, = self.ax1.plot([], [], "--", label="Setpoint")
        self.l_duty, = self.ax1.plot([], [], ":", label="Duty x4")
        self.l_lux, = self.ax2.plot([], [], color="tab:green", label="BH1750 (lux)")
        for a in (self.ax1, self.ax2): a.legend(loc="upper left"); a.grid(True)
        self.canvas = FigureCanvasTkAgg(fig, self); self.canvas.get_tk_widget().pack(fill="both", expand=True)

        ctl = ttk.LabelFrame(self, text="Kontrol"); ctl.pack(fill="x", padx=6, pady=4)
        self.e_sp, self.e_kp, self.e_ki = tk.StringVar(value="2000"), tk.StringVar(value="0.5"), tk.StringVar(value="2.0")
        for i, (lbl, var) in enumerate([("Setpoint", self.e_sp), ("Kp", self.e_kp), ("Ki", self.e_ki)]):
            ttk.Label(ctl, text=lbl).grid(row=0, column=2 * i); ttk.Entry(ctl, textvariable=var, width=7).grid(row=0, column=2 * i + 1)
        ttk.Button(ctl, text="Kirim SP", command=lambda: self.send(P.set_sp(int(self.e_sp.get())))).grid(row=1, column=0, columnspan=2)
        ttk.Button(ctl, text="Kirim PI", command=lambda: self.send(P.set_pi(float(self.e_kp.get()), float(self.e_ki.get())))).grid(row=1, column=2, columnspan=2)
        ttk.Button(ctl, text="AUTO", command=lambda: self.send(P.set_mode(False))).grid(row=1, column=4)
        ttk.Button(ctl, text="MANUAL", command=lambda: self.send(P.set_mode(True))).grid(row=1, column=5)
        self.sl = tk.Scale(ctl, from_=0, to=1000, orient="horizontal", label="Duty manual", length=200,
                           command=lambda v: self.send(P.set_duty(int(v)), quiet=True))
        self.sl.grid(row=0, column=6, rowspan=2, padx=8)

        bad = ttk.LabelFrame(self, text="Uji paket rusak (harus ditolak, sistem tetap jalan)"); bad.pack(fill="x", padx=6, pady=4)
        good = P.set_sp(2000)
        tests = [("CRC salah", good[:-1] + bytes([good[-1] ^ 0xFF])), ("LEN=0", bytes([0xAA, 0, 1, 0])),
                 ("LEN=255", bytes([0xAA, 255, 1, 2, 3])), ("Terpotong", good[:3]), ("Byte acak", None)]
        for name, data in tests:
            ttk.Button(bad, text=name, command=lambda d=data: self.send(d if d is not None else os.urandom(24))).pack(side="left", padx=3)
        ttk.Button(bad, text="Banjir 1000 paket rusak", command=self.flood).pack(side="left", padx=3)
        ttk.Button(bad, text="Demo hang (IWDG)", command=lambda: self.send(P.build(P.CMD_HANG))).pack(side="left", padx=3)

        self.info = ttk.Label(self, text="-", font=("Consolas", 10), justify="left"); self.info.pack(fill="x", padx=6, pady=4)

    # --------------------------------------------------------- koneksi
    def connect(self):
        try:
            self.ser = serial.Serial(self.port.get(), 115200, timeout=0.05)
        except Exception as e:
            messagebox.showerror("Serial", str(e)); return
        threading.Thread(target=self._reader, daemon=True).start()

    def send(self, data: bytes, quiet=False):
        if self.ser and self.ser.is_open:
            try: self.ser.write(data)
            except Exception as e:
                if not quiet: messagebox.showerror("Kirim", str(e))

    def flood(self):
        def run():
            for _ in range(1000):
                self.send(os.urandom(int.from_bytes(os.urandom(1), "little") % 30 + 1)); time.sleep(0.002)
            self.send(P.set_sp(int(self.e_sp.get())))      # satu paket valid di akhir -> harus di-ACK
        threading.Thread(target=run, daemon=True).start()

    def _reader(self):
        while self.ser and self.ser.is_open:
            try: data = self.ser.read(64)
            except Exception: break
            self.parser.check_timeout()
            for b in data:
                pkt = self.parser.feed(b)
                if pkt: self.rxq.put(pkt)

    # -------------------------------------------------------- periodik
    def toggle_log(self):
        if self.logvar.get():
            self.csv_f = open(time.strftime("log_%Y%m%d_%H%M%S.csv"), "w", newline="")
            self.csv_w = csv.writer(self.csv_f)
            self.csv_w.writerow(["pc_time", "tick_ms", "adc", "sp", "duty", "lux", "state", "flags", "ok", "crc_err", "len_err", "tmo_err"])
        elif self.csv_f:
            self.csv_f.close(); self.csv_f = self.csv_w = None

    def _tick(self):
        try:
            while True:
                cmd, pl = self.rxq.get_nowait()
                if cmd == P.TLM_DATA and len(pl) == struct.calcsize(P.TLM_FMT):
                    d = struct.unpack(P.TLM_FMT, pl); self.last_tlm, self.last_rx = d, time.time()
                    self.t.append(d[0] / 1000); self.adc.append(d[1]); self.sp.append(d[2])
                    self.duty.append(d[3] * 4); self.lux.append(d[4])
                    if self.csv_w: self.csv_w.writerow([time.time(), *d])
                elif cmd == P.TLM_ACK and len(pl) == 2:
                    self.acks.append(f"cmd 0x{pl[0]:02X} -> {['OK','BAD_LEN','BAD_ARG','UNKNOWN','BUSY'][min(pl[1],4)]}")
        except queue.Empty:
            pass
        alive = time.time() - self.last_rx < 1.0
        self.status.config(text="Terhubung" if alive else "Terputus (tidak ada telemetri)", foreground="green" if alive else "red")
        if self.t:
            for ln, y in ((self.l_adc, self.adc), (self.l_sp, self.sp), (self.l_duty, self.duty)): ln.set_data(self.t, y)
            self.l_lux.set_data(self.t, self.lux)
            for a in (self.ax1, self.ax2): a.relim(); a.autoscale_view()
            self.canvas.draw_idle()
        if self.last_tlm:
            d = self.last_tlm
            self.info.config(text=f"State: {P.STATES[min(d[5],3)]}  flags=0b{d[6]:03b}  (bit0=BH1750 err, bit1=manual, bit2=sensor fault)\n"
                                  f"Firmware : ok={d[7]}  crc_err={d[8]}  len_err={d[9]}  timeout_err={d[10]}\n"
                                  f"HMI parse: ok={self.parser.ok}  crc_err={self.parser.crc_err}\n"
                                  f"ACK terakhir: {' | '.join(self.acks) or '-'}")
        self.after(100, self._tick)


if __name__ == "__main__":
    App().mainloop()
