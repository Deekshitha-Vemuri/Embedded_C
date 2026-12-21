#ifndef UPDATE_CONTROLLER_H
#define UPDATE_CONTROLLER_H

#include <stdbool.h>
#include "bootloader.h"

/* Stage a firmware image and mark it pending.
   source_path is the path of the firmware image to copy.
   Returns true when staging and pending metadata are saved. */
bool update_controller_start_update(
    BootMetadata *metadata,
    const char *source_path
);

/* Process the simulated candidate boot result.
   trial_boot_successful is true for confirmation and false for failure.
   Returns true when the result is saved successfully. */
bool update_controller_process_trial_result(
    BootMetadata *metadata,
    bool trial_boot_successful
);

#endif
