#ifndef SERVICE_H
#define SERVICE_H

#include <copyfile.h>
#include <sys/xattr.h>

#define _PATH_LAUNCHCTL   "/bin/launchctl"
#define _NAME_YABAI_PLIST "com.asmvik.yabai"
#define _LEGACY_NAME_YABAI_PLIST "com.koekeishiya.yabai"
#define _PATH_YABAI_PLIST "%s/Library/LaunchAgents/"_NAME_YABAI_PLIST".plist"
#define _PATH_LEGACY_YABAI_PLIST "%s/Library/LaunchAgents/"_LEGACY_NAME_YABAI_PLIST".plist"
#define _PATH_YABAI_EXECUTABLE "%s/Library/Application Support/yabai/yabai"

#define _YABAI_PLIST \
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" \
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n" \
    "<plist version=\"1.0\">\n" \
    "<dict>\n" \
    "    <key>Label</key>\n" \
    "    <string>"_NAME_YABAI_PLIST"</string>\n" \
    "    <key>ProgramArguments</key>\n" \
    "    <array>\n" \
    "        <string>%s</string>\n" \
    "    </array>\n" \
    "    <key>EnvironmentVariables</key>\n" \
    "    <dict>\n" \
    "        <key>PATH</key>\n" \
    "        <string>%s</string>\n" \
    "    </dict>\n" \
    "    <key>RunAtLoad</key>\n" \
    "    <true/>\n" \
    "    <key>KeepAlive</key>\n" \
    "    <dict>\n" \
    "        <key>SuccessfulExit</key>\n" \
    " 	     <false/>\n" \
    " 	     <key>Crashed</key>\n" \
    " 	     <true/>\n" \
    "    </dict>\n" \
    "    <key>StandardOutPath</key>\n" \
    "    <string>/tmp/yabai_%s.out.log</string>\n" \
    "    <key>StandardErrorPath</key>\n" \
    "    <string>/tmp/yabai_%s.err.log</string>\n" \
    "    <key>ProcessType</key>\n" \
    "    <string>Interactive</string>\n" \
    "    <key>Nice</key>\n" \
    "    <integer>-20</integer>\n" \
    "    <key>ThrottleInterval</key>\n" \
    "    <integer>1</integer>\n" \
    "</dict>\n" \
    "</plist>"

//
// NOTE(asmvik): A launchd service has the following states:
//
//          1. Installed / Uninstalled
//          2. Active (Enable / Disable)
//          3. Bootstrapped (Load / Unload)
//          4. Running (Start / Stop)
//

static int safe_exec(char *const argv[], bool suppress_output)
{
    pid_t pid;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);

    if (suppress_output) {
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY|O_APPEND, 0);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY|O_APPEND, 0);
    }

    int status = posix_spawn(&pid, argv[0], &actions, NULL, argv, NULL);
    if (status) return 1;

    while ((waitpid(pid, &status, 0) == -1) && (errno == EINTR)) {
        usleep(1000);
    }

    if (WIFSIGNALED(status)) {
        return 1;
    } else if (WIFSTOPPED(status)) {
        return 1;
    } else {
        return WEXITSTATUS(status);
    }
}

static char *populate_home_path(const char *format)
{
    CFStringRef home_ref = (__bridge CFStringRef) NSHomeDirectoryForUser(NULL);
    char *home = home_ref ? cfstring_copy(home_ref) : NULL;

    if (!home) {
        error("yabai: unable to retrieve home directory! abort..\n");
    }

    int size = strlen(format)-2 + strlen(home) + 1;
    char *result = malloc(size);
    if (!result) {
        error("yabai: could not allocate memory for path! abort..\n");
    }

    memset(result, 0, size);
    snprintf(result, size, format, home);
    free(home);

    return result;
}

static char *populate_plist_path(void)
{
    return populate_home_path(_PATH_YABAI_PLIST);
}

static char *populate_executable_path(void)
{
    return populate_home_path(_PATH_YABAI_EXECUTABLE);
}

static void service_cleanup_legacy(void)
{
    CFStringRef home_ref = (__bridge CFStringRef) NSHomeDirectoryForUser(NULL);
    char *home = home_ref ? cfstring_copy(home_ref) : NULL;
    if (!home) return;

    int size = strlen(_PATH_LEGACY_YABAI_PLIST)-2 + strlen(home) + 1;
    char *legacy_plist_path = malloc(size);
    if (!legacy_plist_path) {
        return;
    }

    memset(legacy_plist_path, 0, size);
    snprintf(legacy_plist_path, size, _PATH_LEGACY_YABAI_PLIST, home);

    char legacy_target[MAXLEN];
    snprintf(legacy_target, sizeof(legacy_target), "gui/%d/%s", getuid(), _LEGACY_NAME_YABAI_PLIST);

    char domain_target[MAXLEN];
    snprintf(domain_target, sizeof(domain_target), "gui/%d", getuid());

    bool has_file = file_exists(legacy_plist_path);

    const char *const args_print[] = { _PATH_LAUNCHCTL, "print", legacy_target, NULL };
    bool is_bootstrapped = (safe_exec((char *const*)args_print, true) == 0);

    if (has_file || is_bootstrapped) {
        warn("yabai: detected legacy service '%s', removing and disabling..\n", _LEGACY_NAME_YABAI_PLIST);

        const char *const args_bootout[] = { _PATH_LAUNCHCTL, "bootout", domain_target, legacy_plist_path, NULL };
        safe_exec((char *const*)args_bootout, true);

        const char *const args_disable[] = { _PATH_LAUNCHCTL, "disable", legacy_target, NULL };
        safe_exec((char *const*)args_disable, true);

        if (has_file) {
            unlink(legacy_plist_path);
        }
    }

    free(legacy_plist_path);
}


static char *populate_plist(int *length, char *exe_path)
{
    char *user = getenv("USER");
    if (!user) {
        error("yabai: 'env USER' not set! abort..\n");
    }

    char *path_env = getenv("PATH");
    if (!path_env) {
        error("yabai: 'env PATH' not set! abort..\n");
    }

    int size = strlen(_YABAI_PLIST)-8 + strlen(exe_path) + strlen(path_env) + (2*strlen(user)) + 1;
    char *result = malloc(size);
    if (!result) {
        error("yabai: could not allocate memory for plist contents! abort..\n");
    }

    memset(result, 0, size);
    snprintf(result, size, _YABAI_PLIST, exe_path, path_env, user, user);
    *length = size-1;

    return result;
}

static inline void ensure_directory_exists(char *yabai_plist_path)
{
    //
    // NOTE(asmvik): Temporarily cut the path at each slash after the first,
    // and create every missing directory on the way to the file, like
    // mkdir -p. We know the filepath will contain a slash, as it is
    // controlled by us. Each slash is restored before moving on.
    //

    for (char *slash = strchr(yabai_plist_path + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
        *slash = '\0';

        if (!directory_exists(yabai_plist_path)) {
            mkdir(yabai_plist_path, 0755);
        }

        *slash = '/';
    }
}

static bool service_files_equal(const char *a, const char *b)
{
    struct stat sa, sb;
    if (stat(a, &sa) != 0 || stat(b, &sb) != 0 || sa.st_size != sb.st_size) return false;

    FILE *fa = fopen(a, "rb");
    FILE *fb = fopen(b, "rb");
    bool equal = fa && fb;

    char ba[65536], bb[65536];
    while (equal) {
        size_t na = fread(ba, 1, sizeof(ba), fa);
        size_t nb = fread(bb, 1, sizeof(bb), fb);
        if (na != nb || memcmp(ba, bb, na) != 0) equal = false;
        if (na == 0) break;
    }

    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return equal;
}

//
// NOTE: macOS keeps the Accessibility and Screen Recording grants of a plain executable by its path
// and its designated requirement. Homebrew puts every version under a new Cellar path, so the service
// runs a copy at a path that stays the same; a new build signed with the same Developer ID keeps the
// grants there. The copy is written next to it and renamed over it: a signed binary overwritten in
// place gets the process killed by the kernel at launch.
//
static char *service_sync_executable(void)
{
    char exe_path[4096];
    unsigned int exe_path_size = sizeof(exe_path);
    if (_NSGetExecutablePath(exe_path, &exe_path_size) < 0) {
        error("yabai: unable to retrieve path of executable! abort..\n");
    }

    char source[PATH_MAX];
    if (!realpath(exe_path, source)) {
        error("yabai: unable to resolve path of executable! abort..\n");
    }

    char *target = populate_executable_path();
    if (string_equals(source, target) || service_files_equal(source, target)) return target;

    char temp[PATH_MAX];
    snprintf(temp, sizeof(temp), "%s.new", target);
    ensure_directory_exists(target);

    // NOTE: the extended attributes carry the yabai icon that System Settings shows next to the grant.
    bool copied = copyfile(source, temp, NULL, COPYFILE_DATA | COPYFILE_XATTR) == 0;
    if (copied) removexattr(temp, "com.apple.quarantine", 0);

    if (!copied || chmod(temp, 0755) != 0 || rename(temp, target) != 0) {
        unlink(temp);
        warn("yabai: could not copy '%s' to '%s', the service runs it from where it is..\n", source, target);
        free(target);
        return string_copy(source);
    }

    return target;
}

static bool service_plist_runs(char *yabai_plist_path, char *exe_path)
{
    FILE *handle = fopen(yabai_plist_path, "r");
    if (!handle) return false;

    char contents[16384] = {0};
    fread(contents, 1, sizeof(contents) - 1, handle);
    fclose(handle);

    char needle[PATH_MAX + 32];
    snprintf(needle, sizeof(needle), "<string>%s</string>", exe_path);
    return strstr(contents, needle) != NULL;
}

//
// NOTE: launchd waits ThrottleInterval (10 seconds by default) between two launches of a job, so a second
// `yabai --restart-service` soon after the first left yabai down for ~10 seconds. Older service files lack
// the key and are rewritten.
//
static bool service_plist_current(char *yabai_plist_path, char *exe_path)
{
    if (!service_plist_runs(yabai_plist_path, exe_path)) return false;

    FILE *handle = fopen(yabai_plist_path, "r");
    if (!handle) return false;

    char contents[16384] = {0};
    fread(contents, 1, sizeof(contents) - 1, handle);
    fclose(handle);

    return strstr(contents, "<key>ThrottleInterval</key>") != NULL;
}

//
// NOTE: the first yabai on PATH other than the running one, when it is a different build. The service
// runs its own copy, which `brew upgrade` does not touch; `yabai --restart-service` picks the new one up.
//
static char *service_newer_executable_on_path(const char *self, const char *path_env)
{
    if (!path_env) return NULL;

    char *paths = string_copy((char *) path_env);
    char *result = NULL;

    for (char *dir = strtok(paths, ":"); dir; dir = strtok(NULL, ":")) {
        char candidate[PATH_MAX], resolved[PATH_MAX];
        snprintf(candidate, sizeof(candidate), "%s/yabai", dir);
        if (access(candidate, X_OK) != 0 || !realpath(candidate, resolved) || string_equals(resolved, (char *) self)) continue;

        if (!service_files_equal(resolved, self)) result = string_copy(resolved);
        break;
    }

    free(paths);
    return result;
}

static char *service_newer_executable(void)
{
    char exe_path[4096], self[PATH_MAX];
    unsigned int exe_path_size = sizeof(exe_path);
    if (_NSGetExecutablePath(exe_path, &exe_path_size) < 0 || !realpath(exe_path, self)) return NULL;

    char *copy = populate_executable_path();
    bool runs_copy = string_equals(self, copy);
    free(copy);

    return runs_copy ? service_newer_executable_on_path(self, getenv("PATH")) : NULL;
}

static int service_install_internal(char *yabai_plist_path, char *exe_path)
{
    int yabai_plist_length;
    char *yabai_plist = populate_plist(&yabai_plist_length, exe_path);
    ensure_directory_exists(yabai_plist_path);

    FILE *handle = fopen(yabai_plist_path, "w");
    if (!handle) return 1;

    size_t bytes = fwrite(yabai_plist, yabai_plist_length, 1, handle);
    int result = bytes == 1 ? 0 : 1;
    fclose(handle);

    return result;
}

static int service_install(void)
{
    service_cleanup_legacy();
    char *yabai_plist_path = populate_plist_path();

    if (file_exists(yabai_plist_path)) {
        error("yabai: service file '%s' is already installed! abort..\n", yabai_plist_path);
    }

    return service_install_internal(yabai_plist_path, service_sync_executable());
}

static int service_uninstall(void)
{
    char *yabai_plist_path = populate_plist_path();

    if (!file_exists(yabai_plist_path)) {
        error("yabai: service file '%s' is not installed! abort..\n", yabai_plist_path);
    }

    char *exe_path = populate_executable_path();
    unlink(exe_path);
    free(exe_path);

    return unlink(yabai_plist_path) == 0 ? 0 : 1;
}

//
// NOTE: launchd keeps the definition it was bootstrapped with, so a service file that now runs another
// executable is booted out and bootstrapped again. bootout can return before the job is gone, in which
// case bootstrap fails for a moment.
//
static int service_reload(char *yabai_plist_path)
{
    char domain_target[MAXLEN];
    snprintf(domain_target, sizeof(domain_target), "gui/%d", getuid());

    const char *const args[] = { _PATH_LAUNCHCTL, "bootout", domain_target, yabai_plist_path, NULL };
    safe_exec((char *const*)args, true);

    const char *const args2[] = { _PATH_LAUNCHCTL, "bootstrap", domain_target, yabai_plist_path, NULL };
    int result = 1;
    for (int attempt = 0; attempt < 20 && result != 0; ++attempt) {
        if (attempt) usleep(100000);
        result = safe_exec((char *const*)args2, attempt < 19);
    }

    return result;
}

static int service_start(void)
{
    service_cleanup_legacy();
    char *yabai_plist_path = populate_plist_path();
    char *exe_path = service_sync_executable();
    bool rewritten = false;

    if (!file_exists(yabai_plist_path)) {
        warn("yabai: service file '%s' is not installed! attempting installation..\n", yabai_plist_path);

        int result = service_install_internal(yabai_plist_path, exe_path);
        if (result) {
            error("yabai: service file '%s' could not be installed! abort..\n", yabai_plist_path);
        }
    } else if (!service_plist_current(yabai_plist_path, exe_path)) {
        warn("yabai: updating service file '%s' to run '%s'..\n", yabai_plist_path, exe_path);
        if (service_install_internal(yabai_plist_path, exe_path)) {
            error("yabai: service file '%s' could not be updated! abort..\n", yabai_plist_path);
        }
        rewritten = true;
    }

    char service_target[MAXLEN];
    snprintf(service_target, sizeof(service_target), "gui/%d/%s", getuid(), _NAME_YABAI_PLIST);

    char domain_target[MAXLEN];
    snprintf(domain_target, sizeof(domain_target), "gui/%d", getuid());

    //
    // NOTE(asmvik): Check if service is bootstrapped
    //

    const char *const args[] = { _PATH_LAUNCHCTL, "print", service_target, NULL };
    int is_bootstrapped = safe_exec((char *const*)args, true);

    if (is_bootstrapped != 0) {

        //
        // NOTE(asmvik): Service is not bootstrapped and could be disabled.
        // There is no way to query if the service is disabled, and we cannot
        // bootstrap a disabled service. Try to enable the service. This will be
        // a no-op if the service is already enabled.
        //

        const char *const args[] = { _PATH_LAUNCHCTL, "enable", service_target, NULL };
        safe_exec((char *const*)args, false);

        //
        // NOTE(asmvik): Bootstrap service into the target domain.
        // This will also start the program **iff* RunAtLoad is set to true.
        //

        const char *const args2[] = { _PATH_LAUNCHCTL, "bootstrap", domain_target, yabai_plist_path, NULL };
        return safe_exec((char *const*)args2, false);
    } else if (rewritten) {
        return service_reload(yabai_plist_path);
    } else {

        //
        // NOTE(asmvik): The service has already been bootstrapped.
        // Tell the bootstrapped service to launch immediately; it is an
        // error to bootstrap a service that has already been bootstrapped.
        //

        const char *const args[] = { _PATH_LAUNCHCTL, "kickstart", service_target, NULL };
        return safe_exec((char *const*)args, false);
    }
}

static int service_restart(void)
{
    service_cleanup_legacy();
    char *yabai_plist_path = populate_plist_path();
    if (!file_exists(yabai_plist_path)) {
        error("yabai: service file '%s' is not installed! abort..\n", yabai_plist_path);
    }

    char *exe_path = service_sync_executable();
    if (!service_plist_current(yabai_plist_path, exe_path)) {
        warn("yabai: updating service file '%s' to run '%s'..\n", yabai_plist_path, exe_path);
        if (service_install_internal(yabai_plist_path, exe_path)) {
            error("yabai: service file '%s' could not be updated! abort..\n", yabai_plist_path);
        }
        return service_reload(yabai_plist_path);
    }

    char service_target[MAXLEN];
    snprintf(service_target, sizeof(service_target), "gui/%d/%s", getuid(), _NAME_YABAI_PLIST);

    const char *const args[] = { _PATH_LAUNCHCTL, "kickstart", "-k", service_target, NULL };
    return safe_exec((char *const*)args, false);
}

static int service_stop(void)
{
    service_cleanup_legacy();
    char *yabai_plist_path = populate_plist_path();
    if (!file_exists(yabai_plist_path)) {
        error("yabai: service file '%s' is not installed! abort..\n", yabai_plist_path);
    }

    char service_target[MAXLEN];
    snprintf(service_target, sizeof(service_target), "gui/%d/%s", getuid(), _NAME_YABAI_PLIST);

    char domain_target[MAXLEN];
    snprintf(domain_target, sizeof(domain_target), "gui/%d", getuid());

    //
    // NOTE(asmvik): Check if service is bootstrapped
    //

    const char *const args[] = { _PATH_LAUNCHCTL, "print", service_target, NULL };
    int is_bootstrapped = safe_exec((char *const*)args, true);

    if (is_bootstrapped != 0) {

        //
        // NOTE(asmvik): Service is not bootstrapped, but the program
        // could still be running an instance that was started **while the service
        // was bootstrapped**, so we tell it to stop said service.
        //

        const char *const args[] = { _PATH_LAUNCHCTL, "kill", "SIGTERM", service_target, NULL };
        return safe_exec((char *const*)args, false);
    } else {

        //
        // NOTE(asmvik): Service is bootstrapped; we stop a potentially
        // running instance of the program and unload the service, making it
        // not trigger automatically in the future.
        //
        // This is NOT the same as disabling the service, which will prevent
        // it from being boostrapped in the future (without explicitly re-enabling
        // it first).
        //

        const char *const args[] = { _PATH_LAUNCHCTL, "bootout", domain_target, yabai_plist_path, NULL };
        safe_exec((char *const*)args, false);

        const char *const args2[] = { _PATH_LAUNCHCTL, "disable", service_target, NULL };
        return safe_exec((char *const*)args2, false);
    }
}

#endif
