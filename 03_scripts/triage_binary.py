import hashlib
import json
import math
import sys
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path

import pefile


def compute_hashes(file_path: Path) -> dict:
    sha256 = hashlib.sha256()
    md5 = hashlib.md5()
    with file_path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            sha256.update(chunk)
            md5.update(chunk)
    return {
        "sha256": sha256.hexdigest(),
        "md5": md5.hexdigest(),
    }


def shannon_entropy(data: bytes) -> float:
    if not data:
        return 0.0
    counts = Counter(data)
    length = len(data)
    return round(
        -sum((c / length) * math.log2(c / length) for c in counts.values()),
        4,
    )


def decode_c_str(raw: bytes) -> str:
    return raw.rstrip(b"\x00").decode("latin-1", errors="replace")


def triage_pe(target: Path, output_dir: Path) -> Path:
    if not target.is_file():
        raise FileNotFoundError(f"Arquivo nao encontrado: {target}")

    report = {
        "file_name": target.name,
        "size_bytes": target.stat().st_size,
        "hashes": compute_hashes(target),
        "analyzed_at_utc": datetime.now(timezone.utc).isoformat(),
        "is_pe": False,
    }

    pe = None
    try:
        pe = pefile.PE(str(target), fast_load=True)
        pe.parse_data_directories(
            directories=[
                pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
                pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"],
            ]
        )

        machine = pe.FILE_HEADER.Machine
        arch_map = {
            0x014C: "x86 (32-bit)",
            0x8664: "x64 (64-bit)",
            0x01C0: "ARM",
            0xAA64: "ARM64",
        }
        ts = pe.FILE_HEADER.TimeDateStamp
        compile_ts = datetime.fromtimestamp(ts, tz=timezone.utc).isoformat()

        sections = []
        for sec in pe.sections:
            raw_data = sec.get_data()
            entropy = shannon_entropy(raw_data)
            sections.append(
                {
                    "name": decode_c_str(sec.Name),
                    "virtual_size": sec.Misc_VirtualSize,
                    "raw_size": sec.SizeOfRawData,
                    "entropy": entropy,
                    "high_entropy_flag": entropy > 7.2,
                    "characteristics": hex(sec.Characteristics),
                }
            )

        imports = []
        for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
            dll_name = decode_c_str(entry.dll)
            funcs = []
            for imp in entry.imports:
                if imp.name:
                    funcs.append(imp.name.decode("latin-1", errors="replace"))
                else:
                    funcs.append(f"ordinal_{imp.ordinal}")
            imports.append(
                {
                    "dll": dll_name,
                    "count": len(funcs),
                    "sample_functions": funcs[:25],
                }
            )

        exports = []
        if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") and pe.DIRECTORY_ENTRY_EXPORT:
            for sym in pe.DIRECTORY_ENTRY_EXPORT.symbols[:50]:
                if sym.name:
                    exports.append(sym.name.decode("latin-1", errors="replace"))
                else:
                    exports.append(f"ordinal_{sym.ordinal}")

        report.update(
            {
                "is_pe": True,
                "architecture": arch_map.get(machine, hex(machine)),
                "subsystem": pe.OPTIONAL_HEADER.Subsystem,
                "compile_timestamp_utc": compile_ts,
                "entry_point_rva": hex(pe.OPTIONAL_HEADER.AddressOfEntryPoint),
                "sections": sections,
                "imports": imports,
                "exports_sample": exports,
            }
        )
    except pefile.PEFormatError as exc:
        report["pe_error"] = str(exc)
    finally:
        if pe is not None:
            pe.close()

    output_dir.mkdir(parents=True, exist_ok=True)
    out_file = output_dir / f"{target.stem}_triage.json"
    out_file.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    return out_file


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Uso: python 03_scripts\\triage_binary.py <caminho_do_binario>")
        sys.exit(1)

    target_path = Path(sys.argv[1])
    base_dir = Path(__file__).resolve().parent.parent
    out = triage_pe(target_path, base_dir / "01_triage")
    print(f"[OK] Relatorio gerado em: {out}")
