/*
    TASK 58: SERIAL PROTOCOL FUZZ TESTER

    Build command:
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe
*/

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <inttypes.h>

#include "config.h"

/* ------------------------- DATA STRUCTURES ------------------------- */

typedef struct
{
    uint32_t randomSeed;
    unsigned int corruptionRate;
    unsigned int packetCount;
} ProgramConfig;

typedef enum
{
    CORRUPTION_TYPE_NONE,
    CORRUPTION_TYPE_TRUNCATE,
    CORRUPTION_TYPE_FLIP,
    CORRUPTION_TYPE_DUPLICATE
} CorruptionType;

typedef enum
{
    FAILURE_NONE,
    FAILURE_INVALID_START,
    FAILURE_INVALID_TYPE,
    FAILURE_INVALID_LENGTH,
    FAILURE_BAD_CRC,
    FAILURE_INCOMPLETE,
    FAILURE_EXTRA_BYTES
} FailureReason;

/*
    ParserContext preserves received bytes between chunks.
    expectedLength is calculated after the complete header arrives.
    candidateComplete is set after CRC validation succeeds.
    failureReason stores a failure detected during streaming.
*/
typedef struct
{
    uint8_t packetBuffer[MAX_CORRUPTED_PACKET_SIZE];
    size_t bufferLength;
    size_t expectedLength;
    int candidateComplete;
    FailureReason failureReason;
} ParserContext;

typedef struct
{
    uint8_t bytes[MAX_CORRUPTED_PACKET_SIZE];
    size_t length;
    FailureReason reason;
} FailedPacketRecord;

typedef struct
{
    unsigned int generatedPackets;
    unsigned int corruptedPackets;
    unsigned int acceptedPackets;
    unsigned int rejectedPackets;
    unsigned int incompletePackets;
    unsigned int truncationCount;
    unsigned int flipCount;
    unsigned int duplicationCount;
    unsigned int safetyFailures;
    unsigned int displayedFailureCount;
    FailedPacketRecord failedPackets[MAX_DISPLAYED_FAILED_PACKETS];
} TestStatistics;


static uint32_t randomState;

/*
    Initializes the pseudo-random generator.
    seed - Initial seed supplied by the user.
    Returns: Nothing.
*/
static void initializeRandomGenerator(uint32_t seed)
{
    if (seed == 0U)
    {
        seed = ZERO_SEED_REPLACEMENT;
    }

    randomState = seed;
}

/*
    Generates the next xorshift32 pseudo-random value.
    Parameters: None.
    Returns: A 32-bit pseudo-random value.
*/
static uint32_t generateRandomNumber(void)
{
    randomState ^= randomState << PRNG_SHIFT_LEFT_1;
    randomState ^= randomState >> PRNG_SHIFT_RIGHT;
    randomState ^= randomState << PRNG_SHIFT_LEFT_2;

    return randomState;
}

/*
    Generates a number in an inclusive range.
    minimum - Lowest possible result.
    maximum - Highest possible result.
    Returns: A pseudo-random number in the requested range.
*/
static unsigned int generateRandomRange(
    unsigned int minimum,
    unsigned int maximum)
{
    unsigned int range = maximum - minimum + 1U;

    return minimum +
        (unsigned int)(generateRandomNumber() % range);
}


/* ------------------------- INPUT HANDLING ------------------------- */

/*
    Converts a decimal string to an unsigned long.
    input  - String entered by the user.
    result - Receives the converted value.
    Returns: 1 on success, otherwise 0.
*/
static int parseUnsignedLong(
    const char *input,
    unsigned long *result)
{
    char *endPointer;
    const char *checkPointer = input;
    unsigned long value;

    while (*checkPointer == ' ' || *checkPointer == '\t')
    {
        checkPointer++;
    }

    if (*checkPointer == '-')
    {
        return 0;
    }

    errno = 0;
    value = strtoul(input, &endPointer, 10);

    if (input == endPointer || errno == ERANGE)
    {
        return 0;
    }

    while (*endPointer == ' ' ||
           *endPointer == '\t' ||
           *endPointer == '\n' ||
           *endPointer == '\r')
    {
        endPointer++;
    }

    if (*endPointer != '\0')
    {
        return 0;
    }

    *result = value;
    return 1;
}

/*
    Reads and validates one unsigned integer.
    prompt       - Text displayed before input.
    defaultValue - Value used when Enter is pressed.
    minimum      - Smallest accepted value.
    maximum      - Largest accepted value.
    result       - Receives the validated value.
    Returns: 1 on success, otherwise 0.
*/
static int readUnsignedValue(
    const char *prompt,
    unsigned long defaultValue,
    unsigned long minimum,
    unsigned long maximum,
    unsigned long *result)
{
    char input[INPUT_BUFFER_SIZE];
    char *newlinePointer;
    unsigned long value;
    int character;

    printf("%s", prompt);

    if (fgets(input, sizeof(input), stdin) == NULL)
    {
        return 0;
    }

    newlinePointer = strchr(input, '\n');

    if (newlinePointer != NULL)
    {
        *newlinePointer = '\0';
    }
    else if (!feof(stdin))
    {
        while ((character = getchar()) != '\n' &&
               character != EOF)
        {
        }

        printf("Input is too long.\n");
        return 0;
    }

    if (input[0] == '\0')
    {
        value = defaultValue;
    }
    else if (!parseUnsignedLong(input, &value))
    {
        printf("Invalid number.\n");
        return 0;
    }

    if (value < minimum || value > maximum)
    {
        printf(
            "Value must be between %lu and %lu.\n",
            minimum,
            maximum
        );
        return 0;
    }

    *result = value;
    return 1;
}

/*
    Collects the user's test configuration.
    config - Receives the validated configuration.
    Returns: 1 on success, otherwise 0.
*/
static int getUserConfiguration(ProgramConfig *config)
{
    unsigned long value;

    printf("\n========== SERIAL FUZZ TESTER ==========\n");
    printf("\nPress Enter to use default values.\n\n");

    if (!readUnsignedValue(
        "Random seed [42]: ",
        DEFAULT_RANDOM_SEED,
        0UL,
        UINT32_MAX,
        &value))
    {
        return 0;
    }
    config->randomSeed = (uint32_t)value;

    if (!readUnsignedValue(
        "Corruption rate percentage [10]: ",
        DEFAULT_CORRUPTION_RATE,
        CORRUPTION_RATE_MIN,
        CORRUPTION_RATE_MAX,
        &value))
    {
        return 0;
    }
    config->corruptionRate = (unsigned int)value;

    if (!readUnsignedValue(
        "Number of packets [1000]: ",
        DEFAULT_PACKET_COUNT,
        MIN_PACKET_COUNT,
        MAX_PACKET_COUNT,
        &value))
    {
        return 0;
    }
    config->packetCount = (unsigned int)value;

    return 1;
}


/* ------------------------- CRC-8 ------------------------- */

/*
    Calculates CRC-8.
    data   - Pointer to the bytes covered by the CRC.
    length - Number of bytes to process.
    Returns: Calculated CRC-8 byte.
*/
static uint8_t calculateCRC8(
    const uint8_t *data,
    size_t length)
{
    uint8_t crc = CRC_INITIAL_VALUE;
    size_t index;
    unsigned int bit;

    for (index = 0U; index < length; index++)
    {
        crc ^= data[index];

        for (bit = 0U; bit < CRC_BITS_PER_BYTE; bit++)
        {
            if ((crc & CRC_MSB_MASK) != 0U)
            {
                crc = (uint8_t)(crc << 1);
                crc ^= CRC_POLYNOMIAL;
            }
            else
            {
                crc = (uint8_t)(crc << 1);
            }
        }
    }

    crc ^= CRC_FINAL_XOR;
    return crc;
}


/* ------------------------- PACKET GENERATION ------------------------- */

/*
    Generates a valid packet in [START][TYPE][LENGTH][PAYLOAD][CRC] format.
    packet - Destination buffer with room for MAX_PACKET_SIZE bytes.
    Returns: Number of bytes generated.
*/
static size_t generateValidPacket(uint8_t *packet)
{
    size_t payloadLength;
    size_t index;
    uint8_t packetType;
    uint8_t crc;

    payloadLength = generateRandomRange(
        MIN_PAYLOAD_SIZE,
        MAX_PAYLOAD_SIZE
    );

    packetType = (generateRandomRange(0U, 1U) == 0U)
        ? TYPE_TEMPERATURE
        : TYPE_DEVICE_STATUS;

    packet[0] = START_MARKER;
    packet[1] = packetType;
    packet[2] = (uint8_t)payloadLength;

    for (index = 0U; index < payloadLength; index++)
    {
        packet[HEADER_SIZE + index] =
            (uint8_t)generateRandomNumber();
    }

    /* CRC covers TYPE, LENGTH and PAYLOAD, not START or CRC. */
    crc = calculateCRC8(&packet[1], 2U + payloadLength);
    packet[HEADER_SIZE + payloadLength] = crc;

    return HEADER_SIZE + payloadLength + CHECKSUM_SIZE;
}


/* ------------------------- PACKET CORRUPTION ------------------------- */

/*
    Applies one corruption operation.
    packet       - Packet buffer with room for MAX_CORRUPTED_PACKET_SIZE.
    packetLength - Current packet length.
    operation    - Receives the selected corruption type.
    Returns: Packet length after corruption.
*/
static size_t corruptPacket(
    uint8_t *packet,
    size_t packetLength,
    CorruptionType *operation)
{
    unsigned int selectedOperation;
    unsigned int position;
    unsigned int bitPosition;

    selectedOperation = generateRandomRange(
        1U,
        CORRUPTION_OPERATION_COUNT
    );

    if (selectedOperation == CORRUPTION_TRUNCATE)
    {
        *operation = CORRUPTION_TYPE_TRUNCATE;

        return generateRandomRange(
            0U,
            (unsigned int)packetLength - 1U
        );
    }

    if (selectedOperation == CORRUPTION_FLIP)
    {
        *operation = CORRUPTION_TYPE_FLIP;

        position = generateRandomRange(
            0U,
            (unsigned int)packetLength - 1U
        );

        bitPosition = generateRandomRange(0U, 7U);
        packet[position] ^= (uint8_t)(1U << bitPosition);

        return packetLength;
    }

    *operation = CORRUPTION_TYPE_DUPLICATE;

    position = generateRandomRange(
        0U,
        (unsigned int)packetLength - 1U
    );

    /* Shift trailing bytes right; the buffer has one spare byte. */
    memmove(
        &packet[position + 2U],
        &packet[position + 1U],
        packetLength - position - 1U
    );

    packet[position + 1U] = packet[position];

    return packetLength + 1U;
}


/* ------------------------- PARSER INITIALIZATION ------------------------- */

/*
    Resets a parser session.
    parser - Parser context to initialize.
    Returns: Nothing.
*/
static void initializeParser(ParserContext *parser)
{
    memset(parser, 0, sizeof(*parser));
}


/* ------------------------- INCREMENTAL PARSER ------------------------- */

/*
    Examines all bytes received so far.
    It preserves incomplete data and resumes when another chunk arrives.
    parser - Parser containing the bytes received so far.
    Returns: Nothing.
*/
static void processParserBuffer(ParserContext *parser)
{
    size_t payloadLength;
    size_t expectedLength;
    uint8_t calculatedCRC;
    uint8_t receivedCRC;

    if (parser->failureReason != FAILURE_NONE)
    {
        return;
    }

    if (parser->bufferLength == 0U)
    {
        return;
    }

    if (parser->packetBuffer[0] != START_MARKER)
    {
        parser->failureReason = FAILURE_INVALID_START;
        return;
    }

    /* Wait until START, TYPE and LENGTH have arrived. */
    if (parser->bufferLength < HEADER_SIZE)
    {
        return;
    }

    if (parser->packetBuffer[1] != TYPE_TEMPERATURE &&
        parser->packetBuffer[1] != TYPE_DEVICE_STATUS)
    {
        parser->failureReason = FAILURE_INVALID_TYPE;
        return;
    }

    payloadLength = parser->packetBuffer[2];

    /* Validate the untrusted length before using it. */
    if (payloadLength > MAX_PAYLOAD_SIZE)
    {
        parser->failureReason = FAILURE_INVALID_LENGTH;
        return;
    }

    expectedLength =
        HEADER_SIZE + payloadLength + CHECKSUM_SIZE;

    parser->expectedLength = expectedLength;

    if (parser->bufferLength > expectedLength)
    {
        parser->failureReason = FAILURE_EXTRA_BYTES;
        return;
    }

    /* Preserve the bytes and wait for another chunk. */
    if (parser->bufferLength < expectedLength)
    {
        return;
    }

    calculatedCRC = calculateCRC8(
        &parser->packetBuffer[1],
        2U + payloadLength
    );

    receivedCRC =
        parser->packetBuffer[HEADER_SIZE + payloadLength];

    if (calculatedCRC != receivedCRC)
    {
        parser->failureReason = FAILURE_BAD_CRC;
        return;
    }

    parser->candidateComplete = 1;
}


/* ------------------------- FEED PARSER ------------------------- */

/*
    Appends one serial-data chunk and immediately parses it.
    parser - Parser receiving the bytes.
    data   - Pointer to the incoming bytes; may be NULL for an empty chunk.
    length - Number of bytes in this chunk.
    stats  - Statistics structure used to record safety failures.
    Returns: 1 if successful, otherwise 0.
*/
static int feedParser(
    ParserContext *parser,
    const uint8_t *data,
    size_t length,
    TestStatistics *stats)
{
    if (length == 0U)
    {
        return 1;
    }

    if (data == NULL)
    {
        stats->safetyFailures++;
        return 0;
    }

    if (parser->bufferLength > sizeof(parser->packetBuffer))
    {
        stats->safetyFailures++;
        return 0;
    }

    if (length >
        sizeof(parser->packetBuffer) - parser->bufferLength)
    {
        stats->safetyFailures++;
        return 0;
    }

    memcpy(
        &parser->packetBuffer[parser->bufferLength],
        data,
        length
    );

    parser->bufferLength += length;

    /* This is what makes parsing incremental. */
    processParserBuffer(parser);

    return 1;
}


/* ------------------------- FAILURE RECORDING ------------------------- */

/*
    Saves a failed packet for display.
    stats  - Statistics structure receiving the record.
    parser - Parser containing the failed packet bytes.
    reason - Reason why the packet failed.
    Returns: Nothing.
*/
static void recordFailedPacket(
    TestStatistics *stats,
    const ParserContext *parser,
    FailureReason reason)
{
    FailedPacketRecord *record;
    size_t copyLength;

    if (stats->displayedFailureCount >=
        MAX_DISPLAYED_FAILED_PACKETS)
    {
        return;
    }

    record = &stats->failedPackets[
        stats->displayedFailureCount
    ];

    copyLength = parser->bufferLength;

    if (copyLength > sizeof(record->bytes))
    {
        copyLength = sizeof(record->bytes);
        stats->safetyFailures++;
    }

    if (copyLength > 0U)
    {
        memcpy(
            record->bytes,
            parser->packetBuffer,
            copyLength
        );
    }

    record->length = copyLength;
    record->reason = reason;
    stats->displayedFailureCount++;
}

/*
    Converts a failure code into readable text.
    reason - Failure reason to describe.
    Returns: Constant text describing the reason.
*/
static const char *getFailureReasonText(FailureReason reason)
{
    switch (reason)
    {
        case FAILURE_INVALID_START:
            return "Invalid start marker";

        case FAILURE_INVALID_TYPE:
            return "Invalid packet type";

        case FAILURE_INVALID_LENGTH:
            return "Invalid payload length";

        case FAILURE_BAD_CRC:
            return "CRC mismatch";

        case FAILURE_INCOMPLETE:
            return "Incomplete packet";

        case FAILURE_EXTRA_BYTES:
            return "Unexpected extra bytes";

        default:
            return "Unknown failure";
    }
}


/* ------------------------- FINALIZE PARSER ------------------------- */

/*
    Records the final outcome of one parser session.
    parser - Parser containing the received bytes and parsing result.
    stats  - Statistics receiving accepted/rejected/incomplete counts.
    Returns: Nothing.
*/
static void finalizeParser(
    ParserContext *parser,
    TestStatistics *stats)
{
    if (parser->failureReason == FAILURE_NONE &&
        !parser->candidateComplete)
    {
        parser->failureReason = FAILURE_INCOMPLETE;
    }

    if (parser->failureReason == FAILURE_NONE &&
        parser->candidateComplete)
    {
        stats->acceptedPackets++;
        return;
    }

    if (parser->failureReason == FAILURE_INCOMPLETE)
    {
        stats->incompletePackets++;
    }
    else
    {
        stats->rejectedPackets++;
    }

    recordFailedPacket(
        stats,
        parser,
        parser->failureReason
    );
}


/* ------------------------- SERIAL STREAM SIMULATION ------------------------- */

/*
    Sends one packet in random-sized chunks.
    parser       - Parser receiving the simulated serial data.
    packet       - Packet bytes being transmitted.
    packetLength - Number of bytes to transmit.
    stats        - Statistics receiving parser outcomes.
    Returns: Nothing.
*/
static void simulateSerialPacket(
    ParserContext *parser,
    const uint8_t *packet,
    size_t packetLength,
    TestStatistics *stats)
{
    size_t position = 0U;
    size_t chunkSize;

    initializeParser(parser);

    /* Explicitly test an empty chunk. */
    feedParser(parser, NULL, 0U, stats);

    while (position < packetLength)
    {
        chunkSize = generateRandomRange(
            MIN_CHUNK_SIZE,
            MAX_CHUNK_SIZE
        );

        if (chunkSize > packetLength - position)
        {
            chunkSize = packetLength - position;
        }

        if (!feedParser(
            parser,
            &packet[position],
            chunkSize,
            stats))
        {
            stats->rejectedPackets++;

            recordFailedPacket(
                stats,
                parser,
                FAILURE_EXTRA_BYTES
            );

            return;
        }

        position += chunkSize;
    }

    /* The session ended; record its final result. */
    finalizeParser(parser, stats);
}


/* ------------------------- FAILED PACKET DISPLAY ------------------------- */

/*
    Displays one failed packet in hexadecimal.
    record - Failed packet record to display.
    Returns: Nothing.
*/
static void displayFailedPacket(const FailedPacketRecord *record)
{
    size_t index;

    if (record->length == 0U)
    {
        printf("<no bytes received>");
        return;
    }

    for (index = 0U; index < record->length; index++)
    {
        printf("%02X ", (unsigned int)record->bytes[index]);
    }
}

/*
    Displays the stored failed packets.
    stats - Statistics containing the failed packet records.
    Returns: Nothing.
*/
static void displayFailedPackets(const TestStatistics *stats)
{
    unsigned int index;

    printf("\n========== FAILED PACKET DETAILS ==========\n");

    if (stats->displayedFailureCount == 0U)
    {
        printf("No failed packets to display.\n");
        return;
    }

    for (index = 0U;
         index < stats->displayedFailureCount;
         index++)
    {
        printf("\nFailed packet %u\n", index + 1U);

        printf(
            "Reason : %s\n",
            getFailureReasonText(
                stats->failedPackets[index].reason
            )
        );

        printf("Bytes  : ");

        displayFailedPacket(&stats->failedPackets[index]);

        printf("\n");
    }

    printf(
        "\nDisplayed %u of %u failed packets.\n",
        stats->displayedFailureCount,
        stats->rejectedPackets + stats->incompletePackets
    );
}


/* ------------------------- RESULTS ------------------------- */

/*
    Displays final fuzz-test statistics.
    stats  - Final test statistics.
    config - Configuration used for this test.
    Returns: Nothing.
*/
static void displayResults(
    const TestStatistics *stats,
    const ProgramConfig *config)
{
    unsigned int failedPackets;
    unsigned int accountedPackets;

    failedPackets =
        stats->rejectedPackets + stats->incompletePackets;

    accountedPackets =
        stats->acceptedPackets + failedPackets;

    printf("\n========== FUZZ TEST RESULTS ==========\n");

    printf(
        "Random seed             : %" PRIu32 "\n",
        config->randomSeed
    );

    printf(
        "Corruption rate         : %u%%\n",
        config->corruptionRate
    );

    printf(
        "Generated packets       : %u\n",
        stats->generatedPackets
    );

    printf(
        "Corrupted packets       : %u\n",
        stats->corruptedPackets
    );

    printf("\n--- Corruption Operations ---\n");

    printf("Truncations             : %u\n", stats->truncationCount);
    printf("Bit flips               : %u\n", stats->flipCount);
    printf("Duplications            : %u\n", stats->duplicationCount);

    printf("\n--- Parser Results ---\n");

    printf("Accepted packets        : %u\n", stats->acceptedPackets);
    printf("Rejected packets        : %u\n", stats->rejectedPackets);
    printf("Incomplete packets      : %u\n", stats->incompletePackets);
    printf("Total failed packets    : %u\n", failedPackets);

    printf(
        "Accounted packets       : %u / %u\n",
        accountedPackets,
        stats->generatedPackets
    );

    printf("Safety failures         : %u\n", stats->safetyFailures);

    printf("\n=======================================\n");

    if (stats->safetyFailures == 0U)
    {
        printf("Parser buffer safety checks: PASSED\n");
    }
    else
    {
        printf("Parser buffer safety checks: FAILED\n");
    }

    if (accountedPackets == stats->generatedPackets)
    {
        printf("Packet accounting checks    : PASSED\n");
    }
    else
    {
        printf("Packet accounting checks    : FAILED\n");
    }
}


/* ------------------------- MAIN FUNCTION ------------------------- */

/*
    Program entry point.
    Parameters: None.
    Returns: 0 on success, 1 if configuration input fails.
*/
int main(void)
{
    ProgramConfig config;
    ParserContext parser;
    TestStatistics stats = { 0 };

    uint8_t packet[MAX_CORRUPTED_PACKET_SIZE];

    size_t packetLength;
    size_t packetIndex;

    CorruptionType operation;
    int shouldCorrupt;

    config.randomSeed = DEFAULT_RANDOM_SEED;
    config.corruptionRate = DEFAULT_CORRUPTION_RATE;
    config.packetCount = DEFAULT_PACKET_COUNT;

    if (!getUserConfiguration(&config))
    {
        printf("\nConfiguration input failed.\n");
        return 1;
    }

    initializeRandomGenerator(config.randomSeed);

    printf("\nStarting fuzz testing...\n");

    for (packetIndex = 0U;
         packetIndex < config.packetCount;
         packetIndex++)
    {
        packetLength = generateValidPacket(packet);

        stats.generatedPackets++;

        shouldCorrupt =
            generateRandomRange(0U, 99U) <
            config.corruptionRate;

        if (shouldCorrupt)
        {
            operation = CORRUPTION_TYPE_NONE;

            packetLength = corruptPacket(
                packet,
                packetLength,
                &operation
            );

            stats.corruptedPackets++;

            if (operation == CORRUPTION_TYPE_TRUNCATE)
            {
                stats.truncationCount++;
            }
            else if (operation == CORRUPTION_TYPE_FLIP)
            {
                stats.flipCount++;
            }
            else if (operation == CORRUPTION_TYPE_DUPLICATE)
            {
                stats.duplicationCount++;
            }
        }

        /*
            Each generated packet has its own test session.
            The parser processes every random-sized chunk immediately.
        */
        simulateSerialPacket(
            &parser,
            packet,
            packetLength,
            &stats
        );
    }

    displayResults(&stats, &config);
    displayFailedPackets(&stats);

    return 0;
}
