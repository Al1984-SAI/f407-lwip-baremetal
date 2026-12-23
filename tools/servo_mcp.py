"""MCP server: lets Claude Code drive the JZ-F407VET6 board over a COM port.

Install:  py -m pip install mcp pyserial
Check without AI (moves the servo to 90):  py servo_mcp.py --test COM5
Port for normal use comes from the SERVO_PORT environment variable.

stdout belongs to the MCP protocol: never print() to it in server mode.
"""
import os
import sys
import threading
import time

import serial
from serial.tools import list_ports

try:                                    # mcp 2.x
    from mcp.server.mcpserver import MCPServer
    from mcp.server.mcpserver.exceptions import ToolError
except ImportError:                     # mcp 1.x
    from mcp.server.fastmcp import FastMCP as MCPServer
    from mcp.server.fastmcp.exceptions import ToolError

BAUD = 115200
REPLY_TIMEOUT_S = 2.0

_lock = threading.Lock()
_ser = None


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


def _command(cmd: str, *prefixes: str) -> str:
    """Send one line and return the reply line starting with one of prefixes.

    Other lines (Ethernet link messages, boot banner) are skipped.
    """
    with _lock:
        try:
            ser = _open_port()
            ser.reset_input_buffer()
            ser.write((cmd + "\n").encode("ascii"))
            deadline = time.monotonic() + REPLY_TIMEOUT_S
            buf = b""
            while time.monotonic() < deadline:
                buf += ser.read(ser.in_waiting or 1)
                while b"\n" in buf:
                    raw, buf = buf.split(b"\n", 1)
                    line = raw.decode("ascii", "replace").strip()
                    if line in ("ERR RANGE", "ERR CMD"):
                        raise ToolError(f"Board rejected '{cmd}': {line}")
                    if line.startswith(prefixes):
                        return line
        except (serial.SerialException, OSError) as e:
            _close_port()               # reopen on the next call
            raise ToolError(f"Serial port error: {e}") from e
    raise ToolError(f"No reply from the board to '{cmd}'. Check power, cable and port.")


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
    _command(f"S{degrees}", f"OK {degrees}")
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
    else:
        mcp.run()
