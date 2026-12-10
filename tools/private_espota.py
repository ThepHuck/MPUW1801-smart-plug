"""OTA upload entry point. Invoked only by an explicitly authorized upload target.

Load the installed framework's transport, but never put auth in argv or use its
debug option logger (which prints the password in core 3.1.2).
"""
import argparse
from configparser import ConfigParser, Error as ConfigError
import importlib.util
import logging
from pathlib import Path
import random
import sys


def main(argv=None):
    parser = argparse.ArgumentParser(description="Private ESP8266 firmware uploader")
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--ip", required=True)
    parser.add_argument("-f", "--file", type=Path, required=True)
    parser.add_argument("--port", type=int, default=8266)
    parser.add_argument("--host-ip", default="0.0.0.0")
    parser.add_argument("--host-port", type=int)
    args = parser.parse_args(argv)
    settings = ConfigParser(interpolation=None)
    try:
        settings.read(args.project / "secrets.ini", encoding="utf-8")
    except (ConfigError, OSError, UnicodeError):
        parser.exit(2, "Cannot parse local secrets.ini; inspect it privately.\n")
    password = settings.get("secrets", "ota_password", fallback="")
    if not password or password == "YOUR_OTA_PASSWORD":
        parser.exit(2, "Set the running firmware's OTA password in ignored secrets.ini.\n")
    if not args.file.is_file():
        parser.exit(2, "Firmware file unavailable.\n")
    spec = importlib.util.spec_from_file_location("framework_espota", args.tool)
    transport = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(transport)
    logging.basicConfig(level=logging.WARNING)
    transport.PROGRESS = True
    return transport.serve(args.ip, args.host_ip, args.port,
                           args.host_port or random.randint(10000, 60000),
                           password, str(args.file), transport.FLASH)


if __name__ == "__main__":
    sys.exit(main())
