#ifndef APP_INSTANCE_H
#define APP_INSTANCE_H

/* Returns 1 if another instance is already active: something accepts
 * connections on the loopback port, or the PID in APP_PID_PATH is alive. */
int instance_is_running(int port);

/* Records this process in APP_PID_PATH. Call once the port is bound. */
void instance_write_pid(void);

#endif
