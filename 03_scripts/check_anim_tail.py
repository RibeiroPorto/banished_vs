import json
import struct
from test_pkg_decompress import decompress_stream

m0 = json.loads(open("04_dumps/data0_manifest.json").read())
by0 = {e["path"]: e for e in m0["entries"]}
e = by0["Models\\Animals\\Chicken\\ChickenAnims_resource.crs"]
with open(r"D:\projects\bani\Banished\Win64\WinData\data0.pkg", "rb") as f:
    f.seek(e["offset"])
    raw = decompress_stream(f.read(e["size"]))

def rstr(b, p):
    w = struct.unpack_from("<I", b, p)[0]; p += 4
    ln = w & 0x7FFFFFFF
    return (b[p:p+ln].rstrip(b"\x00").decode("utf-8", "replace"), p+ln) if (w & 0x80000000) else (b[p:p+ln*2].decode("utf-16-le", "replace").rstrip("\x00"), p+ln*2)

depc = struct.unpack_from("<I", raw, 24)[0]; p = 28
for _ in range(depc):
    _, p = rstr(raw, p); p += 8
im, isz, iv = struct.unpack_from("<III", raw, p); p += 12
body = raw[p:p+isz]
q = 4
for _ in range(3):
    _, q = rstr(body, q)
q += 12 + 1 + 8 + 1
fl, fc, fps, fd, bc, tot = struct.unpack_from("<iiffii", body, q); q += 24
print(f"Start of transforms={q}, tot={tot}")
for stride in [28, 32]:
    ep = q + tot * stride
    print(f"  After {stride}B stride (off={ep}): HEX={body[ep:ep+80].hex(' ')}")
    print("  ASC:", "".join(chr(c) if 32 <= c < 127 else "." for c in body[ep:ep+96]))
