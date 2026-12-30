import json
import struct
from pathlib import Path
from test_pkg_decompress import decompress_stream, read_pkg_dir

base = Path(r"D:\projects\bani")
windata = base / "Banished" / "Win64" / "WinData"

def read_pkg_str(raw: bytes, pos: int, utf16: bool):
    (cnt,) = struct.unpack_from("<I", raw, pos); pos += 4
    if utf16:
        b = raw[pos : pos + cnt * 2]
        pos += cnt * 2
        return b.decode("utf-16-le", errors="replace").rstrip("\x00"), pos
    else:
        b = raw[pos : pos + cnt]
        pos += cnt
        return b.decode("utf-8", errors="replace").rstrip("\x00"), pos

def parse_pkg_any_version(pkg_path: Path):
    flag, dir_off, raw = read_pkg_dir(pkg_path)
    pos = 0
    file_count, version = struct.unpack_from("<II", raw, pos); pos += 8
    utf16 = (version <= 2)
    if version >= 3:
        min_ver, user_ver, priority, platform = struct.unpack_from("<IIII", raw, pos); pos += 16
        can_override = raw[pos]; pos += 1
        crc, icon_w, icon_h = struct.unpack_from("<III", raw, pos); pos += 12
        pos += icon_w * icon_h * 4
        (prev_sz,) = struct.unpack_from("<I", raw, pos); pos += 4 + prev_sz
    elif version == 2:
        min_ver, user_ver, priority, platform = struct.unpack_from("<IIII", raw, pos); pos += 16
        can_override = raw[pos]; pos += 1
        crc, icon_w, icon_h = struct.unpack_from("<III", raw, pos); pos += 12
        pos += icon_w * icon_h * 4
        (prev_sz,) = struct.unpack_from("<I", raw, pos); pos += 4 + prev_sz
    else:
        min_ver, user_ver, priority, platform = struct.unpack_from("<IIII", raw, pos); pos += 16
        can_override = raw[pos]; pos += 1
        crc, icon_w, icon_h = struct.unpack_from("<III", raw, pos); pos += 12
        pos += icon_w * icon_h * 4
        prev_sz = 0
    desc, pos = read_pkg_str(raw, pos, utf16)
    author, pos = read_pkg_str(raw, pos, utf16)
    name, pos = read_pkg_str(raw, pos, utf16)
    entries = []
    for _ in range(file_count):
        ep, pos = read_pkg_str(raw, pos, utf16)
        off, sz = struct.unpack_from("<II", raw, pos); pos += 8
        entries.append((ep, off, sz))
    return {"ver": version, "prio": priority, "crc": hex(crc), "name": name, "author": author, "files": len(entries), "rem": len(raw) - pos, "entries": entries}

print("=== ALL 12 .pkm MODS IN WinData ===")
for pkm in sorted(windata.glob("*.pkm")):
    try:
        info = parse_pkg_any_version(pkm)
        print(f"  [OK] {pkm.name:24s} v{info['ver']} prio={info['prio']:5d} files={info['files']:5d} rem={info['rem']} name='{info['name'][:38]}'")
    except Exception as exc:
        # Print bytes around pos=9253 for diagnosis
        _, _, raw = read_pkg_dir(pkm)
        fc, ver = struct.unpack_from("<II", raw, 0)
        print(f"  [ERR] {pkm.name:24s} v{ver} fc={fc} raw={len(raw)} err={exc} tail9253={raw[9250:9320].hex(' ')}")

# 2. Verify Save0.sav MetaData parsing!
def read_crs_str(buf, pos):
    (w,) = struct.unpack_from("<I", buf, pos); pos += 4
    ln = w & 0x7FFFFFFF
    if w & 0x80000000:
        return buf[pos:pos+ln].rstrip(b"\x00").decode("utf-8", errors="replace"), pos + ln
    return buf[pos:pos+ln*2].decode("utf-16-le", errors="replace").rstrip("\x00"), pos + ln * 2

sav_dir = Path.home() / "Documents" / "Banished" / "Save"
if sav_dir.exists():
    print("\n=== REAL BANISHED .sav METADATA ===")
    for sav in sorted(sav_dir.glob("*.sav"))[:4]:
        with sav.open("rb") as f:
            hdr = f.read(12)
            ver, bcnt, magic, crc = struct.unpack("<HHII", hdr)
            blocks = [struct.unpack("<III", f.read(12)) for _ in range(bcnt)]
            f.seek(blocks[0][1])
            dec0 = decompress_stream(f.read(blocks[0][2]))
        m, sz, cv = struct.unpack_from("<III", dec0, 0)
        p = 12
        town, p = read_crs_str(dec0, p)
        tw, th = struct.unpack_from("<ii", dec0, p); p += 8
        p += tw * th * 4
        (gver,) = struct.unpack_from("<i", dec0, p); p += 4
        (mcnt,) = struct.unpack_from("<i", dec0, p); p += 4
        mods = []
        for _ in range(mcnt):
            mn, p = read_crs_str(dec0, p)
            mp, p = read_crs_str(dec0, p)
            mcrc, mver, muver = struct.unpack_from("<III", dec0, p); p += 12
            mods.append(f"{mp}(v{mver})")
        print(f"  [OK] {sav.name:12s} ver={ver} blocks={bcnt} town='{town}' thumb={tw}x{th} gver={hex(gver)} mods={mcnt} {mods[:3]}")

# 3. Inspect WoodHouse_build.crs, WoodHouse_map.crs, WoodHouse_residence.crs, Citizen_citizen.crs (base vs oneyearisoneyear)
m0 = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
by0 = {e["path"]: e for e in m0["entries"]}
pkg0 = windata / "data0.pkg"

def load_crs_body(pkg_p, off, sz):
    with pkg_p.open("rb") as f:
        f.seek(off)
        raw = decompress_stream(f.read(sz))
    depc = struct.unpack_from("<I", raw, 24)[0]
    p = 28
    for _ in range(depc):
        _, p = read_crs_str(raw, p); p += 8
    im, isz, iv = struct.unpack_from("<III", raw, p); p += 12
    return iv, raw[p:p+isz]

print("\n=== TEMPLATE BODIES ===")
for tp in ["Template\\WoodHouse_build.crs", "Template\\WoodHouse_map.crs", "Template\\WoodHouse_residence.crs", "Template\\WoodHouse_work.crs"]:
    iv, b = load_crs_body(pkg0, by0[tp]["offset"], by0[tp]["size"])
    print(f"  [{tp}] iv={iv} len={len(b)} HEX={b.hex(' ')}")

iv0, c0 = load_crs_body(pkg0, by0["Template\\Citizen_citizen.crs"]["offset"], by0["Template\\Citizen_citizen.crs"]["size"])
info_oy = parse_pkg_any_version(windata / "oneyearisoneyear.pkm")
oy_e = [e for e in info_oy["entries"] if e[0].lower().endswith("citizen_citizen.crs")][0]
iv1, c1 = load_crs_body(windata / "oneyearisoneyear.pkm", oy_e[1], oy_e[2])
print(f"\nCitizen_citizen.crs: base iv={iv0} len={len(c0)}, oneyearisoneyear iv={iv1} len={len(c1)}")
# Print first 16 floats of Citizen_citizen.crs!
print("  base floats[0..12]:", [round(x, 3) for x in struct.unpack_from("<12f", c0, 0)])
print("  mod  floats[0..12]:", [round(x, 3) for x in struct.unpack_from("<12f", c1, 0)])
