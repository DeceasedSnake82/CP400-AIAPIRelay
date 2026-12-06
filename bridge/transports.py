"""Byte transports between the laptop and the calculator.

usb    - the calculator's USB port while Claude Chat has it open (pyusb + libusb)
serial - the calculator's 3-pin link port through a USB-serial adapter (pyserial)
tcp    - the host simulator in calc/host (no hardware)
"""
import select
import socket
import sys

CASIO_VID = 0x07CF


class TransportClosed(Exception):
    """The device went away; the caller should reopen."""


class TransportUnavailable(Exception):
    """Nothing to connect to yet (device not plugged in, port missing...)."""


# ---------------------------------------------------------------- USB

def _usb_backend():
    """Prefer the libusb bundled by the `libusb-package` wheel (needed on Windows)."""
    try:
        import libusb_package  # type: ignore
        return libusb_package.get_libusb1_backend()
    except Exception:
        return None


def _import_usb():
    try:
        import usb.core  # noqa: F401
        import usb.util  # noqa: F401
        return usb
    except ImportError:
        sys.exit("pyusb is not installed: pip install pyusb libusb-package")


def describe_usb():
    """Human-readable dump of every CASIO USB device (for --probe)."""
    usb = _import_usb()
    devs = list(usb.core.find(find_all=True, idVendor=CASIO_VID, backend=_usb_backend()) or [])
    if not devs:
        return "No CASIO USB device (vendor 07cf) found.\n" \
               "Is the cable plugged in and Claude Chat running on the calculator?"
    lines = []
    for d in devs:
        lines.append(f"Device {d.idVendor:04x}:{d.idProduct:04x} bus {d.bus} addr {d.address} "
                     f"class {d.bDeviceClass:02x} speed {getattr(d, 'speed', '?')}")
        for attr in ("manufacturer", "product", "serial_number"):
            try:
                lines.append(f"  {attr}: {getattr(d, attr)}")
            except Exception as e:  # string descriptors need permissions on some systems
                lines.append(f"  {attr}: <{e.__class__.__name__}>")
        try:
            for cfg in d:
                lines.append(f"  config {cfg.bConfigurationValue}")
                for intf in cfg:
                    lines.append(f"    interface {intf.bInterfaceNumber} alt {intf.bAlternateSetting} "
                                 f"class {intf.bInterfaceClass:02x}/{intf.bInterfaceSubClass:02x}/"
                                 f"{intf.bInterfaceProtocol:02x}")
                    for ep in intf:
                        kind = ["control", "isochronous", "bulk", "interrupt"][ep.bmAttributes & 3]
                        direction = "IN " if ep.bEndpointAddress & 0x80 else "OUT"
                        lines.append(f"      endpoint 0x{ep.bEndpointAddress:02x} {direction} {kind} "
                                     f"max {ep.wMaxPacketSize}")
        except Exception as e:
            lines.append(f"  (could not read configuration: {e})")
    return "\n".join(lines)


class UsbTransport:
    name = "usb"

    def __init__(self, vid=CASIO_VID, pid=None, interface=None, verbose=False):
        self.vid, self.pid, self.want_intf, self.verbose = vid, pid, interface, verbose
        self.dev = None

    def open(self):
        usb = _import_usb()
        import usb.core
        import usb.util
        kw = {"idVendor": self.vid, "backend": _usb_backend(), "find_all": True}
        if self.pid is not None:
            kw["idProduct"] = self.pid
        devs = list(usb.core.find(**kw) or [])
        if not devs:
            raise TransportUnavailable("no CASIO USB device")
        storage_only = False
        for dev in devs:
            try:
                cfg = dev.get_active_configuration()
            except usb.core.USBError:
                try:
                    dev.set_configuration()
                    cfg = dev.get_active_configuration()
                except usb.core.USBError as e:
                    raise TransportUnavailable(f"cannot configure {dev.idVendor:04x}:{dev.idProduct:04x}: {e}")
            for intf in cfg:
                if self.want_intf is not None and intf.bInterfaceNumber != self.want_intf:
                    continue
                if intf.bInterfaceClass == 0x08:  # mass storage: that's the "USB flash" mode
                    storage_only = True
                    continue
                ep_in = ep_out = None
                for ep in intf:
                    if (ep.bmAttributes & 3) != 2:  # bulk only
                        continue
                    if ep.bEndpointAddress & 0x80:
                        ep_in = ep_in or ep
                    else:
                        ep_out = ep_out or ep
                if ep_in is None or ep_out is None:
                    continue
                n = intf.bInterfaceNumber
                try:
                    if dev.is_kernel_driver_active(n):
                        dev.detach_kernel_driver(n)
                except (NotImplementedError, usb.core.USBError):
                    pass
                try:
                    usb.util.claim_interface(dev, n)
                except usb.core.USBError as e:
                    raise TransportUnavailable(
                        f"cannot claim USB interface {n} of {dev.idVendor:04x}:{dev.idProduct:04x}: {e} "
                        "(Linux: add the udev rule from docs/SETUP.md; Windows: install WinUSB with Zadig)")
                self.dev, self.intf, self.ep_in, self.ep_out = dev, n, ep_in, ep_out
                self.packet = ep_in.wMaxPacketSize or 64
                return (f"USB {dev.idVendor:04x}:{dev.idProduct:04x} interface {n} "
                        f"IN 0x{ep_in.bEndpointAddress:02x} OUT 0x{ep_out.bEndpointAddress:02x}")
        if storage_only:
            raise TransportUnavailable(
                "the calculator is in USB storage mode - eject it on the PC, then start Claude Chat "
                "on the calculator (it opens the USB port itself)")
        raise TransportUnavailable("CASIO device has no bulk IN/OUT interface (run with --probe and report it)")

    def read(self, timeout_ms=50):
        import usb.core
        try:
            data = self.ep_in.read(self.packet * 16, timeout=timeout_ms)
            return bytes(data)
        except usb.core.USBTimeoutError:
            return b""
        except usb.core.USBError as e:
            if getattr(e, "errno", None) in (110, 60, 10060) or "timed out" in str(e).lower():
                return b""
            raise TransportClosed(str(e))

    def write(self, data):
        import usb.core
        try:
            self.ep_out.write(data, timeout=2000)
        except usb.core.USBError as e:
            raise TransportClosed(str(e))

    def close(self):
        if self.dev is not None:
            import usb.util
            try:
                usb.util.release_interface(self.dev, self.intf)
                usb.util.dispose_resources(self.dev)
            except Exception:
                pass
        self.dev = None


# ---------------------------------------------------------------- serial

class SerialTransport:
    name = "serial"

    def __init__(self, port, baud=115200):
        self.port, self.baud, self.ser = port, baud, None

    def open(self):
        try:
            import serial  # type: ignore
        except ImportError:
            sys.exit("pyserial is not installed: pip install pyserial")
        if not self.port:
            from serial.tools import list_ports  # type: ignore
            ports = [p.device for p in list_ports.comports()]
            raise TransportUnavailable("pass --port (available: " + (", ".join(ports) or "none") + ")")
        try:
            self.ser = serial.Serial(self.port, self.baud, timeout=0.05, write_timeout=2)
        except serial.SerialException as e:
            raise TransportUnavailable(str(e))
        return f"serial {self.port} @ {self.baud}"

    def read(self, timeout_ms=50):
        import serial  # type: ignore
        try:
            self.ser.timeout = timeout_ms / 1000
            n = max(1, self.ser.in_waiting)
            return self.ser.read(n)
        except serial.SerialException as e:
            raise TransportClosed(str(e))

    def write(self, data):
        import serial  # type: ignore
        try:
            self.ser.write(data)
        except serial.SerialException as e:
            raise TransportClosed(str(e))

    def close(self):
        if self.ser:
            self.ser.close()
        self.ser = None


# ---------------------------------------------------------------- TCP (simulator)

class TcpTransport:
    name = "tcp"

    def __init__(self, port=7878, host="127.0.0.1"):
        self.addr = (host, port)
        self.srv = None
        self.conn = None

    def open(self):
        if self.srv is None:
            self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            self.srv.bind(self.addr)
            self.srv.listen(1)
        r, _, _ = select.select([self.srv], [], [], 1.0)
        if not r:
            raise TransportUnavailable(f"waiting for the simulator on {self.addr[0]}:{self.addr[1]}")
        self.conn, peer = self.srv.accept()
        self.conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        return f"simulator {peer[0]}:{peer[1]}"

    def read(self, timeout_ms=50):
        r, _, _ = select.select([self.conn], [], [], timeout_ms / 1000)
        if not r:
            return b""
        try:
            data = self.conn.recv(4096)
        except OSError as e:
            raise TransportClosed(str(e))
        if not data:
            raise TransportClosed("simulator disconnected")
        return data

    def write(self, data):
        try:
            self.conn.sendall(data)
        except OSError as e:
            raise TransportClosed(str(e))

    def close(self):
        if self.conn:
            self.conn.close()
        self.conn = None
