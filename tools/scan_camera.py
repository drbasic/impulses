#!/usr/bin/env python3
"""Capture one fixed-camera frame per global LED, plus a dark baseline."""
import argparse
import time
from pathlib import Path
import cv2
import serial
from serial.tools import list_ports

parser = argparse.ArgumentParser()
parser.add_argument('--camera',type=int,default=2)
parser.add_argument('--out',type=Path,default=Path('calibration/camera_scan_low'))
args=parser.parse_args()
args.out.mkdir(parents=True,exist_ok=True)
ports=[p.device for p in list_ports.comports() if p.vid==0xcafe and p.pid==0x4001]
if len(ports)!=1: raise RuntimeError(f'Expected one controller, found {ports}')
camera=cv2.VideoCapture(args.camera,cv2.CAP_V4L2)
if not camera.isOpened(): raise RuntimeError('Camera unavailable')
camera.set(cv2.CAP_PROP_FRAME_WIDTH,1280);camera.set(cv2.CAP_PROP_FRAME_HEIGHT,720)
camera.set(cv2.CAP_PROP_AUTO_EXPOSURE,1)
camera.set(cv2.CAP_PROP_EXPOSURE,3)

def capture(path):
    for _ in range(5):
        ok,frame=camera.read()
        if not ok: raise RuntimeError('Camera frame failed')
    if not cv2.imwrite(str(path),frame): raise RuntimeError('Image write failed')

def command(port,key,expected):
    port.write(key)
    deadline=time.monotonic()+3
    while time.monotonic()<deadline:
        line=port.readline().decode(errors='replace').strip()
        if line==expected: return
    raise RuntimeError(f'No controller acknowledgement {expected}')
try:
    with serial.Serial(ports[0],115200,timeout=.2,write_timeout=2,exclusive=True) as port:
        time.sleep(.5);port.reset_input_buffer()
        command(port,b't','SCAN BACKGROUND')
        capture(args.out/'background.jpg')
        for i in range(413):
            command(port,b'0' if i==0 else b'n',f'SCAN {i}')
            capture(args.out/f'{i:03d}.jpg')
            if i%25==0: print(f'Captured {i+1}/413',flush=True)
        command(port,b'z','SCAN BACKGROUND')
finally:
    camera.set(cv2.CAP_PROP_AUTO_EXPOSURE,3)
    camera.release()
print('Capture complete',flush=True)
