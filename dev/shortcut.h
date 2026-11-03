#ifndef APP_SHORTCUT_H
#define APP_SHORTCUT_H

#include <stddef.h>

/* Home-screen (Media tab) tile that launches the PS5 browser on the web UI
 * through the ShellCore deeplinkUri. */

int shortcut_is_installed(void);

/* Installs or updates the tile. icon_data may be NULL (no icon). On failure
 * returns -1 and writes a message to err_buf. */
int shortcut_install(int port, const void *icon_data, size_t icon_size,
                     char *err_buf, size_t err_size);

int shortcut_uninstall(char *err_buf, size_t err_size);

#endif
