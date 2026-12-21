#ifndef BOOTLOADER_H
#define BOOTLOADER_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

/* Maximum permitted candidate boot attempts. */
#define BOOT_MAX_ATTEMPTS 3u

/* Size of the serialized metadata record. */
#define BOOT_METADATA_SIZE 28u

/* Number of metadata bytes before the CRC field. */
#define BOOT_METADATA_CRC_OFFSET 24u

/* Available firmware slots. */
typedef enum
{
    SLOT_A = 0,
    SLOT_B,
    SLOT_NONE
} FirmwareSlot;

/* Firmware update lifecycle states. */
typedef enum
{
    UPDATE_IDLE = 0,
    UPDATE_STAGED,
    UPDATE_PENDING,
    UPDATE_BOOTING,
    UPDATE_CONFIRMED,
    UPDATE_ROLLBACK
} UpdateState;

/* Metadata used to manage the firmware update process. */
typedef struct
{
    FirmwareSlot confirmed_slot;
    FirmwareSlot pending_slot;
    UpdateState update_state;

    uint32_t boot_attempts;
    uint32_t max_attempts;

    uint32_t sequence_number;
    uint32_t metadata_crc32;
} BootMetadata;

/* Initialize metadata with default values. */
bool bootloader_initialize_metadata(BootMetadata *metadata);

/* Find the slot that is not currently confirmed. */
FirmwareSlot bootloader_get_inactive_slot(const BootMetadata *metadata);

/* Return the slot selected for the next boot. */
FirmwareSlot bootloader_get_selected_boot_slot(const BootMetadata *metadata);

/* Check whether the given slot is a valid firmware slot. */
bool bootloader_is_valid_slot(FirmwareSlot slot);

/* Check whether all metadata fields contain valid values. */
bool bootloader_is_valid_metadata(const BootMetadata *metadata);

/* Check whether metadata fields match the current update state. */
bool bootloader_is_metadata_consistent(const BootMetadata *metadata);

/* Mark the inactive slot as the staged firmware candidate. */
bool bootloader_mark_update_staged(BootMetadata *metadata);

/* Copy the firmware image into the inactive slot. */
bool bootloader_copy_firmware_image(
    const BootMetadata *metadata,
    const char *source_path
);

/* Copy firmware, verify its copied CRC32 internally, and mark it staged. */
bool bootloader_stage_firmware(
    BootMetadata *metadata,
    const char *source_path
);

/* Mark the staged firmware as ready for the next boot. */
bool bootloader_mark_update_pending(BootMetadata *metadata);

/* Record and prepare a candidate trial boot. */
bool bootloader_prepare_trial_boot(BootMetadata *metadata);

/* Confirm the candidate firmware after a successful trial boot. */
bool bootloader_confirm_update(BootMetadata *metadata);

/* Stop the update and return to the confirmed firmware. */
bool bootloader_rollback_update(BootMetadata *metadata);

/* Handle a failed trial boot and decide whether to retry or rollback. */
bool bootloader_handle_boot_failure(BootMetadata *metadata);

/* Convert metadata fields into a fixed byte format. */
bool bootloader_serialize_metadata(
    const BootMetadata *metadata,
    uint8_t *buffer,
    size_t buffer_size
);

/* Convert a fixed byte format back into metadata fields. */
bool bootloader_deserialize_metadata(
    const uint8_t *buffer,
    size_t buffer_size,
    BootMetadata *metadata
);

/* Calculate and store the CRC32 value in metadata. */
bool bootloader_update_metadata_crc32(BootMetadata *metadata);

/* Check whether the stored metadata CRC32 is correct. */
bool bootloader_verify_metadata_crc32(const BootMetadata *metadata);

/* Save metadata to the specified file. */
bool bootloader_save_metadata(
    const BootMetadata *metadata,
    const char *file_path
);

/* Load and validate metadata from the specified file. */
bool bootloader_load_metadata(
    BootMetadata *metadata,
    const char *file_path
);

/* Save metadata safely using two alternating metadata files. */
bool bootloader_save_metadata_atomic(BootMetadata *metadata);

/* Load the newest valid metadata copy after a restart. */
bool bootloader_recover_metadata(BootMetadata *metadata);

/* Recover metadata and prepare the bootloader after startup. */
bool bootloader_startup(BootMetadata *metadata);

#endif
