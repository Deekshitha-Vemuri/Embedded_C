
import struct
import zlib

# Create a sample 1024-byte payload.
payload = bytes(range(256)) * 4

# Calculate CRC32 using CRC-32/ISO-HDLC.
crc = zlib.crc32(payload) & 0xFFFFFFFF

# Construct our 14-byte FWIM header.
header = struct.pack(
    "<4sHII",
    b"FWIM",       # Magic number: 4 bytes
    2,             # Image format version: 2 bytes
    len(payload),  # Payload length: 4 bytes
    crc            # CRC32: 4 bytes
)

# Combine header and payload.
firmware_image = header + payload

# Generate firmware.bin.
with open("firmware.bin", "wb") as file:
    file.write(firmware_image)

print("Test firmware image generated successfully!")
print("Header size:", len(header))
print("Payload size:", len(payload))
print("Total size:", len(firmware_image))
print("CRC32:", hex(crc))
