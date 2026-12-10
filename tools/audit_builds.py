"""Report local build capacity and check normal artifacts for private seed material.

Print sizes and pass/fail only, never secret values or hashes.
"""
from pathlib import Path
import ast
import re
import subprocess

root = Path(__file__).resolve().parents[1]
private_values = []
for name in ("secrets.h", "migration_secrets.h"):
    source = (root / "include" / name).read_text(encoding="utf-8")
    for literal in re.findall(r'(?:WIFI_SSID|WIFI_PASSWORD|OTA_PASSWORD|MIGRATION_RECOVERY_AP_KEY)\s*=\s*("(?:[^"\\]|\\.)*")', source):
        value = ast.literal_eval(literal).encode("utf-8")
        if value:
            private_values.append(value)
if len(private_values) < 3:
    raise SystemExit("Cannot audit private seed literals; inspect their local declaration format.")

size_tool = Path.home() / ".platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-size.exe"
nm_tool = size_tool.with_name("xtensa-lx106-elf-nm.exe")
expected_layout = {"_FS_start": 0x40500000, "_FS_end": 0x405FA000, "_FS_page": 0x100, "_FS_block": 0x2000}
for environment in ("mpuw1801", "mpuw1801_ota", "mpuw1801_migration", "mpuw1801_migration_ota"):
    folder = root / ".pio/build" / environment
    symbols = subprocess.check_output([str(nm_tool), str(folder / "firmware.elf")], text=True)
    layout = {name: int(address, 16) for address, name in re.findall(r"^([0-9a-fA-F]+)\s+A\s+(_FS_\w+)$", symbols, re.MULTILINE)}
    if any(layout.get(name) != value for name, value in expected_layout.items()):
        raise SystemExit(f"FAIL: unexpected filesystem layout in {environment}")
    image = (folder / "firmware.bin").read_bytes()
    if len(image)<4 or image[0]!=0xE9 or image[2]!=3 or image[3]>>4!=4:
        raise SystemExit(f"FAIL: expected a DOUT / 4 MB image header in {environment}")
    listing = subprocess.check_output([str(size_tool), "-A", str(folder / "firmware.elf")], text=True)
    sections = {name: int(size) for name, size in re.findall(r"^(\S+)\s+(\d+)\s+\d+$", listing, re.MULTILINE)}
    ram = sum(sections.get(name, 0) for name in (".data", ".rodata", ".bss"))
    flash = sum(sections.get(name, 0) for name in (".irom0.text", ".text", ".text1", ".data", ".rodata"))
    # Layout: FS begins at flash offset 0x300000; sketch staging starts at its next 4 KiB boundary.
    staging = (layout["_FS_start"] - 0x40200000) - ((len(image) + 4095) & ~4095)
    # Future images must also fit the existing ~1 MiB executable window.
    executable_limit = 1044464
    print(f"{environment}: static RAM={ram}, linked flash={flash}, binary={len(image)}, "
          f"OTA staging={staging}, executable limit={executable_limit}, "
          f"executable headroom={executable_limit-len(image)} bytes")
    print("  Verified LittleFS flash offsets [0x300000, 0x3FA000), size=1024000, page=256, block=8192; DOUT/80 MHz inherited.")
    if "migration" not in environment:
        for artifact in (image, (folder / "firmware.elf").read_bytes()):
            if any(value in artifact for value in private_values):
                raise SystemExit("FAIL: legacy or bootstrap secret present in a normal artifact")
print("PASS: normal BIN and ELF artifacts contain none of the local legacy/bootstrap secret literals.")
