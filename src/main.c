#include "app.h"
#include "app_launch.h"
#include "util/path.h"
#include "logging.h"

#ifndef _WIN32

#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>

#endif

#if defined(TARGET_WEBOS) && !defined(DEBUG)

#include <sys/resource.h>

#endif

static int settings_load(app_settings_t *settings);

#ifndef _WIN32

static void restart_self(const char *exe, char *arg0);

#endif

int main(int argc, char *argv[]) {
#ifdef TARGET_WEBOS
    if (getenv("EGL_PLATFORM") == NULL) {
        setenv("EGL_PLATFORM", "wayland", 0);
    }
    if (getenv("XDG_RUNTIME_DIR") == NULL) {
        setenv("XDG_RUNTIME_DIR", "/tmp/xdg", 0);
    }
#ifndef DEBUG
    // Don't generate core dumps in release builds
    struct rlimit rlim = {0, 0};
    setrlimit(RLIMIT_CORE, &rlim);
#endif
#endif
#ifndef _WIN32
    // Resolved now, because the file may be replaced by an update while the app is running
    char exe[PATH_MAX] = "";
    if (readlink("/proc/self/exe", exe, sizeof(exe) - 1) < 0) {
        exe[0] = '\0';
    }
#endif
    app_t app;
    int ret = app_init(&app, settings_load, argc, argv);
    if (ret != 0) {
        return ret;
    }

    app_launch_params_t *params = app_handle_launch(&app, argc, argv);

    app_ui_open(&app.ui, true, params);

    while (app.running) {
        app_run_loop(&app);
    }

    app_launch_param_free(params);

    app_deinit(&app);
#ifndef _WIN32
    if (app.restart) {
        restart_self(exe, argv[0]);
    }
#endif
    return ret;
}

#ifndef _WIN32

/**
 * Replace this process with a new instance of the app. The process ID stays the same, so the system still sees the same
 * running app. Launch parameters are left out: they may open a game, which is not wanted again.
 * Only returns on failure, and then the app just quits.
 */
static void restart_self(const char *exe, char *arg0) {
    // Libraries may leave files and sockets open, and the new instance must not inherit them
    long max_fd = sysconf(_SC_OPEN_MAX);
    if (max_fd < 0 || max_fd > 4096) {
        max_fd = 4096;
    }
    for (int fd = STDERR_FILENO + 1; fd < max_fd; fd++) {
        int flags = fcntl(fd, F_GETFD);
        if (flags >= 0) {
            fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
        }
    }
    char *args[] = {arg0, NULL};
    if (exe[0] != '\0') {
        execv(exe, args);
    }
    execvp(arg0, args);
    perror("Failed to restart");
}

#endif


static int settings_load(app_settings_t *settings) {
    bool persistent = true;
    settings_initialize(settings, path_pref(&persistent));
    settings->conf_persistent = persistent;
    if (!settings_read(settings)) {
        commons_log_warn("Settings", "Failed to read settings %s", settings->ini_path);
    }
    return 0;
}