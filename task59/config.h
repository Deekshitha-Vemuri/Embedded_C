
#ifndef CONFIG_H
#define CONFIG_H

/* Maximum number of COM ports stored in one snapshot. */
#define MAX_COM_PORTS 256U

/* Maximum number of wide characters stored for one COM port name. */
#define MAX_COM_PORT_NAME_CHARS 32U

/* Window class name used by our invisible message-only window. */
#define WINDOW_CLASS_NAME L"SerialPortHotPlugWatcherWindow"

/* Application name displayed in the console. */
#define APP_TITLE L"Serial Port Hot-Plug Watcher"
#define REFRESH_TIMER_ID 1U
#define REFRESH_DELAY_MS 300U
#endif
