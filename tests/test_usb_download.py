# SPDX-License-Identifier: MIT
"""tools/usb_download.py: the line state it sends restarts the firmware into the download mode,
it finds the download port again by USB serial number, and it hands esptool the right port."""
from pathlib import Path
import sys
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import usb_download  # noqa: E402


class Firmware:
    """The rule of xiaotai_part_usb_console's on_line_state, as its header states it: RTS raised
    with DTR low arms; RTS falling then restarts, into the download mode when DTR is high."""

    def __init__(self):
        self.armed = self.prev_rts = False
        self.restarts = []

    def line_state(self, dtr, rts):
        if not dtr and rts:
            self.armed = True
        elif self.armed and self.prev_rts and not rts:
            self.restarts.append("download" if dtr else "normal")
        elif not rts:
            self.armed = False
        self.prev_rts = rts


class WindowsPort:
    """usbser.sys: a write of DTR sends both lines; a write of RTS alone sends nothing."""

    def __init__(self, firmware):
        self.firmware, self._dtr, self._rts = firmware, False, False

    @property
    def rts(self):
        return self._rts

    @rts.setter
    def rts(self, value):
        self._rts = value

    @property
    def dtr(self):
        return self._dtr

    @dtr.setter
    def dtr(self, value):
        self._dtr = value
        self.firmware.line_state(self._dtr, self._rts)


class LinuxPort(WindowsPort):
    """cdc-acm: every change of either line is sent."""

    @WindowsPort.rts.setter
    def rts(self, value):
        if value != self._rts:
            self._rts = value
            self.firmware.line_state(self._dtr, self._rts)

    @WindowsPort.dtr.setter
    def dtr(self, value):
        if value != self._dtr:
            self._dtr = value
            self.firmware.line_state(self._dtr, self._rts)


def test_request_restarts_into_download():
    for kind in (WindowsPort, LinuxPort):
        firmware = Firmware()
        usb_download.request_download(kind(firmware), sleep=lambda s: None)
        assert firmware.restarts == ["download"], (kind.__name__, firmware.restarts)


def test_terminal_does_not_restart():
    # A terminal raises both lines in one request when it opens and drops both in one when it closes.
    firmware = Firmware()
    for _ in range(2):
        firmware.line_state(True, True)
        firmware.line_state(False, False)
    assert firmware.restarts == []


def test_hard_reset_restarts_normally():
    # esptool's hard reset: an RTS pulse with DTR low.
    firmware = Firmware()
    port = WindowsPort(firmware)
    port.rts, port.dtr = True, False
    port.rts, port.dtr = False, False
    assert firmware.restarts == ["normal"]


def port(device, pid, serial_number, vid=usb_download.ESPRESSIF_VID):
    return SimpleNamespace(device=device, vid=vid, pid=pid, serial_number=serial_number)


def test_find_port():
    mac = "02:00:00:AB:CD:EF"
    ports = [port("COM9", 0x1001, "02:00:00:12:34:56"), port("COM3", 0x7523, mac, vid=0x1A86),
             port("COM46", 0x4001, mac), port("COM45", 0x0020, mac.lower())]
    assert usb_download.find_port(ports, mac, pid=0x4001) == "COM46"
    assert usb_download.find_port(ports, "020000abcdef", exclude_pid=0x4001) == "COM45"
    assert usb_download.find_port(ports[:3], mac, exclude_pid=0x4001) is None
    assert usb_download.find_port(ports, "AA:BB:CC:DD:EE:FF") is None


def test_esptool_command():
    command = usb_download.esptool_command("COM45", ["--chip", "esp32s31", "write-flash", "@flash_args"])
    assert command[1:] == ["-m", "esptool", "--port", "COM45", "--before", "no-reset",
                           "--chip", "esp32s31", "write-flash", "@flash_args"]
    command = usb_download.esptool_command("COM45", ["--before=no-reset", "chip-id"])
    assert command.count("--before") == 0 and command[-2:] == ["--before=no-reset", "chip-id"]


def test_wait():
    calls, now = [], [0.0]
    sleep = lambda s: now.__setitem__(0, now[0] + s)  # noqa: E731
    assert usb_download.wait(lambda: calls.append(1) or (len(calls) == 3 and "x"), 5, sleep, lambda: now[0]) == "x"
    assert usb_download.wait(lambda: None, 1, sleep, lambda: now[0]) is None


if __name__ == "__main__":
    for name, test in sorted(globals().items()):
        if name.startswith("test_"):
            test()
    print("PASS: USB download request, port lookup and esptool hand-over")
