#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "config.h"
#include "instance.h"

#define CONNECT_TIMEOUT_USEC 300000
#define REPLY_TIMEOUT_USEC   800000

int instance_probe_port(int port) {
    static const char REQUEST[] =
        "GET /api/info HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
    struct sockaddr_in addr;
    struct timeval tv;
    char buf[1024];
    size_t total = 0;
    int sock = socket(AF_INET, SOCK_STREAM, 0);

    if(sock < 0) {
        return INSTANCE_PORT_FREE;
    }

    tv.tv_sec = 0;
    tv.tv_usec = CONNECT_TIMEOUT_USEC;
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    tv.tv_usec = REPLY_TIMEOUT_USEC;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if(connect(sock, (struct sockaddr *)&addr, sizeof addr) != 0) {
        close(sock);
        return INSTANCE_PORT_FREE;
    }

    if(send(sock, REQUEST, sizeof REQUEST - 1, 0) < 0) {
        close(sock);
        return INSTANCE_PORT_OTHER;
    }
    while(total + 1 < sizeof buf) {
        ssize_t n = recv(sock, buf + total, sizeof buf - 1 - total, 0);

        if(n <= 0) {
            break;
        }
        total += (size_t)n;
    }
    buf[total] = '\0';
    close(sock);

    /* handle_info() in main.c always sends "name":"<APP_NAME>". */
    if(strstr(buf, "\"name\":\"" APP_NAME "\"") != NULL) {
        return INSTANCE_PORT_OURS;
    }
    return INSTANCE_PORT_OTHER;
}

int instance_load_port(void) {
    FILE *file = fopen(APP_PORT_CONFIG_PATH, "r");
    int port = APP_PORT;

    if(file) {
        int value = 0;

        if(fscanf(file, "%d", &value) == 1 && value >= APP_PORT_MIN &&
           value <= 65535) {
            port = value;
        }
        fclose(file);
    }
    return port;
}

int instance_save_port(int port) {
    FILE *file = fopen(APP_PORT_CONFIG_PATH, "w");
    int failed;

    if(!file) {
        return -1;
    }
    failed = fprintf(file, "%d\n", port) < 0;
    failed |= fclose(file) != 0;
    return failed ? -1 : 0;
}
