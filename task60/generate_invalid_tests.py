
import struct
import zlib
from pathlib import Path

# Valid firmware image details
MAGIC = b"FWIM"
VERSION = 2

payload = bytes(range(256)) * 4  # 1024 bytes

payload_length = len(payload)
crc = zlib.crc32(payload) & 0xFFFFFFFF

# Header format: 4-byte magic, 2-byte version,
# 4-byte payload length, 4-byte CRC32.
header = struct.pack(
    "<4sHII",
    MAGIC,
    VERSION,
    payload_length,
    crc
)

# Generate invalid firmware test images
test_cases = {
    # 1. Incorrect magic number
    "test_wrong_magic.bin":
        struct.pack("<4sHII", b"FAIL", VERSION, payload_length, crc) + payload,

    # 2. Unsupported image version
    "test_wrong_version.bin":
        struct.pack("<4sHII", MAGIC, 99, payload_length, crc) + payload,

    # 3. Incomplete header
    "test_truncated_header.bin":
        header[:8],

    # 4. Payload is shorter than the length specified in header
    "test_truncated_payload.bin":
        header + payload[:-100],

    # 5. Payload modified, but stored CRC remains unchanged
    "test_wrong_crc.bin":
        header + bytes([payload[0] ^ 0xFF]) + payload[1:],

    # 6. Extra bytes after the expected firmware image
    "test_extra_bytes.bin":
        header + payload + b"EXTRA",

    # 7. Payload length exceeds the configured 16 MiB limit
    "test_oversized_payload.bin":
        struct.pack(
            "<4sHII",
            MAGIC,
            VERSION,
            16 * 1024 * 1024 + 1,
            crc
        ) + payload,

    # 8. Zero payload length
    "test_zero_length.bin":
        struct.pack("<4sHII", MAGIC, VERSION, 0, 0)
}

# Write all test files
for filename, image_data in test_cases.items():
    Path(filename).write_bytes(image_data)
    print(f"Generated: {filename}")

print("\nAll invalid firmware test images generated!")
