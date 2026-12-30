import json
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
r2n = {int(e["rva"], 16): e["demangled"] for e in ex}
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

lines = []
for rva, label in [
    (0xfee60, "GraphicsMesh::Node::Serialize"),
    (0xff090, "GraphicsMesh::TriangleList::Serialize"),
    (0x5d4a0, "GraphicsMesh_helper_5d4a0 (nodes loop)"),
    (0x5c120, "GraphicsMesh_helper_5c120 (points/bones loop)"),
    (0xa48e0, "GraphicsMesh::PlatformSerialize"),
    (0xa4670, "GraphicsMesh_helper_a4670 (submesh PlatformSerialize?)"),
]:
    disasm_exact(rva, label, lines)

out_path = base / "04_dumps" / "graphics_mesh_platform_disasm.txt"
out_path.write_text("\n".join(lines), encoding="utf-8")
print(f"Wrote {len(lines)} lines to {out_path}")
for ln in lines[:160]:
    print(ln)
pe.close()
