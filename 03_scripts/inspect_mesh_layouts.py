import json
import struct
from pathlib import Path
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
m1 = json.loads((base / "04_dumps" / "data1_manifest.json").read_text(encoding="utf-8"))
pkg1 = base / "Banished" / "Win64" / "WinData" / "data1.pkg"
by1 = {e["path"]: e for e in m1["entries"]}

print("=== MeshLayout files in data1.pkg ===")
for p in sorted(by1):
    if p.startswith("MeshLayout\\"):
        e = by1[p]
        with pkg1.open("rb") as f:
            f.seek(e["offset"])
            raw = decompress_stream(f.read(e["size"]))
        # Find inner chunk
        pos = 28
        depc = struct.unpack_from("<I", raw, 24)[0]
        for _ in range(depc):
            (w,) = struct.unpack_from("<I", raw, pos); pos += 4
            ln = w & 0x7FFFFFFF
            pos += ln if (w & 0x80000000) else ln * 2
            pos += 8
        im, isz, iv = struct.unpack_from("<III", raw, pos); pos += 12
        body = raw[pos : pos + isz]
        print(f"\n[{p}] len={len(body)}")
        print("  ASC:", "".join(chr(b) if 32<=b<127 else "." for b in body[:200]))
        print("  HEX:", body[:128].hex(" "))
        if "ModelLayout" in p or "Skin" in p:
            # Parse elements!
            q = 0
            (cnt,) = struct.unpack_from("<i", body, q); q += 4
            print(f"  Element count={cnt}")
            for i in range(cnt):
                (w,) = struct.unpack_from("<I", body, q); q += 4
                ln = w & 0x7FFFFFFF
                sname = body[q:q+ln].rstrip(b"\x00").decode("utf-8", errors="replace")
                q += ln
                vals = struct.unpack_from("<5i", body, q); q += 20
                print(f"    [{i}] semantic='{sname}' vals={vals}")
