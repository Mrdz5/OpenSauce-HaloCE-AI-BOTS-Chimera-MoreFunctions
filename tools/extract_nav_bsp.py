import os
import sys
import struct
import zlib
import math

MAPS_DIR = r"C:\HALOCE\maps"
OUT_DIR = r"C:\HALOCE\bots\nav_cache"

# Parámetros de generación de malla caminable
CELL_SIZE = 3.5          # Distancia mínima entre nodos del suelo (unidades Halo)
MAX_LINK_DIST = 6.5      # Distancia máxima para conectar nodos vecinos
MAX_STEP_Z = 0.85        # Altura máxima de escalón/rampa entre nodos conectados
MIN_FLOOR_NZ = 0.70      # Normal Z mínima para considerar superficie caminable (~45°)
BSP_SCAN_LIMIT = 20      # Máximo de BSPs por mapa (campaña multi-BSP)



def u32(buf, off):
    return struct.unpack_from("<I", buf, off)[0]


def i32(buf, off):
    return struct.unpack_from("<i", buf, off)[0]


def i16(buf, off):
    return struct.unpack_from("<h", buf, off)[0]


def u16(buf, off):
    return struct.unpack_from("<H", buf, off)[0]


def f32(buf, off):
    return struct.unpack_from("<f", buf, off)[0]


def read_tag_block(buf, off, magic):
    count = u32(buf, off)
    ptr = u32(buf, off + 4)
    if count == 0 or ptr < magic:
        return 0, 0
    return count, ptr - magic



def load_map_buffer(path):
    with open(path, "rb") as f:
        raw = f.read()
    if len(raw) < 0x800:
        return None, "archivo muy pequeño"

    sig = u32(raw, 0x00)
    ver = u32(raw, 0x04)
    if sig != 0x68656164:  # 'head'
        return None, "firma 'head' inválida"
    if ver not in (0x261, 0x07):
        return None, f"versión no soportada: 0x{ver:X}"

    decompressed_size = u32(raw, 0x08)
    tag_data_offset = u32(raw, 0x10)
    map_name = raw[0x20:0x40].split(b"\x00", 1)[0].decode("latin1", errors="ignore").strip()

    if map_name.lower() in ("ui", "bitmaps", "sounds", "loc"):
        return None, f"mapa de sistema/recursos ({map_name})"

    if len(raw) < decompressed_size and tag_data_offset >= len(raw):
        try:
            body = zlib.decompress(raw[0x800:])
            raw = raw[:0x800] + body
        except Exception as e:
            return None, f"error descomprimiendo zlib: {e}"

    return raw, map_name



def find_collision_bsp_offset(buf, bsp_base, bsp_size, bsp_magic):
    if bsp_base + 0x18 > len(buf) or bsp_magic < bsp_base:
        return None
    real_bsp_magic = bsp_magic - bsp_base
    sbsp_hdr_ptr = u32(buf, bsp_base)
    if sbsp_hdr_ptr < real_bsp_magic:
        return None
    sbsp_off = sbsp_hdr_ptr - real_bsp_magic
    if sbsp_off < bsp_base or sbsp_off + 0xC0 > len(buf):
        return None

    for rel in [0xB0, 0xAC, 0xB4, 0xB8] + list(range(0x00, 0x340, 4)):
        if sbsp_off + rel + 8 > len(buf):
            continue
        cnt = u32(buf, sbsp_off + rel)
        ptr = u32(buf, sbsp_off + rel + 4)
        if 1 <= cnt <= 16 and ptr >= real_bsp_magic:
            c_off_file = ptr - real_bsp_magic
            if bsp_base <= c_off_file <= bsp_base + bsp_size - 0x60 and c_off_file + 0x60 <= len(buf):
                planes_cnt = u32(buf, c_off_file + 0x0C)
                planes_ptr = u32(buf, c_off_file + 0x10)
                surfs_cnt = u32(buf, c_off_file + 0x3C)
                surfs_ptr = u32(buf, c_off_file + 0x40)
                verts_cnt = u32(buf, c_off_file + 0x54)
                verts_ptr = u32(buf, c_off_file + 0x58)
                if (4 <= planes_cnt <= 200000 and planes_ptr >= real_bsp_magic and
                    4 <= surfs_cnt <= 300000 and surfs_ptr >= real_bsp_magic and
                    4 <= verts_cnt <= 300000 and verts_ptr >= real_bsp_magic):
                    return c_off_file
    return None



def write_lua_cache(out_path, nodes, edges):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("-- Generado automaticamente por tools/extract_nav_bsp.py\n")
        f.write("return {\n")
        f.write("  nodes = {\n")
        for nid in sorted(nodes.keys()):
            n = nodes[nid]
            f.write(
                f"    [{nid}] = {{ x={n['x']:.3f}, y={n['y']:.3f}, z={n['z']:.3f}, "
                f"weight={n['weight']}, triggers_near={n['triggers_near']}, "
                f"clearance={n['clearance']}, coverage={n['coverage']:.2f} }},\n"
            )
        f.write("  },\n")
        f.write("  edges = {\n")
        for nid in sorted(edges.keys()):
            nbrs = edges[nid]
            if not nbrs:
                f.write(f"    [{nid}] = {{}},\n")
            else:
                parts = [f"[{oid}]={cost:.3f}" for oid, cost in sorted(nbrs.items())]
                f.write(f"    [{nid}] = {{ {', '.join(parts)} }},\n")
        f.write("  },\n")
        f.write(f"  next_id = {len(nodes) + 1}\n")
        f.write("}\n")



def extract_bsp_walkable_points(buf, bsp_base, bsp_size, bsp_magic):
    cbsp_off = find_collision_bsp_offset(buf, bsp_base, bsp_size, bsp_magic)
    if cbsp_off is None:
        return []

    real_bsp_magic = bsp_magic - bsp_base
    planes_cnt, planes_off = read_tag_block(buf, cbsp_off + 0x0C, real_bsp_magic)
    surfs_cnt, surfs_off = read_tag_block(buf, cbsp_off + 0x3C, real_bsp_magic)
    edges_cnt, edges_off = read_tag_block(buf, cbsp_off + 0x48, real_bsp_magic)
    verts_cnt, verts_off = read_tag_block(buf, cbsp_off + 0x54, real_bsp_magic)

    if (planes_off < bsp_base or surfs_off < bsp_base or edges_off < bsp_base or verts_off < bsp_base or
        planes_off + planes_cnt * 16 > len(buf) or
        surfs_off + surfs_cnt * 12 > len(buf) or
        edges_off + edges_cnt * 24 > len(buf) or
        verts_off + verts_cnt * 16 > len(buf)):
        return []

    verts = []
    for i in range(verts_cnt):
        vo = verts_off + i * 16
        verts.append((f32(buf, vo), f32(buf, vo + 4), f32(buf, vo + 8)))

    walkable_samples = []
    for s in range(surfs_cnt):
        so = surfs_off + s * 12
        plane_idx = u16(buf, so + 0x00)
        first_edge = i32(buf, so + 0x04)

        if plane_idx >= planes_cnt or first_edge < 0 or first_edge >= edges_cnt:
            continue

        po = planes_off + plane_idx * 16
        nx, ny, nz = f32(buf, po), f32(buf, po + 4), f32(buf, po + 8)
        if nz < MIN_FLOOR_NZ:
            continue

        poly_verts = []
        edge_idx = first_edge
        visited = 0
        while 0 <= edge_idx < edges_cnt and visited < 32:
            eo = edges_off + edge_idx * 24
            sv = i32(buf, eo + 0x00)
            ev = i32(buf, eo + 0x04)
            fwd_edge = i32(buf, eo + 0x08)
            rev_edge = i32(buf, eo + 0x0C)
            left_surf = i32(buf, eo + 0x10)

            if left_surf == s:
                if 0 <= sv < verts_cnt:
                    poly_verts.append(verts[sv])
                edge_idx = fwd_edge
            else:
                if 0 <= ev < verts_cnt:
                    poly_verts.append(verts[ev])
                edge_idx = rev_edge

            visited += 1
            if edge_idx == first_edge:
                break

        if len(poly_verts) >= 3:
            cx = sum(p[0] for p in poly_verts) / len(poly_verts)
            cy = sum(p[1] for p in poly_verts) / len(poly_verts)
            cz = sum(p[2] for p in poly_verts) / len(poly_verts)
            walkable_samples.append((cx, cy, cz, nz))

    return walkable_samples


def extract_firing_positions(buf, scnr_off, tag_magic):
    best_fps = []
    for rel in range(0x3D0, 0x520, 4):
        enc_cnt, enc_off = read_tag_block(buf, scnr_off + rel, tag_magic)
        if 1 <= enc_cnt <= 512 and enc_off + enc_cnt * 0xB0 <= len(buf):
            for fp_rel in (0x5C, 0x60, 0x64, 0x68, 0x58):
                valid_enc = True
                temp_fps = []
                for e in range(enc_cnt):
                    eo = enc_off + e * 0xB0
                    fp_cnt, fp_off = read_tag_block(buf, eo + fp_rel, tag_magic)
                    if fp_cnt > 8192 or (fp_cnt > 0 and fp_off + fp_cnt * 0x18 > len(buf)):
                        valid_enc = False
                        break
                    for f in range(fp_cnt):
                        fo = fp_off + f * 0x18
                        x, y, z = f32(buf, fo), f32(buf, fo + 4), f32(buf, fo + 8)
                        if not (math.isfinite(x) and math.isfinite(y) and math.isfinite(z)):
                            valid_enc = False
                            break
                        if abs(x) > 5000.0 or abs(y) > 5000.0 or abs(z) > 5000.0:
                            valid_enc = False
                            break
                        if abs(x) > 0.001 or abs(y) > 0.001 or abs(z) > 0.001:
                            temp_fps.append((x, y, z))
                    if not valid_enc:
                        break
                if valid_enc and len(temp_fps) > len(best_fps):
                    best_fps = temp_fps
    return best_fps





def build_nav_graph(walk_samples, firing_positions):
    grid = {}

    def cell_key(x, y, z):
        return (int(math.floor(x / CELL_SIZE)),
                int(math.floor(y / CELL_SIZE)),
                int(math.floor(z / 2.0)))

    for (x, y, z) in firing_positions:
        k = cell_key(x, y, z)
        if k not in grid:
            grid[k] = {
                "x": x, "y": y, "z": z + 0.05,
                "weight": 99, "triggers_near": 1, "clearance": 8, "coverage": 1.0
            }

    for (x, y, z, nz) in walk_samples:
        k = cell_key(x, y, z)
        if k not in grid:
            clearance = 8 if nz >= 0.92 else 5
            coverage = 0.85 if nz >= 0.95 else 0.55
            grid[k] = {
                "x": x, "y": y, "z": z + 0.05,
                "weight": 10, "triggers_near": 0, "clearance": clearance, "coverage": coverage
            }

    items = sorted(grid.items(), key=lambda kv: (kv[0][2], kv[0][0], kv[0][1]))
    nodes = {}
    key_to_id = {}
    for idx, (k, data) in enumerate(items, start=1):
        nodes[idx] = data
        key_to_id[k] = idx

    edges = {idx: {} for idx in nodes}
    for k, uid in key_to_id.items():
        u = nodes[uid]
        gx, gy, gz = k
        for dx in (-2, -1, 0, 1, 2):
            for dy in (-2, -1, 0, 1, 2):
                for dz in (-1, 0, 1):
                    if dx == 0 and dy == 0 and dz == 0:
                        continue
                    nk = (gx + dx, gy + dy, gz + dz)
                    vid = key_to_id.get(nk)
                    if vid is None or vid <= uid:
                        continue
                    v = nodes[vid]
                    dist_xy = math.hypot(u["x"] - v["x"], u["y"] - v["y"])
                    diff_z = abs(u["z"] - v["z"])
                    if dist_xy <= MAX_LINK_DIST and diff_z <= MAX_STEP_Z:
                        cost = round(math.hypot(dist_xy, diff_z), 3)
                        edges[uid][vid] = cost
                        edges[vid][uid] = cost

    return nodes, edges
    
def process_map(path):
    buf, info = load_map_buffer(path)
    if buf is None:
        return f"OMITIDO ({os.path.basename(path)}): {info}"

    map_name = info
    tag_data_offset = u32(buf, 0x10)
    if tag_data_offset + 0x28 > len(buf):
        return f"ERROR ({map_name}): tag_data_offset fuera de rango"

    index_magic = 0x40440000 - tag_data_offset
    tag_array_ptr = u32(buf, tag_data_offset + 0x00)
    tag_count = u32(buf, tag_data_offset + 0x0C)
    tag_array_off = tag_array_ptr - index_magic

    if tag_array_off < 0 or tag_array_off + tag_count * 32 > len(buf):
        return f"ERROR ({map_name}): tag_array inválido"

    scnr_off = None
    for i in range(min(tag_count, 32)):
        to = tag_array_off + i * 32
        cls = u32(buf, to + 0x00)
        data_ptr = u32(buf, to + 0x14)
        if cls == 0x73636E72 and data_ptr >= index_magic:
            scnr_off = data_ptr - index_magic
            break

    if scnr_off is None or scnr_off + 0x5B0 > len(buf):
        return f"ERROR ({map_name}): no se encontró tag 'scnr'"

    bsps_cnt, bsps_off = read_tag_block(buf, scnr_off + 0x5A4, index_magic)
    if bsps_cnt == 0:
        bsps_cnt, bsps_off = read_tag_block(buf, scnr_off + 0x540, index_magic)
    if bsps_cnt == 0:
        return f"ERROR ({map_name}): 0 structure_bsps"

    all_walk = []
    for b in range(min(bsps_cnt, BSP_SCAN_LIMIT)):
        bo = bsps_off + b * 0x20
        bsp_base = u32(buf, bo + 0x00)
        bsp_size = u32(buf, bo + 0x04)
        bsp_magic = u32(buf, bo + 0x08)
        pts = extract_bsp_walkable_points(buf, bsp_base, bsp_size, bsp_magic)
        all_walk.extend(pts)

    fps = extract_firing_positions(buf, scnr_off, index_magic)
    if not all_walk and not fps:
        return f"AVISO ({map_name}): 0 puntos extraídos"

    nodes, edges = build_nav_graph(all_walk, fps)
    out_file = os.path.join(OUT_DIR, f"{map_name}.lua")
    write_lua_cache(out_file, nodes, edges)
    return (
        f"OK ({os.path.basename(path)} -> {map_name}.lua): "
        f"{len(nodes)} nodos, {len(fps)} firing_positions, {bsps_cnt} BSP(s)"
    )



def main():
    maps_dir = sys.argv[1] if len(sys.argv) > 1 else MAPS_DIR
    if not os.path.isdir(maps_dir):
        print(f"No existe la carpeta: {maps_dir}")
        sys.exit(1)

    files = sorted(
        os.path.join(maps_dir, fn)
        for fn in os.listdir(maps_dir)
        if fn.lower().endswith((".map", ".yelo"))
    )
    print(f"Escaneando {len(files)} archivo(s) en {maps_dir}...")
    for path in files:
        print(" ", process_map(path))


if __name__ == "__main__":
    main()
