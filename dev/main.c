/*
 * Payload template - serves a small web UI from the PS5.
 *
 *   main.c      wiring: routes requests and starts everything
 *   server.c    minimal HTTP server (GET/POST), knows nothing about the app
 *   shortcut.c  Media tab home-screen tile that opens the web UI
 *   instance.c  detects an already running instance (port probe + PID file)
 *   notify.c    native PS5 notification popups
 *   web/index.html  the web page, embedded into the payload at build time
 *   config.h    every project-specific string and constant
 *
 * Open the UI from any device on the same network at
 * http://<ps5-ip>:<APP_PORT>, and (if APP_OPEN_IN_CONSOLE_BROWSER is 1 in
 * config.h) on the PS5 browser, which is launched automatically.
 *
 * To add an API endpoint: add a branch in handle_request() and reply with
 * server_send(). To add a module (for example SQLite access), add its .c/.h
 * files and list them in the Makefile.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <sys/syscall.h>

#include "config.h"
#include "instance.h"
#include "notify.h"
#include "server.h"
#include "shortcut.h"

/*
 * Embed web/index.html into the payload at build time (no external tools
 * needed). Defines: const uint8_t web_index_html[]; const size_t web_index_html_size;
 * The path is relative to the directory `make` runs in.
 */
#define INCASSET(name, file)                    \
    __asm__(".section .rodata\n"                \
            ".global " #name "\n"               \
            ".global " #name "_end\n"           \
            ".global " #name "_size\n"          \
            ".align 16\n"                       \
            #name ":\n"                         \
            ".incbin \"" file "\"\n"            \
            #name "_end:\n"                     \
            #name "_size:\n"                    \
            ".quad " #name "_end - " #name "\n" \
            ".previous\n");                     \
    extern const uint8_t name[];                \
    extern const size_t name##_size;

INCASSET(web_index_html, "web/index.html");

#ifdef APP_HAS_ICON
INCASSET(res_app_icon, "resources/app_icon.png");
#define SHORTCUT_ICON res_app_icon
#define SHORTCUT_ICON_SIZE res_app_icon_size
#else
#define SHORTCUT_ICON NULL
#define SHORTCUT_ICON_SIZE 0
#endif

/* The process-list name is a thread name: 19 characters at most. */
_Static_assert(sizeof(PAYLOAD_PROCESS_NAME) <= 20,
               "PAYLOAD_PROCESS_NAME must be at most 19 characters");

_Static_assert(sizeof(APP_SHORTCUT_TITLE_ID) == 10,
               "APP_SHORTCUT_TITLE_ID must be exactly 9 characters");

int sceUserServiceInitialize(void *arg);
int sceSystemServiceLaunchWebBrowser(const char *uri, void *arg);

static void send_json(int fd, int status, const char *body) {
    server_send(fd, status, "application/json; charset=utf-8", body,
                strlen(body), 0);
}

static void send_json_error(int fd, int status, const char *message) {
    char body[320];

    snprintf(body, sizeof body, "{\"error\":\"%s\"}", message);
    send_json(fd, status, body);
}

/* Replies and returns 0 unless the request is a POST carrying the CSRF header. */
static int require_post(int fd, const server_request_t *req) {
    if(strcmp(req->method, "POST") != 0) {
        server_send(fd, 405, "text/plain", "Method not allowed", 18, 0);
        return 0;
    }
    if(!req->has_custom_header) {
        send_json_error(fd, 403, "Missing " APP_CSRF_HEADER " header.");
        return 0;
    }
    return 1;
}

static void handle_info(int fd) {
    char ip[64];
    char body[640];

    /* Strings come from config.h; avoid " and \ in them. */
    server_local_ip(ip, sizeof ip);
    snprintf(body, sizeof body,
             "{\"ip\":\"%s\",\"port\":%d,\"version\":\"%s\","
             "\"name\":\"%s\",\"tagline\":\"%s\",\"footer\":\"%s\","
             "\"csrf\":\"%s\"}",
             ip, APP_PORT, PAYLOAD_VERSION, APP_NAME, APP_TAGLINE,
             APP_FOOTER_TEXT, APP_CSRF_HEADER);
    send_json(fd, 200, body);
}

static void handle_shortcut_status(int fd) {
    send_json(fd, 200, shortcut_is_installed() ? "{\"installed\":true}"
                                               : "{\"installed\":false}");
}

static void handle_shortcut_install(int fd) {
    char error[256] = {0};

    if(shortcut_install(APP_PORT, SHORTCUT_ICON, SHORTCUT_ICON_SIZE, error,
                        sizeof error) != 0) {
        send_json_error(fd, 500, error[0] ? error : "Failed to install shortcut.");
        return;
    }
    app_notify("%s\nShortcut added to Media tab!", APP_NAME);
    send_json(fd, 200, "{\"ok\":true,\"installed\":true}");
}

static void handle_shortcut_remove(int fd) {
    char error[256] = {0};

    if(shortcut_uninstall(error, sizeof error) != 0) {
        send_json_error(fd, 500, error[0] ? error : "Failed to remove shortcut.");
        return;
    }
    app_notify("%s\nShortcut removed from Media tab", APP_NAME);
    send_json(fd, 200, "{\"ok\":true,\"installed\":false}");
}

static void handle_request(int fd, const server_request_t *req, void *user) {
    const int is_get = strcmp(req->method, "GET") == 0;

    (void)user;

    if(strcmp(req->path, "/api/shortcut/install") == 0) {
        if(require_post(fd, req)) {
            handle_shortcut_install(fd);
        }
    } else if(strcmp(req->path, "/api/shortcut/remove") == 0) {
        if(require_post(fd, req)) {
            handle_shortcut_remove(fd);
        }
    } else if(!is_get) {
        server_send(fd, 405, "text/plain", "Method not allowed", 18, 0);
    } else if(strcmp(req->path, "/") == 0 ||
              strcmp(req->path, "/index.html") == 0) {
        server_send(fd, 200, "text/html; charset=utf-8",
                    (const char *)web_index_html, web_index_html_size, 0);
    } else if(strcmp(req->path, "/api/info") == 0) {
        handle_info(fd);
    } else if(strcmp(req->path, "/api/shortcut/status") == 0) {
        handle_shortcut_status(fd);
    } else {
        server_send(fd, 404, "text/plain", "Not found", 9, 0);
    }
}

/* Opens the UI on the console itself, unless disabled in config.h. */
static void launch_ps5_browser(void) {
#if APP_OPEN_IN_CONSOLE_BROWSER
    char url[64];

    snprintf(url, sizeof url, "http://127.0.0.1:%d", APP_PORT);
    (void)sceSystemServiceLaunchWebBrowser(url, NULL);
#endif
}

/* A second launch must not start another server: tell the user and open the
 * UI of the instance that is already serving. */
static void open_running_instance(void) {
    app_notify("%s is already running\nOpening browser...", APP_NAME);
    launch_ps5_browser();
}

int main(void) {
    int listen_fd;

#if APP_OPEN_IN_CONSOLE_BROWSER
    (void)sceUserServiceInitialize(NULL);
#endif

    if(instance_is_running(APP_PORT)) {
        open_running_instance();
        return 0;
    }

    /* Name shown in the running-process list (see config.h). */
    syscall(SYS_thr_set_name, -1, PAYLOAD_PROCESS_NAME);

    listen_fd = server_start(APP_PORT);
    if(listen_fd < 0) {
        open_running_instance();
        return 0;
    }

    instance_write_pid();
    app_notify("%s %s\nReady on port %d", APP_NAME, PAYLOAD_VERSION, APP_PORT);
    launch_ps5_browser();
    server_run(listen_fd, handle_request, NULL);
    return 0;
}
