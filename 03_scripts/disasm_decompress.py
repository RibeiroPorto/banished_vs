import json
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
rva_to_name = {int(e["rva"], 16): e["demangled"] for e in ex}

pe = pefile.PE(str(base / "00_inbox" / "Runtime-x64.dll"))
image_base = pe.OPTIONAL_HEADER.ImageBase

pdata = {}
for sec in pe.sections:
    if sec.Name.startswith(b".pdata"):
        raw = sec.get_data()
        for off in range(0, len(raw) - 11, 12):
            begin = int.from_bytes(raw[off:off+4], "little")
            end = int.from_bytes(raw[off+4:off+8], "little")
            if begin:
                pdata[begin] = end

def disasm_exact(rva: int, label: str):
    end = pdata.get(rva, rva + 512)
    size = end - rva
    print(f"\n================ {label} (RVA {hex(rva)}..{hex(end)}, {size} bytes) ================")
    data = pe.get_data(rva, size)
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    for ins in md.disasm(data, image_base + rva):
        note = ""
        if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
            try:
                tgt_rva = int(ins.op_str, 16) - image_base
                if tgt_rva in rva_to_name:
                    note = f"  ; {rva_to_name[tgt_rva]}"
            except ValueError:
                pass
        print(f"  {ins.address - image_base:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

disasm_exact(0xc4660, "System::Compression::Decompress")
# Also check first 900 bytes of IO::PackageFile::ReadPackfile to see header layout
print("\n--- IO::PackageFile::ReadPackfile header (first 400 bytes) ---")
data = pe.get_data(0xb46b0, 450)
md = Cs(CS_ARCH_X86, CS_MODE_64)
for ins in md.disasm(data, image_base + 0xb46b0):
    note = ""
    if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
        try:
            tgt_rva = int(ins.op_str, 16) - image_base
            if tgt_rva in rva_to_name:
                note = f"  ; {rva_to_name[tgt_rva]}"
        except ValueError:
            pass
    print(f"  {ins.address - image_base:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

pe.close()
