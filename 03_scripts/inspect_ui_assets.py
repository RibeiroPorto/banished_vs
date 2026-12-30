import json
import struct
from pathlib import Path
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
manifest = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
by_path = {e["path"]: e for e in manifest["entries"]}
pkg = base / "Banished" / "Win64" / "WinData" / "data0.pkg"

def load_body(path: str):
    e = by_path[path]
    with pkg.open("rb") as f:
        f.seek(e["offset"])
        raw = decompress_stream(f.read(e["size"]))
    magic, osz, ver, oh, ih, fver, depc = struct.unpack_from("<IIIIIII", raw, 0)
    pos = 28
    for _ in range(depc):
        (w,) = struct.unpack_from("<I", raw, pos); pos += 4
        ln = w & 0x7FFFFFFF
        pos += ln if (w & 0x80000000) else ln * 2
        pos += 8
    im, isz, iv = struct.unpack_from("<III", raw, pos); pos += 12
    return ih, fver, iv, raw[pos : pos + isz]

def read_str(buf, pos):
    (w,) = struct.unpack_from("<I", buf, pos); pos += 4
    ln = w & 0x7FFFFFFF
    if w & 0x80000000:
        s = buf[pos : pos + ln].rstrip(b"\x00").decode("utf-8", errors="replace")
        pos += ln
    else:
        s = buf[pos : pos + ln * 2].decode("utf-16-le", errors="replace").rstrip("\x00")
        pos += ln * 2
    return s, pos

# 1. SpriteSheet
ih, fv, iv, body = load_body("Dialog\\SpriteSheet_resource.crs")
pos = 0
s1, pos = read_str(body, pos)
s2, pos = read_str(body, pos)
w, h = struct.unpack_from("<ii", body, pos); pos += 8
flag = body[pos]; pos += 1
(cnt,) = struct.unpack_from("<i", body, pos); pos += 4
print(f"[SpriteSheet] ih=0x{ih:08x} fv={fv} iv={iv} s1='{s1}' s2='{s2}' {w}x{h} flag={flag} cnt={cnt}")
print("  Next 96 bytes:", body[pos:pos+96].hex(" "))
print("  Next ASCII:   ", "".join(chr(b) if 32 <= b < 127 else "." for b in body[pos:pos+120]))

# 2. Font
ih, fv, iv, body = load_body("Font\\Font_resource.crs")
pos = 0
f1, pos = read_str(body, pos)
(fsize,) = struct.unpack_from("<i", body, pos); pos += 4
f2, pos = read_str(body, pos)
i1, i2 = struct.unpack_from("<ii", body, pos); pos += 8
f3, pos = read_str(body, pos)
f4, pos = read_str(body, pos)
print(f"\n[Font] ih=0x{ih:08x} fv={fv} iv={iv} name='{f1}' size={fsize} f2='{f2}' ({i1},{i2}) f3='{f3}' f4='{f4}'")
print("  Next 128 bytes:", body[pos:pos+128].hex(" "))
print("  Next ASCII:    ", "".join(chr(b) if 32 <= b < 127 else "." for b in body[pos:pos+128]))
