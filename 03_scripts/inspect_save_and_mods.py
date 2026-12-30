import json
import struct
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from inspect_pkg_contents import parse_pkg_entries
from test_pkg_decompress import decompress_stream

base = Path(r"D:\projects\bani")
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
for rva, lbl in [
    (0xc1490, "Save::SaveLoad::SaveMetaData"),
    (0xc1b30, "Save::SaveLoad::LoadMetaData"),
    (0xc2560, "Save::SaveLoad::UpdateLoadFromFile"),
    (0xc2a80, "Save::SaveLoad::UpdateSave"),
]:
    disasm_exact(rva, lbl, lines)
(base / "04_dumps" / "save_disasm.txt").write_text("\n".join(lines), encoding="utf-8")
print(f"Wrote {len(lines)} lines to save_disasm.txt")

# Print IO::Persistence exports
print("\n=== IO::Persistence exports ===")
for e in ex:
    if "IO::Persistence::" in e["demangled"]:
        print(f"  {e['rva']:10s} {e['demangled']}")

# Inspect real .pkm mods in Banished\Win64\WinData!
windata = base / "Banished" / "Win64" / "WinData"
print("\n=== REAL .pkm MODS IN WinData ===")
for pkm in sorted(windata.glob("*.pkm")):
    if pkm.stat().st_size > 5_000_000:
        print(f"  {pkm.name:28s} size={pkm.stat().st_size:>11d} B (large pack)")
        continue
    try:
        meta, entries = parse_pkg_entries(pkm)
        print(f"  {pkm.name:28s} name='{meta['name']}' author='{meta['author']}' ver={meta['version']} prio={meta['priority']} files={meta['file_count']}")
        for e in entries[:5]:
            print(f"      -> {e['path']} ({e['size']} B)")
    except Exception as exc:
        print(f"  {pkm.name:28s} ERROR: {exc}")

# Check if any real Banished .sav files exist in Documents\Banished\Save
docs_save = Path.home() / "Documents" / "Banished" / "Save"
if docs_save.exists():
    savs = list(docs_save.glob("*.sav"))
    print(f"\n=== Real Banished .sav files in {docs_save} ({len(savs)}) ===")
    for s in savs[:5]:
        print(f"  {s.name} ({s.stat().st_size} B)")
else:
    print(f"\nNo {docs_save} directory found.")

pe.close()
