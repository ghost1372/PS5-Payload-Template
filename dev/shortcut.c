#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>

#include "config.h"
#include "shortcut.h"

int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *arg);
int sceAppInstUtilAppUnInstall(const char *title_id);

#define APP_DIR "/user/app"
#define TILE_DIR APP_DIR "/" APP_SHORTCUT_TITLE_ID
#define TILE_SYS_DIR TILE_DIR "/sce_sys"
#define TILE_PARAM_JSON TILE_SYS_DIR "/param.json"
#define TILE_ICON_PNG TILE_SYS_DIR "/icon0.png"

/* Resolved by hash from libSceAppInstUtil: installs a single title directory. */
#define INSTALL_TITLE_DIR_NID "Wudg3Xe3heE"

typedef int (*install_title_dir_fn)(const char *title_id, const char *dir,
                                    void *arg);

static void set_error(char *err_buf, size_t err_size, const char *what,
                      int detail) {
    if(err_buf && err_size > 0) {
        snprintf(err_buf, err_size, "%s: 0x%08x", what, detail);
    }
}

static void raise_privileges(void) {
    pid_t pid = getpid();
    intptr_t rootvnode = kernel_get_root_vnode();

    if(rootvnode) {
        kernel_set_proc_rootdir(pid, rootvnode);
        kernel_set_proc_jaildir(pid, 0);
    }
    kernel_set_ucred_uid(pid, 0);
    kernel_set_ucred_ruid(pid, 0);
    kernel_set_ucred_svuid(pid, 0);
    kernel_set_ucred_rgid(pid, 0);
    kernel_set_ucred_svgid(pid, 0);
}

static int write_file(const char *path, const void *data, size_t size) {
    const uint8_t *bytes = data;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

    if(fd < 0) {
        return -1;
    }
    while(size > 0) {
        ssize_t n = write(fd, bytes, size);

        if(n < 0) {
            if(errno == EINTR) {
                continue;
            }
            close(fd);
            return -1;
        }
        bytes += n;
        size -= (size_t)n;
    }
    return close(fd);
}

static int register_tile(void) {
    install_title_dir_fn install_title_dir = NULL;
    uint32_t handle = 0;
    int err = sceAppInstUtilInitialize();

    if(err) {
        return err;
    }
    if(!kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle) && handle) {
        install_title_dir =
            (install_title_dir_fn)kernel_dynlib_resolve(-1, handle,
                                                        INSTALL_TITLE_DIR_NID);
    }
    if(install_title_dir) {
        err = install_title_dir(APP_SHORTCUT_TITLE_ID, APP_DIR "/", NULL);
    } else {
        err = sceAppInstUtilAppInstallAll(NULL);
    }
    sceAppInstUtilTerminate();
    return err;
}

int shortcut_is_installed(void) {
    struct stat st;

    raise_privileges();
    return stat(TILE_PARAM_JSON, &st) == 0 && S_ISREG(st.st_mode);
}

int shortcut_install(int port, const void *icon_data, size_t icon_size,
                     char *err_buf, size_t err_size) {
    char param_json[512];
    int length;
    int err;

    raise_privileges();

    mkdir(APP_DIR, 0755);
    mkdir(TILE_DIR, 0755);
    mkdir(TILE_SYS_DIR, 0755);

    /* applicationCategoryType 65536 puts the tile in the Media tab. */
    length = snprintf(param_json, sizeof param_json,
                      "{\n"
                      "    \"titleId\": \"" APP_SHORTCUT_TITLE_ID "\",\n"
                      "    \"applicationCategoryType\": 65536,\n"
                      "    \"deeplinkUri\": \"http://127.0.0.1:%d/\",\n"
                      "    \"localizedParameters\": {\n"
                      "        \"defaultLanguage\": \"en-US\",\n"
                      "        \"en-US\": {\n"
                      "            \"titleName\": \"" APP_NAME "\"\n"
                      "        }\n"
                      "    }\n"
                      "}\n",
                      port);
    if(length < 0 || (size_t)length >= sizeof param_json ||
       write_file(TILE_PARAM_JSON, param_json, (size_t)length) != 0) {
        set_error(err_buf, err_size, "Failed to write param.json", errno);
        return -1;
    }

    if(icon_data && icon_size > 0 &&
       write_file(TILE_ICON_PNG, icon_data, icon_size) != 0) {
        set_error(err_buf, err_size, "Failed to write icon0.png", errno);
        return -1;
    }

    err = register_tile();
    klog_printf("[%s] shortcut register returned 0x%08x\n", APP_NAME, err);
    if(err) {
        set_error(err_buf, err_size, "Registering shortcut failed", err);
        return -1;
    }
    return 0;
}

int shortcut_uninstall(char *err_buf, size_t err_size) {
    int err = sceAppInstUtilInitialize();

    raise_privileges();

    if(err) {
        set_error(err_buf, err_size, "sceAppInstUtilInitialize failed", err);
        return -1;
    }
    err = sceAppInstUtilAppUnInstall(APP_SHORTCUT_TITLE_ID);
    sceAppInstUtilTerminate();
    klog_printf("[%s] shortcut uninstall returned 0x%08x\n", APP_NAME, err);

    unlink(TILE_PARAM_JSON);
    unlink(TILE_ICON_PNG);
    rmdir(TILE_SYS_DIR);
    rmdir(TILE_DIR);

    if(err) {
        set_error(err_buf, err_size, "Removing shortcut failed", err);
        return -1;
    }
    return 0;
}
