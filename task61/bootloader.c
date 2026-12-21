#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <windows.h>

#include "bootloader.h"

/* Paths used for the two metadata copies and temporary files. */
#define METADATA_FILE_A "storage/metadataA.bin"
#define METADATA_FILE_B "storage/metadataB.bin"
#define METADATA_TEMP_A "storage/metadataA.tmp"
#define METADATA_TEMP_B "storage/metadataB.tmp"

/* Internal helper declarations. */
static void bootloader_write_u32(uint8_t *buffer, uint32_t value);
static uint32_t bootloader_read_u32(const uint8_t *buffer);

static uint32_t bootloader_calculate_crc32(
    const uint8_t *data,
    size_t data_size
);

static bool bootloader_calculate_file_crc32(
    const char *image_path,
    uint32_t *crc32_value
);

static bool bootloader_commit_metadata(
    BootMetadata *metadata,
    const BootMetadata *previous_metadata
);

static bool bootloader_write_metadata_atomic(
    const BootMetadata *metadata,
    const char *temp_path,
    const char *destination_path
);

/* Store a 32-bit value as four little-endian bytes. */
static void bootloader_write_u32(uint8_t *buffer, uint32_t value)
{
    buffer[0] = (uint8_t)(value & 0xFFu);
    buffer[1] = (uint8_t)((value >> 8) & 0xFFu);
    buffer[2] = (uint8_t)((value >> 16) & 0xFFu);
    buffer[3] = (uint8_t)((value >> 24) & 0xFFu);
}

/* Read four little-endian bytes and return a 32-bit value. */
static uint32_t bootloader_read_u32(const uint8_t *buffer)
{
    return ((uint32_t)buffer[0]) |
           ((uint32_t)buffer[1] << 8) |
           ((uint32_t)buffer[2] << 16) |
           ((uint32_t)buffer[3] << 24);
}

/* Initialize the boot metadata with default values. */
bool bootloader_initialize_metadata(BootMetadata *metadata)
{
    if (metadata == NULL)
    {
        return false;
    }

    metadata->confirmed_slot = SLOT_A;
    metadata->pending_slot = SLOT_NONE;
    metadata->update_state = UPDATE_IDLE;
    metadata->boot_attempts = 0;
    metadata->max_attempts = BOOT_MAX_ATTEMPTS;
    metadata->sequence_number = 1;
    metadata->metadata_crc32 = 0;

    return true;
}

/* Find the slot that is not currently confirmed. */
FirmwareSlot bootloader_get_inactive_slot(const BootMetadata *metadata)
{
    if (metadata == NULL)
    {
        return SLOT_NONE;
    }

    if (metadata->confirmed_slot == SLOT_A)
    {
        return SLOT_B;
    }

    if (metadata->confirmed_slot == SLOT_B)
    {
        return SLOT_A;
    }

    return SLOT_NONE;
}

/* Return the slot that should be selected for the next boot. */
FirmwareSlot bootloader_get_selected_boot_slot(const BootMetadata *metadata)
{
    if (metadata == NULL || !bootloader_is_metadata_consistent(metadata))
    {
        return SLOT_NONE;
    }

    if (metadata->update_state == UPDATE_PENDING ||
        metadata->update_state == UPDATE_BOOTING)
    {
        return metadata->pending_slot;
    }

    return metadata->confirmed_slot;
}

/* Check whether the given slot is a valid firmware slot. */
bool bootloader_is_valid_slot(FirmwareSlot slot)
{
    return (slot == SLOT_A || slot == SLOT_B);
}

/* Check whether all metadata fields contain valid values. */
bool bootloader_is_valid_metadata(const BootMetadata *metadata)
{
    if (metadata == NULL)
    {
        return false;
    }

    if (!bootloader_is_valid_slot(metadata->confirmed_slot))
    {
        return false;
    }

    if (metadata->pending_slot != SLOT_NONE &&
        !bootloader_is_valid_slot(metadata->pending_slot))
    {
        return false;
    }

    if (metadata->update_state < UPDATE_IDLE ||
        metadata->update_state > UPDATE_ROLLBACK)
    {
        return false;
    }

    if (metadata->max_attempts == 0)
    {
        return false;
    }

    if (metadata->boot_attempts > metadata->max_attempts)
    {
        return false;
    }

    return true;
}

/* Check whether metadata fields match the current update state. */
bool bootloader_is_metadata_consistent(const BootMetadata *metadata)
{
    if (!bootloader_is_valid_metadata(metadata))
    {
        return false;
    }

    switch (metadata->update_state)
    {
        case UPDATE_IDLE:
            return (metadata->pending_slot == SLOT_NONE &&
                    metadata->boot_attempts == 0);

        case UPDATE_STAGED:
            return (metadata->pending_slot != SLOT_NONE &&
                    metadata->pending_slot != metadata->confirmed_slot &&
                    metadata->boot_attempts == 0);

        case UPDATE_PENDING:
            return (metadata->pending_slot != SLOT_NONE &&
                    metadata->pending_slot != metadata->confirmed_slot &&
                    metadata->boot_attempts < metadata->max_attempts);

        case UPDATE_BOOTING:
            return (metadata->pending_slot != SLOT_NONE &&
                    metadata->pending_slot != metadata->confirmed_slot &&
                    metadata->boot_attempts > 0);

        case UPDATE_CONFIRMED:
        case UPDATE_ROLLBACK:
            return (metadata->pending_slot == SLOT_NONE &&
                    metadata->boot_attempts == 0);

        default:
            return false;
    }
}

/* Check whether a slot is ready to receive a new firmware image. */
static bool bootloader_can_start_update(const BootMetadata *metadata)
{
    if (!bootloader_is_metadata_consistent(metadata))
    {
        return false;
    }

    return (metadata->update_state == UPDATE_IDLE ||
            metadata->update_state == UPDATE_CONFIRMED ||
            metadata->update_state == UPDATE_ROLLBACK);
}

/* Mark the inactive slot as the staged firmware candidate. */
bool bootloader_mark_update_staged(BootMetadata *metadata)
{
    FirmwareSlot inactive_slot;
    BootMetadata previous_metadata;

    if (!bootloader_can_start_update(metadata))
    {
        return false;
    }

    inactive_slot = bootloader_get_inactive_slot(metadata);

    if (!bootloader_is_valid_slot(inactive_slot))
    {
        return false;
    }

    previous_metadata = *metadata;

    metadata->pending_slot = inactive_slot;
    metadata->update_state = UPDATE_STAGED;
    metadata->boot_attempts = 0;

    return bootloader_commit_metadata(metadata, &previous_metadata);
}

/* Copy the firmware image into the inactive slot. */
bool bootloader_copy_firmware_image(
    const BootMetadata *metadata,
    const char *source_path)
{
    FILE *source_file;
    FILE *destination_file;

    FirmwareSlot inactive_slot;
    const char *destination_path;

    uint8_t buffer[1024];
    size_t bytes_read;
    bool copy_success = true;

    if (source_path == NULL || source_path[0] == '\0')
    {
        return false;
    }

    if (!bootloader_can_start_update(metadata))
    {
        return false;
    }

    inactive_slot = bootloader_get_inactive_slot(metadata);

    if (inactive_slot == SLOT_A)
    {
        destination_path = "storage/slotA.bin";
    }
    else if (inactive_slot == SLOT_B)
    {
        destination_path = "storage/slotB.bin";
    }
    else
    {
        return false;
    }

    source_file = fopen(source_path, "rb");
    if (source_file == NULL)
    {
        return false;
    }

    destination_file = fopen(destination_path, "wb");
    if (destination_file == NULL)
    {
        fclose(source_file);
        return false;
    }

    while ((bytes_read = fread(buffer, 1, sizeof(buffer), source_file)) > 0)
    {
        if (fwrite(buffer, 1, bytes_read, destination_file) != bytes_read)
        {
            copy_success = false;
            break;
        }
    }

    if (ferror(source_file))
    {
        copy_success = false;
    }

    if (fclose(source_file) != 0)
    {
        copy_success = false;
    }

    if (fclose(destination_file) != 0)
    {
        copy_success = false;
    }

    if (!copy_success)
    {
        (void)remove(destination_path);
        return false;
    }

    return true;
}

/* Copy firmware, compare source and copied CRC32 values, and stage it. */
bool bootloader_stage_firmware(
    BootMetadata *metadata,
    const char *source_path)
{
    FirmwareSlot inactive_slot;
    const char *destination_path;
    uint32_t source_crc32;
    uint32_t copied_crc32;

    if (!bootloader_can_start_update(metadata))
    {
        return false;
    }

    if (!bootloader_calculate_file_crc32(source_path, &source_crc32))
    {
        return false;
    }

    inactive_slot = bootloader_get_inactive_slot(metadata);

    if (inactive_slot == SLOT_A)
    {
        destination_path = "storage/slotA.bin";
    }
    else if (inactive_slot == SLOT_B)
    {
        destination_path = "storage/slotB.bin";
    }
    else
    {
        return false;
    }

    if (!bootloader_copy_firmware_image(metadata, source_path))
    {
        return false;
    }

    /* Calculate CRC32 again from the copied slot image. */
    if (!bootloader_calculate_file_crc32(destination_path, &copied_crc32) ||
        source_crc32 != copied_crc32)
    {
        (void)remove(destination_path);
        return false;
    }

    if (!bootloader_mark_update_staged(metadata))
    {
        return false;
    }

    return true;
}

/* Mark the staged firmware as ready for the next boot. */
bool bootloader_mark_update_pending(BootMetadata *metadata)
{
    BootMetadata previous_metadata;

    if (!bootloader_is_metadata_consistent(metadata) ||
        metadata->update_state != UPDATE_STAGED)
    {
        return false;
    }

    previous_metadata = *metadata;

    metadata->boot_attempts = 0;
    metadata->update_state = UPDATE_PENDING;

    return bootloader_commit_metadata(metadata, &previous_metadata);
}

/* Prepare the candidate firmware for a trial boot. */
bool bootloader_prepare_trial_boot(BootMetadata *metadata)
{
    BootMetadata previous_metadata;

    if (!bootloader_is_metadata_consistent(metadata) ||
        metadata->update_state != UPDATE_PENDING)
    {
        return false;
    }

    if (metadata->boot_attempts >= metadata->max_attempts)
    {
        return false;
    }

    previous_metadata = *metadata;

    /* Record the attempt before the candidate is launched. */
    metadata->boot_attempts++;
    metadata->update_state = UPDATE_BOOTING;

    return bootloader_commit_metadata(metadata, &previous_metadata);
}

/* Confirm the candidate firmware after a successful trial boot. */
bool bootloader_confirm_update(BootMetadata *metadata)
{
    BootMetadata previous_metadata;

    if (!bootloader_is_metadata_consistent(metadata) ||
        metadata->update_state != UPDATE_BOOTING)
    {
        return false;
    }

    previous_metadata = *metadata;

    metadata->confirmed_slot = metadata->pending_slot;
    metadata->pending_slot = SLOT_NONE;
    metadata->update_state = UPDATE_CONFIRMED;
    metadata->boot_attempts = 0;

    return bootloader_commit_metadata(metadata, &previous_metadata);
}

/* Stop the update and return to the confirmed firmware. */
bool bootloader_rollback_update(BootMetadata *metadata)
{
    BootMetadata previous_metadata;

    if (!bootloader_is_metadata_consistent(metadata))
    {
        return false;
    }

    if (metadata->update_state != UPDATE_PENDING &&
        metadata->update_state != UPDATE_BOOTING)
    {
        return false;
    }

    previous_metadata = *metadata;

    metadata->pending_slot = SLOT_NONE;
    metadata->update_state = UPDATE_ROLLBACK;
    metadata->boot_attempts = 0;

    return bootloader_commit_metadata(metadata, &previous_metadata);
}

/* Handle a failed trial boot and decide whether to retry or rollback. */
bool bootloader_handle_boot_failure(BootMetadata *metadata)
{
    BootMetadata previous_metadata;

    if (!bootloader_is_metadata_consistent(metadata) ||
        metadata->update_state != UPDATE_BOOTING)
    {
        return false;
    }

    if (metadata->boot_attempts >= metadata->max_attempts)
    {
        return bootloader_rollback_update(metadata);
    }

    previous_metadata = *metadata;

    metadata->update_state = UPDATE_PENDING;

    return bootloader_commit_metadata(metadata, &previous_metadata);
}

/* Convert metadata fields into a fixed byte format. */
bool bootloader_serialize_metadata(
    const BootMetadata *metadata,
    uint8_t *buffer,
    size_t buffer_size)
{
    if (metadata == NULL || buffer == NULL)
    {
        return false;
    }

    if (buffer_size < BOOT_METADATA_SIZE)
    {
        return false;
    }

    if (!bootloader_is_metadata_consistent(metadata))
    {
        return false;
    }

    bootloader_write_u32(&buffer[0], (uint32_t)metadata->confirmed_slot);
    bootloader_write_u32(&buffer[4], (uint32_t)metadata->pending_slot);
    bootloader_write_u32(&buffer[8], (uint32_t)metadata->update_state);
    bootloader_write_u32(&buffer[12], metadata->boot_attempts);
    bootloader_write_u32(&buffer[16], metadata->max_attempts);
    bootloader_write_u32(&buffer[20], metadata->sequence_number);
    bootloader_write_u32(&buffer[24], metadata->metadata_crc32);

    return true;
}

/* Convert a fixed byte format back into metadata fields. */
bool bootloader_deserialize_metadata(
    const uint8_t *buffer,
    size_t buffer_size,
    BootMetadata *metadata)
{
    BootMetadata temporary_metadata;

    if (buffer == NULL || metadata == NULL)
    {
        return false;
    }

    if (buffer_size < BOOT_METADATA_SIZE)
    {
        return false;
    }

    temporary_metadata.confirmed_slot =
        (FirmwareSlot)bootloader_read_u32(&buffer[0]);

    temporary_metadata.pending_slot =
        (FirmwareSlot)bootloader_read_u32(&buffer[4]);

    temporary_metadata.update_state =
        (UpdateState)bootloader_read_u32(&buffer[8]);

    temporary_metadata.boot_attempts =
        bootloader_read_u32(&buffer[12]);

    temporary_metadata.max_attempts =
        bootloader_read_u32(&buffer[16]);

    temporary_metadata.sequence_number =
        bootloader_read_u32(&buffer[20]);

    temporary_metadata.metadata_crc32 =
        bootloader_read_u32(&buffer[24]);

    if (!bootloader_is_metadata_consistent(&temporary_metadata))
    {
        return false;
    }

    *metadata = temporary_metadata;
    return true;
}

/* Calculate CRC32 for the given byte buffer. */
static uint32_t bootloader_calculate_crc32(
    const uint8_t *data,
    size_t data_size)
{
    uint32_t crc = 0xFFFFFFFFu;

    for (size_t i = 0; i < data_size; i++)
    {
        crc ^= data[i];

        for (uint32_t bit = 0; bit < 8; bit++)
        {
            if (crc & 1u)
            {
                crc = (crc >> 1) ^ 0xEDB88320u;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

/* Calculate a firmware file's CRC32 without asking the user for it. */
static bool bootloader_calculate_file_crc32(
    const char *image_path,
    uint32_t *crc32_value)
{
    FILE *image_file;
    uint8_t buffer[1024];
    size_t bytes_read;
    size_t total_bytes = 0;
    uint32_t crc = 0xFFFFFFFFu;

    if (image_path == NULL || image_path[0] == '\0' || crc32_value == NULL)
    {
        return false;
    }

    image_file = fopen(image_path, "rb");
    if (image_file == NULL)
    {
        return false;
    }

    while ((bytes_read = fread(buffer, 1, sizeof(buffer), image_file)) > 0)
    {
        for (size_t i = 0; i < bytes_read; i++)
        {
            crc ^= buffer[i];
            for (uint32_t bit = 0; bit < 8; bit++)
            {
                if (crc & 1u)
                {
                    crc = (crc >> 1) ^ 0xEDB88320u;
                }
                else
                {
                    crc >>= 1;
                }
            }
        }
        total_bytes += bytes_read;
    }

    {
        bool read_failed = (ferror(image_file) != 0);
        bool close_failed = (fclose(image_file) != 0);

        if (read_failed || close_failed || total_bytes == 0)
        {
            return false;
        }
    }

    *crc32_value = crc ^ 0xFFFFFFFFu;
    return true;
}

/* Calculate and store the CRC32 value in metadata. */
bool bootloader_update_metadata_crc32(BootMetadata *metadata)
{
    uint8_t buffer[BOOT_METADATA_SIZE];

    if (!bootloader_is_metadata_consistent(metadata))
    {
        return false;
    }

    metadata->metadata_crc32 = 0;

    if (!bootloader_serialize_metadata(metadata, buffer, sizeof(buffer)))
    {
        return false;
    }

    metadata->metadata_crc32 =
        bootloader_calculate_crc32(buffer, BOOT_METADATA_CRC_OFFSET);

    return true;
}

/* Check whether the stored metadata CRC32 is correct. */
bool bootloader_verify_metadata_crc32(const BootMetadata *metadata)
{
    BootMetadata temporary_metadata;
    uint32_t stored_crc32;
    uint8_t buffer[BOOT_METADATA_SIZE];

    if (metadata == NULL)
    {
        return false;
    }

    temporary_metadata = *metadata;
    stored_crc32 = temporary_metadata.metadata_crc32;
    temporary_metadata.metadata_crc32 = 0;

    if (!bootloader_serialize_metadata(
            &temporary_metadata, buffer, sizeof(buffer)))
    {
        return false;
    }

    return (bootloader_calculate_crc32(
                buffer, BOOT_METADATA_CRC_OFFSET) == stored_crc32);
}

/* Save metadata to the specified file. */
bool bootloader_save_metadata(
    const BootMetadata *metadata,
    const char *file_path)
{
    BootMetadata temporary_metadata;
    uint8_t buffer[BOOT_METADATA_SIZE];
    FILE *metadata_file;

    if (metadata == NULL || file_path == NULL || file_path[0] == '\0')
    {
        return false;
    }

    temporary_metadata = *metadata;

    if (!bootloader_update_metadata_crc32(&temporary_metadata))
    {
        return false;
    }

    if (!bootloader_serialize_metadata(
            &temporary_metadata, buffer, sizeof(buffer)))
    {
        return false;
    }

    metadata_file = fopen(file_path, "wb");
    if (metadata_file == NULL)
    {
        return false;
    }

    if (fwrite(buffer, 1, BOOT_METADATA_SIZE, metadata_file)
        != BOOT_METADATA_SIZE)
    {
        (void)fclose(metadata_file);
        return false;
    }

    if (fclose(metadata_file) != 0)
    {
        return false;
    }

    return true;
}

/* Load and validate metadata from the specified file. */
bool bootloader_load_metadata(
    BootMetadata *metadata,
    const char *file_path)
{
    uint8_t buffer[BOOT_METADATA_SIZE];
    BootMetadata temporary_metadata;
    FILE *metadata_file;
    size_t bytes_read;
    int extra_byte;

    if (metadata == NULL || file_path == NULL || file_path[0] == '\0')
    {
        return false;
    }

    metadata_file = fopen(file_path, "rb");
    if (metadata_file == NULL)
    {
        return false;
    }

    bytes_read = fread(buffer, 1, BOOT_METADATA_SIZE, metadata_file);

    /* Reject short records and records with extra trailing data. */
    extra_byte = fgetc(metadata_file);

    if (bytes_read != BOOT_METADATA_SIZE || extra_byte != EOF ||
        ferror(metadata_file))
    {
        (void)fclose(metadata_file);
        return false;
    }

    if (fclose(metadata_file) != 0)
    {
        return false;
    }

    if (!bootloader_deserialize_metadata(
            buffer, sizeof(buffer), &temporary_metadata))
    {
        return false;
    }

    if (!bootloader_verify_metadata_crc32(&temporary_metadata))
    {
        return false;
    }

    *metadata = temporary_metadata;
    return true;
}

/* Write metadata to a temporary file and replace the destination file. */
static bool bootloader_write_metadata_atomic(
    const BootMetadata *metadata,
    const char *temp_path,
    const char *destination_path)
{
    uint8_t buffer[BOOT_METADATA_SIZE];
    HANDLE file_handle;
    DWORD bytes_written = 0;

    if (metadata == NULL || temp_path == NULL || destination_path == NULL)
    {
        return false;
    }

    if (!bootloader_serialize_metadata(metadata, buffer, sizeof(buffer)))
    {
        return false;
    }

    file_handle = CreateFileA(
        temp_path,                  /* Temporary file path. */
        GENERIC_WRITE,              /* Allow writing to the file. */
        0,                          /* Do not share the file while writing. */
        NULL,                       /* Use default security settings. */
        CREATE_ALWAYS,              /* Create or overwrite the temporary file. */
        FILE_ATTRIBUTE_NORMAL,      /* Use normal file attributes. */
        NULL                        /* No template file. */
    );

    if (file_handle == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    if (!WriteFile(
            file_handle,
            buffer,
            BOOT_METADATA_SIZE,
            &bytes_written,
            NULL))
    {
        (void)CloseHandle(file_handle);
        (void)DeleteFileA(temp_path);
        return false;
    }

    if (bytes_written != BOOT_METADATA_SIZE)
    {
        (void)CloseHandle(file_handle);
        (void)DeleteFileA(temp_path);
        return false;
    }

    if (!FlushFileBuffers(file_handle))
    {
        (void)CloseHandle(file_handle);
        (void)DeleteFileA(temp_path);
        return false;
    }

    if (!CloseHandle(file_handle))
    {
        (void)DeleteFileA(temp_path);
        return false;
    }

    if (!MoveFileExA(
            temp_path,
            destination_path,
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        (void)DeleteFileA(temp_path);
        return false;
    }

    return true;
}

/* Save metadata safely using two alternating metadata files. */
bool bootloader_save_metadata_atomic(BootMetadata *metadata)
{
    BootMetadata temporary_metadata;
    const char *temp_path;
    const char *destination_path;

    if (!bootloader_is_metadata_consistent(metadata))
    {
        return false;
    }

    if (metadata->sequence_number == UINT32_MAX)
    {
        return false;
    }

    temporary_metadata = *metadata;
    temporary_metadata.sequence_number++;

    if (!bootloader_update_metadata_crc32(&temporary_metadata))
    {
        return false;
    }

    /* Even sequence numbers use copy A; odd sequence numbers use copy B. */
    if ((temporary_metadata.sequence_number % 2u) == 0u)
    {
        temp_path = METADATA_TEMP_A;
        destination_path = METADATA_FILE_A;
    }
    else
    {
        temp_path = METADATA_TEMP_B;
        destination_path = METADATA_FILE_B;
    }

    if (!bootloader_write_metadata_atomic(
            &temporary_metadata, temp_path, destination_path))
    {
        return false;
    }

    *metadata = temporary_metadata;
    return true;
}

/* Load the newest valid metadata copy after a restart. */
bool bootloader_recover_metadata(BootMetadata *metadata)
{
    BootMetadata metadata_a;
    BootMetadata metadata_b;
    bool valid_a;
    bool valid_b;

    if (metadata == NULL)
    {
        return false;
    }

    valid_a = bootloader_load_metadata(&metadata_a, METADATA_FILE_A);
    valid_b = bootloader_load_metadata(&metadata_b, METADATA_FILE_B);

    if (!valid_a && !valid_b)
    {
        return false;
    }

    if (valid_a && !valid_b)
    {
        *metadata = metadata_a;
        return true;
    }

    if (!valid_a && valid_b)
    {
        *metadata = metadata_b;
        return true;
    }

    if (metadata_a.sequence_number == metadata_b.sequence_number)
    {
        if (metadata_a.confirmed_slot != metadata_b.confirmed_slot ||
            metadata_a.pending_slot != metadata_b.pending_slot ||
            metadata_a.update_state != metadata_b.update_state ||
            metadata_a.boot_attempts != metadata_b.boot_attempts ||
            metadata_a.max_attempts != metadata_b.max_attempts ||
            metadata_a.metadata_crc32 != metadata_b.metadata_crc32)
        {
            return false;
        }

        *metadata = metadata_a;
        return true;
    }

    if (metadata_a.sequence_number > metadata_b.sequence_number)
    {
        *metadata = metadata_a;
    }
    else
    {
        *metadata = metadata_b;
    }

    return true;
}

/* Save updated metadata and restore previous values if saving fails. */
static bool bootloader_commit_metadata(
    BootMetadata *metadata,
    const BootMetadata *previous_metadata)
{
    if (metadata == NULL || previous_metadata == NULL)
    {
        return false;
    }

    if (!bootloader_save_metadata_atomic(metadata))
    {
        *metadata = *previous_metadata;
        return false;
    }

    return true;
}

/* Recover metadata and prepare the bootloader after program startup. */
bool bootloader_startup(BootMetadata *metadata)
{
    DWORD attributes_a;
    DWORD attributes_b;
    DWORD error_a;
    DWORD error_b;

    bool file_a_missing;
    bool file_b_missing;

    if (metadata == NULL)
    {
        return false;
    }

    attributes_a = GetFileAttributesA(METADATA_FILE_A);
    error_a = (attributes_a == INVALID_FILE_ATTRIBUTES)
                  ? GetLastError()
                  : ERROR_SUCCESS;

    attributes_b = GetFileAttributesA(METADATA_FILE_B);
    error_b = (attributes_b == INVALID_FILE_ATTRIBUTES)
                  ? GetLastError()
                  : ERROR_SUCCESS;

    if (attributes_a == INVALID_FILE_ATTRIBUTES &&
        attributes_b == INVALID_FILE_ATTRIBUTES)
    {
        file_a_missing =
            (error_a == ERROR_FILE_NOT_FOUND ||
             error_a == ERROR_PATH_NOT_FOUND);

        file_b_missing =
            (error_b == ERROR_FILE_NOT_FOUND ||
             error_b == ERROR_PATH_NOT_FOUND);

        if (!file_a_missing || !file_b_missing)
        {
            return false;
        }

        if (!bootloader_initialize_metadata(metadata))
        {
            return false;
        }

        if (!bootloader_save_metadata_atomic(metadata))
        {
            return false;
        }

        return true;
    }

    if (!bootloader_recover_metadata(metadata))
    {
        return false;
    }

    /* An interrupted trial boot is treated as a failed attempt. */
    if (metadata->update_state == UPDATE_BOOTING)
    {
        if (!bootloader_handle_boot_failure(metadata))
        {
            return false;
        }
    }

    return true;
}
