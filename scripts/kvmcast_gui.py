#!/usr/bin/env python3
# Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt.
"""Lightweight native-widget KVMCast sender (Python/Tk, macOS/Windows/Linux)."""
import queue
import re
import threading
import tkinter as tk
from tkinter import ttk, messagebox, filedialog
from kvmcast_share import share_media
from kvmcast_sender import Options, discover, run_cast, PORT

class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("KVMCast Sender 0.7 Beta 1")
        self.geometry("650x620");self.minsize(540,560)
        self.configure(bg="#101010")
        self.messages=queue.Queue();self.stop_event=None;self.worker=None;self.devices=[]
        style=ttk.Style(self)
        style.theme_use("clam")
        style.configure(".",background="#101010",foreground="#ededed",fieldbackground="#242424",bordercolor="#424242",font=("TkDefaultFont",11))
        style.configure("TFrame",background="#101010")
        style.configure("TLabel",background="#101010",foreground="#ededed")
        style.configure("Muted.TLabel",foreground="#ababab")
        style.configure("Title.TLabel",font=("TkDefaultFont",24,"bold"))
        style.configure("TButton",background="#242424",foreground="#eeeeee",padding=(11,8))
        style.map("TButton",background=[("active","#353535"),("disabled","#202020")],foreground=[("disabled","#777777")])
        style.configure("Primary.TButton",background="#e8e8e8",foreground="#101010",padding=(15,9))
        style.map("Primary.TButton",background=[("active","#cfcfcf"),("disabled","#555555")],foreground=[("disabled","#888888")])
        style.configure("TCombobox",fieldbackground="#242424",background="#242424",foreground="#eeeeee",arrowcolor="#dddddd")
        style.map("TCombobox",fieldbackground=[("readonly","#242424")],foreground=[("readonly","#eeeeee")])
        style.configure("TCheckbutton",background="#101010",foreground="#ededed")
        self.option_add("*TCombobox*Listbox.background","#242424")
        self.option_add("*TCombobox*Listbox.foreground","#eeeeee")
        wrap=ttk.Frame(self,padding=(24,18));wrap.pack(fill="both",expand=True)
        wrap.columnconfigure(1,weight=1)
        ttk.Label(wrap,text="KVMCast",style="Title.TLabel").grid(row=0,column=0,columnspan=2,sticky="w")
        ttk.Label(wrap,text="Cast to a receiver on your local network",style="Muted.TLabel").grid(row=1,column=0,columnspan=2,sticky="w",pady=(0,16))
        ttk.Label(wrap,text="Receivers").grid(row=2,column=0,sticky="nw",pady=6)
        discover_row=ttk.Frame(wrap);discover_row.grid(row=2,column=1,sticky="ew");discover_row.columnconfigure(0,weight=1)
        self.receiver=tk.StringVar(value="")
        self.receiver_list=ttk.Combobox(discover_row,textvariable=self.receiver,state="readonly")
        self.receiver_list.grid(row=0,column=0,sticky="ew",padx=(0,8))
        self.receiver_list.bind("<<ComboboxSelected>>",self.choose_receiver)
        self.scan=ttk.Button(discover_row,text="Find",command=self.scan_devices);self.scan.grid(row=0,column=1)
        self.host=tk.StringVar();self.port=PORT
        self.pin=tk.StringVar()
        self.codec=tk.StringVar(value="Automatic")
        self.res=tk.StringVar(value="Auto (low latency)")
        self.fps=tk.StringVar(value="15")
        self.source=tk.StringVar(value="Screen")
        self.audio=tk.StringVar(value="Off")
        self.audio_device=tk.StringVar()
        self.legacy=tk.BooleanVar(value=False)
        self.res_box=ttk.Combobox(wrap,textvariable=self.res,
            values=("Auto (low latency)","480 × 270","480 × 300","480 × 360","640 × 360","640 × 400","640 × 480","854 × 480","960 × 540","960 × 600","1024 × 768","1280 × 720","1280 × 800","1280 × 960","1280 × 1024"),state="normal")
        fields=[
            ("Receiver address",ttk.Entry(wrap,textvariable=self.host)),
            ("Pairing code",ttk.Entry(wrap,textvariable=self.pin,show="•")),
            ("Video codec",ttk.Combobox(wrap,textvariable=self.codec,values=("Automatic","H.264","JPEG","Lossless"),state="readonly")),
            ("Resolution / max size",self.res_box),
            ("Frame rate",ttk.Combobox(wrap,textvariable=self.fps,values=("5","10","15","20","25","30"),state="readonly")),
            ("Source",ttk.Combobox(wrap,textvariable=self.source,values=("Screen","Test pattern"),state="readonly")),
            ("Audio",ttk.Combobox(wrap,textvariable=self.audio,values=("Off","Test tone","Selected input"),state="readonly")),
            ("Input device (optional)",ttk.Entry(wrap,textvariable=self.audio_device)),
        ]
        self.fields=[self.receiver_list,self.scan]
        for row,(label,widget) in enumerate(fields,3):
            ttk.Label(wrap,text=label).grid(row=row,column=0,sticky="w",padx=(0,12),pady=5)
            widget.grid(row=row,column=1,sticky="ew",pady=4)
            self.fields.append(widget)
        self.legacy_box=ttk.Checkbutton(wrap,text="Compatibility mode for Casting OS 0.4",variable=self.legacy)
        self.legacy_box.grid(row=11,column=0,columnspan=2,sticky="w",pady=(10,6));self.fields.append(self.legacy_box)
        self.status=tk.StringVar(value="Ready. Choose a receiver or enter its IP address.")
        ttk.Label(wrap,textvariable=self.status,wraplength=540,style="Muted.TLabel").grid(row=12,column=0,columnspan=2,sticky="ew",pady=(7,10))
        buttons=ttk.Frame(wrap);buttons.grid(row=13,column=0,columnspan=2,sticky="ew")
        self.connect=ttk.Button(buttons,text="Start casting",style="Primary.TButton",command=self.start)
        self.connect.pack(side="left",fill="x",expand=True,padx=(0,6))
        self.share=ttk.Button(buttons,text="Share media",command=self.send_media);self.share.pack(side="left",padx=6)
        self.disconnect=ttk.Button(buttons,text="Stop",command=self.stop,state="disabled")
        self.disconnect.pack(side="left",padx=(6,0))
        ttk.Label(wrap,text="Unencrypted media • trusted LAN only",style="Muted.TLabel").grid(row=14,column=0,columnspan=2,sticky="w",pady=(10,0))
        self.protocol("WM_DELETE_WINDOW",self.close)
        self.after(80,self.dispatch)
        self.after(200,self.scan_devices)
    def scan_devices(self):
        self.scan.configure(state="disabled")
        self.status.set("Searching your local network…")
        def worker():
            try:self.messages.put(("devices",discover()))
            except OSError as exc:self.messages.put(("scan_error",str(exc)))
        threading.Thread(target=worker,daemon=True).start()
    def choose_receiver(self,event=None):
        i=self.receiver_list.current()
        if i<0 or i>=len(self.devices):return
        d=self.devices[i];self.host.set(d.address);self.port=d.port
        if d.busy:self.status.set("This receiver is currently busy.")
        else:self.status.set("Receiver selected. Enter the pairing code shown on its screen.")
    def set_running(self,value):
        self.connect.configure(state="disabled" if value else "normal")
        self.share.configure(state="disabled" if value else "normal")
        self.disconnect.configure(state="normal" if value else "disabled")
        for w in self.fields:
            w.configure(state="disabled" if value else "readonly" if isinstance(w,ttk.Combobox) and w is not self.res_box else "normal")
    def start(self):
        host=self.host.get().strip();pin=self.pin.get().strip()
        if not host or len(pin)!=8 or not pin.isascii() or not pin.isdigit():
            self.status.set("Enter the receiver address and its eight-digit pairing code.");return
        auto=self.res.get()=="Auto (low latency)"
        if auto:w,h=640,480
        else:
            m=re.fullmatch(r"\s*(\d+)\s*[xX×]\s*(\d+)\s*",self.res.get())
            if not m:
                self.status.set("Enter a custom resolution as width x height, or select a preset.");return
            w,h=map(int,m.groups())
            if not 2<=w<=1280 or not 2<=h<=1024:
                self.status.set("Custom resolution: 2–1280 wide and 2–1024 high.");return
        a={"Off":"off","Test tone":"demo","Selected input":"input"}[self.audio.get()]
        if self.legacy.get() and a!="off":
            self.status.set("Audio is unavailable in 0.4 compatibility mode.");return
        if a=="input" and not messagebox.askokcancel("Record selected audio input","The chosen recording input will be transmitted to the receiver. Use only an input you intend to share. Continue?"):
            return
        opts=Options(host=host,port=self.port,pin=pin,width=w,height=h,fps=float(self.fps.get()),
            codec={"Automatic":"auto","H.264":"h264","JPEG":"jpeg","Lossless":"lossless"}[self.codec.get()],
            demo=self.source.get()=="Test pattern",audio=a,audio_device=self.audio_device.get().strip(),legacy=self.legacy.get(),auto_size=auto)
        self.pin.set("");self.stop_event=threading.Event();self.set_running(True);self.status.set("Connecting…")
        def worker():
            try:run_cast(opts,self.stop_event,lambda x:self.messages.put(("status",x)));self.messages.put(("finished","Disconnected."))
            except Exception as exc:self.messages.put(("finished",str(exc)))
        self.worker=threading.Thread(target=worker,daemon=True);self.worker.start()
    def send_media(self):
        host=self.host.get().strip();pin=self.pin.get().strip()
        if not host or not re.fullmatch(r"[0-9]{8}",pin):
            self.status.set("Enter the receiver address and its eight-digit pairing code.");return
        path=filedialog.askopenfilename(title="Share media",filetypes=[("Media", "*.jpg *.jpeg *.png *.webp *.bmp *.gif *.wav *.mp3 *.flac *.ogg *.mp4 *.mkv *.webm"),("All files","*")])
        if not path:return
        if not messagebox.askokcancel("Share media","Send this file to the selected receiver on your trusted local network? The receiver must approve it. The transfer is not encrypted."):return
        self.pin.set("");self.stop_event=threading.Event();self.set_running(True)
        def worker():
            try:
                share_media(host,pin,path,stop=self.stop_event,status=lambda x:self.messages.put(("status",x)))
                self.messages.put(("finished","Media saved."))
            except Exception as exc:self.messages.put(("finished",str(exc)))
        self.worker=threading.Thread(target=worker,daemon=True);self.worker.start()
    def stop(self):
        if self.stop_event:self.stop_event.set()
        self.status.set("Stopping…")
        self.disconnect.configure(state="disabled")
    def dispatch(self):
        try:
            while True:
                kind,data=self.messages.get_nowait()
                if kind=="devices":
                    self.devices=data;self.receiver_list["values"]=[f"{x.name} — {x.address}"+(" (busy)" if x.busy else "") for x in data]
                    self.scan.configure(state="normal")
                    if data:self.receiver_list.current(0);self.choose_receiver()
                    else:self.status.set("No receivers found. Enter the IP address manually.")
                elif kind=="scan_error":self.scan.configure(state="normal");self.status.set("Discovery unavailable: "+data)
                elif kind=="status":self.status.set(data)
                elif kind=="finished":self.set_running(False);self.status.set(data);self.worker=None
        except queue.Empty:pass
        self.after(80,self.dispatch)
    def close(self):
        if self.stop_event:self.stop_event.set()
        self.destroy()

if __name__=="__main__":
    App().mainloop()
