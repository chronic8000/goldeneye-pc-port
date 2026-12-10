#!/usr/bin/env python3
"""
Patch PE32+ ARM64 base relocations (.reloc) so absolute N64/ROM/DRAM symbols
are not corrupted by mandatory Windows ARM64 ASLR.

Windows ARM64 requires IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE (ASLR) to be set,
so the loader relocates the image at startup. However, ld.lld emits DIR64 base
relocations for .refptr slots and static pointers referencing absolute symbols
defined in dram_syms.S (0x70xxxxxx) and romassets_*.s (0x10xxxxxx). If those
slots are relocated by (actual_base - preferred_base), they become garbage.

This script walks the PE .reloc table, reads the 64-bit value at each DIR64
relocation target, and converts any entry whose target value lies below
ImageBase (< 0x140000000) from IMAGE_REL_BASED_DIR64 (10) to
IMAGE_REL_BASED_ABSOLUTE (0, a no-op padding entry in the PE spec).
Real in-image pointers (>= ImageBase and < ImageBase + SizeOfImage) are kept
intact so ASLR works normally.
"""
import struct
import sys

IMAGE_DOS_SIGNATURE = 0x5A4D
IMAGE_NT_SIGNATURE = 0x00004550
IMAGE_NT_OPTIONAL_HDR64_MAGIC = 0x20B
IMAGE_DIRECTORY_ENTRY_BASERELOC = 5
IMAGE_REL_BASED_ABSOLUTE = 0
IMAGE_REL_BASED_DIR64 = 10


def rva_to_offset(sections, rva):
    for virt_size, virt_addr, raw_size, raw_ptr in sections:
        span = max(virt_size, raw_size)
        if virt_addr <= rva < virt_addr + span:
            off = raw_ptr + (rva - virt_addr)
            if off < raw_ptr + raw_size:
                return off
            return None
    return None


def main():
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <pe64-exe>", file=sys.stderr)
        return 1

    path = sys.argv[1]
    with open(path, "r+b") as f:
        data = bytearray(f.read())

    if len(data) < 0x40 or struct.unpack_from("<H", data, 0)[0] != IMAGE_DOS_SIGNATURE:
        print(f"error: {path} is not a valid PE file (bad DOS header)", file=sys.stderr)
        return 1

    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    if struct.unpack_from("<I", data, e_lfanew)[0] != IMAGE_NT_SIGNATURE:
        print(f"error: {path} has bad NT signature", file=sys.stderr)
        return 1

    file_hdr_off = e_lfanew + 4
    num_sections = struct.unpack_from("<H", data, file_hdr_off + 2)[0]
    opt_hdr_size = struct.unpack_from("<H", data, file_hdr_off + 16)[0]
    opt_hdr_off = file_hdr_off + 20

    magic = struct.unpack_from("<H", data, opt_hdr_off)[0]
    if magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC:
        print(f"error: {path} is not PE32+ (magic=0x{magic:x})", file=sys.stderr)
        return 1

    image_base = struct.unpack_from("<Q", data, opt_hdr_off + 24)[0]
    size_of_image = struct.unpack_from("<I", data, opt_hdr_off + 56)[0]
    num_rvas = struct.unpack_from("<I", data, opt_hdr_off + 108)[0]
    if num_rvas <= IMAGE_DIRECTORY_ENTRY_BASERELOC:
        return 0

    dd_off = opt_hdr_off + 112 + IMAGE_DIRECTORY_ENTRY_BASERELOC * 8
    reloc_rva, reloc_size = struct.unpack_from("<II", data, dd_off)
    if reloc_rva == 0 or reloc_size == 0:
        return 0

    sec_off = opt_hdr_off + opt_hdr_size
    sections = []
    for i in range(num_sections):
        off = sec_off + i * 40
        virt_size, virt_addr, raw_size, raw_ptr = struct.unpack_from("<IIII", data, off + 8)
        sections.append((virt_size, virt_addr, raw_size, raw_ptr))

    reloc_file_off = rva_to_offset(sections, reloc_rva)
    if reloc_file_off is None:
        print(f"error: cannot map .reloc RVA 0x{reloc_rva:x} to file offset", file=sys.stderr)
        return 1

    patched = 0
    kept = 0
    pos = reloc_file_off
    end = reloc_file_off + reloc_size
    while pos + 8 <= end:
        page_rva, block_size = struct.unpack_from("<II", data, pos)
        if block_size == 0:
            break
        num_entries = (block_size - 8) // 2
        for i in range(num_entries):
            entry_off = pos + 8 + i * 2
            entry = struct.unpack_from("<H", data, entry_off)[0]
            rtype = entry >> 12
            roff = entry & 0x0FFF
            if rtype == IMAGE_REL_BASED_DIR64:
                target_rva = page_rva + roff
                target_file_off = rva_to_offset(sections, target_rva)
                if target_file_off is not None and target_file_off + 8 <= len(data):
                    val = struct.unpack_from("<Q", data, target_file_off)[0]
                    if val < image_base or val >= image_base + size_of_image:
                        struct.pack_into("<H", data, entry_off, IMAGE_REL_BASED_ABSOLUTE)
                        patched += 1
                    else:
                        kept += 1
        pos += block_size

    if patched:
        with open(path, "wb") as f:
            f.write(data)
    print(f"fix_arm64_relocs: {path}: patched {patched} absolute-symbol relocs, kept {kept} image relocs")
    return 0


if __name__ == "__main__":
    sys.exit(main())
