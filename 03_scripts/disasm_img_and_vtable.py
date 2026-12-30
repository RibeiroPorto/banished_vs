import json
import struct
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
r2n = {int(e["rva"], 16): e["demangled"] for e in ex}
pe = pefile.PE(str(base / "00_inbox" / "Runtime-x64.dll"))
ib = pe.OPTIONAL_HEADER.ImageBase

print("=== IO::BinaryReader vtable ===")
vt = [int(e["rva"], 16) for e in ex if "IO::BinaryReader::`vftable'" in e["demangled"]][0]
raw = pe.get_data(vt, 0x100)
for i in range(28):
    addr = struct.unpack_from("<Q", raw, i * 8)[0]
    rva = addr - ib
    print(f"  +0x{i*8:02x}: {r2n.get(rva, hex(rva))}")

pdata = {}
for sec in pe.sections:
    if sec.Name.startswith(b".pdata"):
        pr = sec.get_data()
        for off in range(0, len(pr) - 11, 12):
            b = int.from_bytes(pr[off:off+4], "little")
            e = int.from_bytes(pr[off+4:off+8], "little")
            if b:
                pdata[b] = e

def disasm_exact(rva: int, label: str):
    end = pdata.get(rva, rva + 512)
    print(f"\n=== {label} ({hex(rva)}..{hex(end)}) ===")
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
        print(f"  {ins.address - ib:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

disasm_exact(0xf2ec0, "Video::ImageBuffer::PlatformSerialize")
pe.close()
