
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

/* PACKET PROTOCOL */

#define START_MARKER                 0xAAU

#define TYPE_TEMPERATURE             0x01U
#define TYPE_DEVICE_STATUS           0x02U

#define HEADER_SIZE                  3U
#define CHECKSUM_SIZE                1U

#define MIN_PAYLOAD_SIZE             0U
#define MAX_PAYLOAD_SIZE             64U

#define MIN_PACKET_SIZE              (HEADER_SIZE + MIN_PAYLOAD_SIZE + CHECKSUM_SIZE)
#define MAX_PACKET_SIZE              (HEADER_SIZE + MAX_PAYLOAD_SIZE + CHECKSUM_SIZE)


/* CRC-8 SETTINGS */

#define CRC_POLYNOMIAL               0x07U
#define CRC_INITIAL_VALUE            0x00U
#define CRC_FINAL_XOR                0x00U
#define CRC_MSB_MASK                 0x80U
#define CRC_BITS_PER_BYTE            8U


/* RANDOM NUMBER GENERATOR */

#define DEFAULT_RANDOM_SEED          UINT32_C(42)
#define ZERO_SEED_REPLACEMENT        UINT32_C(0xA341316C)

#define PRNG_SHIFT_LEFT_1            13U
#define PRNG_SHIFT_RIGHT             17U
#define PRNG_SHIFT_LEFT_2            5U


/* CORRUPTION SETTINGS */

#define DEFAULT_CORRUPTION_RATE      10U

#define CORRUPTION_RATE_MIN          0U
#define CORRUPTION_RATE_MAX          100U

#define CORRUPTION_TRUNCATE          1U
#define CORRUPTION_FLIP              2U
#define CORRUPTION_DUPLICATE         3U

#define CORRUPTION_OPERATION_COUNT   3U


/* RANDOM CHUNK SETTINGS */

#define MIN_CHUNK_SIZE               1U
#define MAX_CHUNK_SIZE               16U


/* PACKET TEST SETTINGS */

#define DEFAULT_PACKET_COUNT         1000U

#define MIN_PACKET_COUNT             1U
#define MAX_PACKET_COUNT             100000U


/* BUFFER SETTINGS */

#define PACKET_BUFFER_SIZE           MAX_PACKET_SIZE

#define MAX_CORRUPTED_PACKET_SIZE    (MAX_PACKET_SIZE + 1U)

#define INPUT_BUFFER_SIZE            128U

#define MAX_DISPLAYED_FAILED_PACKETS 10U


#endif
