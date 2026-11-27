# nvs_dump.py —— 解析 NVS 分区二进制，列出所有 namespace/key/type/value
import struct, sys

PATH = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\05-音乐方案\nvs_current.bin"
PAGE = 4096
ENTRY = 32
NAMESPACE_TYPE = 0x71

TYPE_NAMES = {
    0x01: "u8", 0x11: "i8", 0x02: "u16", 0x12: "i16",
    0x04: "u32", 0x14: "i32", 0x08: "u64", 0x18: "i64",
    0x21: "str", 0x42: "blob", 0x48: "blob_data", 0x40: "blob_idx",
    NAMESPACE_TYPE: "namespace",
}

data = open(PATH, "rb").read()
# 收集所有 entry（按 page 顺序），ns 索引 -> 名称
ns_name = {0: "<root>"}
entries = []

n_pages = len(data) // PAGE
for p in range(n_pages):
    base = p * PAGE
    state, seq, version, hcrc = struct.unpack_from("<IIII", data, base)
    # entries 从 page 偏移 64 开始，共 126 个
    for i in range(126):
        off = base + 64 + i * ENTRY
        ns, typ, span, chunk = struct.unpack_from("<BBBB", data, off)
        crc, = struct.unpack_from("<I", data, off + 4)
        key = data[off+8:off+24].split(b"\x00", 1)[0].decode("utf-8", "replace")
        if typ == 0xFF or ns == 0xFF:
            continue
        entries.append((p, i, ns, typ, span, chunk, key, off))

# 先解析 namespace 映射
for (p, i, ns, typ, span, chunk, key, off) in entries:
    if typ == NAMESPACE_TYPE and ns == 0:
        idx = data[off+24]
        ns_name[idx] = key

print("=== NAMESPACE 映射 ===")
for idx, name in sorted(ns_name.items()):
    print(f"  {idx}: {name}")

print("\n=== 条目 ===")
for (p, i, ns, typ, span, chunk, key, off) in entries:
    tname = TYPE_NAMES.get(typ, hex(typ))
    nslabel = ns_name.get(ns, f"ns{ns}")
    if typ in (0x21, 0x42, 0x40, 0x48):
        # 变长：index entry 的 8 字节 = size, chunkSize
        size, csize = struct.unpack_from("<II", data, off+24)
        # 数据从下一个 entry 开始，每 entry 32 字节
        raw = b""
        for k in range(1, span):
            doff = base  # placeholder
        # 直接从该 entry 之后连续 span-1 个 entry 取，共 csize 字节
        raw = data[off+ENTRY : off+ENTRY + csize]
        if typ == 0x21:
            val = raw[:size].decode("utf-8", "replace")
            print(f"  [{nslabel}] {key} = STRING {repr(val)} (size={size}, span={span})")
        else:
            print(f"  [{nslabel}] {key} = BLOB size={size} csize={csize} span={span} chunk={chunk}")
    elif typ == NAMESPACE_TYPE:
        print(f"  [{nslabel}] {key} = namespace index {data[off+24]}")
    else:
        # 定长，取数据区
        rb = data[off+24:off+32]
        if typ in (0x01,): val = rb[0]
        elif typ in (0x11,): val = struct.unpack("<b", rb[:1])[0]
        elif typ in (0x02,): val = struct.unpack("<H", rb[:2])[0]
        elif typ in (0x12,): val = struct.unpack("<h", rb[:2])[0]
        elif typ in (0x04,): val = struct.unpack("<I", rb[:4])[0]
        elif typ in (0x14,): val = struct.unpack("<i", rb[:4])[0]
        elif typ in (0x08,): val = struct.unpack("<Q", rb[:8])[0]
        elif typ in (0x18,): val = struct.unpack("<q", rb[:8])[0]
        else: val = rb.hex()
        print(f"  [{nslabel}] {key} = {tname} {val}")
