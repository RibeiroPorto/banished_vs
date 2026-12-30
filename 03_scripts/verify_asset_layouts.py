import json
import struct
from pathlib import Path
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
manifest = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
by_path = {e["path"]: e for e in manifest["entries"]}
pkg = base / "Banished" / "Win64" / "WinData" / "data0.pkg"

def load_crs(path: str) -> bytes:
    e = by_path[path]
    with pkg.open("rb") as f:
        f.seek(e["offset"])
        return decompress_stream(f.read(e["size"]))

def read_str(buf: bytes, pos: int) -> tuple[str, int]:
    (w,) = struct.unpack_from("<I", buf, pos)
    pos += 4
    is_utf8 = bool(w & 0x80000000)
    ln = w & 0x7FFFFFFF
    if is_utf8:
        s = buf[pos : pos + ln].rstrip(b"\x00").decode("utf-8", errors="replace")
        pos += ln
    else:
        s = buf[pos : pos + ln * 2].decode("utf-16-le", errors="replace").rstrip("\x00")
        pos += ln * 2
    return s, pos

def parse_outer_crs(buf: bytes):
    magic, outer_sz, ver, outer_h, inner_h, fver, dep_cnt = struct.unpack_from("<IIIIIII", buf, 0)
    pos = 28
    deps = []
    for _ in range(dep_cnt):
        s, pos = read_str(buf, pos)
        (ft,) = struct.unpack_from("<Q", buf, pos)
        pos += 8
        deps.append((s, ft))
    # Inner chunk header: 0xAAAAAAAA, inner_sz, inner_ver
    imagic, isz, iver = struct.unpack_from("<III", buf, pos)
    pos += 12
    return inner_h, fver, deps, iver, buf[pos : pos + isz]

# 1. Inspect SoundBuffer
for sp in ["Audio\\Animal\\Chicken_version0.crs"] + [p for p in by_path if p.startswith("Audio\\Music\\") and p.endswith(".crs")][:4]:
    raw = load_crs(sp)
    ih, fv, deps, iv, body = parse_outer_crs(raw)
    if ih != 0x15b34526:
        print(f"[SKIP non-SoundBuffer] {sp} type=0x{ih:08x}")
        continue
    pos = 0
    loop = body[pos]; pos += 1
    streamed = body[pos]; pos += 1
    s1, pos = read_str(body, pos)
    s2, pos = read_str(body, pos)
    (flt,) = struct.unpack_from("<f", body, pos); pos += 4
    data_len, wma_len = struct.unpack_from("<ii", body, pos); pos += 8
    pos += wma_len
    wfx = body[pos : pos + 40]; pos += 40
    wFormatTag, nChannels, nSamplesPerSec, nAvgBytesPerSec, nBlockAlign, wBitsPerSample, cbSize = struct.unpack_from("<HHIIHHH", wfx, 0)
    rem = len(body) - pos
    print(f"[SoundBuffer] {sp}: loop={loop} streamed={streamed} s1='{s1}' s2='{s2}' flt={flt} data_len={data_len} wma_len={wma_len} rem={rem}")
    print(f"   WFX: tag=0x{wFormatTag:x} ch={nChannels} rate={nSamplesPerSec} bits={wBitsPerSample} align={nBlockAlign}")

# 2. Inspect ImageBuffers
img_samples = [
    "Cursor\\Arrow_resource.crs",
    "Dialog\\SpriteSheetTexture_resource.crs",
    "Font\\FontTexture_resource.crs",
    "Models\\Animals\\Chicken\\MaterialInstance\\ChickenTexture_resource.crs",
]
for sp in img_samples:
    if sp not in by_path:
        continue
    raw = load_crs(sp)
    ih, fv, deps, iv, body = parse_outer_crs(raw)
    w, h, fmt, usage, u, v, flt, mipf, aniso, flags = struct.unpack_from("<iiIIIIIIII", body, 0)
    pos = 40
    src, pos = read_str(body, pos)
    (mip_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
    print(f"\n[ImageBuffer] {sp}: {w}x{h} fmt={fmt} usage={usage} src='{src}' mip_cnt={mip_cnt} next_bytes={body[pos:pos+24].hex(' ')}")
    # Try reading mip_cnt * (int32 size, bytes)
    p2 = pos
    mips = []
    for _ in range(mip_cnt):
        (mlen,) = struct.unpack_from("<i", body, p2); p2 += 4
        mips.append(mlen)
        p2 += mlen
    print(f"   mips={mips} consumed={p2}/{len(body)}")
