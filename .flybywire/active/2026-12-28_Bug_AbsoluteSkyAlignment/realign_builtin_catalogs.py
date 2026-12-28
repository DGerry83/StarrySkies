import hashlib
import json
import os
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SESSION = ROOT / ".flybywire" / "active" / "2026-12-28_Bug_AbsoluteSkyAlignment"
ROTATION_OFFSET = 52
ROTATION_SIZE = 12
OLD_ROTATION = (18.103866577148438, 313.4615478515625, 245.0877685546875)
PREVIOUS_ROTATION = (18.343523025512695, 313.546142578125, 244.74859619140625)
NEW_ROTATION = (17.871358770087642, 313.58671555725823, 245.39921808421423)
NEW_ROTATION_PACKED = struct.pack("<3f", *NEW_ROTATION)
NEW_FLOAT_ROTATION = struct.unpack("<3f", NEW_ROTATION_PACKED)
TARGETS = [
    ("canonical-109k", "assets/catalogs/RealSky.bin", 5251456, 109400),
    ("dist-109k", "dist/StarrySkies-DEV/StarrySkies/Catalogs/RealSky.bin", 5251456, 109400),
    ("dist-250k", "dist/StarrySkies-DEV/StarrySkies/Catalogs/hyg_v42_tycho2_250k.bin", 12000256, 250000),
    ("dist-400k", "dist/StarrySkies-DEV/StarrySkies/Catalogs/hyg_v42_tycho2_400k.bin", 19200256, 400000),
]


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def without_rotation(data):
    return data[:ROTATION_OFFSET] + data[ROTATION_OFFSET + ROTATION_SIZE:]


def atomic_write(path, data):
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_bytes(data)
    os.replace(temporary, path)


def changed_ranges(before, after):
    indices = [index for index, (left, right) in enumerate(zip(before, after)) if left != right]
    if not indices:
        return []
    ranges = []
    start = previous = indices[0]
    for index in indices[1:]:
        if index != previous + 1:
            ranges.append([start, previous])
            start = index
        previous = index
    ranges.append([start, previous])
    return ranges


def main():
    states = []
    for name, relative, expected_size, expected_count in TARGETS:
        path = ROOT / relative
        before = path.read_bytes()
        assert len(before) == expected_size, (relative, len(before), expected_size)
        assert struct.unpack_from("<I", before, 0)[0] == 0x53545243, relative
        assert struct.unpack_from("<H", before, 4)[0] >= 5, relative
        assert struct.unpack_from("<I", before, 8)[0] == expected_count, relative
        old_rotation = struct.unpack_from("<3f", before, ROTATION_OFFSET)
        assert old_rotation in (OLD_ROTATION, PREVIOUS_ROTATION, NEW_FLOAT_ROTATION), (relative, old_rotation)
        after = before[:ROTATION_OFFSET] + NEW_ROTATION_PACKED + before[ROTATION_OFFSET + ROTATION_SIZE:]
        assert without_rotation(after) == without_rotation(before), relative
        states.append({
            "name": name,
            "path": path,
            "relative": relative,
            "before": before,
            "after": after,
            "beforeRotation": old_rotation,
        })

    written = []
    try:
        for state in states:
            atomic_write(state["path"], state["after"])
            written.append(state)
            actual = state["path"].read_bytes()
            assert actual == state["after"], state["relative"]
    except Exception:
        for state in states:
            if state["path"].read_bytes() != state["before"]:
                atomic_write(state["path"], state["before"])
        raise

    report = {"rotationOffset": ROTATION_OFFSET, "newRotation": NEW_ROTATION, "files": []}
    for state in states:
        before = state["before"]
        after = state["after"]
        report["files"].append({
            "name": state["name"],
            "path": state["relative"],
            "bytes": len(after),
            "starCount": struct.unpack_from("<I", after, 8)[0],
            "beforeRotation": state["beforeRotation"],
            "afterRotation": struct.unpack_from("<3f", after, ROTATION_OFFSET),
            "beforeSha256": sha256(before),
            "afterSha256": sha256(after),
            "beforeOutsideRotationSha256": sha256(without_rotation(before)),
            "afterOutsideRotationSha256": sha256(without_rotation(after)),
            "changedByteRangesInclusive": changed_ranges(before, after),
        })
    assert states[0]["after"] == states[1]["after"], "Canonical and dist RealSky differ"
    (SESSION / "CATALOG_REALIGNMENT.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
