import json
import struct
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
r2n = {int(e["rva"], 16): e["demangled"] for e in ex}

print("=== VertexBuffer / IndexBuffer Serialize RVAs ===")
for e in ex:
    if any(k in e["demangled"] for k in ["Video::VertexBuffer::Serialize", "Video::IndexBuffer::Serialize", "Video::VertexLayout::Serialize"]):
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
            if b:
                pdata[b] = e

for e in ex:
    if any(k in e["demangled"] for k in ["Video::VertexBuffer::Serialize(", "Video::IndexBuffer::Serialize("]):
        rva = int(e["rva"], 16)
        end = pdata.get(rva, rva + 300)
        print(f"\n--- {e['demangled']} ({hex(rva)}..{hex(end)}) ---")
        md = Cs(CS_ARCH_X86, CS_MODE_64)
        for ins in md.disasm(pe.get_data(rva, end - rva), ib + rva):
            note = ""
            if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
                try:
                    t = int(ins.op_str, 16) - ib
                    if t in r2n: note = f"  ; {r2n[t]}"
                except ValueError: pass
            print(f"  {ins.address - ib:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")
pe.close()
