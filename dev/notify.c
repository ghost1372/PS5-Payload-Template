#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "notify.h"

typedef struct {
    char reserved[45];
    char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int device, notify_request_t *request,
                                     size_t size, int blocking);

void app_notify(const char *fmt, ...) {
    notify_request_t request;
    va_list args;

    memset(&request, 0, sizeof request);
    va_start(args, fmt);
    vsnprintf(request.message, sizeof request.message, fmt, args);
    va_end(args);

    (void)sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
}
