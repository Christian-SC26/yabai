#include "sa.h"

extern int csr_get_active_config(uint32_t *config);
#define CSR_ALLOW_UNRESTRICTED_FS 0x02
#define CSR_ALLOW_TASK_FOR_PID    0x04

extern char g_sa_socket_file[MAXLEN];

static char osax_base_dir[MAXLEN];
static char osax_contents_dir[MAXLEN];
static char osax_contents_macos_dir[MAXLEN];
static char osax_contents_res_dir[MAXLEN];
static char osax_info_plist[MAXLEN];
static char osax_payload_dir[MAXLEN];
static char osax_payload_contents_dir[MAXLEN];
static char osax_payload_contents_macos_dir[MAXLEN];
static char osax_payload_plist[MAXLEN];
static char osax_bin_payload[MAXLEN];
static char osax_bin_loader[MAXLEN];
static char osax_bin_rfs[MAXLEN];

#ifdef TESTS
static struct
{
    uint32_t a_wid;
    int order;
    uint32_t b_wid;
    int count;
} g_test_scripting_addition_order_window;
#endif

static char sa_plist[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "<key>CFBundleDevelopmentRegion</key>\n"
    "<string>en</string>\n"
    "<key>CFBundleExecutable</key>\n"
    "<string>loader</string>\n"
    "<key>CFBundleIdentifier</key>\n"
    "<string>com.asmvik.yabai-osax</string>\n"
    "<key>CFBundleInfoDictionaryVersion</key>\n"
    "<string>6.0</string>\n"
    "<key>CFBundleName</key>\n"
    "<string>yabai</string>\n"
    "<key>CFBundlePackageType</key>\n"
    "<string>osax</string>\n"
    "<key>CFBundleShortVersionString</key>\n"
    "<string>"OSAX_VERSION"</string>\n"
    "<key>CFBundleVersion</key>\n"
    "<string>"OSAX_VERSION"</string>\n"
    "<key>NSHumanReadableCopyright</key>\n"
    "<string>Copyright © 2019 Åsmund Vikane. All rights reserved.</string>\n"
    "<key>OSAXHandlers</key>\n"
    "<dict>\n"
    "</dict>\n"
    "</dict>\n"
    "</plist>";

static char sa_bundle_plist[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "<key>CFBundleDevelopmentRegion</key>\n"
    "<string>en</string>\n"
    "<key>CFBundleExecutable</key>\n"
    "<string>payload</string>\n"
    "<key>CFBundleIdentifier</key>\n"
    "<string>com.asmvik.yabai-sa</string>\n"
    "<key>CFBundleInfoDictionaryVersion</key>\n"
    "<string>6.0</string>\n"
    "<key>CFBundleName</key>\n"
    "<string>payload</string>\n"
    "<key>CFBundlePackageType</key>\n"
    "<string>BNDL</string>\n"
    "<key>CFBundleShortVersionString</key>\n"
    "<string>"OSAX_VERSION"</string>\n"
    "<key>CFBundleVersion</key>\n"
    "<string>"OSAX_VERSION"</string>\n"
    "<key>NSHumanReadableCopyright</key>\n"
    "<string>Copyright © 2019 Åsmund Vikane. All rights reserved.</string>\n"
    "<key>NSPrincipalClass</key>\n"
    "<string></string>\n"
    "</dict>\n"
    "</plist>";

static void scripting_addition_set_path(void)
{
    snprintf(osax_base_dir, sizeof(osax_base_dir), "%s", "/Library/ScriptingAdditions/yabai.osax");

    snprintf(osax_contents_dir, sizeof(osax_contents_dir), "%s/%s", osax_base_dir, "Contents");
    snprintf(osax_contents_macos_dir, sizeof(osax_contents_macos_dir), "%s/%s", osax_contents_dir, "MacOS");
    snprintf(osax_contents_res_dir, sizeof(osax_contents_res_dir), "%s/%s", osax_contents_dir, "Resources");
    snprintf(osax_info_plist, sizeof(osax_info_plist), "%s/%s", osax_contents_dir, "Info.plist");

    snprintf(osax_payload_dir, sizeof(osax_payload_dir), "%s/%s", osax_contents_res_dir, "payload.bundle");
    snprintf(osax_payload_contents_dir, sizeof(osax_payload_contents_dir), "%s/%s", osax_payload_dir, "Contents");
    snprintf(osax_payload_contents_macos_dir, sizeof(osax_payload_contents_macos_dir), "%s/%s", osax_payload_contents_dir, "MacOS");
    snprintf(osax_payload_plist, sizeof(osax_payload_plist), "%s/%s", osax_payload_contents_dir, "Info.plist");

    snprintf(osax_bin_loader, sizeof(osax_bin_loader), "%s/%s", osax_contents_macos_dir, "loader");
    snprintf(osax_bin_payload, sizeof(osax_bin_payload), "%s/%s", osax_payload_contents_macos_dir, "payload");
    snprintf(osax_bin_rfs, sizeof(osax_bin_rfs), "%s/%s", osax_contents_res_dir, "rfs.dylib");
}

static bool scripting_addition_create_directory(void)
{
    if (mkdir(osax_base_dir, 0755))                   goto err;
    if (mkdir(osax_contents_dir, 0755))               goto err;
    if (mkdir(osax_contents_macos_dir, 0755))         goto err;
    if (mkdir(osax_contents_res_dir, 0755))           goto err;
    if (mkdir(osax_payload_dir, 0755))                goto err;
    if (mkdir(osax_payload_contents_dir, 0755))       goto err;
    if (mkdir(osax_payload_contents_macos_dir, 0755)) goto err;
    return true;
err:
    return false;
}

static bool scripting_addition_write_file(char *buffer, unsigned int size, char *file, char *file_mode)
{
    FILE *handle = fopen(file, file_mode);
    if (!handle) return false;

    size_t bytes = fwrite(buffer, size, 1, handle);
    bool result = bytes == 1;
    fclose(handle);

    return result;
}

//
// NOTE: this runs as root, but with the PATH of the user that ran sudo. Programs are therefore named by their full path, are
// not started through a shell, and get an empty environment.
//
static int scripting_addition_spawn_and_wait(char *const argv[], bool show_errors)
{
    pid_t child = 0;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY | O_APPEND, 0);
    if (!show_errors) posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY | O_APPEND, 0);

    char *const envp[] = { NULL };
    int spawn_err = posix_spawn(&child, argv[0], &actions, NULL, argv, envp);
    posix_spawn_file_actions_destroy(&actions);
    if (spawn_err != 0) return 1;

    int status = 0;
    while (waitpid(child, &status, 0) == -1) {
        if (errno != EINTR) return 1;
    }

    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : 1;
}

static void scripting_addition_prepare_binary(char *file, bool is_executable)
{
    if (is_executable && chmod(file, 0755) != 0) warn("yabai: could not make '%s' executable!\n", file);

    char *const argv[] = { "/usr/bin/codesign", "-f", "-s", "-", file, NULL };
    if (scripting_addition_spawn_and_wait(argv, false) != 0) warn("yabai: could not sign '%s'!\n", file);
}

static void scripting_addition_prepare_binaries(void)
{
    scripting_addition_prepare_binary(osax_bin_loader, true);
    scripting_addition_prepare_binary(osax_bin_payload, true);
    scripting_addition_prepare_binary(osax_bin_rfs, false);
}

static void scripting_addition_restart_dock(void)
{
    NSArray *dock = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.dock"];
    [dock makeObjectsPerformSelector:@selector(terminate)];
}

static bool scripting_addition_set_socket_path(void)
{
    const char *sudo_uid = getenv("SUDO_UID");

    uid_t uid = getuid();
    assert(uid == 0);

    if (sudo_uid == NULL)                  return false;
    if (sscanf(sudo_uid, "%u", &uid) != 1) return false;

    struct passwd *pw = getpwuid(uid);
    if (!pw) return false;

    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), SA_SOCKET_PATH_FMT, pw->pw_name);
    return true;
}

static bool scripting_addition_is_installed(void)
{
    if (osax_base_dir[0] == 0) scripting_addition_set_path();

    DIR *dir = opendir(osax_base_dir);
    if (!dir) return false;

    closedir(dir);
    return true;
}

static int scripting_addition_check(void)
{
    bool result = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    if (scripting_addition_is_installed()) {
        NSString *payload_path = [NSString stringWithUTF8String:osax_payload_dir];
        NSBundle *payload_bundle = [NSBundle bundleWithPath:payload_path];
        NSString *ns_version = [payload_bundle objectForInfoDictionaryKey:@"CFBundleVersion"];

        bool status = string_equals([ns_version UTF8String], OSAX_VERSION);
        result = status ? 0 : 1;
    } else {
        result = 1;
    }

    [pool drain];
    return result;
}

static bool scripting_addition_remove(void)
{
    char *const argv[] = { "/bin/rm", "-rf", osax_base_dir, NULL };
    return scripting_addition_spawn_and_wait(argv, false) == 0;
}

static int scripting_addition_install(void)
{
    umask(S_IWGRP | S_IWOTH);

    if ((scripting_addition_is_installed()) && (!scripting_addition_remove())) {
        return 1;
    }

    if (!scripting_addition_create_directory()) {
        goto cleanup;
    }

    if (!scripting_addition_write_file(sa_plist, strlen(sa_plist), osax_info_plist, "w")) {
        goto cleanup;
    }

    if (!scripting_addition_write_file(sa_bundle_plist, strlen(sa_bundle_plist), osax_payload_plist, "w")) {
        goto cleanup;
    }

    if (!scripting_addition_write_file((char *) __src_osax_loader, __src_osax_loader_len, osax_bin_loader, "wb")) {
        goto cleanup;
    }

    if (!scripting_addition_write_file((char *) __src_osax_payload, __src_osax_payload_len, osax_bin_payload, "wb")) {
        goto cleanup;
    }

    if (!scripting_addition_write_file((char *) __src_osax_rfs_payload, __src_osax_rfs_payload_len, osax_bin_rfs, "wb")) {
        goto cleanup;
    }

    scripting_addition_prepare_binaries();
    scripting_addition_restart_dock();
    return 0;

cleanup:
    scripting_addition_remove();
    return 2;
}

//
// NOTE: The handshake reply is the payload's version, a NUL and its attribute
// bits. Whatever listens on the payload socket writes it and `--load-sa` reads
// it as root, so we read it only within the bytes that arrived, and give up on
// a listener whose whole reply has not come in a few seconds, however it
// trickles in; a payload that has just loaded answers once it has looked up
// Dock's internals.
//

#define SA_HANDSHAKE_TIMEOUT_NS 5000000000ULL

static bool scripting_addition_parse_handshake(const char *reply, size_t length, char *version, size_t version_size, uint32_t *attrib)
{
    const char *zero = memchr(reply, '\0', length);
    if (!zero) return false;

    size_t version_length = zero - reply;
    if (version_length >= version_size) return false;
    if (length - version_length - 1 < sizeof(uint32_t)) return false;

    memcpy(version, reply, version_length + 1);
    memcpy(attrib, zero + 1, sizeof(uint32_t));
    return true;
}

static bool scripting_addition_request_handshake(char *version, size_t version_size, uint32_t *attrib, uint64_t timeout_ns)
{
    int sockfd;
    bool result = false;
    char rsp[BUFSIZ];
    char bytes[] = { 0x01, 0x00, SA_OPCODE_HANDSHAKE };
    uint64_t deadline = read_os_timer() + timeout_ns;

    if (socket_open(&sockfd)) {
        // The payload closes the connection after its reply. Each read waits
        // only for the time left; a zero timeout would wait forever.
        if (socket_connect(sockfd, g_sa_socket_file) && send(sockfd, bytes, sizeof(bytes), MSG_NOSIGNAL) == sizeof(bytes)) {
            size_t length = 0;
            for (;;) {
                uint64_t now = read_os_timer();
                if (now >= deadline) {
                    length = 0;
                    break;
                }

                uint64_t left = deadline - now;
                struct timeval timeout = { .tv_sec = left / 1000000000ULL, .tv_usec = (left % 1000000000ULL) / 1000 };
                if (!timeout.tv_sec && !timeout.tv_usec) timeout.tv_usec = 1;
                setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

                ssize_t count = recv(sockfd, rsp + length, sizeof(rsp) - length, 0);
                if (count > 0) {
                    length += count;
                    if (length < sizeof(rsp)) continue;
                } else if (count == -1 && errno == EINTR) {
                    continue;
                } else if (count == -1) {
                    length = 0;
                }
                break;
            }

            result = scripting_addition_parse_handshake(rsp, length, version, version_size, attrib);
        }

        socket_close(sockfd);
    }

    return result;
}

static uint32_t scripting_addition_expected_attrib_for_version(NSOperatingSystemVersion os_version)
{
    if (os_version.majorVersion > 27 || (os_version.majorVersion == 27 && os_version.minorVersion >= 2)) {
        return OSAX_ATTRIB_REDUCED;
    }

    return OSAX_ATTRIB_ALL;
}

static uint32_t scripting_addition_expected_attrib(void)
{
    NSOperatingSystemVersion os_version = [[NSProcessInfo processInfo] operatingSystemVersion];
    return scripting_addition_expected_attrib_for_version(os_version);
}

static int scripting_addition_perform_validation(void)
{
    uint32_t attrib = 0;
    char version[SA_SOCKET_BUFF_LEN] = {0};
    bool is_latest_version_installed = scripting_addition_check() == 0;

    if (!scripting_addition_request_handshake(version, sizeof(version), &attrib, SA_HANDSHAKE_TIMEOUT_NS)) {
        notify("scripting-addition", "connection failed!");
        return 1;
    }

    if (string_equals(version, OSAX_VERSION)) {
        uint32_t expected_attrib = scripting_addition_expected_attrib();
        if ((attrib & expected_attrib) == expected_attrib) {
            notify("scripting-addition", "payload v%s", version);
            return 0;
        }

        notify("scripting-addition", "payload (0x%X) doesn't support this macOS version!", attrib);
        return 1;
    }

    if (!is_latest_version_installed) {
        notify("scripting-addition", "payload is outdated, updating..");
        return scripting_addition_install();
    }

    notify("scripting-addition", "payload is outdated, restarting Dock.app..");
    scripting_addition_restart_dock();
    return 0;
}

static bool scripting_addition_is_sip_friendly(void)
{
    uint32_t config = 0;
    csr_get_active_config(&config);

    if (!(config & CSR_ALLOW_UNRESTRICTED_FS)) {
        return false;
    }

    if (!(config & CSR_ALLOW_TASK_FOR_PID)) {
        return false;
    }

    return true;
}

#ifdef __arm64__
static bool scripting_addition_is_arm64e_enabled(void)
{
    char bootargs[2048];
    size_t len = sizeof(bootargs) - 1;

    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) == 0) {
        if (strnstr(bootargs, "-arm64e_preview_abi", len)) {
            return true;
        }
    }

    return false;
}
#endif

static bool mach_loader_inject_payload(void)
{
    FILE *handle = popen("/Library/ScriptingAdditions/yabai.osax/Contents/MacOS/loader", "r");
    if (!handle) return false;

    int result = pclose(handle);
    if (WIFEXITED(result)) {
        return WEXITSTATUS(result) == 0;
    } else if (WIFSIGNALED(result)) {
        return false;
    } else if (WIFSTOPPED(result)) {
        return false;
    }

    return false;
}

static bool scripting_addition_parse_uid(const char *str, uid_t *out_uid)
{
    if (!str || !*str) return false;
    for (const char *p = str; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
    }

    errno = 0;
    char *end = NULL;
    unsigned long value = strtoul(str, &end, 10);
    if (errno == ERANGE || !end || *end != '\0' || value > UINT_MAX) return false;

    *out_uid = (uid_t) value;
    return true;
}

static bool scripting_addition_proc_owned_by_uid(const struct proc_bsdshortinfo *info, uid_t uid)
{
    return info && info->pbsi_uid == uid && info->pbsi_ruid == uid && info->pbsi_svuid == uid;
}

//
// NOTE: loads the real fullscreen payload into an app, run as `sudo yabai --load-rfs <pid>` by the
// daemon. Only into a process of the user that ran sudo, and only from the installed osax.
//
int scripting_addition_load_rfs(pid_t pid)
{
    if (!is_root()) {
        warn("yabai: real-fullscreen must be loaded as root!\n");
        return 1;
    }

    if (!scripting_addition_is_sip_friendly()) {
        warn("yabai: System Integrity Protection: Filesystem Protections and Debugging Restrictions must be disabled!\n");
        return 1;
    }

    if (scripting_addition_check() != 0) {
        warn("yabai: the scripting-addition is missing or outdated, run 'sudo yabai --load-sa' first!\n");
        return 1;
    }

    uid_t sudo_uid = 0;
    struct proc_bsdshortinfo info;
    if (pid <= 1 ||
        !scripting_addition_parse_uid(getenv("SUDO_UID"), &sudo_uid) ||
        proc_pidinfo(pid, PROC_PIDT_SHORTBSDINFO, 0, &info, sizeof(info)) != sizeof(info) ||
        !scripting_addition_proc_owned_by_uid(&info, sudo_uid)) {
        warn("yabai: real-fullscreen can only be loaded into a process of the user that ran sudo!\n");
        return 1;
    }

    char pid_str[32], uid_str[32];
    snprintf(pid_str, sizeof(pid_str), "%d", pid);
    snprintf(uid_str, sizeof(uid_str), "%u", sudo_uid);
    char *const argv[] = { osax_bin_loader, pid_str, osax_bin_rfs, uid_str, NULL };

    if (scripting_addition_spawn_and_wait(argv, true) != 0) {
        warn("yabai: could not load real-fullscreen into pid %d!\n", pid);
        return 1;
    }

    return 0;
}

int scripting_addition_uninstall(void)
{
    if (!scripting_addition_is_sip_friendly()) {
        warn("yabai: System Integrity Protection: Filesystem Protections and Debugging Restrictions must be disabled!\n");
        notify("scripting-addition", "System Integrity Protection: Filesystem Protections and Debugging Restrictions must be disabled!");
        return 1;
    }

    if (!is_root()) {
        warn("yabai: scripting-addition must be uninstalled as root!\n");
        notify("scripting-addition", "must be uninstalled as root!");
        return 1;
    }

    if (!scripting_addition_is_installed()) return  0;
    if (!scripting_addition_remove())       return -1;
    return 0;
}

int scripting_addition_load(void)
{
    int result = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    if (!is_root()) {
        warn("yabai: scripting-addition must be loaded as root!\n");
        notify("scripting-addition", "must be loaded as root!");
        result = 1;
        goto out;
    }

    if (!scripting_addition_is_sip_friendly()) {
        warn("yabai: System Integrity Protection: Filesystem Protections and Debugging Restrictions must be disabled!\n");
        notify("scripting-addition", "System Integrity Protection: Filesystem Protections and Debugging Restrictions must be disabled!");
        result = 1;
        goto out;
    }

    if (scripting_addition_check() != 0) {
        result = scripting_addition_install();
        goto out;
    }

#ifdef __arm64__
    if (!scripting_addition_is_arm64e_enabled()) {
        warn("yabai: missing required nvram boot-arg '-arm64e_preview_abi'!\n");
        notify("scripting-addition", "missing required nvram boot-arg '-arm64e_preview_abi'!");
        result = 1;
        goto out;
    }
#endif

    if (!mach_loader_inject_payload()) {
        warn("yabai: scripting-addition failed to inject payload into Dock.app!\n");
        notify("scripting-addition", "failed to inject payload into Dock.app!");
        result = 1;
        goto out;
    }

    if (scripting_addition_set_socket_path()) {
        result = scripting_addition_perform_validation();
    }

out:
    [pool drain];
    return result;
}

int scripting_addition_status(void)
{
    char *user = getenv("USER");
    if (!user) {
        fprintf(stdout, "scripting-addition: could not determine current user!\n");
        return 1;
    }

    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), SA_SOCKET_PATH_FMT, user);

    uint32_t attrib = 0;
    char version[SA_SOCKET_BUFF_LEN] = {0};

    if (!scripting_addition_request_handshake(version, sizeof(version), &attrib, SA_HANDSHAKE_TIMEOUT_NS)) {
        fprintf(stdout, "scripting-addition: not loaded (no response on %s)\n", g_sa_socket_file);
        return 1;
    }

    if (!string_equals(version, OSAX_VERSION)) {
        fprintf(stdout, "scripting-addition: outdated payload v%s (expected v%s); run 'sudo yabai --load-sa'\n", version, OSAX_VERSION);
        return 1;
    }

    uint32_t expected_attrib = scripting_addition_expected_attrib();
    if ((attrib & expected_attrib) != expected_attrib) {
        fprintf(stdout, "scripting-addition: payload v%s is missing support for this macOS version (attrib 0x%X)\n", version, attrib);
        return 1;
    }

    fprintf(stdout, "scripting-addition: loaded and healthy (payload v%s)\n", version);
    return 0;
}

#define sa_payload_init() char bytes[SA_SOCKET_BUFF_LEN]; int16_t length = 1+sizeof(length)
#define pack(v) memcpy(bytes+length, &v, sizeof(v)); length += sizeof(v)
#define sa_payload_send(op) *(int16_t*)bytes = length-sizeof(length), bytes[sizeof(length)] = op, scripting_addition_send_bytes(bytes, length)

//
// NOTE: a payload fits in one SA_SOCKET_BUFF_LEN buffer, after the length and the
// opcode. A list too long for that is sent in several messages of at most the
// given number of entries; the Dock handles each entry on its own.
//
#define SA_PAYLOAD_SPACE(fixed) (SA_SOCKET_BUFF_LEN - (int)(sizeof(int16_t) + 1) - (int)(fixed))
#define SA_SWAP_PROXY_MAX_COUNT SA_PAYLOAD_SPACE(sizeof(int)) / (int)(2 * sizeof(uint32_t))
#define SA_LIST_MOVE_MAX_COUNT SA_PAYLOAD_SPACE(sizeof(int)) / (int)(sizeof(uint32_t) + 2 * sizeof(int))
#define SA_LIST_ARRANGE_MAX_COUNT SA_PAYLOAD_SPACE(2 * sizeof(int)) / (int)(sizeof(uint32_t) + 2 * sizeof(int))
#define SA_ORDER_IN_MAX_COUNT SA_PAYLOAD_SPACE(sizeof(int)) / (int)sizeof(uint32_t)
#define SA_LIST_TO_SPACE_MAX_COUNT SA_PAYLOAD_SPACE(sizeof(uint64_t) + sizeof(int)) / (int)sizeof(uint32_t)

static bool scripting_addition_send_bytes(char *bytes, int length)
{
    int sockfd;
    char dummy;
    bool result = false;

    if (socket_open(&sockfd)) {
        if (socket_connect(sockfd, g_sa_socket_file)) {
            if (send(sockfd, bytes, length, 0) != -1) {
                recv(sockfd, &dummy, 1, 0);
                result = true;
            }
        }

        socket_close(sockfd);
    }

    return result;
}

bool scripting_addition_focus_space(uint64_t sid, float duration, int type)
{
    sa_payload_init();
    pack(sid);
    pack(duration);
    pack(type);
    return sa_payload_send(SA_OPCODE_SPACE_FOCUS);
}

bool scripting_addition_create_space(uint64_t sid)
{
    sa_payload_init();
    pack(sid);
    return sa_payload_send(SA_OPCODE_SPACE_CREATE);
}

bool scripting_addition_destroy_space(uint64_t sid)
{
    sa_payload_init();
    pack(sid);
    return sa_payload_send(SA_OPCODE_SPACE_DESTROY);
}

//
// NOTE: The payload ignores a space move when it has no way to move spaces on this macOS version,
// but the socket write itself still succeeds. Ask for the supported attributes first, so that we can report failure.
//

static bool scripting_addition_can_move_space(void)
{
    uint32_t attrib = 0;
    char version[SA_SOCKET_BUFF_LEN] = {0};
    if (!scripting_addition_request_handshake(version, sizeof(version), &attrib, SA_HANDSHAKE_TIMEOUT_NS)) return false;

    return attrib & OSAX_ATTRIB_MOV_SPACE;
}

bool scripting_addition_move_space_to_display(uint64_t src_sid, uint64_t dst_sid, uint64_t src_prev_sid, bool focus)
{
    if (!scripting_addition_can_move_space()) return false;

    sa_payload_init();
    pack(src_sid);
    pack(dst_sid);
    pack(src_prev_sid);
    pack(focus);
    return sa_payload_send(SA_OPCODE_SPACE_MOVE);
}

bool scripting_addition_move_space_after_space(uint64_t src_sid, uint64_t dst_sid, bool focus)
{
    if (!scripting_addition_can_move_space()) return false;

    uint64_t dummy_sid = 0;
    sa_payload_init();
    pack(src_sid);
    pack(dst_sid);
    pack(dummy_sid);
    pack(focus);
    return sa_payload_send(SA_OPCODE_SPACE_MOVE);
}

bool scripting_addition_move_window(uint32_t wid, int x, int y)
{
    sa_payload_init();
    pack(wid);
    pack(x);
    pack(y);
    return sa_payload_send(SA_OPCODE_WINDOW_MOVE);
}

bool scripting_addition_move_window_list(struct window_slide *window_list, int window_count)
{
    bool result = true;
    int start = 0;

    do {
        int count = min(window_count - start, SA_LIST_MOVE_MAX_COUNT);
        sa_payload_init();
        pack(count);
        for (int i = start; i < start + count; ++i) {
            int x = (int) roundf(window_list[i].x);
            int y = (int) roundf(window_list[i].y);
            pack(window_list[i].wid);
            pack(x);
            pack(y);
        }
        result &= (sa_payload_send(SA_OPCODE_WINDOW_LIST_MOVE));
        start += count;
    } while (start < window_count);

    return result;
}

//
// NOTE: a payload ignores a message it does not know, and sending that still succeeds. One from before an update keeps
// running in the Dock until --load-sa runs, so ask for its version before relying on a message that was added later.
//
static bool scripting_addition_is_payload_outdated(void)
{
    static bool is_reported;

    uint32_t attrib = 0;
    char version[SA_SOCKET_BUFF_LEN] = {0};
    if (!scripting_addition_request_handshake(version, sizeof(version), &attrib, SA_HANDSHAKE_TIMEOUT_NS)) return false;

    bool result = !string_equals(version, OSAX_VERSION);
    if (result && !is_reported) {
        notify("scripting-addition", "payload v%s is outdated (expected v%s), run 'sudo yabai --load-sa'", version, OSAX_VERSION);
    }

    is_reported = result;
    return result;
}

//
// NOTE: orders windows and moves them. All of the order changes at once, but it can be seen a few milliseconds after the
// moves (WINDOW_HELD_MS).
//
bool scripting_addition_arrange_window_list(struct window_order *order_list, int order_count, struct window_slide *window_list, int window_count)
{
    if (!order_count) return !window_count || scripting_addition_move_window_list(window_list, window_count);

    if (order_count + window_count > SA_LIST_ARRANGE_MAX_COUNT || scripting_addition_is_payload_outdated()) {
        for (int i = 0; i < order_count; ++i) {
            if (!scripting_addition_order_window(order_list[i].wid, order_list[i].order, order_list[i].other_wid)) return false;
        }
        return !window_count || scripting_addition_move_window_list(window_list, window_count);
    }

    sa_payload_init();
    pack(order_count);
    for (int i = 0; i < order_count; ++i) {
        pack(order_list[i].wid);
        pack(order_list[i].order);
        pack(order_list[i].other_wid);
    }

    pack(window_count);
    for (int i = 0; i < window_count; ++i) {
        int x = (int) roundf(window_list[i].x);
        int y = (int) roundf(window_list[i].y);
        pack(window_list[i].wid);
        pack(x);
        pack(y);
    }

    return sa_payload_send(SA_OPCODE_WINDOW_LIST_ARRANGE);
}

bool scripting_addition_set_opacity(uint32_t wid, float opacity, float duration)
{
    sa_payload_init();
    pack(wid);
    pack(opacity);
    pack(duration);
    return sa_payload_send(duration > 0.0f ? SA_OPCODE_WINDOW_OPACITY_FADE : SA_OPCODE_WINDOW_OPACITY);
}

bool scripting_addition_set_layer(uint32_t wid, int layer)
{
    sa_payload_init();
    pack(wid);
    pack(layer);
    return sa_payload_send(SA_OPCODE_WINDOW_LAYER);
}

bool scripting_addition_set_sticky(uint32_t wid, bool sticky)
{
    sa_payload_init();
    pack(wid);
    pack(sticky);
    return sa_payload_send(SA_OPCODE_WINDOW_STICKY);
}

bool scripting_addition_set_shadow(uint32_t wid, bool shadow)
{
    sa_payload_init();
    pack(wid);
    pack(shadow);
    return sa_payload_send(SA_OPCODE_WINDOW_SHADOW);
}

bool scripting_addition_focus_window(uint32_t wid)
{
    sa_payload_init();
    pack(wid);
    return sa_payload_send(SA_OPCODE_WINDOW_FOCUS);
}

bool scripting_addition_scale_window(uint32_t wid, float x, float y, float w, float h)
{
    sa_payload_init();
    pack(wid);
    pack(x);
    pack(y);
    pack(w);
    pack(h);
    return sa_payload_send(SA_OPCODE_WINDOW_SCALE);
}

bool scripting_addition_swap_window_proxy_in(struct window_animation *animation_list, int animation_count)
{
    uint32_t dummy_wid = 0;
    bool result = true;
    int start = 0;

    do {
        int count = min(animation_count - start, SA_SWAP_PROXY_MAX_COUNT);
        sa_payload_init();
        pack(count);
        for (int i = start; i < start + count; ++i) {
            if (__atomic_load_n(&animation_list[i].skip, __ATOMIC_RELAXED)) {
                pack(dummy_wid);
            } else {
                pack(animation_list[i].wid);
                pack(animation_list[i].proxy.id);
            }
        }
        result &= (sa_payload_send(SA_OPCODE_WINDOW_SWAP_PROXY_IN));
        start += count;
    } while (start < animation_count);

    return result;
}

bool scripting_addition_swap_window_proxy_out(struct window_animation *animation_list, int animation_count)
{
    uint32_t dummy_wid = 0;
    bool result = true;
    int start = 0;

    do {
        int count = min(animation_count - start, SA_SWAP_PROXY_MAX_COUNT);
        sa_payload_init();
        pack(count);
        for (int i = start; i < start + count; ++i) {
            if (__atomic_load_n(&animation_list[i].skip, __ATOMIC_RELAXED)) {
                pack(dummy_wid);
            } else {
                pack(animation_list[i].wid);
                pack(animation_list[i].proxy.id);
            }
        }
        result &= (sa_payload_send(SA_OPCODE_WINDOW_SWAP_PROXY_OUT));
        start += count;
    } while (start < animation_count);

    return result;
}

bool scripting_addition_order_window(uint32_t a_wid, int order, uint32_t b_wid)
{
#ifdef TESTS
    g_test_scripting_addition_order_window.a_wid = a_wid;
    g_test_scripting_addition_order_window.order = order;
    g_test_scripting_addition_order_window.b_wid = b_wid;
    ++g_test_scripting_addition_order_window.count;
#endif

    sa_payload_init();
    pack(a_wid);
    pack(order);
    pack(b_wid);
    return sa_payload_send(SA_OPCODE_WINDOW_ORDER);
}

extern int g_connection;
bool scripting_addition_order_window_in(uint32_t *window_list, int window_count)
{
    uint32_t dummy_wid = 0;
    uint8_t ordered_in = 0;
    bool result = true;
    int start = 0;

    do {
        int count = min(window_count - start, SA_ORDER_IN_MAX_COUNT);
        sa_payload_init();
        pack(count);
        for (int i = start; i < start + count; ++i) {
            SLSWindowIsOrderedIn(g_connection, window_list[i], &ordered_in);
            if (ordered_in) {
                pack(dummy_wid);
            } else {
                pack(window_list[i]);
            }
        }
        result &= (sa_payload_send(SA_OPCODE_WINDOW_ORDER_IN));
        start += count;
    } while (start < window_count);

    return result;
}

bool scripting_addition_move_window_list_to_space(uint64_t sid, uint32_t *window_list, int window_count)
{
    bool result = true;
    int start = 0;

    do {
        int count = min(window_count - start, SA_LIST_TO_SPACE_MAX_COUNT);
        sa_payload_init();
        pack(sid);
        pack(count);
        for (int i = start; i < start + count; ++i) {
            pack(window_list[i]);
        }
        result &= (sa_payload_send(SA_OPCODE_WINDOW_LIST_TO_SPACE));
        start += count;
    } while (start < window_count);

    return result;
}

bool scripting_addition_move_window_to_space(uint64_t sid, uint32_t wid)
{
    sa_payload_init();
    pack(sid);
    pack(wid);
    return sa_payload_send(SA_OPCODE_WINDOW_TO_SPACE);
}

#undef sa_payload_init
#undef pack
#undef sa_payload_send
#undef SA_PAYLOAD_SPACE
#undef SA_SWAP_PROXY_MAX_COUNT
#undef SA_LIST_MOVE_MAX_COUNT
#undef SA_LIST_ARRANGE_MAX_COUNT
#undef SA_ORDER_IN_MAX_COUNT
#undef SA_LIST_TO_SPACE_MAX_COUNT
