"""Copy a merged ESP32 image without the empty (0xFF) padding at its end."""
import sys

src, dst = sys.argv[1:3]
data = open(src, "rb").read()
if data[:1] != b"\xe9":
    sys.exit(f"{src} is not a merged ESP32 image (it must start at address 0x0)")
size = -(-len(data.rstrip(b"\xff")) // 4096) * 4096
open(dst, "wb").write(data[:size])
print(f"{dst}: {size} bytes (was {len(data)})")
