import argparse
import json
import struct
import subprocess
from pathlib import Path


def packed_version(major, minor, patch, build):
    return (major << 24) | (minor << 16) | (patch << 4) | build


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dll", required=True, type=Path)
    parser.add_argument("--readobj", required=True, type=Path)
    args = parser.parse_args()

    result = subprocess.run(
        [str(args.readobj), "--coff-exports", str(args.dll)],
        check=True,
        capture_output=True,
        text=True,
    )
    exports = result.stdout
    required_exports = ["F4SEPlugin_Query", "F4SEPlugin_Load", "F4SEPlugin_Version"]
    missing_exports = [name for name in required_exports if name not in exports]
    if missing_exports:
        raise SystemExit(f"Missing exports: {missing_exports}")

    expected = {
        "data_version": 1,
        "plugin_version": packed_version(1, 1, 0, 0),
        "address_independence": 1 << 2,
        "structure_independence": 1 << 2,
        "compatible_versions": [
            packed_version(1, 10, 163, 0),
            packed_version(1, 11, 240, 0),
            0,
        ],
    }

    data = args.dll.read_bytes()
    metadata = None
    for name_offset in (i for i in range(len(data)) if data.startswith(b"StarrySkies\0", i)):
        start = name_offset - 8
        if start < 0 or start + 0x45C > len(data):
            continue
        candidate = data[start:start + 0x45C]
        if struct.unpack_from("<I", candidate, 0)[0] != expected["data_version"]:
            continue
        if struct.unpack_from("<I", candidate, 4)[0] != expected["plugin_version"]:
            continue
        if candidate[0x108:0x108 + 9] != b"DGerry83\0":
            continue
        if struct.unpack_from("<I", candidate, 0x208)[0] != expected["address_independence"]:
            continue
        if struct.unpack_from("<I", candidate, 0x20C)[0] != expected["structure_independence"]:
            continue
        versions = struct.unpack_from("<3I", candidate, 0x210)
        if versions != tuple(expected["compatible_versions"]):
            continue
        metadata = candidate
        break

    if metadata is None:
        raise SystemExit("Valid OG/AE PluginVersionData not found")

    print(json.dumps({
        "dll": str(args.dll),
        "exports": required_exports,
        "plugin": "StarrySkies",
        "author": "DGerry83",
        "version": "1.1.0.0",
        "compatible_versions": ["1.10.163", "1.11.240"],
        "status": "PASS",
    }, indent=2))


if __name__ == "__main__":
    main()
