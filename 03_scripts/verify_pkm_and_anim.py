import json
import struct
from pathlib import Path
from test_pkg_decompress import read_pkg_dir, decompress_stream

windata = Path(r"D:\projects\bani\Banished\Win64\WinData")

def read_str_bytes(raw, pos, utf16):
    (blen,) = struct.unpack_from("<I", raw, pos); pos += 4
    b = raw[pos : pos + blen]; pos += blen
    return (b.decode("utf-16-le", errors="replace") if utf16 else b.decode("utf-8", errors="replace")).rstrip("\x00"), pos

_, _, pr = read_pkg_dir(windata / "Priority.pkm")
print("Priority.pkm [0..44]:", pr[:44].hex(" "))
print("Priority.pkm [9240..9270]:", pr[9240:9270].hex(" "))

print("\n=== ALL 12 .pkm MODS TEST ===")
for pkm in sorted(windata.glob("*.pkm")):
    _, _, r = read_pkg_dir(pkm)
    fc, ver, mver, uver, prio, plat = struct.unpack_from("<IIIIII", r, 0)
    co = r[24]
    crc, iw, ih = struct.unpack_from("<III", r, 25)
    pos = 37 + iw * ih * 4
    if ver >= 2:
        (psz,) = struct.unpack_from("<I", r, pos)
        if psz <= len(r) - (pos + 4):
            pos += 4 + psz
        else:
            print(f"  [SKIP-PREV] {pkm.name} ver={ver} iw={iw} ih={ih} bytes@pos={r[pos:pos+12].hex(' ')}")
            pos += 4  # see what happens!
    utf16 = (ver <= 2)
    s1, pos = read_str_bytes(r, pos, utf16)
    s2, pos = read_str_bytes(r, pos, utf16)
    s3, pos = read_str_bytes(r, pos, utf16)
    for _ in range(fc):
        ep, pos = read_str_bytes(r, pos, utf16)
        pos += 8
    print(f"  [OK] {pkm.name:24s} v{ver} files={fc:5d} rem={len(r)-pos} s1='{s1[:28]}' s2='{s2[:18]}'")

# Inspect ChickenAnims_resource.crs keyframes!
m0 = json.loads((Path(r"D:\projects\bani\04_dumps\data0_manifest.json")).read_text(encoding="utf-8"))
by0 = {e["path"]: e for e in m0["entries"]}
def read_crs_str(buf, pos):
    (w,) = struct.unpack_from("<I", buf, pos); pos += 4
    ln = w & 0x7FFFFFFF
    if w & 0x80000000:
        return buf[pos:pos+ln].rstrip(b"\x00").decode("utf-8", errors="replace"), pos + ln
    return buf[pos:pos+ln*2].decode("utf-16-le", errors="replace").rstrip("\x00"), pos + ln * 2

e = by0["Models\\Animals\\Chicken\\ChickenAnims_resource.crs"]
with (windata / "data0.pkg").open("rb") as f:
    f.seek(e["offset"])
    raw = decompress_stream(f.read(e["size"]))
depc = struct.unpack_from("<I", raw, 24)[0]
p = 28
for _ in range(depc):
    _, p = read_crs_str(raw, p); p += 8
im, isz, iv = struct.unpack_from("<III", raw, p); p += 12
body = raw[p:p+isz]
q = 0
(anim_cnt,) = struct.unpack_from("<i", body, q); q += 4
print(f"\n=== ChickenAnims: anim_cnt={anim_cnt} ===")
name, q = read_crs_str(body, q)
mesh, q = read_crs_str(body, q)
src, q = read_crs_str(body, q)
st, et, rate = struct.unpack_from("<iif", body, q); q += 12
loop = body[q]; q += 1
inst_cnt, bone_cnt = struct.unpack_from("<ii", body, q); q += 8
is_inst = body[q]; q += 1
print(f"  Anim[0]: name='{name}' mesh='{mesh}' start={st} end={et} rate={rate} loop={loop} inst_cnt={inst_cnt} bone_cnt={bone_cnt} is_inst={is_inst}")
print(f"  Next 64 bytes (keyframes header): {body[q:q+64].hex(' ')}")
print(f"  Next 8 ints: {struct.unpack_from('<8i', body, q)}")
