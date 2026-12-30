import json
import re
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))

targets = [
    "IO::PackageFile::",
    "IO::CompressedStream::",
    "IO::CompressedFileStream::",
    "IO::FileSystem::",
    "Audio::Device::",
    "Audio::SoundBuffer::",
]

for kw in targets:
    print(f"\n=== {kw} ===")
    for e in ex:
        if kw in e["demangled"]:
            print(f"  {e['rva']:10s} {e['demangled']}")

# Also extract game-specific strings from Application-x64.exe (object/component types)
app_data = (base / "00_inbox" / "Application-x64.exe").read_bytes()
strs = sorted(set(m.decode("ascii") for m in re.findall(rb"[A-Za-z0-9_\\/.:-]{6,80}", app_data)))
pkg_strs = [s for s in strs if any(k in s.lower() for k in [".pkg", ".crs", ".rsc", ".pkm", "windata", "audio\\", "dialog\\", "game\\"])]
print(f"\n=== Application-x64.exe resource/path strings ({len(pkg_strs)} matches, first 80) ===")
for s in pkg_strs[:80]:
    print(" ", s)
