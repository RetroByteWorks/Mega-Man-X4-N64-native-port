import struct

blob = open(r"C:\Users\Ricardo\Desktop\mmx4 sheets\PL00_U.ARC", "rb").read()
count, _ = struct.unpack_from("<II", blob, 0)
off = 0x800
entry2 = None
for i in range(count):
    tid, sz = struct.unpack_from("<II", blob, 8 + i * 8)
    if tid == 2:
        entry2 = blob[off : off + sz]
        break
    off += ((sz + 0x7FF) // 0x800) * 0x800

ptrs = struct.unpack_from("<14I", entry2, 0)
for idx, p in enumerate(ptrs):
    print(f"Section {idx:02d}: 0x{p:06X} ({p})")

# Dump first 32 bytes at Section 0 (0x38) and Section 1 (0x026280)
print("\nAt Section 0 (0x38):", " ".join(f"{b:02X}" for b in entry2[ptrs[0]:ptrs[0]+32]))
print("At Section 1 (0x26280):", " ".join(f"{b:02X}" for b in entry2[ptrs[1]:ptrs[1]+32]))
