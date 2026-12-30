import struct
from collections import Counter
from pathlib import Path

dumps = Path(r"D:\projects\bani\04_dumps")

def dump_after_icon(name: str):
    raw = (dumps / f"{name}_dir.bin").read_bytes()
    pos = 0
    file_count, version, min_ver, user_ver, priority, platform = struct.unpack_from("<IIIIII", raw, pos)
    pos += 24
    can_override = raw[pos]
    pos += 1
    (crc, icon_w, icon_h) = struct.unpack_from("<III", raw, pos)
    pos += 12
    icon_bytes = icon_w * icon_h * 4
    pos += icon_bytes
    print(f"\n=== {name} (files={file_count}, ver={version}, prio={priority}, crc={hex(crc)}, icon={icon_w}x{icon_h}) ===")
    print(f"After icon offset={pos}, remaining={len(raw)-pos}")
    rem = raw[pos : pos + 256]
    print("HEX:", rem.hex(" "))
    print("ASC:", "".join(chr(b) if 32 <= b < 127 else "." for b in rem))

for n in ["patch0", "data0", "data1"]:
    dump_after_icon(n)
