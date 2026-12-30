import json
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))

rva_to_name = {int(e["rva"], 16): e["demangled"] for e in ex}

print("=== IO::CompressedStream & CompressedFileStream ===")
for e in ex:
    if "IO::Compressed" in e["demangled"]:
        print(f"  {e['rva']:10s} {e['demangled']}")

pe = pefile.PE(str(base / "00_inbox" / "Runtime-x64.dll"))
image_base = pe.OPTIONAL_HEADER.ImageBase

def disasm_func(rva: int, max_bytes: int = 1200, label: str = ""):
    print(f"\n================ {label} (RVA {hex(rva)}) ================")
    data = pe.get_data(rva, max_bytes)
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = False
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
        if ins.mnemonic == "ret" and (ins.address - (image_base + rva)) > 40:
            break

# Disassemble IO::PackageFile::ReadPackfile (0xb46b0)
disasm_func(0xb46b0, 1400, "IO::PackageFile::ReadPackfile")
pe.close()
