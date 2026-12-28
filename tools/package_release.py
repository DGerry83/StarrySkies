#!/usr/bin/env python3
import hashlib
import json
import shutil
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VERSION = "1.0.0"
STAGING = ROOT / "build" / "release" / f"StarrySkies-{VERSION}-win-x64"
OUTPUT = ROOT / "dist" / f"StarrySkies-{VERSION}-win-x64.zip"


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage(relative, source):
    destination = STAGING / relative
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination)
    return sha256(destination)


def main():
    dll = ROOT / "build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll"
    real_sky = ROOT / "assets/catalogs/RealSky.bin"
    expanded_250k = ROOT / "assets/catalogs/hyg_v42_tycho2_250k.bin"
    expanded_400k = ROOT / "assets/catalogs/hyg_v42_tycho2_400k.bin"
    required_sources = {
        "Data/F4SE/Plugins/StarrySkies.dll": dll,
        "Data/StarrySkies/Catalogs/RealSky.bin": real_sky,
        "Data/StarrySkies/Catalogs/hyg_v42_tycho2_250k.bin": expanded_250k,
        "Data/StarrySkies/Catalogs/hyg_v42_tycho2_400k.bin": expanded_400k,
        "Data/StarrySkies/Config/default.recipe.json": ROOT / "assets/config/default.recipe.json",
        "Data/StarrySkies/Config/recipe.schema.json": ROOT / "assets/config/recipe.schema.json",
        "Data/StarrySkies/Config/settings.schema.json": ROOT / "assets/config/settings.schema.json",
        "Data/Interface/Translations/StarrySkies_en.txt": ROOT / "assets/translations/StarrySkies_en.txt",
        "README.md": ROOT / "README.md",
        "CHANGELOG.md": ROOT / "CHANGELOG.md",
        "LICENSE": ROOT / "LICENSE",
        "DATA_LICENSE.txt": ROOT / "DATA_LICENSE.txt",
        "THIRD_PARTY_NOTICES.md": ROOT / "THIRD_PARTY_NOTICES.md",
    }
    for name in ("hyg_v42_tycho2_NOTICE.txt", "Tycho2_ReadMe.txt"):
        required_sources[f"assets/data/{name}"] = ROOT / "assets/data" / name
    for name in (
        "CommonLibF4-AV-MIT.txt",
        "DearModdingUI-API-GPL-3.0.txt",
        "TheStars-MIT.txt",
        "fmt-copyright.txt",
        "nlohmann-json-MIT.txt",
        "spdlog-copyright.txt",
    ):
        required_sources[f"licenses/{name}"] = ROOT / "licenses" / name
    for source in required_sources.values():
        if not source.is_file():
            raise FileNotFoundError(source)

    if STAGING.exists():
        shutil.rmtree(STAGING)
    hashes = {relative: stage(relative, source) for relative, source in required_sources.items()}
    if hashes["Data/F4SE/Plugins/StarrySkies.dll"] != sha256(dll):
        raise ValueError("DLL hash mismatch")
    for relative, source in required_sources.items():
        if hashes[relative] != sha256(source):
            raise ValueError(f"Hash mismatch: {relative}")

    actual_entries = sorted(path.relative_to(STAGING).as_posix() for path in STAGING.rglob("*") if path.is_file())
    if actual_entries != sorted(required_sources):
        raise ValueError(f"Unexpected staging entries: {actual_entries}")

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(OUTPUT, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for relative in actual_entries:
            archive.write(STAGING / relative, relative)
    with zipfile.ZipFile(OUTPUT) as archive:
        if archive.testzip() is not None:
            raise ValueError("ZIP integrity check failed")
        if sorted(archive.namelist()) != actual_entries:
            raise ValueError("ZIP entries differ from staging")

    print(json.dumps({
        "status": "PASS",
        "archive": str(OUTPUT),
        "files": len(actual_entries),
        "dll_sha256": hashes["Data/F4SE/Plugins/StarrySkies.dll"],
        "real_sky_sha256": hashes["Data/StarrySkies/Catalogs/RealSky.bin"],
        "expanded_250k_sha256": hashes["Data/StarrySkies/Catalogs/hyg_v42_tycho2_250k.bin"],
        "expanded_400k_sha256": hashes["Data/StarrySkies/Catalogs/hyg_v42_tycho2_400k.bin"],
        "entries": actual_entries,
    }, indent=2))


if __name__ == "__main__":
    main()
