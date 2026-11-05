#!/usr/bin/env python3
"""USB Serial LED calibration, immediate key input on Linux/macOS."""

import argparse
import os
import select
import sys
import termios
import tty

import serial
from serial.tools import list_ports


def find_port():
    ports = [p.device for p in list_ports.comports()
             if p.vid == 0xCAFE and p.pid == 0x4001]
    if len(ports) != 1:
        raise RuntimeError("Плата не найдена однозначно. Укажи --port /dev/ttyACM0")
    return ports[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="USB Serial port, autodetected by default")
    parser.add_argument("--log", help="Save controller output, including pixel indices, to a file")
    args = parser.parse_args()
    if not sys.stdin.isatty():
        parser.error("Запусти программу в интерактивном терминале")
    fd = sys.stdin.fileno()
    settings = termios.tcgetattr(fd)
    log = open(args.log, "a", encoding="utf-8") if args.log else None
    try:
        port = args.port or find_port()
        with serial.Serial(port, 115200, timeout=0, write_timeout=1) as device:
            print(f"Подключено: {port}", flush=True)
            print("Без Enter: 1/m светомузыка; 2/s круг; 3/f огонь; 4/w вихрь; "
                  "5/a сияние; 6/p кольца; 7/n туман; 8/l молния; 9/b маятник; 0/c столкновение; z затмение; r дождь; h ядро; +/- следующий/предыдущий; "
                  "пробел пауза; ? состояние; t телеметрия; q выход", flush=True)
            tty.setcbreak(fd)
            device.write(b"?")
            while True:
                ready, _, _ = select.select([fd, device.fileno()], [], [])
                if device.fileno() in ready:
                    data = device.read(max(device.in_waiting, 1))
                    if not data:
                        raise RuntimeError("USB Serial отключён")
                    decoded = data.decode("utf-8", errors="replace")
                    if log:
                        log.write(decoded)
                        log.flush()
                    sys.stdout.write(decoded)
                    sys.stdout.flush()
                if fd in ready:
                    keys = os.read(fd, 64)
                    if not keys:
                        break
                    for key in keys:
                        if key in b"qQ":
                            return
                        if key in b"1234567890msfw apnlbczrh? t+-":
                            device.write(bytes([key]))
    except (OSError, RuntimeError, serial.SerialException) as error:
        print(f"\nОшибка: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        pass
    finally:
        if log:
            log.close()
        termios.tcsetattr(fd, termios.TCSADRAIN, settings)
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
