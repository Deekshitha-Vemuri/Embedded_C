#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/* build command : cl /std:c17 /W4 /TC /D_CRT_SECURE_NO_WARNINGS main.c bootloader.c update_controller.c /Fe:main.exe
test firmware image bin file path: D:\Embedded_C\task61\test_firmware.bin*/

#include "bootloader.h"
#include "update_controller.h"

#define INPUT_SIZE 512

/* Read one complete line and remove its trailing newline. */
static bool read_line(const char *prompt, char *buffer, size_t buffer_size)
{
    size_t length;
    int character;

    printf("%s", prompt);

    if (fgets(buffer, (int)buffer_size, stdin) == NULL)
    {
        return false;
    }

    length = strlen(buffer);
    if (length > 0 && buffer[length - 1] == '\n')
    {
        buffer[length - 1] = '\0';
    }
    else
    {
        /* Clear extra input when the entered line is longer than the buffer. */
        while ((character = getchar()) != '\n' && character != EOF)
        {
        }
    }

    return true;
}

/* Read a menu number and reject invalid input. */
static bool read_menu_choice(unsigned int *choice)
{
    char input[INPUT_SIZE];
    char *end_pointer;
    unsigned long value;

    if (!read_line("Select an option: ", input, sizeof(input)))
    {
        return false;
    }

    value = strtoul(input, &end_pointer, 10);
    if (input[0] == '\0' || *end_pointer != '\0' || value > 4)
    {
        return false;
    }

    *choice = (unsigned int)value;
    return true;
}

/* Convert a slot value into readable text. */
static const char *slot_name(FirmwareSlot slot)
{
    switch (slot)
    {
        case SLOT_A: return "Slot A";
        case SLOT_B: return "Slot B";
        default:     return "None";
    }
}

/* Convert an update state into readable text. */
static const char *state_name(UpdateState state)
{
    switch (state)
    {
        case UPDATE_IDLE:      return "IDLE";
        case UPDATE_STAGED:    return "STAGED";
        case UPDATE_PENDING:   return "PENDING";
        case UPDATE_BOOTING:   return "BOOTING";
        case UPDATE_CONFIRMED: return "CONFIRMED";
        case UPDATE_ROLLBACK:  return "ROLLBACK";
        default:               return "UNKNOWN";
    }
}

/* Display the current A/B slot and boot metadata status. */
static void display_boot_status(const BootMetadata *metadata)
{
    FirmwareSlot selected_slot = bootloader_get_selected_boot_slot(metadata);

    printf("\n========== BOOT STATUS ==========\n");
    printf("Confirmed slot       : %s\n", slot_name(metadata->confirmed_slot));
    printf("Pending candidate    : %s\n", slot_name(metadata->pending_slot));
    printf("Update state         : %s\n", state_name(metadata->update_state));
    printf("Boot attempts        : %u\n", (unsigned int)metadata->boot_attempts);
    printf("Maximum attempts     : %u\n", (unsigned int)metadata->max_attempts);
    printf("Selected boot slot   : %s\n", slot_name(selected_slot));
    printf("Metadata sequence    : %u\n", (unsigned int)metadata->sequence_number);
    printf("=================================\n\n");
}

/* Ask for a firmware path and start the update. */
static void start_firmware_update(BootMetadata *metadata)
{
    char source_path[INPUT_SIZE];

    if (!read_line("Enter firmware image path: ", source_path, sizeof(source_path)))
    {
        printf("Input could not be read.\n");
        return;
    }

    if (!update_controller_start_update(metadata, source_path))
    {
        printf("Firmware staging failed. Check the file path, storage folder, and update state.\n");
        return;
    }

    printf("Firmware copied and CRC32 verified successfully.\n");
    printf("Update marked as pending.\n");
    printf("Candidate slot: %s\n", slot_name(metadata->pending_slot));
}

/* Simulate one candidate boot and process its success or failure. */
static void simulate_trial_boot(BootMetadata *metadata)
{
    char input[INPUT_SIZE];
    FirmwareSlot trial_slot;
    bool successful;

    if (metadata->update_state != UPDATE_PENDING)
    {
        printf("No pending firmware update is available for a trial boot.\n");
        return;
    }

    printf("Candidate slot: %s\n", slot_name(metadata->pending_slot));
    if (!read_line("Enter trial result (1 = Success, 2 = Failure): ",
                   input, sizeof(input)))
    {
        printf("Input could not be read.\n");
        return;
    }

    if (strcmp(input, "1") == 0)
    {
        successful = true;
    }
    else if (strcmp(input, "2") == 0)
    {
        successful = false;
    }
    else
    {
        printf("Invalid trial result. Enter 1 or 2.\n");
        return;
    }

    trial_slot = metadata->pending_slot;

    /* Persist the attempt before processing the candidate's result. */
    if (!bootloader_prepare_trial_boot(metadata))
    {
        printf("The candidate trial boot could not be started.\n");
        return;
    }

    printf("Trial boot attempt %u of %u started for %s.\n",
           (unsigned int)metadata->boot_attempts,
           (unsigned int)metadata->max_attempts,
           slot_name(trial_slot));

    if (!update_controller_process_trial_result(metadata, successful))
    {
        printf("The trial result could not be saved.\n");
        return;
    }

    if (successful)
    {
        printf("Candidate firmware confirmed successfully.\n");
        printf("New confirmed slot: %s\n", slot_name(metadata->confirmed_slot));
    }
    else if (metadata->update_state == UPDATE_ROLLBACK)
    {
        printf("Maximum boot attempts reached. Rollback completed.\n");
        printf("Selected boot slot: %s\n", slot_name(metadata->confirmed_slot));
    }
    else
    {
        printf("Candidate boot failed. Another trial attempt is allowed.\n");
        printf("The candidate remains pending in %s.\n", slot_name(metadata->pending_slot));
    }
}

/* Show the available simulator operations. */
static void display_menu(void)
{
    printf("\n========== BOOTLOADER UPDATE SIMULATOR ==========\n");
    printf("1. Stage a firmware update\n");
    printf("2. Simulate candidate trial boot\n");
    printf("3. View boot status\n");
    printf("4. Exit\n");
    printf("=================================================\n");
}

int main(void)
{
    BootMetadata metadata;
    unsigned int choice;

    if (!bootloader_startup(&metadata))
    {
        fprintf(stderr, "Bootloader startup failed. Check that the storage folder exists and is accessible.\n");
        return EXIT_FAILURE;
    }

    printf("Bootloader simulator started successfully.\n");

    for (;;)
    {
        display_menu();

        if (!read_menu_choice(&choice))
        {
            printf("Invalid menu choice. Enter a number from 1 to 4.\n");
            continue;
        }

        switch (choice)
        {
            case 1:
                start_firmware_update(&metadata);
                break;

            case 2:
                simulate_trial_boot(&metadata);
                break;

            case 3:
                display_boot_status(&metadata);
                break;

            case 4:
                printf("Exiting bootloader simulator.\n");
                return EXIT_SUCCESS;

            default:
                printf("Invalid menu choice. Enter a number from 1 to 4.\n");
                break;
        }
    }
}
