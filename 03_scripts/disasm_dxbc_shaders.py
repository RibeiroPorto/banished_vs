import ctypes
import json
import struct
from pathlib import Path
from audit_banished_parity import by0, crs_body, rstr

dumps = Path(r"D:\projects\bani\04_dumps")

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

def disasm_dxbc(path: str, out_name: str):
    body = crs_body(path)
    idx = body.find(b"DXBC")
    if idx < 0:
        print(f"No DXBC in {path}")
        return
    (dxbc_len,) = struct.unpack_from("<I", body, idx + 24)
    dxbc = body[idx : idx + dxbc_len]
    blob = ctypes.POINTER(ID3DBlob)()
    hr = d3dcomp.D3DDisassemble(ctypes.c_char_p(dxbc), ctypes.c_size_t(len(dxbc)), 0, None, ctypes.byref(blob))
    if hr != 0 or not blob:
        print(f"FAIL {path} hr={hex(hr)} len={dxbc_len}")
        return
    vt = blob.contents.lpVtbl.contents
    txt = ctypes.string_at(vt.GetBufferPointer(blob), vt.GetBufferSize(blob)).decode("utf-8", "replace")
    (dumps / out_name).write_text(txt, encoding="utf-8")
    print(f"[OK] {path} -> {out_name} ({len(txt.splitlines())} lines)")

for sp, fn in [
    ("Material\\Opaque\\OpaqueMaterial_vs.crs", "shader_opaque_vs.asm"),
    ("Material\\Opaque\\OpaqueMaterial_ps.crs", "shader_opaque_ps.asm"),
    ("Material\\AlphaTest\\AlphaTestMaterial_vs.crs", "shader_alphatest_vs.asm"),
    ("Material\\AlphaTest\\AlphaTestMaterial_ps.crs", "shader_alphatest_ps.asm"),
    ("Material\\OpaqueSkin\\OpaqueSkinMaterial_vs.crs", "shader_skin_vs.asm"),
    ("Material\\Terrain\\TerrainMaterial_ps.crs", "shader_terrain_ps.asm"),
    ("Material\\Billboard\\BillboardMaterial_vs.crs", "shader_billboard_vs.asm"),
]:
    if sp in by0:
        disasm_dxbc(sp, fn)

# Also inspect MaterialInstance texture params & base material for key objects!
print("\n=== MATERIAL INSTANCE AUDIT ===")
for mp in [
    "Models\\NaturalResource\\Tree\\MaterialInstance\\OakTree_resource.crs",
    "Models\\NaturalResource\\FruitTrees\\MaterialInstance\\AppleTree_resource.crs",
    "Models\\Buildings\\WoodHouse\\MaterialInstance\\WoodHouse1_resource.crs",
    "Models\\Buildings\\Chapel\\MaterialInstance\\Chapel_resource.crs",
    "Models\\Buildings\\Blacksmith\\MaterialInstance\\Blacksmith_resource.crs",
    "Models\\Citizen\\MaterialInstance\\citizen_resource.crs",
    "Models\\NaturalResource\\Ore\\MaterialInstance\\Ore_resource.crs",
]:
    # case-insensitive lookup
    key = next((k for k in by0 if k.lower() == mp.lower()), None)
    if not key:
        print(f"  [MISS] {mp}")
        continue
    b = crs_body(key)
    p = 0
    has = b[p]; p += 1
    base_mat = ""
    if has: base_mat, p = rstr(b, p)
    (tcnt,) = struct.unpack_from("<i", b, p); p += 4
    texs = []
    for _ in range(tcnt):
        tn, p = rstr(b, p)
        h = b[p]; p += 1
        tr = ""
        if h: tr, p = rstr(b, p)
        texs.append((tn, tr))
    print(f"  [{key}] base='{base_mat}' texs={texs}")
