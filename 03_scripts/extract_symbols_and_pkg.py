import ctypes
import json
import re
from collections import defaultdict
from pathlib import Path

import pefile

dbghelp = ctypes.windll.dbghelp
UnDecorateSymbolName = dbghelp.UnDecorateSymbolName
UnDecorateSymbolName.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32]
UnDecorateSymbolName.restype = ctypes.c_uint32

UNDNAME_COMPLETE = 0x0000
UNDNAME_NO_ACCESS_SPECIFIERS = 0x0080


def demangle(name: str) -> str:
    if not name.startswith("?"):
        return name
    buf = ctypes.create_string_buffer(4096)
    res = UnDecorateSymbolName(name.encode("ascii", errors="ignore"), buf, 4096, UNDNAME_COMPLETE)
    return buf.value.decode("utf-8", errors="replace") if res else name


def demangle_rtti(raw_rtti: str) -> str:
    # MSVC TypeDescriptor name looks like .?AVClassName@Namespace@@ or .?AU...@@
    # Wrap as a dummy symbol to demangle type name, or parse directly
    if raw_rtti.startswith(".?AV") or raw_rtti.startswith(".?AU"):
        body = raw_rtti[4:]
        if body.endswith("@@"):
            body = body[:-2]
        parts = [p for p in body.split("@") if p]
        return "::".join(reversed(parts))
    return raw_rtti


def extract_rtti(binary_path: Path) -> list[str]:
    data = binary_path.read_bytes()
    matches = set(re.findall(rb"\.\?A[VU][A-Za-z0-9_@$?]+@@", data))
    demangled = sorted({demangle_rtti(m.decode("ascii", errors="ignore")) for m in matches})
    return demangled


def extract_exports(binary_path: Path) -> list[dict]:
    pe = pefile.PE(str(binary_path), fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
    out = []
    if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") and pe.DIRECTORY_ENTRY_EXPORT:
        for sym in pe.DIRECTORY_ENTRY_EXPORT.symbols:
            raw = sym.name.decode("ascii", errors="replace") if sym.name else f"ordinal_{sym.ordinal}"
            out.append({
                "ordinal": sym.ordinal,
                "rva": hex(sym.address),
                "mangled": raw,
                "demangled": demangle(raw),
            })
    pe.close()
    return out


def group_by_namespace(names: list[str]) -> dict[str, list[str]]:
    groups = defaultdict(list)
    for n in names:
        ns = n.split("::")[0] if "::" in n else "<global>"
        groups[ns].append(n)
    return {k: sorted(v) for k, v in sorted(groups.items())}


def main():
    base = Path(__file__).resolve().parent.parent
    inbox = base / "00_inbox"
    dumps = base / "04_dumps"
    dumps.mkdir(parents=True, exist_ok=True)

    summary = {}

    for bin_name in ["Runtime-x64.dll", "Application-x64.exe", "VideoDX11-x64.dll", "VideoDX9-x64.dll"]:
        p = inbox / bin_name
        exports = extract_exports(p)
        rtti = extract_rtti(p)
        ns_groups = group_by_namespace(rtti)

        (dumps / f"{p.stem}_exports.json").write_text(json.dumps(exports, indent=2), encoding="utf-8")
        (dumps / f"{p.stem}_rtti.json").write_text(json.dumps(ns_groups, indent=2), encoding="utf-8")

        summary[bin_name] = {
            "export_count": len(exports),
            "rtti_class_count": len(rtti),
            "rtti_namespaces": {k: len(v) for k, v in ns_groups.items()},
        }

    # Inspect .pkg headers
    windata = base / "Banished" / "Win64" / "WinData"
    pkg_info = {}
    for pkg_name in ["patch0.pkg", "patch1.pkg", "data0.pkg", "data1.pkg"]:
        pp = windata / pkg_name
        if pp.exists():
            head = pp.read_bytes()[:256]
            tail = b""
            size = pp.stat().st_size
            with pp.open("rb") as f:
                if size > 256:
                    f.seek(size - 256)
                    tail = f.read(256)
                else:
                    tail = head
            pkg_info[pkg_name] = {
                "size": size,
                "head_hex": head[:128].hex(" "),
                "head_ascii": "".join(chr(b) if 32 <= b < 127 else "." for b in head[:128]),
                "tail_hex": tail[-128:].hex(" "),
                "tail_ascii": "".join(chr(b) if 32 <= b < 127 else "." for b in tail[-128:]),
            }

    (dumps / "pkg_headers.json").write_text(json.dumps(pkg_info, indent=2), encoding="utf-8")
    (dumps / "binary_symbol_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary, indent=2))
    print("\n--- PKG HEADERS ---")
    for k, v in pkg_info.items():
        print(f"\n[{k}] size={v['size']}")
        print("  HEAD:", v["head_hex"][:95])
        print("  ASCI:", v["head_ascii"][:64])
        print("  TAIL:", v["tail_ascii"][-64:])


if __name__ == "__main__":
    main()
