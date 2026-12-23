"""MCP server: lets Claude Code drive the JZ-F407VET6 board over a COM port.

Install:  py -m pip install mcp pyserial pillow
Check without AI (moves the servo to 90):  py servo_mcp.py --test COM5
Check the camera step by step, saves three pictures:  py servo_mcp.py --camera COM5
Port for normal use comes from the SERVO_PORT environment variable.

stdout belongs to the MCP protocol: never print() to it in server mode.
"""
import io
import os
import sys
import threading
import time
import zlib
from pathlib import Path

import serial
from serial.tools import list_ports

try:                                    # mcp 2.x
    from mcp.server.mcpserver import Image, MCPServer
    from mcp.server.mcpserver.exceptions import ToolError
except ImportError:                     # mcp 1.x
    from mcp.server.fastmcp import FastMCP as MCPServer, Image
    from mcp.server.fastmcp.exceptions import ToolError

BAUD = 115200
REPLY_TIMEOUT_S = 2.0
CAMERA_TIMEOUT_S = 8.0                  # sensor init + capture
FRAME_TIMEOUT_S = 10.0                  # 38400 bytes take 3.4 s at 115200
SERVO_SETTLE_S = 1.0                    # let the servo stop before a snapshot
SNAPSHOT_SCALE = 4                      # 160x120 is shown as 640x480
# Outside the repository on purpose: snapshots must not get to GitHub
SNAPSHOT_DIR = Path.home() / "servo_snapshots"

_lock = threading.Lock()
_ser = None
_last_move = 0.0


def _open_port():
    """Open the port on first use, so the server starts without the board."""
    global _ser
    if _ser is None:
        name = os.environ.get("SERVO_PORT")
        if not name:
            found = ", ".join(p.device for p in list_ports.comports()) or "none"
            raise ToolError(f"SERVO_PORT is not set. Ports found: {found}")
        _ser = serial.Serial(name, BAUD, timeout=0.1, write_timeout=1.0)
    return _ser


def _close_port():
    global _ser
    if _ser is not None:
        try:
            _ser.close()
        except Exception:
            pass
        _ser = None


def _exchange(cmd, prefixes, timeout_s):
    """Send one line, return (reply line, bytes received after it).

    The reply is the first line starting with one of prefixes. Other lines
    (Ethernet link messages, boot banner) are skipped. Call with _lock held.
    """
    ser = _open_port()
    ser.reset_input_buffer()
    ser.write((cmd + "\n").encode("ascii"))
    deadline = time.monotonic() + timeout_s
    buf = b""
    while time.monotonic() < deadline:
        buf += ser.read(ser.in_waiting or 1)
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            line = raw.decode("ascii", "replace").strip()
            if line.startswith("ERR "):
                raise ToolError(f"Board rejected '{cmd}': {line}")
            if line.startswith(prefixes):
                return line, buf
    raise ToolError(f"No reply from the board to '{cmd}'. Check power, cable and port.")


def _command(cmd: str, *prefixes: str) -> str:
    """Send one line and return the reply line starting with one of prefixes."""
    with _lock:
        try:
            return _exchange(cmd, prefixes, REPLY_TIMEOUT_S)[0]
        except (serial.SerialException, OSError) as e:
            _close_port()               # reopen on the next call
            raise ToolError(f"Serial port error: {e}") from e


def _read_frame(cmd: str):
    """Run a camera command, return (width, height, RGB565 big-endian bytes)."""
    with _lock:
        try:
            header, data = _exchange(cmd, ("C ",), CAMERA_TIMEOUT_S)
            _, width, height, size, crc = header.split()
            size = int(size)
            deadline = time.monotonic() + FRAME_TIMEOUT_S
            while len(data) < size and time.monotonic() < deadline:
                data += _ser.read(min(size - len(data), _ser.in_waiting or 1))
        except (serial.SerialException, OSError) as e:
            _close_port()
            raise ToolError(f"Serial port error: {e}") from e
        except ValueError as e:
            raise ToolError(f"Unexpected frame header: {header}") from e
    data = data[:size]
    if len(data) < size:
        raise ToolError(f"Frame is incomplete: {len(data)} of {size} bytes")
    if zlib.crc32(data) != int(crc, 16):
        raise ToolError("Frame was damaged on the serial line (CRC error), try again")
    return int(width), int(height), data


def _to_png(width, height, data, name):
    """Convert to an enlarged PNG, save it, return (png bytes, path)."""
    try:
        from PIL import Image as PilImage
    except ImportError as e:
        raise ToolError("Pillow is not installed: py -m pip install pillow") from e
    rgb = bytearray(width * height * 3)
    for i in range(width * height):
        v = (data[2 * i] << 8) | data[2 * i + 1]
        r, g, b = v >> 11, (v >> 5) & 0x3F, v & 0x1F
        rgb[3 * i] = (r << 3) | (r >> 2)
        rgb[3 * i + 1] = (g << 2) | (g >> 4)
        rgb[3 * i + 2] = (b << 3) | (b >> 2)
    img = PilImage.frombytes("RGB", (width, height), bytes(rgb))
    rotate = int(os.environ.get("SNAPSHOT_ROTATE", "0"))    # 0, 90, 180, 270
    if rotate:
        img = img.rotate(-rotate, expand=True)              # clockwise
    img = img.resize((img.width * SNAPSHOT_SCALE, img.height * SNAPSHOT_SCALE),
                     PilImage.BICUBIC)
    out = io.BytesIO()
    img.save(out, "PNG")
    SNAPSHOT_DIR.mkdir(exist_ok=True)
    path = SNAPSHOT_DIR / f"{time.strftime('%Y%m%d_%H%M%S')}_{name}.png"
    path.write_bytes(out.getvalue())
    return out.getvalue(), path


mcp = MCPServer("servo")


@mcp.tool()
def set_angle(degrees: int) -> str:
    """Turn the servo to an absolute angle, 0 to 180 degrees (90 = center).

    The board confirms the command, not the physical position: the servo has
    no feedback. For a relative turn, call get_angle first.
    Also switches auto mode off.
    """
    if not 0 <= degrees <= 180:
        raise ToolError("Angle must be from 0 to 180 degrees")
    global _last_move
    _command(f"S{degrees}", f"OK {degrees}")
    _last_move = time.monotonic()
    return f"Servo commanded to {degrees} degrees"


@mcp.tool()
def get_angle() -> str:
    """Return the last commanded servo angle, or OFF if the servo is released."""
    return _command("S?", "S ")[2:]


@mcp.tool()
def servo_off() -> str:
    """Release the servo: stop the pulses, so it no longer holds its position.

    Also switches auto mode off.
    """
    _command("SOFF", "OK OFF")
    return "Servo released"


@mcp.tool()
def set_auto(degrees: int) -> str:
    """Switch auto mode on: the board itself reacts to the PIR sensor.

    On each new motion the servo turns to 'degrees' (0 to 180); when the PIR
    output drops (about 8 s after the last motion) it returns to 90. The servo
    does not move until the next motion starts. set_angle and servo_off
    switch auto mode off.
    """
    if not 0 <= degrees <= 180:
        raise ToolError("Angle must be from 0 to 180 degrees")
    _command(f"A{degrees}", f"OK A{degrees}")
    return f"Auto mode on: motion -> {degrees} degrees, no motion -> 90"


@mcp.tool()
def auto_off() -> str:
    """Switch auto mode off. The servo stays where it is."""
    _command("AOFF", "OK AOFF")
    return "Auto mode off"


@mcp.tool()
def get_auto() -> str:
    """Return the auto mode angle, or OFF if auto mode is off."""
    return _command("A?", "A ")[2:]


@mcp.tool()
def get_motion() -> str:
    """Read the PIR motion sensor. It stays active about 8 s after motion."""
    return "motion" if _command("P?", "P0", "P1") == "P1" else "no motion"


@mcp.tool()
def get_motion_log() -> str:
    """Return how many motions the board counted and how long ago the last was.

    The board counts every new motion since reset or clear_motion_log,
    whether auto mode is on or off.
    """
    parts = _command("M?", "M ").split()
    if len(parts) != 3:
        raise ToolError(f"Unexpected reply to 'M?': {' '.join(parts)}")
    count, ago = int(parts[1]), int(parts[2])
    if count == 0 or ago < 0:
        return "No motion since reset or last clear"
    return f"{count} motion(s), last one {ago} s ago"


@mcp.tool()
def clear_motion_log() -> str:
    """Reset the board's motion counter and last motion time."""
    _command("MCLR", "OK MCLR")
    return "Motion log cleared"


@mcp.tool()
def get_snapshot():
    """Take a photo with the camera and return it as an image. Takes about 4 s.

    The sensor gives only 160x120 pixels, the picture is enlarged 4 times:
    do not guess small details, faces or text. The camera is fixed or mounted
    on the servo, depending on the user's setup.
    """
    wait = _last_move + SERVO_SETTLE_S - time.monotonic()
    if _last_move and wait > 0:
        time.sleep(wait)
    png, path = _to_png(*_read_frame("C?"), "photo")
    return [Image(data=png, format="png"), f"Saved to {path}"]


def _camera_check():
    """Three steps, so a failure points to its cause."""
    def stats():
        _, samples, lines, low, high, period = _command("CS?", "CS ").split()
        return (f"clocks {samples}, lines {lines}, bytes per line {low}..{high}, "
                f"frame period {period} ms")

    print("1. Computed picture (UART only, camera not used)")
    print("   OK:", _to_png(*_read_frame("CTEST"), "1_test")[1])

    print("2. Colour bars made by the sensor (clock and data wires)")
    try:
        width, height, data = _read_frame("CBAR")
    finally:
        print("  ", stats())
    all_or, all_and = 0, 0xFF
    for byte in data:
        all_or |= byte
        all_and &= byte
    for bit in range(8):
        if not (all_or >> bit) & 1:
            print(f"   WARNING: D{bit} is always 0, check its wire")
        if (all_and >> bit) & 1:
            print(f"   WARNING: D{bit} is always 1, check its wire")
    print("   OK:", _to_png(width, height, data, "2_bars")[1])
    print("   Expected left to right: white, yellow, cyan, green, magenta, red, blue, black")

    print("3. Photo")
    print("   OK:", _to_png(*_read_frame("C?"), "3_photo")[1])
    print("  ", stats())


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--test":
        os.environ["SERVO_PORT"] = sys.argv[2]
        try:
            print(set_angle(90))
            print("Angle:", get_angle())
            print("PIR:", get_motion())
            print("Motion log:", get_motion_log())
        except ToolError as err:
            sys.exit(f"FAILED: {err}")
    elif len(sys.argv) == 3 and sys.argv[1] == "--camera":
        os.environ["SERVO_PORT"] = sys.argv[2]
        try:
            _camera_check()
        except ToolError as err:
            sys.exit(f"FAILED: {err}")
    else:
        mcp.run()
