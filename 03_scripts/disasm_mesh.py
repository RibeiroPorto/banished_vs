import json
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
r2n = {int(e["rva"], 16): e["demangled"] for e in ex}

print("=== GRAPHICS SERIALIZE EXPORTS ===")
for e in ex:
    if "::Serialize(" in e["demangled"] and ("Graphics::GraphicsMesh" in e["demangled"] or "Graphics::Geometry" in e["demangled"] or "Graphics::MaterialInstance" in e["demangled"] or "Video::VertexLayout" in e["demangled"]):
        print(f"  {e['rva']:10s} {e['demangled']}")

# List sample Models\ mesh files from data0_manifest.json
manifest = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
meshes = [e["path"] for e in manifest["entries"] if e["path"].startswith("Models\\") and "Mesh" in e["path"] and e["path"].endswith(".crs")]
mats = [e["path"] for e in manifest["entries"] if e["path"].startswith("Models\\") and "MaterialInstance" in e["path"] and e["path"].endswith(".crs")]
print(f"\nTotal Models\\*Mesh*.crs: {len(meshes)}")
for m in meshes[:20]:
    print(" ", m)
print(f"\nTotal Models\\*MaterialInstance*.crs: {len(mats)}")
for m in mats[:10]:
    print(" ", m)

pe = pefile.PE(str(base / "00_inbox" / "Runtime-x64.dll"))
ib = pe.OPTIONAL_HEADER.ImageBase
pdata = {}
for sec in pe.sections:
    if sec.Name.startswith(b".pdata"):
        pr = sec.get_data()
        for off in range(0, len(pr) - 11, 12):
            b = int.from_bytes(pr[off:off+4], "little")
            e = int.from_bytes(pr[off+4:off+8], "little")
            if b:
                pdata[b] = e

def disasm_exact(rva: int, label: str, out: list[str]):
    end = pdata.get(rva, rva + 512)
    out.append(f"\n================ {label} ({hex(rva)}..{hex(end)}, {end-rva} B) ================")
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    for ins in md.disasm(pe.get_data(rva, end - rva), ib + rva):
        note = ""
        if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
            try:
                t = int(ins.op_str, 16) - ib
                if t in r2n:
                    note = f"  ; {r2n[t]}"
            except ValueError:
                pass
        out.append(f"  {ins.address - ib:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

targets = []
for e in ex:
    d = e["demangled"]
    if any(k in d for k in [
        "Graphics::GraphicsMesh::Serialize(",
        "Graphics::Geometry::Serialize(",
        "Graphics::MaterialInstance::Serialize(",
    ]):
        targets.append((int(e["rva"], 16), d))

lines = []
for rva, name in targets:
    disasm_exact(rva, name, lines)

out_path = base / "04_dumps" / "graphics_mesh_disasm.txt"
out_path.write_text("\n".join(lines), encoding="utf-8")
print(f"\nWrote {len(lines)} lines to {out_path}")
pe.close()
