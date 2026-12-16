
#ifndef CONFIG_H
#define CONFIG_H

/* Default executable and command-line arguments */
#define DEFAULT_EXECUTABLE_PATH L"C:\\Windows\\System32\\cmd.exe"
#define DEFAULT_ARGUMENTS       L"/c exit 0"

/* Default timeout */
#define DEFAULT_TIMEOUT_SECONDS 5ULL

/* Input buffer capacities (number of wchar_t elements) */
#define EXECUTABLE_PATH_MAX 32768
#define ARGUMENTS_MAX       16384
#define COMMAND_LINE_MAX    32767
#define INPUT_BUFFER_MAX    32768

/* Timeout configuration */
#define TIMEOUT_MIN_SECONDS 1ULL
#define TIMEOUT_MAX_SECONDS 86400ULL

/* Time conversion */
#define MILLISECONDS_PER_SECOND 1000ULL

/* Exit code assigned when the supervisor terminates a timed-out child */
#define TIMEOUT_EXIT_CODE 124

#endif /* CONFIG_H */
