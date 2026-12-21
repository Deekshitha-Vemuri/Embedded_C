#include "update_controller.h"

bool update_controller_start_update(
    BootMetadata *metadata,
    const char *source_path)
{
    /* Copy and verify the image, then mark it as staged. */
    if (!bootloader_stage_firmware(metadata, source_path))
    {
        return false;
    }

    /* Tell the bootloader to try the staged candidate next. */
    if (!bootloader_mark_update_pending(metadata))
    {
        return false;
    }

    return true;
}

bool update_controller_process_trial_result(
    BootMetadata *metadata,
    bool trial_boot_successful)
{
    if (trial_boot_successful)
    {
        return bootloader_confirm_update(metadata);
    }

    return bootloader_handle_boot_failure(metadata);
}
