import json
import struct
from collections import Counter
from pathlib import Path
from test_pkg_decompress import decompress_stream, read_pkg_dir


def parse_pkg_entries(pkg_path: Path) -> tuple[dict, list[dict]]:
    flag, dir_off, raw = read_pkg_dir(pkg_path)
    pos = 0
    file_count, version, min_ver, user_ver, priority, platform = struct.unpack_from("<IIIIII", raw, pos)
    pos += 24
    can_override = raw[pos]
    pos += 1
    crc, icon_w, icon_h = struct.unpack_from("<III", raw, pos)
    pos += 12 + icon_w * icon_h * 4
    (preview_size,) = struct.unpack_from("<I", raw, pos)
    pos += 4 + preview_size

    def read_str():
        nonlocal pos
        (slen,) = struct.unpack_from("<I", raw, pos)
        pos += 4
        s = raw[pos : pos + slen].rstrip(b"\x00").decode("utf-8", errors="replace")
        pos += slen
        return s

    desc = read_str()
    author = read_str()
    name = read_str()

    entries = []
    for _ in range(file_count):
        path = read_str()
        off, size = struct.unpack_from("<II", raw, pos)
        pos += 8
        entries.append({"path": path, "offset": off, "size": size})

    assert pos == len(raw), f"Leftover bytes in {pkg_path.name}: {len(raw) - pos}"
    meta = {
        "file": pkg_path.name,
        "name": name,
        "author": author,
        "description": desc,
        "version": version,
        "priority": priority,
        "crc": hex(crc),
        "file_count": file_count,
    }
    return meta, entries


def main():
    windata = Path(r"D:\projects\bani\Banished\Win64\WinData")
    dumps = Path(r"D:\projects\bani\04_dumps")

    for pkg_name in ["data0.pkg", "data1.pkg"]:
        pkg_path = windata / pkg_name
        meta, entries = parse_pkg_entries(pkg_path)
        print(f"\n=== {pkg_name}: {meta['file_count']} files ({meta['name']} by {meta['author']}) ===")
        top_dirs = Counter(e["path"].split("\\")[0] for e in entries)
        for d, c in top_dirs.most_common():
            print(f"  {d:20s}: {c}")
        (dumps / f"{pkg_path.stem}_manifest.json").write_text(
            json.dumps({"meta": meta, "entries": entries}, indent=2), encoding="utf-8"
        )

        # Peek at 5 representative files from data0.pkg
        if pkg_name == "data0.pkg":
            samples = [
                "Audio\\Animal\\Chicken_version0.crs",
                "Dialog\\MainMenu.crs",
                "Dialog\\StringTable_globalNames.crs",
                "Texture\\UI\\WhiteTexture.crs",
            ]
            by_path = {e["path"]: e for e in entries}
            # Also find one texture, one font, one mesh, one shader
            for prefix in ["Texture\\", "Font\\", "Models\\", "Material\\", "Shader\\", "Dialog\\StringTable"]:
                for e in entries:
                    if e["path"].startswith(prefix):
                        samples.append(e["path"])
                        break
            with pkg_path.open("rb") as f:
                print("\n--- SAMPLE FILE HEADERS (data0.pkg) ---")
                seen = set()
                for sp in samples:
                    if sp in seen or sp not in by_path:
                        continue
                    seen.add(sp)
                    e = by_path[sp]
                    f.seek(e["offset"])
                    blob = f.read(e["size"])
                    # Check if blob is a CompressedStream!
                    is_comp = False
                    try:
                        dec = decompress_stream(blob)
                        is_comp = True
                        view = dec
                    except Exception:
                        view = blob
                    print(f"\n[{sp}] raw_size={e['size']} compressed_stream={is_comp} decoded_size={len(view)}")
                    print("  HEX:", view[:80].hex(" "))
                    print("  ASC:", "".join(chr(b) if 32 <= b < 127 else "." for b in view[:96]))


if __name__ == "__main__":
    main()
