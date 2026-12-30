import json
import struct
from pathlib import Path
from inspect_mesh_binary import load_body, read_str, read_ext_ref, by_path

def parse_dx11_mesh(path: str):
    body = load_body(path)
    pos = 0
    fbx, pos = read_str(body, pos)
    pos += 24 + 12  # bounds + i0,f0,f1
    (lod_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
    for _ in range(lod_cnt):
        pos += 4
        _, pos = read_str(body, pos)
        _, pos = read_ext_ref(body, pos)
    (mat_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
    for _ in range(mat_cnt):
        (sub_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
        for _ in range(sub_cnt):
            _, pos = read_ext_ref(body, pos)
    (node_cnt,) = struct.unpack_from("<i", body, pos); pos += 4
    for _ in range(node_cnt):
        _, pos = read_str(body, pos)
        pos += 4 + 16 + 12 + 16 + 12
    aab_min = struct.unpack_from("<3f", body, pos); pos += 12
    aab_max = struct.unpack_from("<3f", body, pos); pos += 12

    print(f"\n=== {path} (lods={lod_cnt}, nodes={node_cnt}, AABB={tuple(round(x,2) for x in aab_min)}..{tuple(round(x,2) for x in aab_max)}) ===")
    # Chunk 1: DX9
    m1, sz1, v1 = struct.unpack_from("<III", body, pos); pos += 12
    print(f"  DX9 chunk: magic={hex(m1)} sz={sz1} ver={v1} end_tag={body[pos+sz1-4:pos+sz1].hex()}")
    pos += sz1  # sz ALREADY includes 0xBBBBBBBB!

    # Chunk 2: DX11
    m2, sz2, v2 = struct.unpack_from("<III", body, pos); pos += 12
    cstart = pos
    print(f"  DX11 chunk: magic={hex(m2)} sz={sz2} ver={v2} end_tag={body[cstart+sz2-4:cstart+sz2].hex()}")
    p = cstart
    (dx11_hdr,) = struct.unpack_from("<i", body, p); p += 4
    (tl_cnt,) = struct.unpack_from("<i", body, p); p += 4
    print(f"  dx11_hdr={dx11_hdr}, tl_cnt={tl_cnt}")
    for ti in range(tl_cnt):
        tl = struct.unpack_from("<6i", body, p); p += 24
        print(f"    TL[{ti}]: mat={tl[0]} startVert={tl[1]} vertCnt={tl[2]} startIdx={tl[3]} idxCnt={tl[4]} unk={tl[5]}")

    # Next is [lod+0x40] (IndexBuffer!) then [lod+0x20] (VertexBuffer!)!
    # Look at bytes right here:
    print(f"  At IB (off={p-cstart}): {body[p:p+32].hex(' ')}")
    ib_flag = body[p]; p += 1
    (ib_bytes,) = struct.unpack_from("<i", body, p); p += 4
    print(f"  IB: flag={ib_flag}, bytes={ib_bytes} ({ib_bytes//2} uint16s), first 6 idx={struct.unpack_from('<6H', body, p)}")
    p += ib_bytes

    print(f"  At VB (off={p-cstart}): {body[p:p+40].hex(' ')}")
    vb_flag = body[p]; p += 1
    vstride, vbytes = struct.unpack_from("<ii", body, p); p += 8
    print(f"  VB: flag={vb_flag}, stride={vstride}, bytes={vbytes} ({vbytes//vstride if vstride else 0} verts)")
    if vstride and vbytes >= vstride * 2:
        # Print first 2 vertices as floats!
        nf = vstride // 4
        for vi in range(2):
            flts = struct.unpack_from(f"<{nf}f", body, p + vi * vstride)
            print(f"    V[{vi}] floats: {[round(x, 3) for x in flts]}")
            print(f"    V[{vi}] hex:    {body[p+vi*vstride:p+(vi+1)*vstride].hex(' ')}")
    p += vbytes

    # Check remaining bytes (depth IB + depth VB + trailing int + 0xBBBBBBBB!)
    print(f"  After main VB: pos={p-cstart}/{sz2}, next 20 bytes={body[p:p+20].hex(' ')}")

for cand in [
    "Models\\Buildings\\WoodHouse\\WoodHouse1Mesh_resource.crs",
    "Models\\Buildings\\WoodHouse\\WoodHouse1Build01Mesh_resource.crs",
    "Models\\Buildings\\Chapel\\ChapelMesh_resource.crs",
    "Models\\Animals\\Chicken\\ChickenMesh_resource.crs",
]:
    if cand in by_path:
        parse_dx11_mesh(cand)
