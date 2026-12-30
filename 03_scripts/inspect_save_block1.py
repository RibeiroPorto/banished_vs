import os, struct, pathlib, sys
sys.path.insert(0, r"D:\projects\bani\03_scripts")
from test_pkg_decompress import decompress_stream

data = (pathlib.Path(os.environ["USERPROFILE"]) / "Documents" / "Banished" / "Save" / "Save0.sav").read_bytes()
ver, bcnt, magic, crc = struct.unpack_from("<HHII", data, 0)
pos = 12
for _ in range(bcnt):
    bid, boff, bsz = struct.unpack_from("<III", data, pos); pos += 12
    if bid == 1:
        b1 = decompress_stream(data[boff : boff + bsz])

m2, sz2, cv2 = struct.unpack_from("<III", b1, 12)
q = 12 + 12 + sz2 + 12 + 8
p = b1.find(b"\xAA\xAA\xAA\xAA", q)
chunks = []
while p + 12 <= len(b1):
    cm, csz, cver = struct.unpack_from("<III", b1, p)
    if cm != 0xAAAAAAAA:
        break
    chunks.append((p + 12, csz, cver))
    p += 12 + csz

off4, sz4, _ = chunks[4]
for h in [0x27e290, 0x2c6df2, 0x2c8edf, 0x2c9e1a]:
    print(f"\n=== WoodHouse @0x{h:X} ===")
    print("  [-24..+64]:", b1[off4 + h - 24 : off4 + h + 64].hex(" "))
    ep = b1.find(b"\xAA\xAA\xAA\xAA", off4 + h, off4 + h + 80)
    if ep >= 0:
        for ci in range(5):
            cm, csz, cver = struct.unpack_from("<III", b1, ep)
            if cm != 0xAAAAAAAA:
                break
            cb = b1[ep + 12 : ep + 12 + csz]
            hx = cb[:44].hex(" ")
            print(f"    sub[{ci}] sz={csz:3d} v={cver}: {hx}")
            if csz == 16:
                print("      i16:", struct.unpack_from("<8h", cb))
            ep += 12 + csz
