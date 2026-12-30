import json
import struct
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from test_pkg_decompress import decompress_stream

base = Path(__file__).resolve().parent.parent
ex = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))
rva_to_name = {int(e["rva"], 16): e["demangled"] for e in ex}

print("=== KEY SERIALIZE & ASSET METHODS ===")
for kw in [
    "Audio::SoundBuffer::Serialize",
    "Audio::SoundBuffer::PlatformSerialize",
    "Video::ImageBuffer::Serialize",
    "Graphics::GraphicsMesh::Serialize",
    "UI::Font::Serialize",
    "UI::SpriteSheet::Serialize",
    "UI::StringTable::Serialize",
    "System::Hash::",
]:
    for e in ex:
        if kw in e["demangled"]:
            print(f"  {e['rva']:10s} {e['demangled']}")

# Check manifest for Texture / Font / Audio / SpriteSheet files in data0.pkg
manifest = json.loads((base / "04_dumps" / "data0_manifest.json").read_text(encoding="utf-8"))
entries = manifest["entries"]
print("\n=== SAMPLE ASSET PATHS BY CATEGORY ===")
for cat in ["Audio\\", "Font\\", "Material\\", "Models\\", "Dialog\\SpriteSheet", "StatusIcons\\"]:
    found = [e["path"] for e in entries if e["path"].startswith(cat)]
    print(f"  [{cat}] ({len(found)} total): {found[:5]}")

# Find all distinct concreteTypeHash values across data0.pkg (sample first 400 files or scan all!)
windata = base / "Banished" / "Win64" / "WinData" / "data0.pkg"
type_examples = {}
with windata.open("rb") as f:
    for e in entries:
        if not e["path"].endswith(".crs"):
            continue
        f.seek(e["offset"])
        blob = f.read(e["size"])
        try:
            dec = decompress_stream(blob)
            if len(dec) >= 24 and dec[:4] == b"\xaa\xaa\xaa\xaa":
                outer_h, inner_h, fver = struct.unpack_from("<III", dec, 12)
                if inner_h not in type_examples:
                    type_examples[inner_h] = (fver, e["path"], len(dec))
        except Exception:
            pass

print(f"\n=== DISTINCT .crs TYPE HASHES IN data0.pkg ({len(type_examples)} types) ===")
for h, (fv, path, sz) in sorted(type_examples.items(), key=lambda kv: kv[1][1]):
    print(f"  0x{h:08x}  v{fv:2d}  ({sz:7d} B)  {path}")
