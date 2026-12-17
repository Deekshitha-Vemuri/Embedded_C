#ifndef CONFIG_H
#define CONFIG_H

/* Maximum number of COM ports stored in one snapshot. */
#define MAX_COM_PORTS 256U

/* Maximum characters for one COM port name, including null terminator. */
#define MAX_COM_PORT_NAME_CHARS 32U

/* Window class name used when registering our message-only window. */
#define WINDOW_CLASS_NAME L"SerialPortHotPlugWatcherWindow"

/* Console application title. */
#define APP_TITLE L"Serial Port Hot-Plug Watcher"

#endif
