
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

/* Firmware image magic number: ASCII "FWIM" */
#define FW_MAGIC_0             'F'
#define FW_MAGIC_1             'W'
#define FW_MAGIC_2             'I'
#define FW_MAGIC_3             'M'

#define FW_MAGIC_SIZE          4U

/* Supported firmware image format version */
#define FW_SUPPORTED_VERSION   2U

/* Header field sizes */
#define FW_VERSION_SIZE        2U
#define FW_LENGTH_SIZE         4U
#define FW_CRC_SIZE            4U

/* Header field offsets */
#define FW_MAGIC_OFFSET        0U
#define FW_VERSION_OFFSET      4U
#define FW_LENGTH_OFFSET       6U
#define FW_CRC_OFFSET          10U

/* Total header size: 4 + 2 + 4 + 4 = 14 bytes */
#define FW_HEADER_SIZE         14U

/* Allowed payload size */
#define FW_MIN_PAYLOAD_SIZE    1U
#define FW_MAX_PAYLOAD_SIZE    (16U * 1024U * 1024U)

/* CRC-32/ISO-HDLC configuration */
#define CRC32_INITIAL_VALUE    UINT32_C(0xFFFFFFFF)
#define CRC32_POLYNOMIAL       UINT32_C(0xEDB88320)
#define CRC32_FINAL_XOR        UINT32_C(0xFFFFFFFF)

/* Buffer used for reading payload chunks */
#define FW_READ_BUFFER_SIZE    4096U

/* Maximum characters accepted for the input file path */
#define FW_PATH_BUFFER_SIZE    1024U

#endif
