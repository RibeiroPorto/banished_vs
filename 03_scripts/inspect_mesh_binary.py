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
    pos = 28
    depc = struct.unpack_from("<I", raw, 24)[0]
    for _ in range(depc):
        (w,) = struct.unpack_from("<I", raw, pos); pos += 4
        ln = w & 0x7FFFFFFF
        pos += ln if (w & 0x80000000) else ln * 2
        pos += 8
    im, isz, iv = struct.unpack_from("<III", raw, pos); pos += 12
    return raw[pos : pos + isz]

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

def read_ext_ref(buf, pos):
    has = buf[pos]; pos += 1
    if has:
        return read_str(buf, pos)
    return "", pos

def inspect_mesh(path: str):
    body = load_body(path)
    pos = 0
    fbx, pos = read_str(body, pos)
    bmin = struct.unpack_from("<3f", body, pos); pos += 12
    bmax = struct.unpack_from("<3f", body, pos); pos += 12
    i0, f0, f1, lod_cnt = struct.unpack_from("<iffi", body, pos); pos += 16
    print(f"\n=== {path} ===")
    print(f"  fbx='{fbx}' lod_cnt={lod_cnt}")
    for li in range(lod_cnt):
        (dist,) = struct.unpack_from("<f", body, pos); pos += 4
        lname, pos = read_str(body, pos)
        ao_ref, pos = read_ext_ref(body, pos)
        print(f"  LOD[{li}]: dist={dist} name='{lname}' ao='{ao_ref}'")
    (mat_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
    print(f"  mat_list_cnt={mat_cnt}")
    for mi in range(mat_cnt):
        (sub_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
        mats = []
        for _ in range(sub_cnt):
            mr, pos = read_ext_ref(body, pos)
            mats.append(mr)
        print(f"    MatList[{mi}] ({sub_cnt}): {mats}")
    (node_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
    print(f"  node_cnt={node_cnt}")
    for ni in range(node_cnt):
        nname, pos = read_str(body, pos)
        parent = struct.unpack_from("<i", body, pos)[0]; pos += 4
        q1 = struct.unpack_from("<4f", body, pos); pos += 16
        t1 = struct.unpack_from("<3f", body, pos); pos += 12
        q2 = struct.unpack_from("<4f", body, pos); pos += 16
        t2 = struct.unpack_from("<3f", body, pos); pos += 12
        if ni < 3:
            print(f"    Node[{ni}] '{nname}' parent={parent} pos={tuple(round(x,2) for x in t1)}")
    aab_min = struct.unpack_from("<3f", body, pos); pos += 12
    aab_max = struct.unpack_from("<3f", body, pos); pos += 12
    print(f"  AABB: min={tuple(round(x,2) for x in aab_min)} max={tuple(round(x,2) for x in aab_max)}")

    # Now PlatformSerialize: two 0xAAAAAAAA chunks (DX9, then DX11)!
    for plat in ["DX9", "DX11"]:
        m, sz, ver = struct.unpack_from("<III", body, pos); pos += 12
        cstart = pos
        print(f"  [{plat} chunk] magic={hex(m)} sz={sz} ver={ver}")
        if plat == "DX11":
            p = cstart
            (unk_hdr,) = struct.unpack_from("<i", body, p); p += 4
            print(f"    dx11_hdr={unk_hdr}")
            for li in range(lod_cnt):
                (tl_cnt,) = struct.unpack_from("<i", body, p); p += 4
                print(f"    LOD[{li}] tl_cnt={tl_cnt}:")
                for ti in range(tl_cnt):
                    tl = struct.unpack_from("<6i", body, p); p += 24
                    print(f"      TL[{ti}]={tl}")
                # Peek next 80 bytes (VertexBuffer + IndexBuffer!)
                print(f"    After TLs ({p - cstart}/{sz}): HEX={body[p:p+64].hex(' ')}")
                vbytes, vstride, vusage = struct.unpack_from("<iii", body, p)
                print(f"    Guess VB header: int0={vbytes}, int1={vstride}, int2={vusage}")
                # Also check if VB starts with 0xAAAAAAAA or raw int32s!
                break
        pos = cstart + sz + 4  # skip chunk body + 0xBBBBBBBB

for p in [
    "Models\\Buildings\\WoodHouse\\WoodHouseMesh_resource.crs",
    "Models\\Animals\\Chicken\\ChickenMesh_resource.crs",
]:
    if p in by_path:
        inspect_mesh(p)
    else:
        print("NOT FOUND:", p)
        matches = [k for k in by_path if "WoodHouse" in k and "Mesh_resource" in k]
        if matches:
            inspect_mesh(matches[0])
