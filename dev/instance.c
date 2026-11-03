#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "config.h"
#include "instance.h"

#define PROBE_TIMEOUT_USEC 300000

static int port_is_serving(int port) {
    struct sockaddr_in addr;
    struct timeval tv;
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    int connected;

    if(sock < 0) {
        return 0;
    }

    tv.tv_sec = 0;
    tv.tv_usec = PROBE_TIMEOUT_USEC;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    connected = connect(sock, (struct sockaddr *)&addr, sizeof addr) == 0;
    close(sock);
    return connected;
}

static int pid_file_is_alive(void) {
    FILE *file = fopen(APP_PID_PATH, "r");
    int pid = 0;
    int alive;

    if(!file) {
        return 0;
    }
    alive = fscanf(file, "%d", &pid) == 1 && pid > 1 && pid != (int)getpid();
    fclose(file);

    if(alive && (kill((pid_t)pid, 0) == 0 || errno == EPERM)) {
        return 1;
    }
    unlink(APP_PID_PATH);
    return 0;
}

int instance_is_running(int port) {
    return port_is_serving(port) || pid_file_is_alive();
}

void instance_write_pid(void) {
    FILE *file = fopen(APP_PID_PATH, "w");

    if(file) {
        fprintf(file, "%d\n", (int)getpid());
        fclose(file);
    }
}
