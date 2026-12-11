# SPDX-License-Identifier: MIT
"""Put a board into the ROM download mode over its own USB serial port, without buttons, and
optionally flash it with esptool.

For boards whose only USB port is the chip's USB OTG, which XiaoTai runs as a serial port
(xiaotai_part_usb_console with auto_download, e.g. ESP-Mosaico). The firmware reads the port's
line state the way a USB-to-UART bridge wired to EN (RTS) and the boot pin (DTR) would: RTS
raised with DTR low arms it, RTS falling with DTR high restarts it into the download mode. The
chip then leaves the bus and comes back as the ROM's own USB device, which the computer may name
differently (another COM number on Windows), so esptool alone cannot follow it; this tool finds
it again by its USB serial number (the chip's MAC) and hands that port to esptool.

  python tools/usb_download.py COM46
  python tools/usb_download.py COM46 -- --chip esp32s31 --after watchdog-reset write-flash @flash_args

Arguments after -- go to `python -m esptool`, with --port set to the download port and
--before no-reset unless they name --before themselves.
"""
import argparse
import subprocess
import sys
import time

ESPRESSIF_VID = 0x303A


def normalized(serial_number):
    return (serial_number or "").upper().replace(":", "")


def request_download(port, sleep=time.sleep):
    """Line state for the download restart on an open port (pyserial's Serial). Windows'
    usbser.sys sends the line state to the device only when DTR is written, so DTR is
    written again after each change of RTS."""
    port.rts = True
    port.dtr = False   # arm: DTR low, RTS high
    sleep(0.1)
    port.dtr = True    # both high: still armed
    sleep(0.05)
    port.rts = False
    port.dtr = True    # RTS falls while DTR is high: restart into the download mode


def find_port(ports, serial_number, pid=None, exclude_pid=None):
    """The device name of the listed port with this USB serial number (pyserial ListPortInfo
    objects), only with product id pid when given, never with exclude_pid; None if none."""
    wanted = normalized(serial_number)
    for p in ports:
        if (p.vid == ESPRESSIF_VID and normalized(p.serial_number) == wanted and p.pid != exclude_pid
                and (pid is None or p.pid == pid)):
            return p.device
    return None


def wait(condition, seconds, sleep=time.sleep, clock=time.monotonic):
    end = clock() + seconds
    while True:
        result = condition()
        if result or clock() >= end:
            return result
        sleep(0.1)


def esptool_command(port, extra):
    command = [sys.executable, "-m", "esptool", "--port", port]
    if not any(arg == "--before" or arg.startswith("--before=") for arg in extra):
        command += ["--before", "no-reset"]
    return command + list(extra)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    extra = []
    if "--" in argv:
        at = argv.index("--")
        argv, extra = argv[:at], argv[at + 1:]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("port", help="the board's running serial port, e.g. COM46 or /dev/ttyACM0")
    parser.add_argument("--timeout", type=float, default=15, help="seconds to wait for the download port")
    args = parser.parse_args(argv)

    import serial
    from serial.tools import list_ports

    app = next((p for p in list_ports.comports() if p.device == args.port), None)
    if app is None or not app.serial_number:
        sys.exit(f"{args.port}: 找不到这个口，或它没有 USB 序列号 / no such port, or it has no USB serial number")
    link = serial.Serial()
    link.port, link.baudrate, link.timeout = args.port, 115200, 0.1
    link.dtr = link.rts = False
    link.open()
    try:
        request_download(link)
        time.sleep(0.3)
    finally:
        try:
            link.close()
        except serial.SerialException:
            pass  # the device may have left already

    # The running firmware's device leaves; the download port may come back under the same name.
    gone = wait(lambda: find_port(list_ports.comports(), app.serial_number, pid=app.pid) is None, 10)
    if not gone:
        sys.exit("板子没有重启：固件可能没开自动进下载。手动进：按住 BOOT 再上电 / "
                 "the board did not restart: its firmware may lack auto-download; hold BOOT while powering on")
    rom = wait(lambda: find_port(list_ports.comports(), app.serial_number, exclude_pid=app.pid), args.timeout)
    if not rom:
        sys.exit("下载口没有出现 / no download port appeared")
    print(f"download port: {rom}", flush=True)
    if extra:
        sys.exit(subprocess.call(esptool_command(rom, extra)))
    return 0


if __name__ == "__main__":
    main()
