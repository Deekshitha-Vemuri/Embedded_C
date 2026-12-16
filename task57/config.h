
#ifndef CONFIG_H
#define CONFIG_H

/* Default user input values */
#define DEFAULT_FILE_PATH       L"sample.bin"
#define DEFAULT_BLOCK_SIZE      4096UL

/* Test file configuration */
#define TEST_FILE_SIZE          16384UL  /* 16 KB */

/* Input limits */
#define FILE_PATH_MAX           32768
#define BLOCK_SIZE_INPUT_MAX    32

/* Read buffer limits */
#define MAX_BLOCK_SIZE          (1024UL * 1024UL) /* 1 MB */

/* Data verification */
#define DATA_PATTERN_MODULUS    256UL

/* Time conversion */
#define MILLISECONDS_PER_SECOND 1000.0
#define MICROSECONDS_PER_SECOND 1000000.0

#endif /* CONFIG_H */
