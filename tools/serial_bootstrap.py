"""Explicit physical serial bootstrap; never echo a key or reset serial control lines.

This utility sends INITIALIZE, which may format the LittleFS partition. It is
not run by builds. Only run it when deliberately initializing the device.
"""
import argparse
import ast
import getpass
from pathlib import Path
import re
import sys
import time
import warnings

import serial


def recovery_key(path):
    if path is None:
        try:
            with warnings.catch_warnings():
                warnings.simplefilter("error", getpass.GetPassWarning)
                value = getpass.getpass("Recovery password (12-63 characters; 16 random letters/digits recommended; not echoed): ")
        except (getpass.GetPassWarning, EOFError):
            raise ValueError("Secure terminal input unavailable; use --key-file with the ignored private header.") from None
    else:
        try:
            source = path.read_text(encoding="utf-8")
            matches = re.findall(r'MIGRATION_RECOVERY_AP_KEY\s*=\s*("(?:[^"\\]|\\.)*")\s*;', source)
            if len(matches) != 1:
                raise ValueError()
            value = ast.literal_eval(matches[0])
        except (OSError, UnicodeError, ValueError, SyntaxError):
            raise ValueError("Cannot read recovery key declaration; inspect the local header privately.") from None
    if (not isinstance(value, str) or not 12 <= len(value) <= 63
            or any(not 32 <= ord(c) <= 126 for c in value)
            or value == "REPLACE_WITH_PRIVATE_RANDOM_KEY"):
        raise ValueError("Recovery password must contain 12-63 printable ASCII characters; 16 random letters/digits are recommended. The template value is not allowed.")
    return value


def initialize(connection, key, timeout=30, clock=time.monotonic):
    """Send one non-echoing command and accept only known, secret-free acknowledgements."""
    connection.reset_input_buffer()
    command = ("INITIALIZE " + key + "\n").encode("ascii")
    if connection.write(command) != len(command):
        return False
    deadline = clock() + timeout
    while clock() < deadline:
        # Bound each line. Do not print raw serial data: an echoed command might contain a key.
        line = connection.read_until(b"\n", 512).strip()
        if line == b"Storage initialized; reboot pending.":
            return True
        if (line in (b"Initialization failed.", b"Maintenance command refused.")
                or line.startswith(b"[maintenance] Command refused:")):
            return False
    return False


def main(argv=None):
    parser = argparse.ArgumentParser(description="Explicit LittleFS bootstrap over physical serial; never performs a firmware upload")
    parser.add_argument("--port", default="COM3")
    parser.add_argument("--key-file", type=Path, help="Ignored local header containing MIGRATION_RECOVERY_AP_KEY; omitted means a hidden prompt")
    parser.add_argument("--initialize", action="store_true", required=True,
                        help="Explicitly initialize unmounted/pristine LittleFS; may replace its contents")
    args = parser.parse_args(argv)
    try:
        key = recovery_key(args.key_file)
    except ValueError as error:
        parser.exit(2, str(error) + "\n")

    print("Close other serial monitors. Keep the board powered only by the programmer; no household AC.")
    print("INITIALIZE may format the LittleFS partition. It refuses mounted existing configuration.")
    try:
        # Set both lines BEFORE opening the port; do not issue a boot/reset pulse.
        connection = serial.Serial(port=None, baudrate=115200, timeout=0.25, write_timeout=2)
        connection.dtr = False
        connection.rts = False
        connection.port = args.port
        with connection:
            input("After successful boot, hold the device button for about 5 seconds, RELEASE before 15 seconds, then press Enter here: ")
            success = initialize(connection, key)
    except (serial.SerialException, OSError):
        parser.exit(2, "Serial operation failed. Check COM3, monitor ownership, and the programmer connection.\n")
    if not success:
        parser.exit(1, "Initialization was refused, failed, or timed out. Reopen the runtime maintenance window and inspect secret-free firmware diagnostics.\n")
    print("Device acknowledged initialization. Reconnect the serial monitor and verify the independent reboot and network state.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
