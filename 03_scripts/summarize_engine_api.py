import json
import re
from collections import defaultdict
from pathlib import Path


def parse_class(demangled: str) -> tuple[str, str]:
    # Strip access specifiers and return types to extract Namespace::Class::Method
    m = re.search(r"([A-Za-z_][A-Za-z0-9_<>:, ]*?)::(~?[A-Za-z_][A-Za-z0-9_]*|operator[^ (]*)\(", demangled)
    if not m:
        return ("<other>", "<func>")
    full_cls = m.group(1).strip()
    # Strip leading return type words (take last space-separated token if outside templates)
    depth = 0
    last_space = -1
    for i, ch in enumerate(full_cls):
        if ch == "<":
            depth += 1
        elif ch == ">":
            depth -= 1
        elif ch == " " and depth == 0:
            last_space = i
    if last_space != -1:
        full_cls = full_cls[last_space + 1 :].lstrip("*&")
    ns = full_cls.split("::")[0] if "::" in full_cls else "<global>"
    return (ns, full_cls)


def main():
    base = Path(__file__).resolve().parent.parent
    exports = json.loads((base / "04_dumps" / "Runtime-x64_exports.json").read_text(encoding="utf-8"))

    by_ns = defaultdict(lambda: defaultdict(list))
    for e in exports:
        ns, cls = parse_class(e["demangled"])
        by_ns[ns][cls].append(e)

    print(f"Total Runtime-x64.dll exports: {len(exports)}\n")
    print("=== NAMESPACE SUMMARY ===")
    for ns in sorted(by_ns.keys()):
        classes = by_ns[ns]
        total = sum(len(v) for v in classes.values())
        print(f"  {ns:20s} : {len(classes):3d} classes, {total:4d} exports")

    # Dump full class catalog to 04_dumps/runtime_class_catalog.json
    catalog = {}
    for ns, classes in sorted(by_ns.items()):
        catalog[ns] = {cls: [e["demangled"] for e in items] for cls, items in sorted(classes.items())}
    (base / "04_dumps" / "runtime_class_catalog.json").write_text(json.dumps(catalog, indent=2), encoding="utf-8")

    # Print IO, Audio, Video, Object classes and IO methods in detail
    for interesting_ns in ["IO", "Audio", "Sound", "Video", "Graphics", "Object", "UI", "System"]:
        if interesting_ns in by_ns:
            print(f"\n=== {interesting_ns} CLASSES ===")
            for cls in sorted(by_ns[interesting_ns].keys()):
                print(f"  {cls} ({len(by_ns[interesting_ns][cls])})")

    if "IO" in by_ns:
        print("\n=== IO PACKAGE/FILE METHODS ===")
        for cls, items in sorted(by_ns["IO"].items()):
            if any(k in cls.lower() for k in ["pack", "file", "comp", "stream", "dir", "zip", "data"]):
                print(f"\n[{cls}]")
                for e in items:
                    print(f"  {e['rva']}  {e['demangled']}")


if __name__ == "__main__":
    main()
