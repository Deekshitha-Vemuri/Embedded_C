
/*
Build command (Visual Studio Developer Command Prompt):

cl /W4 /std:c17 /TC main.c /Fe:main.exe
*/

#include <stdio.h>       // FILE, fopen, fread, fseek, ftell, fclose, printf
#include <stdint.h>      // uint8_t, uint16_t, uint32_t, uint64_t
#include <stddef.h>      // size_t
#include <stdlib.h>      // EXIT_SUCCESS, EXIT_FAILURE
#include <string.h>      // memcmp, strcspn
#include <inttypes.h>    // PRIu32, PRIu64, PRIX32

#include "config.h"


/*
Function: read_u16_le

Purpose:
Decode two little-endian bytes into a 16-bit integer.

Parameter:
bytes - Pointer to the first byte of the field.

Returns:
Decoded 16-bit unsigned integer.
*/
static uint16_t read_u16_le(const uint8_t *bytes)
{
    return (uint16_t)(
        (uint16_t)bytes[0] |
        ((uint16_t)bytes[1] << 8U)
    );
}


/*
Function: read_u32_le

Purpose:
Decode four little-endian bytes into a 32-bit integer.

Parameter:
bytes - Pointer to the first byte of the field.

Returns:
Decoded 32-bit unsigned integer.
*/
static uint32_t read_u32_le(const uint8_t *bytes)
{
    return
        (uint32_t)bytes[0] |
        ((uint32_t)bytes[1] << 8U) |
        ((uint32_t)bytes[2] << 16U) |
        ((uint32_t)bytes[3] << 24U);
}


/*
Function: crc32_update

Purpose:
Process one payload byte and update the CRC32 value.

Parameters:
crc  - Current CRC32 calculation value.
data - Payload byte to process.

Returns:
Updated CRC32 value.
*/
static uint32_t crc32_update(uint32_t crc, uint8_t data)
{
    unsigned int bit;

    /* Mix the incoming byte into the CRC value. */
    crc ^= (uint32_t)data;

    /* Process all eight bits of the byte. */
    for (bit = 0U; bit < 8U; bit++)
    {
        if ((crc & 1U) != 0U)
        {
            crc = (crc >> 1U) ^ CRC32_POLYNOMIAL;
        }
        else
        {
            crc >>= 1U;
        }
    }

    return crc;
}


/*
Function: calculate_crc32

Purpose:
Read the payload in chunks and calculate CRC32.

Parameters:
file          - Open file positioned at the payload.
payloadLength - Number of payload bytes to process.
result        - Pointer to store the calculated CRC32.

Returns:
1 - CRC calculation successful.
0 - File reading failed.
*/
static int calculate_crc32(
    FILE *file,
    uint32_t payloadLength,
    uint32_t *result)
{
    uint8_t buffer[FW_READ_BUFFER_SIZE];

    uint32_t crc = CRC32_INITIAL_VALUE;
    uint32_t remaining = payloadLength;

    while (remaining > 0U)
    {
        size_t bytesToRead;
        size_t bytesRead;
        size_t i;

        /* Select the smaller of remaining bytes and buffer capacity. */
        bytesToRead = (remaining > FW_READ_BUFFER_SIZE)
                    ? FW_READ_BUFFER_SIZE
                    : (size_t)remaining;

        bytesRead = fread(
            buffer,       /* Buffer receiving payload bytes. */
            1U,           /* Each element is one byte. */
            bytesToRead,  /* Number of bytes to read. */
            file          /* Open firmware file. */
        );

        if (bytesRead != bytesToRead)
        {
            if (ferror(file))
            {
                printf("[ERROR] Payload read failed.\n");
            }
            else
            {
                printf("[ERROR] Firmware payload is truncated.\n");
            }

            return 0;
        }

        /* Update CRC using every byte in the current chunk. */
        for (i = 0U; i < bytesRead; i++)
        {
            crc = crc32_update(crc, buffer[i]);
        }

        remaining -= (uint32_t)bytesRead;
    }

    /* Apply the final XOR required by CRC-32/ISO-HDLC. */
    *result = crc ^ CRC32_FINAL_XOR;

    return 1;
}


/*
Function: validate_firmware_image

Purpose:
Check whether the file follows our FWIM image specification.

Parameter:
file - Open firmware file positioned at its beginning.

Returns:
1 - Firmware image is valid.
0 - Firmware image is invalid.
*/
static int validate_firmware_image(FILE *file)
{
    uint8_t header[FW_HEADER_SIZE];

    const uint8_t expectedMagic[FW_MAGIC_SIZE] =
    {
        FW_MAGIC_0, FW_MAGIC_1, FW_MAGIC_2, FW_MAGIC_3
    };

    uint16_t version;
    uint32_t payloadLength;
    uint32_t storedCrc;
    uint32_t calculatedCrc;

    long fileSize;
    uint64_t expectedFileSize;

    size_t bytesRead;

    /* Step 1: Read the complete 14-byte header. */
    bytesRead = fread(
        header,          /* Memory buffer receiving the header. */
        1U,              /* Each element is one byte. */
        FW_HEADER_SIZE,  /* Number of header bytes to read. */
        file             /* Open firmware file. */
    );

    if (bytesRead != FW_HEADER_SIZE)
    {
        printf("[ERROR] Firmware header is incomplete.\n");
        return 0;
    }

    /* Step 2: Check the magic number. */
    if (memcmp(
            header + FW_MAGIC_OFFSET, /* Location of magic in header. */
            expectedMagic,             /* Expected FWIM bytes. */
            FW_MAGIC_SIZE               /* Number of bytes to compare. */
        ) != 0)
    {
        printf("[ERROR] Invalid firmware magic number.\n");
        return 0;
    }

    /* Step 3: Read and check the image format version. */
    version = read_u16_le(header + FW_VERSION_OFFSET);

    if (version != FW_SUPPORTED_VERSION)
    {
        printf("[ERROR] Unsupported image version: %u\n",
               (unsigned int)version);
        return 0;
    }

    /* Step 4: Read and check the payload length. */
    payloadLength = read_u32_le(header + FW_LENGTH_OFFSET);

    if (payloadLength < FW_MIN_PAYLOAD_SIZE)
    {
        printf("[ERROR] Payload length is zero or invalid.\n");
        return 0;
    }

    if (payloadLength > FW_MAX_PAYLOAD_SIZE)
    {
        printf("[ERROR] Payload exceeds maximum permitted size.\n");
        return 0;
    }

    /* Step 5: Read the CRC32 value stored in the header. */
    storedCrc = read_u32_le(header + FW_CRC_OFFSET);

    /* Step 6: Find the actual file size. */
    if (fseek(file, 0L, SEEK_END) != 0)
    {
        printf("[ERROR] Unable to seek to the end of the file.\n");
        return 0;
    }

    fileSize = ftell(file);

    if (fileSize < 0L)
    {
        printf("[ERROR] Unable to determine file size.\n");
        return 0;
    }

    expectedFileSize =
        (uint64_t)FW_HEADER_SIZE + (uint64_t)payloadLength;

    if ((uint64_t)fileSize != expectedFileSize)
    {
        printf("[ERROR] Firmware file size mismatch.\n");
        printf("        Expected: %" PRIu64 " bytes\n", expectedFileSize);
        printf("        Actual:   %ld bytes\n", fileSize);
        return 0;
    }

    /* Step 7: Move to the beginning of the payload. */
    if (fseek(file, (long)FW_HEADER_SIZE, SEEK_SET) != 0)
    {
        printf("[ERROR] Unable to seek to payload.\n");
        return 0;
    }

    /* Step 8: Calculate CRC32 over the payload. */
    if (!calculate_crc32(file, payloadLength, &calculatedCrc))
    {
        return 0;
    }

    /* Step 9: Compare stored CRC with calculated CRC. */
    if (calculatedCrc != storedCrc)
    {
        printf("[ERROR] CRC32 mismatch.\n");
        printf("        Stored:     0x%08" PRIX32 "\n", storedCrc);
        printf("        Calculated: 0x%08" PRIX32 "\n", calculatedCrc);
        return 0;
    }

    printf(
        "[VALID] version=%u length=%" PRIu32 "\n",
        (unsigned int)version,
        payloadLength
    );

    return 1;
}


/*
Function: main

Purpose:
Ask the user for a firmware file path and start validation.

Parameters:
None.

Returns:
EXIT_SUCCESS - Firmware image is valid.
EXIT_FAILURE - Input, file opening or validation failed.
*/
int main(void)
{
    char filePath[FW_PATH_BUFFER_SIZE];

    FILE *file;
    int validationResult;

    /* Ask the user to enter the firmware file path. */
    printf("Enter firmware file path: ");

    if (fgets(filePath, sizeof(filePath), stdin) == NULL)
    {
        printf("[ERROR] Unable to read file path.\n");
        return EXIT_FAILURE;
    }

    /* Reject an input line that did not fit in the path buffer. */
    if (strchr(filePath, '\n') == NULL &&
        strchr(filePath, '\r') == NULL &&
        !feof(stdin))
    {
        int character;

        /* Discard the remaining characters from the input line. */
        while ((character = getchar()) != '\n' && character != EOF)
        {
            /* Discard input. */
        }

        printf("[ERROR] File path is too long.\n");
        return EXIT_FAILURE;
    }

    /* Remove the newline characters left by pressing Enter. */
    filePath[strcspn(filePath, "\r\n")] = '\0';

    if (filePath[0] == '\0')
    {
        printf("[ERROR] File path cannot be empty.\n");
        return EXIT_FAILURE;
    }

    /* Open the selected firmware file in binary read mode. */
    file = fopen(filePath, "rb");

    if (file == NULL)
    {
        printf("[ERROR] Unable to open firmware file.\n");
        return EXIT_FAILURE;
    }

    /* Start firmware image validation. */
    validationResult = validate_firmware_image(file);

    /* Close the file after validation. */
    if (fclose(file) != 0)
    {
        printf("[ERROR] Failed to close firmware file.\n");
        return EXIT_FAILURE;
    }

    if (validationResult == 0)
    {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
