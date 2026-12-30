#!/usr/bin/env python3
"""Terrain analyzer for Kingscraft region dumps.

Parses world/regions/r.<rx>.<rz>.kcr (the KCR-1 binary region container) into a
per-column surface model and prints a text-based terrain report: height stats,
exposed surface material composition, cliff detector, ASCII heightmap/material
maps and cross-section strips. No image output, and no third-party packages --
this only uses the Python standard library, so it runs anywhere the game runs.

FILE FORMAT (KCR-1, see src/engine/IO/Serializer/KcrFormat.hpp)
    r.<regX>.<regZ>.kcr =
        KcrHeader (32 bytes: magic "KCR\\x01", u16 version, i32 regionX,
                   i32 regionZ, u32 chunkCount, reserved[3], u16 pad)
        DirEntry[1024] (24 bytes each: u64 offset, u32 size, u32 rawSize,
                        u8 flags, 7 bytes pad; index = localX + localZ*32)
        chunk records, each = KCH header (22 bytes: magic "KCH\\x01",
                   u16 version, i32 chunkX, i32 chunkZ, u8 state, u8 flags,
                   u16 payloadVersion, u32 payloadSize) + payload bytes.
    All fields little-endian. Each payload is the current sectioned KCSB v2
    format: a sparse block section with a string palette and packed positions,
    plus the required biome palette section.

Run after exploring with the F5 save-all toggle ON:

    python3 tools/terrain_analyzer.py --world cmake-build-release

WHAT THIS TOOL CANNOT DO
    It reports SURFACE MATERIAL, not biome identity. The current chunk payload
    also stores biome identifiers, but this analyzer intentionally ignores that
    section. Use tools/kcr_to_text.py --biome to inspect persisted biome columns
    or the in-game F3 overlay to check runtime biome lookup.

    So do not read the material breakdown as a biome map, and do not use it to
    validate a change to biome classification. Since the surface material is now
    derived FROM the biome (Biome::resolveSurface), inferring biome back out of
    the material would be circular: it would rubber-stamp whatever the surface
    rules just decided. For the real biome at a position, use the in-game F3
    overlay ("Biome: <name>"), which queries the world's biome lookup.

    An earlier version of this script guessed a biome from the top two blocks
    (grass over stone -> "Mountains", sand -> "Desert"). That mapping is gone;
    it reported confidently wrong labels and could not see the forest/desert
    surface conflict it was supposed to catch.

IMPORTANT: --miny
    A chunk's block grid is indexed by LOCAL Y, where local 0 is the world's
    minY (RendererSettings::minY, -64 by default). Rows decoded here are local,
    so the topmost non-air row has to have minY added to it before it means
    anything as a world height. Get this wrong and every height reads 64 too
    high -- which is the same class of mistake as World::getBlock() passing a
    world Y straight into a local-indexed grid.
"""

import argparse
import glob
import os
import struct
import sys

# KCR-1 container layout (must match src/engine/IO/Serializer/KcrFormat.hpp).
# Magics mirror kc::common::Magics in src/common/Versions.hpp.
KCR_MAGIC = b"KCR\x01"
KCH_MAGIC = b"KCH\x02"
REGION_HEADER_SIZE = 32
DIR_ENTRY_SIZE = 24
CHUNK_HEADER_SIZE = 22
CHUNK_STRIDE = 32 * 32
DIRECTORY_SIZE = CHUNK_STRIDE * DIR_ENTRY_SIZE
REGION_DATA_OFFSET = REGION_HEADER_SIZE + DIRECTORY_SIZE
FLAG_PRESENT = 0x01
REGION_FORMAT_VERSION = 1
CHUNK_RECORD_VERSION = 2
CHUNK_PAYLOAD_MAGIC = b"KCSB"
CHUNK_PAYLOAD_VERSION = 2

RAMP = ".:-=+*#%@"

# One letter per EXPOSED SURFACE BLOCK -- a fact read straight out of the dump,
# not an inference about which biome produced it.
SURFACE_LEGEND = {
    ".": "water",
    "g": "grass_block",
    "f": "forest_grass",
    "s": "sand",
    "S": "sandstone",
    "d": "dirt",
    "#": "stone",
    "r": "gravel",
    "?": "unknown",
}
SURFACE_ORDER = [".", "g", "f", "s", "S", "d", "#", "r", "?"]
SURFACE_BY_IDENTIFIER = {
    "kingscraft:water": ".",
    "kingscraft:grass_block": "g",
    "kingscraft:forest_grass": "f",
    "kingscraft:sand": "s",
    "kingscraft:sandstone": "S",
    "kingscraft:dirt": "d",
    "kingscraft:stone": "#",
    "kingscraft:gravel": "r",
}

# Blocks that count as a soil layer under the surface block. Biome::resolveSurface
# always writes one unless the column is bare rock, so "no soil here" is a real
# signal about which columns took the bare-rock path.
SOIL_BLOCKS = ("kingscraft:dirt", "kingscraft:sand", "kingscraft:sandstone")


def surface_code(identifier):
    """Exposed top block -> legend letter. Pure lookup, no guessing."""
    return SURFACE_BY_IDENTIFIER.get(identifier, "?")


def has_soil(identifier):
    return identifier in SOIL_BLOCKS


def parse_command_line():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--world", default=".", help="directory containing world/regions (default: cwd)")
    p.add_argument("--chunk", type=int, default=16)
    p.add_argument("--height", type=int, default=384,
                   help="world height in blocks (must match RendererSettings::worldHeight)")
    p.add_argument("--miny", type=int, default=-64,
                   help="lowest world Y (must match RendererSettings::minY; the dump's "
                        "decoded chunk row 0 is this Y)")
    p.add_argument("--sea", type=int, default=63, help="sea level in world Y")
    p.add_argument("--dump", action="store_true", help="write heights.csv (wx,wz,height,surface,soil)")
    p.add_argument("--maxchars", type=int, default=180, help="max ASCII map width in characters")
    return p.parse_args()


def find_region_files(world_dir):
    candidates = [
        os.path.join(world_dir, "regions"),
        os.path.join(world_dir, "world", "regions"),
        os.path.join(world_dir, "..", "world", "regions"),
    ]
    files = []
    for base in candidates:
        files = sorted(glob.glob(os.path.join(base, "r.*.kcr")))
        if files:
            break
    return files


def decode_block_section(section, chunk_size, world_height):
    """Decode the current block-name palette and sparse packed positions."""
    if len(section) < 6 or not 0 < chunk_size <= 16 or not 0 < world_height <= 512:
        return None

    offset = 0
    palette_count, = struct.unpack_from("<H", section, offset)
    offset += 2
    palette = []
    for _ in range(palette_count):
        if offset + 2 > len(section):
            return None
        name_length, = struct.unpack_from("<H", section, offset)
        offset += 2
        if name_length == 0 or offset + name_length > len(section):
            return None
        try:
            identifier = section[offset:offset + name_length].decode("utf-8")
        except UnicodeDecodeError:
            return None
        offset += name_length
        separator = identifier.find(":")
        if (separator <= 0 or separator + 1 >= len(identifier) or
                identifier.find(":", separator + 1) != -1 or identifier in palette):
            return None
        palette.append(identifier)

    if offset + 4 > len(section):
        return None
    entry_count, = struct.unpack_from("<I", section, offset)
    offset += 4
    cells = world_height * chunk_size * chunk_size
    if entry_count > cells or len(section) - offset != entry_count * 6:
        return None

    rows = [[None] * chunk_size for _ in range(world_height * chunk_size)]
    for _ in range(entry_count):
        packed_position, palette_index = struct.unpack_from("<IH", section, offset)
        offset += 6
        if palette_index >= len(palette):
            return None
        x = packed_position & 0xF
        z = (packed_position >> 4) & 0xF
        y = (packed_position >> 8) & 0x1FF
        if x >= chunk_size or z >= chunk_size or y >= world_height:
            return None
        row = rows[y * chunk_size + z]
        if row[x] is not None:
            return None
        row[x] = palette[palette_index]
    return rows


def validate_biome_section(section, chunk_size):
    """Check the required biome palette/map section structure."""
    if len(section) < 7 or chunk_size <= 0:
        return False
    offset = 0
    palette_count, = struct.unpack_from("<H", section, offset)
    offset += 2
    if palette_count == 0:
        return False
    for _ in range(palette_count):
        if offset + 2 > len(section):
            return False
        name_length, = struct.unpack_from("<H", section, offset)
        offset += 2
        if name_length == 0 or offset + name_length > len(section):
            return False
        try:
            identifier = section[offset:offset + name_length].decode("utf-8")
        except UnicodeDecodeError:
            return False
        offset += name_length
        separator = identifier.find(":")
        if separator <= 0 or separator + 1 >= len(identifier) or identifier.find(":", separator + 1) != -1:
            return False
    if offset + 5 > len(section):
        return False
    column_count, = struct.unpack_from("<I", section, offset)
    offset += 4
    bits = section[offset]
    offset += 1
    expected_columns = chunk_size * chunk_size
    expected_bits = (palette_count - 1).bit_length()
    if column_count != expected_columns or bits != expected_bits:
        return False
    packed_size = (column_count * bits + 7) // 8
    if len(section) - offset != packed_size:
        return False
    packed = section[offset:]
    for column in range(column_count):
        index = 0
        for bit in range(bits):
            bit_index = column * bits + bit
            if packed[bit_index // 8] & (1 << (bit_index % 8)):
                index |= 1 << bit
        if index >= palette_count:
            return False
    return True


def decode_payload(data, chunk_size, world_height):
    """Decode a strict v2 KCSB payload into sparse block-name rows."""
    if len(data) < 8 or data[:4] != CHUNK_PAYLOAD_MAGIC:
        return None
    version, section_count = struct.unpack_from("<HH", data, 4)
    if version != CHUNK_PAYLOAD_VERSION:
        return None

    offset = 8
    rows = None
    saw_blocks = False
    saw_biomes = False
    for _ in range(section_count):
        if offset + 5 > len(data):
            return None
        section_type = data[offset]
        section_length, = struct.unpack_from("<I", data, offset + 1)
        offset += 5
        end = offset + section_length
        if end > len(data):
            return None
        section = data[offset:end]
        if section_type == 1:
            if saw_blocks:
                return None
            rows = decode_block_section(section, chunk_size, world_height)
            if rows is None:
                return None
            saw_blocks = True
        elif section_type == 2:
            if saw_biomes:
                return None
            if not validate_biome_section(section, chunk_size):
                return None
            saw_biomes = True
        offset = end

    if offset != len(data) or not saw_blocks or not saw_biomes:
        return None
    return rows


def parse_region_file(path, chunk_size, world_height):
    """Read one .kcr file -> [(chunkX, chunkZ, rows), ...].

    Corrupt regions or directory entries are skipped individually rather than
    aborting the run, so one bad file cannot hide the rest of the dump.
    """
    with open(path, "rb") as fh:
        data = fh.read()
    if (len(data) < REGION_DATA_OFFSET or data[0:4] != KCR_MAGIC or
            struct.unpack_from("<H", data, 4)[0] != REGION_FORMAT_VERSION):
        return []

    out = []
    for i in range(CHUNK_STRIDE):
        base = REGION_HEADER_SIZE + i * DIR_ENTRY_SIZE
        e_off, e_size, _e_raw, e_flags = struct.unpack_from("<QIIB", data, base)
        if not (e_flags & FLAG_PRESENT) or e_size == 0:
            continue
        if e_off < REGION_DATA_OFFSET or e_off + e_size > len(data):
            continue
        rec = data[e_off:e_off + e_size]
        if (len(rec) < CHUNK_HEADER_SIZE or rec[0:4] != KCH_MAGIC or
                struct.unpack_from("<H", rec, 4)[0] != CHUNK_RECORD_VERSION or
                struct.unpack_from("<H", rec, 16)[0] != CHUNK_PAYLOAD_VERSION):
            continue
        gx, gz = struct.unpack_from("<ii", rec, 6)
        payload_size, = struct.unpack_from("<I", rec, 18)
        if CHUNK_HEADER_SIZE + payload_size > len(rec):
            continue
        payload = rec[CHUNK_HEADER_SIZE:CHUNK_HEADER_SIZE + payload_size]
        rows = decode_payload(payload, chunk_size, world_height)
        if rows is None:
            continue
        out.append((gx, gz, rows))
    return out


def parse_regions(files, chunk_size, world_height):
    """-> {(gridX, gridZ): (heights, surface, soil, valid)} across all files."""
    chunks = {}
    for path in files:
        for gx, gz, rows in parse_region_file(path, chunk_size, world_height):
            store_chunk(chunks, gx, gz, rows, chunk_size, world_height)
    return chunks


def store_chunk(chunks, gx, gz, rows, chunk_size, world_height):
    n_rows = len(rows)
    if n_rows != world_height * chunk_size:
        return
    # Column tops: walk down from the top of the world and stop at the first
    # non-air cell per column. A column is only resolved once, so the scan can
    # stop entirely as soon as every column has an answer.
    tops = [[-1] * chunk_size for _ in range(chunk_size)]
    unresolved = [set(range(chunk_size)) for _ in range(chunk_size)]

    for y in range(world_height - 1, -1, -1):
        if not any(unresolved):
            break
        base = y * chunk_size
        for z in range(chunk_size):
            pending = unresolved[z]
            if not pending:
                continue
            row = rows[base + z]
            if row is None or not any(cell is not None for cell in row):
                continue
            for x in [c for c in pending if row[c] is not None]:
                tops[z][x] = y
                pending.discard(x)

    # Water is not terrain. `tops` is the *exposed* block, which over an ocean
    # column is the water surface at sea level -- correct for the material tally
    # and the ASCII map, wrong for every height statistic, because it pinned the
    # low percentiles at exactly sea level and made the whole ocean look like it
    # was terrain at Y=63. Descend past the water to get the ground underneath.
    # Only submerged columns pay for this, so it is a second short walk down the
    # columns that actually have water in them.
    ground = [row[:] for row in tops]
    for z in range(chunk_size):
        for x in range(chunk_size):
            y = tops[z][x]
            if y < 0:
                continue
            while y > 0 and rows[y * chunk_size + z][x] == "kingscraft:water":
                y -= 1
            ground[z][x] = y

    heights = [[-1] * chunk_size for _ in range(chunk_size)]
    surface = [[" "] * chunk_size for _ in range(chunk_size)]
    soil = [[False] * chunk_size for _ in range(chunk_size)]
    valid = [[False] * chunk_size for _ in range(chunk_size)]

    for z in range(chunk_size):
        for x in range(chunk_size):
            top = tops[z][x]
            if top < 0:
                continue
            # Local Y -> world Y. Without this every height is minY too high.
            # `ground`, not `top`: an ocean column reports its seabed, not the
            # water sitting above it.
            heights[z][x] = ground[z][x]
            valid[z][x] = True
            src = rows[top * chunk_size + z][x]
            below_row = rows[(top - 1) * chunk_size + z] if top > 0 else None
            below = below_row[x] if below_row is not None else None
            surface[z][x] = surface_code(src)
            soil[z][x] = has_soil(below)

    chunks[(gx, gz)] = (heights, surface, soil, valid)


def build_globals(chunks, chunk_size):
    keys = list(chunks)
    if not keys:
        sys.exit("No chunks parsed from region files.")
    gx0 = min(k[0] for k in keys)
    gx1 = max(k[0] for k in keys)
    gz0 = min(k[1] for k in keys)
    gz1 = max(k[1] for k in keys)
    W = (gx1 - gx0 + 1) * chunk_size
    H = (gz1 - gz0 + 1) * chunk_size
    height = [[-1] * W for _ in range(H)]
    surface = [[" "] * W for _ in range(H)]
    soil = [[False] * W for _ in range(H)]
    valid = [[False] * W for _ in range(H)]
    for (gx, gz), (h, s, so, v) in chunks.items():
        bx = (gx - gx0) * chunk_size
        bz = (gz - gz0) * chunk_size
        for z in range(chunk_size):
            for x in range(chunk_size):
                height[bz + z][bx + x] = h[z][x]
                surface[bz + z][bx + x] = s[z][x]
                soil[bz + z][bx + x] = so[z][x]
                valid[bz + z][bx + x] = v[z][x]
    return height, surface, soil, valid, gx0 * chunk_size, gz0 * chunk_size


def percentile(sorted_vals, p):
    if not sorted_vals:
        return 0
    i = int(len(sorted_vals) * p / 100.0)
    if i >= len(sorted_vals):
        i = len(sorted_vals) - 1
    return sorted_vals[i]


def downsample(values, valid, width):
    hv, wh = len(values), len(values[0])
    cols = min(width, wh)
    rows = max(1, round(cols * hv / wh))
    out = []
    for r in range(rows):
        line = []
        for c in range(cols):
            y = min(hv - 1, r * hv // rows)
            x = min(wh - 1, c * wh // cols)
            line.append((values[y][x], valid[y][x]))
        out.append(line)
    return out


def ascii_map(values, valid, width, ramp, minv, maxv):
    grid = downsample(values, valid, width)
    edges = [minv + (maxv - minv) * i / len(ramp) for i in range(len(ramp) + 1)]
    chars = []
    for line in grid:
        s = ""
        for v, ok in line:
            if not ok:
                s += " "
                continue
            idx = 0
            for e in range(1, len(ramp)):
                if v >= edges[e]:
                    idx = e
            s += ramp[idx]
        chars.append(s)
    return chars


def ascii_material_map(surface, valid, width):
    grid = downsample(surface, valid, width)
    return ["".join(v if ok else " " for v, ok in line) for line in grid]


def strip_from(values, valid, fixed_idx, along_z, width, minv, maxv):
    if along_z:
        row = [values[i][fixed_idx] for i in range(len(values))]
        mask = [valid[i][fixed_idx] for i in range(len(valid))]
    else:
        row = values[fixed_idx]
        mask = valid[fixed_idx]
    n = len(row)
    cols = min(width, n)
    edges = [minv + (maxv - minv) * i / len(RAMP) for i in range(len(RAMP) + 1)]
    s = ""
    for c in range(cols):
        if not mask[min(n - 1, c * n // cols)]:
            s += " "
            continue
        v = row[min(n - 1, c * n // cols)]
        idx = 0
        for e in range(1, len(RAMP)):
            if v >= edges[e]:
                idx = e
        s += RAMP[idx]
    return s


def print_report(height, surface, soil, valid, origin_x, origin_z, chunks, n_files, args):
    hv, wh = len(height), len(height[0])
    gx0, gz0 = origin_x, origin_z
    gx1, gz1 = gx0 + wh - 1, gz0 + hv - 1

    hm = sorted(height[y][x] for y in range(hv) for x in range(wh) if valid[y][x])

    print("=" * 60)
    print("KINGSCRAFT REGION TERRAIN REPORT")
    print("=" * 60)
    print(f"Region files parsed : {n_files}")
    print(f"Chunks present      : {len(chunks)}")
    print(f"minY / sea level    : {args.miny} / {args.sea}   (row 0 of the dump is Y={args.miny})")
    print(f"World X bounds      : [{gx0}, {gx1}]  ({wh} blocks)")
    print(f"World Z bounds      : [{gz0}, {gz1}]  ({hv} blocks)")
    if hm:
        print(f"Surface columns     : {len(hm)}  ({100.0 * len(hm) / (wh * hv):.0f}% of bounds)")
        print(f"Height  min/max     : {hm[0]} / {hm[-1]}")
        print(f"Height  mean        : {sum(hm) / len(hm):.1f}")
        print("Height  percentiles : " + " ".join(
            f"p{p}:{percentile(hm, p)}" for p in (1, 5, 25, 50, 75, 95, 99)))
    print("-" * 60)

    if hm:
        lo, hi = hm[0], hm[-1]
        nbins = 12
        span = max(1, hi - lo)
        counts = [0] * nbins
        for v in hm:
            b = min(nbins - 1, int((v - lo) * nbins / span))
            counts[b] += 1
        hmax = max(1, max(counts))
        print("Height histogram:")
        for b in range(nbins):
            blo = lo + b * span // nbins
            bhi = lo + (b + 1) * span // nbins
            print(f"  [{blo:3d}-{bhi:3d}) {'#' * round(counts[b] / hmax * 40)} {counts[b]}")
        ocean = sum(1 for v in hm if v < args.sea)
        print(f"\nOcean (ground below Y={args.sea}) : {100.0 * ocean / len(hm):.1f}%")
        print(f"Land                               : {100.0 * (len(hm) - ocean) / len(hm):.1f}%")
    print("-" * 60)

    tally = {}
    for y in range(hv):
        for x in range(wh):
            if valid[y][x]:
                ch = surface[y][x]
                tally[ch] = tally.get(ch, 0) + 1
    total = max(1, len(hm))
    print("Exposed surface material (read from the dump, NOT a biome map):")
    for ch in SURFACE_ORDER:
        if tally.get(ch):
            print(f"  {ch}  {SURFACE_LEGEND[ch]:<13} {100.0 * tally[ch] / total:6.1f}%  "
                  f"({tally[ch]})")
    # Biome::resolveSurface writes a soil layer under every land column except the
    # bare-rock ones, so land columns missing soil are exactly the rock line.
    land = [1 for y in range(hv) for x in range(wh)
            if valid[y][x] and surface[y][x] not in (".", "?")]
    no_soil = sum(1 for y in range(hv) for x in range(wh)
                  if valid[y][x] and surface[y][x] not in (".", "?")
                  and not soil[y][x])
    if land:
        print(f"  land columns with no soil layer (bare rock): {no_soil} "
              f"({100.0 * no_soil / len(land):.1f}% of land)")
    print("-" * 60)

    within, boundary = [], []
    for y in range(hv):
        for x in range(wh):
            for dy, dx in ((0, 1), (1, 0)):
                y2, x2 = y + dy, x + dx
                if y2 >= hv or x2 >= wh:
                    continue
                if not (valid[y][x] and valid[y2][x2]):
                    continue
                d = abs(height[y][x] - height[y2][x2])
                (boundary if surface[y][x] != surface[y2][x2] else within).append(d)
    print("Cliff detector -- |delta height| between horizontal neighbors,")
    print("split by whether the pair crosses a surface-material boundary:")
    for label, arr in (("same material", within), ("across border ", boundary)):
        if not arr:
            print(f"  {label}: no data")
            continue
        arr_sorted = sorted(arr)
        print(f"  {label}: n={len(arr):7d}  mean={sum(arr)/len(arr):5.2f}  "
              f"p90={percentile(arr_sorted, 90):5.1f}  max={arr_sorted[-1]:5.1f}  "
              f"|dh|>=3:{sum(1 for v in arr if v >= 3):6d}  "
              f"|dh|>=6:{sum(1 for v in arr if v >= 6):5d}")
    if within and boundary:
        mw = sum(within) / len(within)
        mb = sum(boundary) / len(boundary)
        ratio = mb / max(mw, 1e-9)
        if ratio >= 2.0:
            print(f"  WARNING: material-boundary cliffs average {ratio:.1f}x steeper than "
                  "interior -- material borders are hard/unblended.")
        else:
            print(f"  Border blending ratio: {ratio:.2f}x (1.0 = seamless).")
    print("-" * 60)

    if hm:
        minv, maxv = hm[0], hm[-1] + 1
        print(f"ASCII heightmap (ramp '.:-=+*#%@', {minv}-{maxv}). Valid columns only:")
        for line in ascii_map(height, valid, args.maxchars, RAMP, minv, maxv):
            if line.strip():
                print("  " + line)
        print("-" * 60)
        print("ASCII surface material map "
              "(.=water g=grass_block f=forest_grass s=sand S=sandstone d=dirt "
              "#=stone r=gravel ?=unknown):")
        for line in ascii_material_map(surface, valid, args.maxchars):
            if line.strip():
                print("  " + line)
        print("-" * 60)
        print(f"Cross-section strips along +x at selected z (heights {minv}-{maxv}):")
        for frac in (0.15, 0.5, 0.85):
            print(f"  z={int(gz0 + hv * frac)}: "
                  + strip_from(height, valid, min(hv - 1, int(hv * frac)), False,
                               args.maxchars, minv, maxv))
        print("Cross-section strips along +z at selected x:")
        for frac in (0.15, 0.5, 0.85):
            print(f"  x={int(gx0 + wh * frac)}: "
                  + strip_from(height, valid, min(wh - 1, int(wh * frac)), True,
                               args.maxchars, minv, maxv))
        print("-" * 60)

    if args.dump:
        outp = os.path.join(os.path.abspath(args.world), "heights.csv")
        with open(outp, "w", encoding="utf-8") as fh:
            fh.write("wx,wz,height,surface,soil\n")
            for y in range(hv):
                for x in range(wh):
                    if not valid[y][x]:
                        continue
                    fh.write(f"{gx0 + x},{gz0 + y},{height[y][x]},"
                             f"{SURFACE_LEGEND.get(surface[y][x], '?')},"
                             f"{int(soil[y][x])}\n")
        print("Wrote " + outp)
    print("=" * 60)
    print("NOTE: 'surface' is the exposed block, not a biome. The current payload")
    print("      stores biome names separately; use kcr_to_text.py --biome or F3.")
    print("=" * 60)


if __name__ == "__main__":
    args = parse_command_line()
    files = find_region_files(args.world)
    if not files:
        sys.exit(f"No region files found under '{args.world}'.")
    chunks = parse_regions(files, args.chunk, args.height)
    # One last local -> world conversion, applied in one place so the report,
    # the histograms and the CSV can never disagree with each other.
    for _, (h, _, _, _) in chunks.items():
        for z in range(len(h)):
            for x in range(len(h[z])):
                if h[z][x] != -1:
                    h[z][x] += args.miny
    height, surface, soil, valid, ox, oz = build_globals(chunks, args.chunk)
    print_report(height, surface, soil, valid, ox, oz, chunks, len(files), args)
