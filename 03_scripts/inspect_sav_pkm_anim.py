import json
import struct
from pathlib import Path
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
windata = base / "Banished" / "Win64" / "WinData"

print("=== PKM HEADER WORDS (bit31 & dir_offset) ===")
for pkm in sorted(windata.glob("*.pkm")):
    with pkm.open("rb") as f:
        (w,) = struct.unpack("<I", f.read(4))
        flag = bool(w & 0x80000000)
        off = w & 0x7FFFFFFF
        sz = pkm.stat().st_size
        f.seek(min(off, sz))
        nxt = f.read(24)
    print(f"  {pkm.name:24s} size={sz:10d} bit31={int(flag)} off={off:10d} rem={sz-off:10d} at_off={nxt[:16].hex(' ')}")

# Inspect Save0.sav (read-only!)
sav0 = Path.home() / "Documents" / "Banished" / "Save" / "Save0.sav"
if sav0.exists():
    with sav0.open("rb") as f:
        head = f.read(256)
    print(f"\n=== Save0.sav (size={sav0.stat().st_size}) ===")
    print("  HEAD HEX:", head[:128].hex(" "))
    print("  HEAD ASC:", "".join(chr(b) if 32<=b<127 else "." for b in head[:128]))
    # Check if Save0.sav starts with block table (count, {id, offset, size})!
    cnt = struct.unpack_from("<I", head, 0)[0]
    print(f"  First uint32={cnt}")
    if 0 < cnt < 64:
        for i in range(cnt):
            bid, boff, bsz = struct.unpack_from("<III", head, 4 + i * 12)
            print(f"    Block[{i}]: id={bid} ({hex(bid)}) off={boff} size={bsz}")
        # Check first block payload (MetaData!)
        bid0, boff0, bsz0 = struct.unpack_from("<III", head, 4)
        with sav0.open("rb") as f:
            f.seek(boff0)
            b0 = f.read(bsz0)
        print(f"  Block[0] raw ({len(b0)} B): {b0[:48].hex(' ')}")
        try:
            dec0 = decompress_stream(b0)
            print(f"  Block[0] DECOMPRESSED ({len(dec0)} B):")
            print("    HEX:", dec0[:96].hex(" "))
            print("    ASC:", "".join(chr(b) if 32<=b<127 else "." for b in dec0[:160]))
            print("    TAIL ASC:", "".join(chr(b) if 32<=b<127 else "." for b in dec0[-256:]))
        except Exception as e:
            print("  Block[0] not compressed_stream:", e)

# Compare Template\Citizen_citizen.crs in data0.pkg vs oneyearisoneyear.pkm
m0 = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
by0 = {e["path"]: e for e in m0["entries"]}
pkg0 = windata / "data0.pkg"

def load_from_pkg(pkg_p: Path, off: int, sz: int) -> bytes:
    with pkg_p.open("rb") as f:
        f.seek(off)
        return decompress_stream(f.read(sz))

print("\n=== Template\\WoodHouse* in data0.pkg ===")
for p in sorted(by0):
    if p.startswith("Template\\WoodHouse_"):
        dec = load_from_pkg(pkg0, by0[p]["offset"], by0[p]["size"])
        print(f"  {p:40s} len={len(dec)} ASC={''.join(chr(b) if 32<=b<127 else '.' for b in dec[28:120])}")

# Inspect ChickenAnims_resource.crs & CitizenAnims_resource.crs
for ap in ["Models\\Animals\\Chicken\\ChickenAnims_resource.crs", "Models\\Citizen\\CitizenAnims_resource.crs"]:
    if ap in by0:
        dec = load_from_pkg(pkg0, by0[ap]["offset"], by0[ap]["size"])
        print(f"\n[{ap}] len={len(dec)}")
        print("  ASC(0..220):", "".join(chr(b) if 32<=b<127 else "." for b in dec[:220]))
