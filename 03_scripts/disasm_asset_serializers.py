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

def read_cstr(rva: int) -> str | None:
    try:
        chunk = pe.get_data(rva, 64)
        z = chunk.find(b"\x00")
        if z > 0:
            s = chunk[:z]
            if all(32 <= b < 127 for b in s):
                return s.decode("ascii")
    except Exception:
        pass
    return None

def disasm_exact(rva: int, label: str, out: list[str]):
    end = pdata.get(rva, rva + 512)
    size = end - rva
    out.append(f"\n================ {label} (RVA {hex(rva)}..{hex(end)}, {size} bytes) ================")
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
        elif "rip +" in ins.op_str:
            try:
                # extract hex offset after rip +
                disp = int(ins.op_str.split("rip + ")[1].split("]")[0], 16)
                tgt_rva = (ins.address + ins.size + disp) - image_base
                s = read_cstr(tgt_rva)
                if s:
                    note = f'  ; "{s}"'
            except Exception:
                pass
        out.append(f"  {ins.address - image_base:08x}: {ins.mnemonic:8s} {ins.op_str}{note}")

lines = []
for rva, name in [
    (0xe0210, "Audio::SoundBuffer::Serialize"),
    (0xe0350, "Audio::SoundBuffer::PlatformSerialize"),
    (0xf2480, "Video::ImageBuffer::Serialize"),
    (0x11d6d0, "UI::StringTable::Serialize"),
    (0x11d4c0, "UI::SpriteSheet::Serialize"),
    (0x117460, "UI::Font::Serialize"),
]:
    disasm_exact(rva, name, lines)

out_path = base / "04_dumps" / "asset_serializers_disasm.txt"
out_path.write_text("\n".join(lines), encoding="utf-8")
print(f"Wrote {len(lines)} lines to {out_path}")
for ln in lines[:180]:
    print(ln)
pe.close()
