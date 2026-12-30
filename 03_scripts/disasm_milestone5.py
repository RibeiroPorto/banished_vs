import json
import struct
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(r"D:\projects\bani")
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
r2n = {int(e["rva"], 16): e["demangled"] for e in ex}

for kw in ["Save::", "IO::Modification::", "Graphics::AnimationGroup::", "Graphics::Animation::"]:
    print(f"\n=== {kw} ===")
    for e in ex:
        if kw in e["demangled"] and not any(x in e["demangled"] for x in ["operator new", "operator delete", "_TypeName", "_ParentTypeName", "CreateInPlace", "CreateNew"]):
            print(f"  {e['rva']:10s} {e['demangled']}")

pe = pefile.PE(str(base / "00_inbox" / "Runtime-x64.dll"))
ib = pe.OPTIONAL_HEADER.ImageBase
pdata = {}
for sec in pe.sections:
    if sec.Name.startswith(b".pdata"):
        pr = sec.get_data()
        for off in range(0, len(pr) - 11, 12):
            b = int.from_bytes(pr[off:off+4], "little")
            e = int.from_bytes(pr[off+4:off+8], "little")
            if b: pdata[b] = e

def disasm_exact(rva: int, label: str, out: list[str]):
    end = pdata.get(rva, rva + 512)
    out.append(f"\n================ {label} ({hex(rva)}..{hex(end)}, {end-rva} B) ================")
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    for ins in md.disasm(pe.get_data(rva, end - rva), ib + rva):
        note = ""
        if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
            try:
                t = int(ins.op_str, 16) - ib
                if t in r2n: note = f"  ; {r2n[t]}"
            except ValueError: pass
        out.append(f"  {ins.address - ib:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

lines = []
for e in ex:
    d = e["demangled"]
    if any(k in d for k in [
        "Save::SaveFile::ReadHeader",
        "Save::SaveFile::Open",
        "Save::SaveFile::Create",
        "Save::SaveFile::Serialize",
        "Save::SaveGame::",
        "Graphics::Animation::Serialize(",
        "Graphics::AnimationGroup::Serialize(",
        "IO::Modification::Load",
        "IO::Modification::Mount",
    ]):
        disasm_exact(int(e["rva"], 16), d, lines)

out_path = base / "04_dumps" / "milestone5_disasm.txt"
out_path.write_text("\n".join(lines), encoding="utf-8")
print(f"\nWrote {len(lines)} lines to {out_path}")
pe.close()
