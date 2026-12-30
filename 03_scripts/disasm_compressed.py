import json
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
rva_to_name = {int(e["rva"], 16): e["demangled"] for e in ex}

pe = pefile.PE(str(base / "00_inbox" / "Runtime-x64.dll"))
image_base = pe.OPTIONAL_HEADER.ImageBase

# Build PDATA function table so we know exact end of every function!
pdata = {}
for sec in pe.sections:
    if sec.Name.startswith(b".pdata"):
        raw = sec.get_data()
        for off in range(0, len(raw) - 11, 12):
            begin = int.from_bytes(raw[off:off+4], "little")
            end = int.from_bytes(raw[off+4:off+8], "little")
            if begin:
                pdata[begin] = end

def disasm_exact(rva: int, label: str, out_lines: list[str]):
    end = pdata.get(rva, rva + 512)
    size = end - rva
    out_lines.append(f"\n================ {label} (RVA {hex(rva)}..{hex(end)}, {size} bytes) ================")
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
        out_lines.append(f"  {ins.address - image_base:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

lines = []
for rva, name in [
    (0xaa560, "IO::CompressedStream::Open"),
    (0xa9aa0, "IO::CompressedStream::SetWindow"),
    (0xa96b0, "IO::CompressedStream::DecompressFromSource"),
    (0xa9780, "IO::CompressedStream::DecompressFromData"),
    (0xa9810, "IO::CompressedStream::CompressWindow"),
]:
    disasm_exact(rva, name, lines)

out_path = base / "04_dumps" / "compressed_stream_disasm.txt"
out_path.write_text("\n".join(lines), encoding="utf-8")
print(f"Wrote {len(lines)} lines to {out_path}")
for ln in lines[:180]:
    print(ln)
pe.close()
