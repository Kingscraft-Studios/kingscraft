#!/usr/bin/env python3
import argparse
import sys
import struct

# Mirrors kc::common::Magics in src/common/Versions.hpp.
REGION_MAGIC = b'KCR\x01'
CHUNK_MAGIC = b'KCH\x02'
CHUNK_BINARY_MAGIC = b'KCSB'
CHUNK_FORMAT_VERSION = 2
SECTION_BLOCKS = 1
SECTION_BIOMES = 2
CHUNK_SIZE = 16
REGION_SIZE = 32
CHUNK_STRIDE = REGION_SIZE * REGION_SIZE
REGION_HEADER_SIZE = 32
DIR_ENTRY_SIZE = 24
CHUNK_HEADER_SIZE = 22

def read_u8(b, off):
    return b[off], off + 1

def read_u16(b, off):
    return struct.unpack('<H', b[off:off+2])[0], off + 2

def read_u32(b, off):
    return struct.unpack('<I', b[off:off+4])[0], off + 4

def read_u64(b, off):
    return struct.unpack('<Q', b[off:off+8])[0], off + 8

def read_i32(b, off):
    return struct.unpack('<i', b[off:off+4])[0], off + 4

def dump_sparse_entries(section, lines, packed_positions, omit_entries=False):
    if len(section) < 2:
        lines.append("    [BLOCKS] truncated palette header")
        return
    palette_count = struct.unpack('<H', section[:2])[0]
    off = 2
    palette = []
    for i in range(palette_count):
        if off + 2 > len(section):
            lines.append("    [BLOCKS] truncated palette entry")
            return
        length = struct.unpack('<H', section[off:off+2])[0]
        off += 2
        if length == 0 or off + length > len(section):
            lines.append("    [BLOCKS] invalid or truncated block name")
            return
        palette.append(section[off:off+length].decode('utf-8', errors='replace'))
        off += length
    if off + 4 > len(section):
        lines.append("    [BLOCKS] truncated sparse-entry count")
        return
    count = struct.unpack('<I', section[off:off+4])[0]
    off += 4
    if off + count * 6 != len(section):
        lines.append("    [BLOCKS] malformed sparse-entry data")
        return
    lines.append(f"    [BLOCK PALETTE] entries={palette_count} sparseBlocks={count}")
    for i, name in enumerate(palette):
        lines.append(f"      palette[{i}]={name}")
    if not omit_entries:
        lines.append(f"    [SPARSE BLOCKS] count={count}")
    for j in range(count):
        position = struct.unpack('<I', section[off:off+4])[0]
        palette_index = struct.unpack('<H', section[off+4:off+6])[0]
        off += 6
        if palette_index >= len(palette):
            lines.append(f"    [BLOCKS] invalid palette index {palette_index} at entry {j}")
            return
        if omit_entries:
            continue
        label = "packedPos" if packed_positions else "index"
        lines.append(f"      entry[{j}]: {label}={position} block={palette[palette_index]}")
    if omit_entries:
        lines.append(f"    [SPARSE BLOCKS] omitted entries={count}")

def dump_biomes(section, lines):
    if len(section) < 2:
        lines.append("    [BIOMES] truncated palette header")
        return
    palette_count = struct.unpack('<H', section[:2])[0]
    off = 2
    palette = []
    for i in range(palette_count):
        if off + 2 > len(section):
            lines.append("    [BIOMES] truncated palette entry")
            return
        length = struct.unpack('<H', section[off:off+2])[0]
        off += 2
        if off + length > len(section):
            lines.append("    [BIOMES] truncated identifier")
            return
        palette.append(section[off:off+length].decode('utf-8', errors='replace'))
        off += length

    if off + 5 > len(section):
        lines.append("    [BIOMES] truncated column map header")
        return
    column_count = struct.unpack('<I', section[off:off+4])[0]
    off += 4
    bits = section[off]
    off += 1
    packed_size = (column_count * bits + 7) // 8
    if off + packed_size != len(section):
        lines.append("    [BIOMES] malformed packed column map")
        return
    if column_count == 0:
        lines.append("    [BIOMES] empty column map")
        return

    lines.append(f"    [BIOME PALETTE] entries={palette_count} columns={column_count} bits={bits}")
    for i, identifier in enumerate(palette):
        lines.append(f"      palette[{i}]={identifier}")

    packed = section[off:off+packed_size]
    indices = []
    for column in range(column_count):
        index = 0
        for bit in range(bits):
            bit_index = column * bits + bit
            index |= ((packed[bit_index // 8] >> (bit_index % 8)) & 1) << bit
        if index >= len(palette):
            lines.append(f"    [BIOMES] invalid palette index {index} at column {column}")
            return
        indices.append(index)
    row_width = CHUNK_SIZE if column_count == CHUNK_SIZE * CHUNK_SIZE else column_count
    for row_start in range(0, column_count, row_width):
        row = indices[row_start:row_start+row_width]
        lines.append(f"      columns[{row_start}:{row_start+len(row)}]: " + ' '.join(map(str, row)))

def dump_chunk_payload(payload, lines, biome_only=False):
    lines.append(f"  PAYLOAD ({len(payload)} bytes):")
    if len(payload) < 6 or payload[:4] != CHUNK_BINARY_MAGIC:
        lines.append(f"    {payload[:64].hex()}")
        return

    version = struct.unpack('<H', payload[4:6])[0]
    if version != CHUNK_FORMAT_VERSION or len(payload) < 8:
        lines.append(f"    [KCSB] unsupported or truncated version={version}")
        return

    section_count = struct.unpack('<H', payload[6:8])[0]
    lines.append(f"    [SECTIONED] magic=KCSB version={version} sections={section_count}")
    off = 8
    section_types = set()
    for _ in range(section_count):
        if off + 5 > len(payload):
            lines.append("    [SECTIONED] truncated section header")
            return
        section_type = payload[off]
        section_types.add(section_type)
        section_size = struct.unpack('<I', payload[off+1:off+5])[0]
        off += 5
        end = off + section_size
        if end > len(payload):
            lines.append("    [SECTIONED] truncated section payload")
            return
        section = payload[off:end]
        if section_type == SECTION_BLOCKS:
            dump_sparse_entries(section, lines, True, biome_only)
        elif section_type == SECTION_BIOMES:
            dump_biomes(section, lines)
        else:
            lines.append(f"    [SECTION] unknown type={section_type} size={section_size}")
        off = end
    if version == CHUNK_FORMAT_VERSION and not {
            SECTION_BLOCKS, SECTION_BIOMES}.issubset(section_types):
        lines.append("    [SECTIONED] invalid: required block and biome sections must both be present")

def main():
    parser = argparse.ArgumentParser(description="Decode a KCR region file into readable text.")
    parser.add_argument("file", help="input region file")
    parser.add_argument("output", nargs="?", help="output text file (defaults to <file>.txt)")
    parser.add_argument("--biome", action="store_true",
                        help="omit sparse block entries and focus the dump on biome data")
    args = parser.parse_args()

    path = args.file
    out_path = args.output if args.output else path + ".txt"
    
    with open(path, 'rb') as f:
        data = f.read()
    
    lines = []
    lines.append(f"# KCR Dump: {path}")
    lines.append(f"# File size: {len(data)} bytes")
    lines.append("")
    
    off = 0
    magic = data[off:off+4]; off += 4
    lines.append(f"[HEADER] magic={magic}")
    version, off = read_u16(data, off)
    lines.append(f"[HEADER] version={version}")
    rx, off = read_i32(data, off)
    rz, off = read_i32(data, off)
    lines.append(f"[HEADER] regionX={rx} regionZ={rz}")
    chunkCount, off = read_u32(data, off)
    lines.append(f"[HEADER] chunkCount={chunkCount}")
    off = REGION_HEADER_SIZE
    lines.append("")
    
    lines.append("[DIRECTORY]")
    for i in range(CHUNK_STRIDE):
        offset, off = read_u64(data, off)
        size, off = read_u32(data, off)
        rawSize, off = read_u32(data, off)
        flags, off = read_u8(data, off)
        stored_crc, off = read_u32(data, off)
        off += 3
        if flags & 0x01:
            lx = i % REGION_SIZE
            lz = i // REGION_SIZE
            cx = rx * REGION_SIZE + lx
            cz = rz * REGION_SIZE + lz
            lines.append(f"  slot={i:4d} (cx={cx:4d},cz={cz:4d}) offset={offset:10d} size={size:8d} rawSize={rawSize:8d} flags=0x{flags:02X} crc={stored_crc:08X}")
    lines.append("")
    
    lines.append("[RECORDS]")
    off_dir = REGION_HEADER_SIZE
    for i in range(CHUNK_STRIDE):
        offset, off_dir2 = read_u64(data, off_dir)
        size, off_dir2 = read_u32(data, off_dir2)
        rawSize, off_dir2 = read_u32(data, off_dir2)
        flags, off_dir2 = read_u8(data, off_dir2)
        stored_crc, off_dir2 = read_u32(data, off_dir2)
        off_dir = off_dir2 + 3
        if flags & 0x01 and size > 0 and offset > 0:
            lx = i % REGION_SIZE
            lz = i // REGION_SIZE
            cx = rx * REGION_SIZE + lx
            cz = rz * REGION_SIZE + lz
            lines.append(f"--- Record slot={i} (cx={cx},cz={cz}) at offset={offset} size={size} ---")
            if offset + size <= len(data):
                rec = data[offset:offset+size]
                if rec[:4] == CHUNK_MAGIC:
                    roff = 4
                    cver, roff = read_u16(rec, roff)
                    ccx, roff = read_i32(rec, roff)
                    ccz, roff = read_i32(rec, roff)
                    cstate, roff = read_u8(rec, roff)
                    cflags, roff = read_u8(rec, roff)
                    pver, roff = read_u16(rec, roff)
                    psize, roff = read_u32(rec, roff)
                    lines.append(f"  KCH: ver={cver} chunk=({ccx},{ccz}) state={cstate} flags=0x{cflags:02X} pver={pver} psize={psize}")
                    if cver != CHUNK_FORMAT_VERSION or pver != CHUNK_FORMAT_VERSION:
                        lines.append("    [KCH] invalid: record and payload versions must match the current chunk format")
                    payload = rec[roff:roff+psize]
                    dump_chunk_payload(payload, lines, args.biome)
                else:
                    lines.append(f"  RAW: {rec[:32].hex()}")
            lines.append("")
    
    with open(out_path, 'w') as f:
        f.write('\n'.join(lines))
    
    print(f"Wrote {out_path}")

if __name__ == '__main__':
    main()
