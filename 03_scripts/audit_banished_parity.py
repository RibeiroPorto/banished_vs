import ctypes
import json
import struct
from pathlib import Path
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
windata = base / "Banished" / "Win64" / "WinData"
pkg0 = windata / "data0.pkg"
m0 = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
by0 = {e["path"]: e for e in m0["entries"]}

def load_crs(path: str) -> bytes:
    e = by0[path]
    with pkg0.open("rb") as f:
        f.seek(e["offset"])
        return decompress_stream(f.read(e["size"]))

def rstr(b: bytes, p: int):
    (w,) = struct.unpack_from("<I", b, p); p += 4
    ln = w & 0x7FFFFFFF
    if w & 0x80000000:
        return b[p:p+ln].rstrip(b"\x00").decode("utf-8", "replace"), p + ln
    return b[p:p+ln*2].decode("utf-16-le", "replace").rstrip("\x00"), p + ln * 2

def crs_body(path: str) -> bytes:
    raw = load_crs(path)
    depc = struct.unpack_from("<I", raw, 24)[0]; p = 28
    for _ in range(depc):
        _, p = rstr(raw, p); p += 8
    im, isz, iv = struct.unpack_from("<III", raw, p); p += 12
    return raw[p:p+isz]

# 1. Dump Dialog\StringTable_gameKeys.crs (EXACT Banished keybindings!)
print("=== 1. ORIGINAL BANISHED KEYBINDINGS (Dialog\\StringTable_gameKeys.crs) ===")
gk = crs_body("Dialog\\StringTable_gameKeys.crs")
q = 0
(cnt,) = struct.unpack_from("<i", gk, q); q += 4
for _ in range(cnt):
    k, q = rstr(gk, q)
    v, q = rstr(gk, q)
    print(f"  {k:28s} = {v}")

# 2. Disassemble real Banished DXBC Vertex & Pixel shaders via d3dcompiler_47.dll!
print("\n=== 2. BANISHED DXBC SHADER DISASSEMBLY ===")
d3dcomp = ctypes.windll.LoadLibrary("d3dcompiler_47.dll")
class ID3DBlobVtbl(ctypes.Structure):
    _fields_ = [
        ("QueryInterface", ctypes.c_void_p),
        ("AddRef", ctypes.c_void_p),
        ("Release", ctypes.c_void_p),
        ("GetBufferPointer", ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)),
        ("GetBufferSize", ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)),
    ]
class ID3DBlob(ctypes.Structure):
    _fields_ = [("lpVtbl", ctypes.POINTER(ID3DBlobVtbl))]

def disasm_dxbc_from_crs(path: str, out_file: Path):
    body = crs_body(path)
    idx = body.find(b"DXBC")
    if idx < 0:
        print(f"  No DXBC in {path}")
        return
    dxbc = body[idx:]
    blob_ptr = ctypes.POINTER(ID3DBlob)()
    hr = d3dcomp.D3DDisassemble(
        ctypes.c_char_p(dxbc), ctypes.c_size_t(len(dxbc)),
        ctypes.c_uint(0), ctypes.c_char_p(None),
        ctypes.byref(blob_ptr)
    )
    if hr != 0 or not blob_ptr:
        print(f"  D3DDisassemble failed ({hex(hr)}) on {path}")
        return
    vt = blob_ptr.contents.lpVtbl.contents
    ptr = vt.GetBufferPointer(blob_ptr)
    sz = vt.GetBufferSize(blob_ptr)
    text = ctypes.string_at(ptr, sz).decode("utf-8", "replace")
    out_file.write_text(text, encoding="utf-8")
    print(f"  Disassembled {path} -> {out_file.name} ({len(text.splitlines())} lines)")

dumps = base / "04_dumps"
for sp, fn in [
    ("Material\\Opaque\\OpaqueMaterial_vs.crs", "shader_opaque_vs.asm"),
    ("Material\\Opaque\\OpaqueMaterial_ps.crs", "shader_opaque_ps.asm"),
    ("Material\\AlphaTest\\AlphaTestMaterial_ps.crs", "shader_alphatest_ps.asm"),
    ("Material\\OpaqueSkin\\OpaqueSkinMaterial_vs.crs", "shader_skin_vs.asm"),
    ("Material\\Terrain\\TerrainMaterial_ps.crs", "shader_terrain_ps.asm"),
]:
    if sp in by0:
        disasm_dxbc_from_crs(sp, dumps / fn)
    else:
        cands = [k for k in by0 if fn.split("_")[1] in k.lower() and k.endswith("_vs.crs" if "_vs" in fn else "_ps.crs")]
        if cands:
            disasm_dxbc_from_crs(cands[0], dumps / fn)

# 3. Audit multi-material / multi-section structure of key meshes!
print("\n=== 3. MULTI-MATERIAL & SUBSECTION AUDIT ===")
def audit_mesh(path: str):
    body = crs_body(path)
    p = 0
    _, p = rstr(body, p); p += 36
    (lc,) = struct.unpack_from("<i", body, p); p += 4
    lods_ao = []
    for _ in range(lc):
        p += 4; _, p = rstr(body, p)
        has = body[p]; p += 1
        ao = ""
        if has: ao, p = rstr(body, p)
        lods_ao.append(ao)
    (mc,) = struct.unpack_from("<i", body, p); p += 4
    mat_sets = []
    for _ in range(mc):
        (sc,) = struct.unpack_from("<i", body, p); p += 4
        ms = []
        for _ in range(sc):
            has = body[p]; p += 1
            mr = ""
            if has: mr, p = rstr(body, p)
            ms.append(mr)
        mat_sets.append(ms)
    (nc,) = struct.unpack_from("<i", body, p); p += 4
    for _ in range(nc): _, p = rstr(body, p); p += 60
    p += 24
    _, sz1, _ = struct.unpack_from("<III", body, p); p += 12 + sz1
    _, sz2, _ = struct.unpack_from("<III", body, p); p += 12
    q = p + 4
    (tlc,) = struct.unpack_from("<i", body, q); q += 4
    tls = [struct.unpack_from("<6i", body, q + i*24) for i in range(tlc)]
    print(f"  [{path}] lods={lc} nodes={nc} matSets={len(mat_sets)} mat0_count={len(mat_sets[0]) if mat_sets else 0} TLs={len(tls)}")
    for i, tl in enumerate(tls):
        mname = mat_sets[0][tl[0]] if (mat_sets and tl[0] < len(mat_sets[0])) else "?"
        print(f"    TL[{i}]: matIdx={tl[0]} verts={tl[1]} startV={tl[2]} idxCnt={tl[3]} startI={tl[4]} bone={tl[5]} -> {mname}")

for mp in [
    "Models\\NaturalResource\\Tree\\OakTreeMesh_resource.crs",
    "Models\\NaturalResource\\FruitTrees\\AppleTreeMesh_resource.crs",
    "Models\\Buildings\\WoodHouse\\WoodHouse1Mesh_resource.crs",
    "Models\\Buildings\\Chapel\\ChapelMesh_resource.crs",
    "Models\\Buildings\\Blacksmith\\BlacksmithMesh_resource.crs",
    "Models\\Buildings\\FishermansDock\\FishermansDockMesh_resource.crs",
    "Models\\Buildings\\StorageBarn\\StorageBarnMesh_resource.crs",
    "Models\\Buildings\\ForesterLodge\\ForesterLodgeMesh_resource.crs",
    "Models\\Buildings\\GathererShelter\\GathererShelterMesh_resource.crs",
    "Models\\Citizen\\CitizenMaleMesh_resource.crs",
    "Models\\NaturalResource\\Ore\\Ore01Mesh_resource.crs",
]:
    if mp in by0:
        audit_mesh(mp)

# 4. Peek at Save0.sav Block 1 header (decompressed)
sav0 = Path.home() / "Documents" / "Banished" / "Save" / "Save0.sav"
if sav0.exists():
    with sav0.open("rb") as f:
        ver, bcnt, magic, crc = struct.unpack("<HHII", f.read(12))
        blocks = [struct.unpack("<III", f.read(12)) for _ in range(bcnt)]
        f.seek(blocks[1][1])
        b1_comp = f.read(min(blocks[1][2], 200000))
    # Just read first window of Block 1!
    (wc,) = struct.unpack_from("<I", b1_comp, 0)
    off0, cs0, us0 = struct.unpack_from("<IHH", b1_comp, 4)
    print(f"\n=== 4. Save0.sav BLOCK 1 (GameState) ===")
    print(f"  total_windows={wc} (~{wc*32/1024:.1f} MB uncompressed), win0: off={off0} cs={cs0} us={us0}")
    if off0 + (cs0 or us0) <= len(b1_comp):
        from test_pkg_decompress import lzf_decompress
        win0 = lzf_decompress(b1_comp[off0:off0+cs0], max(us0, 0x8000)) if cs0 else b1_comp[off0:off0+us0]
        print("  win0 HEX[0..128]:", win0[:128].hex(" "))
        print("  win0 ASC[0..192]:", "".join(chr(c) if 32<=c<127 else "." for c in win0[:192]))
