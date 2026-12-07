#ifndef APP_INSTANCE_H
#define APP_INSTANCE_H

/* Detects other instances and remembers the chosen port. There is no PID file:
 * PIDs are reused by the PS5 after a reboot or crash, so a stale file could
 * wrongly report "already running". The only reliable test is to ask the port. */

enum {
    INSTANCE_PORT_FREE = 0,    /* nothing accepts connections there */
    INSTANCE_PORT_OURS = 1,    /* APP_NAME is serving there (GET /api/info) */
    INSTANCE_PORT_OTHER = 2    /* some other program holds the port */
};

/* Connects to 127.0.0.1:<port> and asks GET /api/info. */
int instance_probe_port(int port);

/* Port saved in APP_PORT_CONFIG_PATH, or APP_PORT if missing/invalid. */
int instance_load_port(void);

/* Saves the port to APP_PORT_CONFIG_PATH. Returns 0, or -1 on failure. */
int instance_save_port(int port);

#endif
