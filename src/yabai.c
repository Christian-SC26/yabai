#define SA_SOCKET_PATH_FMT      "/tmp/yabai-sa_%s.socket"
#define SOCKET_PATH_FMT         "/tmp/yabai_%s.socket"
#define LCFILE_PATH_FMT         "/tmp/yabai_%s.lock"

#define SCRPT_ADD_LOAD_OPT      "--load-sa"
#define SCRPT_ADD_UNINSTALL_OPT "--uninstall-sa"
#define SCRPT_ADD_CHECK_OPT     "--check-sa"
#define RFS_LOAD_OPT            "--load-rfs"
#define RFS_CHECK_OPT           "--check-rfs"
#define SERVICE_INSTALL_OPT     "--install-service"
#define SERVICE_UNINSTALL_OPT   "--uninstall-service"
#define SERVICE_START_OPT       "--start-service"
#define SERVICE_RESTART_OPT     "--restart-service"
#define SERVICE_STOP_OPT        "--stop-service"
#define CLIENT_OPT_LONG         "--message"
#define CLIENT_OPT_SHRT         "-m"
#define CONFIG_OPT_LONG         "--config"
#define CONFIG_OPT_SHRT         "-c"
#define DEBUG_VERBOSE_OPT_LONG  "--verbose"
#define DEBUG_VERBOSE_OPT_SHRT  "-V"
#define VERSION_OPT_LONG        "--version"
#define VERSION_OPT_SHRT        "-v"
#define HELP_OPT_LONG           "--help"
#define HELP_OPT_SHRT           "-h"

#define MAJOR  7
#define MINOR  15
#define PATCH  0

struct signal *g_signal_event[SIGNAL_TYPE_COUNT];
struct process_manager g_process_manager;
struct display_manager g_display_manager;
struct window_manager g_window_manager;
struct space_manager g_space_manager;
struct memory_pool g_signal_storage;
struct mouse_state g_mouse_state;
struct event_loop g_event_loop;
void *g_workspace_context;

enum mission_control_mode g_mission_control_mode;
double g_cv_host_clock_frequency;
int g_layer_normal_window_level;
int g_layer_below_window_level;
int g_layer_above_window_level;
uint8_t *g_event_bytes;

char g_sa_socket_file[MAXLEN];
char g_socket_file[MAXLEN];
char g_config_file[4096];
char g_lock_file[MAXLEN];

mach_port_t g_bs_port;
int g_connection;
bool g_verbose;
pid_t g_pid;

//
// NOTE: Packs the arguments after argv[0] as the daemon reads them: an int
// length, then each argument with its NUL, then an empty argument.
//
static char *client_request(int argc, char **argv, size_t *size)
{
    size_t length = 1;
    for (int i = 1; i < argc; ++i) length += strlen(argv[i]) + 1;
    if (length > INT_MAX) return NULL;

    char *request = malloc(sizeof(int) + length);
    if (!request) return NULL;

    int header = (int) length;
    memcpy(request, &header, sizeof(int));

    char *cursor = request + sizeof(int);
    for (int i = 1; i < argc; ++i) {
        size_t argument = strlen(argv[i]) + 1;
        memcpy(cursor, argv[i], argument);
        cursor += argument;
    }
    *cursor = '\0';

    *size = sizeof(int) + length;
    return request;
}

// A daemon that has gone fails the send without raising SIGPIPE.
static bool client_send(int sockfd, const char *bytes, size_t size)
{
    while (size > 0) {
        ssize_t count = send(sockfd, bytes, size, MSG_NOSIGNAL);
        if (count > 0) {
            bytes += count;
            size -= (size_t) count;
        } else if (count == -1 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }

    return true;
}

// Reads until the daemon closes; false if the connection fails first.
static bool client_receive(int sockfd, char **reply, size_t *length)
{
    size_t capacity = 0;
    *reply = NULL;
    *length = 0;

    for (;;) {
        if (*length == capacity) {
            capacity = capacity ? capacity * 2 : 4096;
            char *grown = realloc(*reply, capacity);
            if (!grown) return false;
            *reply = grown;
        }

        ssize_t count = recv(sockfd, *reply + *length, capacity - *length, 0);
        if (count > 0) {
            *length += (size_t) count;
        } else if (count == 0) {
            return true;
        } else if (errno != EINTR) {
            return false;
        }
    }
}

// The daemon starts each failure it reports with FAILURE_MESSAGE, at the start
// of a line, see daemon_fail.
static bool client_reply_failed(const char *reply, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        if (reply[i] == FAILURE_MESSAGE[0] && (i == 0 || reply[i-1] == '\n')) return true;
    }

    return false;
}

// Prints the reply to `output`, or, if it reports a failure, to `errors` with
// the failure markers removed.
static int client_print_reply(const char *reply, size_t length, FILE *output, FILE *errors)
{
    bool failed = client_reply_failed(reply, length);
    FILE *stream = failed ? errors : output;

    for (size_t start = 0; start < length;) {
        const char *newline = memchr(reply + start, '\n', length - start);
        size_t end = newline ? (size_t) (newline - reply) + 1 : length;
        size_t marker = reply[start] == FAILURE_MESSAGE[0] ? 1 : 0;

        fwrite(reply + start + marker, 1, end - start - marker, stream);
        start = end;
    }

    fflush(stream);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

//
// NOTE: The daemon gives a client one second to read its reply, so we read
// all of it before printing any. A reader of our output that stalls, such as a
// pager, then holds us instead of the daemon, and nothing is cut off.
//
static int client_exchange(int sockfd, const char *request, size_t size, FILE *output, FILE *errors)
{
    bool sent = client_send(sockfd, request, size);
    shutdown(sockfd, SHUT_WR);

    char *reply = NULL;
    size_t length = 0;
    int result = EXIT_FAILURE;

    if (!client_receive(sockfd, &reply, &length)) {
        fprintf(errors, "yabai-msg: lost the connection to yabai..\n");
    } else {
        // A daemon that refuses a request can close before taking all of it,
        // but it says why first.
        result = client_print_reply(reply, length, output, errors);
        if (!sent && result == EXIT_SUCCESS) {
            fprintf(errors, "yabai-msg: failed to send data..\n");
            result = EXIT_FAILURE;
        }
    }

    free(reply);
    return result;
}

static int client_send_message(int argc, char **argv)
{
    if (argc <= 1) {
        error("yabai-msg: no arguments given! abort..\n");
    }

    char *user = getenv("USER");
    if (!user) {
        error("yabai-msg: 'env USER' not set! abort..\n");
    }

    size_t size = 0;
    char *request = client_request(argc, argv, &size);
    if (!request) {
        error("yabai-msg: arguments are too long! abort..\n");
    }

    int sockfd;
    char socket_file[MAXLEN];
    snprintf(socket_file, sizeof(socket_file), SOCKET_PATH_FMT, user);

    if (!socket_open(&sockfd)) {
        error("yabai-msg: failed to open socket..\n");
    }

    if (!socket_connect(sockfd, socket_file)) {
        error("yabai-msg: failed to connect to socket..\n");
    }

    int result = client_exchange(sockfd, request, size, stdout, stderr);
    socket_close(sockfd);
    free(request);
    return result;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static inline bool configure_settings_and_acquire_lock(void)
{
    char *user = getenv("USER");
    if (!user) {
        error("yabai: 'env USER' not set! abort..\n");
    }

    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), SA_SOCKET_PATH_FMT, user);
    snprintf(g_socket_file, sizeof(g_socket_file), SOCKET_PATH_FMT, user);
    snprintf(g_lock_file, sizeof(g_lock_file), LCFILE_PATH_FMT, user);

    NSApplicationLoad();
    g_pid = getpid();
    g_event_bytes = malloc(0x100);
    memset(g_event_bytes, 0, 0x100);
    g_connection = SLSMainConnectionID();
    g_cv_host_clock_frequency   = CVGetHostClockFrequency();
    g_layer_normal_window_level = CGWindowLevelForKey(LAYER_NORMAL);
    g_layer_below_window_level  = CGWindowLevelForKey(LAYER_BELOW);
    g_layer_above_window_level  = CGWindowLevelForKey(LAYER_ABOVE);
    CGSGetConnectionPortById    = macho_find_symbol("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight", "_CGSGetConnectionPortById");
    SLSPerformAsynchronousBridgedWindowManagementOperation = macho_find_symbol("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight", "__ZL54SLSPerformAsynchronousBridgedWindowManagementOperationP47SLSAsynchronousBridgedWindowManagementOperation");

    signal(SIGCHLD, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    CGSetLocalEventsSuppressionInterval(0.0f);
    CGEnableEventStateCombining(false);
    mouse_state_init(&g_mouse_state);
    task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &g_bs_port);

#if 0
    hook_nsobject_autorelease();
    hook_autoreleasepool_drain();
    hook_autoreleasepool_release();
#endif

    int handle = open(g_lock_file, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    if (handle == -1) {
        error("yabai: could not create lock-file! abort..\n");
    }

    struct flock lockfd = {
        .l_start  = 0,
        .l_len    = 0,
        .l_pid    = g_pid,
        .l_type   = F_WRLCK,
        .l_whence = SEEK_SET
    };

    if (fcntl(handle, F_SETLK, &lockfd) == -1) {
        lockfd.l_type = F_WRLCK;
        if (fcntl(handle, F_GETLK, &lockfd) != -1 && lockfd.l_pid > 0) {
            warn("yabai: another instance of yabai is already running (PID %d)! abort..\n", lockfd.l_pid);
        } else {
            warn("yabai: could not acquire lock-file! abort..\n");
        }
        return false;
    }

    // NOTE: macOS deletes old files in /tmp. Then the lock-file is new, and the lock does not find the other instance.
    if (message_loop_is_active(g_socket_file)) {
        warn("yabai: another instance of yabai is already running! abort..\n");
        return false;
    }

    return true;
}
#pragma clang diagnostic pop

//
// NOTE: once at startup and then every hour, so an upgrade without `yabai --restart-service` is noticed.
// Each new build is reported once.
//
static void check_for_newer_build(void)
{
    static char *reported;

    char *newer = service_newer_executable();
    if (newer && (!reported || !string_equals(newer, reported))) {
        warn("yabai: '%s' is a different build than the one running, run 'yabai --restart-service' to switch to it\n", newer);
        notify("update", "A new yabai is installed. Run yabai --restart-service to switch to it.");
        free(reported);
        reported = newer;
    } else {
        free(newer);
    }

    static dispatch_source_t timer;
    if (!timer) {
        timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
        dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 3600 * NSEC_PER_SEC), 3600 * NSEC_PER_SEC, 60 * NSEC_PER_SEC);
        dispatch_source_set_event_handler(timer, ^{ check_for_newer_build(); });
        dispatch_resume(timer);
    }
}

//
// NOTE: a running yabai that loses Accessibility access quits before the next click has to wait for it.
//
static void watch_accessibility_access(void)
{
    static dispatch_source_t timer;
    timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC), 5 * NSEC_PER_SEC, NSEC_PER_SEC);
    dispatch_source_set_event_handler(timer, ^{ mouse_handler_quit_if_untrusted(&g_mouse_state); });
    dispatch_resume(timer);
}

static void parse_arguments(int argc, char **argv)
{
    if ((string_equals(argv[1], HELP_OPT_LONG)) ||
        (string_equals(argv[1], HELP_OPT_SHRT))) {
        fprintf(stdout, "Usage: yabai [option]\n"
                        "Options:\n"
                        "    --load-sa              Install and load the scripting-addition.\n"
                        "    --uninstall-sa         Uninstall the scripting-addition.\n"
                        "    --check-sa             Report whether the scripting-addition is loaded and healthy.\n"
                        "    --load-rfs <pid>       Load real-fullscreen into the app with the given pid.\n"
                        "    --check-rfs [app]      List running apps and whether they need amfi_get_out_of_my_way=1 (or check one app).\n"
                        "    --install-service      Write launchd service file to disk.\n"
                        "    --uninstall-service    Remove launchd service file from disk.\n"
                        "    --start-service        Enable, load, and start the launchd service.\n"
                        "    --restart-service      Attempts to restart the service instance.\n"
                        "    --stop-service         Stops a running instance of the service.\n"
                        "    --message, -m <msg>    Send message to a running instance of yabai.\n"
                        "    --config, -c <config>  Use the specified configuration file.\n"
                        "    --verbose, -V          Output debug information to stdout.\n"
                        "    --version, -v          Print version to stdout and exit.\n"
                        "    --help, -h             Print options to stdout and exit.\n"
                        "Type `man yabai` for more information, or visit: "
                        "https://github.com/Christian-SC26/yabai/blob/v%d.%d.%d/doc/yabai.asciidoc\n", MAJOR, MINOR, PATCH);
        exit(EXIT_SUCCESS);
    }

    if ((string_equals(argv[1], VERSION_OPT_LONG)) ||
        (string_equals(argv[1], VERSION_OPT_SHRT))) {
        fprintf(stdout, "yabai-v%d.%d.%d\n", MAJOR, MINOR, PATCH);
        exit(EXIT_SUCCESS);
    }

    if ((string_equals(argv[1], CLIENT_OPT_LONG)) ||
        (string_equals(argv[1], CLIENT_OPT_SHRT))) {
        exit(client_send_message(argc-1, argv+1));
    }

    if (string_equals(argv[1], SCRPT_ADD_UNINSTALL_OPT)) {
        exit(scripting_addition_uninstall());
    }

    if (string_equals(argv[1], SCRPT_ADD_LOAD_OPT)) {
        exit(scripting_addition_load());
    }

    if (string_equals(argv[1], SCRPT_ADD_CHECK_OPT)) {
        exit(scripting_addition_status());
    }

    if (string_equals(argv[1], RFS_LOAD_OPT)) {
        pid_t pid = 0;
        if (argc != 3 || !rfs_parse_pid(argv[2], &pid)) {
            warn("yabai: --load-rfs requires a single positive pid!\n");
            exit(1);
        }
        exit(scripting_addition_load_rfs(pid));
    }

    if (string_equals(argv[1], RFS_CHECK_OPT)) {
        exit(rfs_check(argc > 2 ? argv[2] : NULL));
    }

    if (string_equals(argv[1], SERVICE_INSTALL_OPT)) {
        exit(service_install());
    }

    if (string_equals(argv[1], SERVICE_UNINSTALL_OPT)) {
        exit(service_uninstall());
    }

    if (string_equals(argv[1], SERVICE_START_OPT)) {
        exit(service_start());
    }

    if (string_equals(argv[1], SERVICE_RESTART_OPT)) {
        exit(service_restart());
    }

    if (string_equals(argv[1], SERVICE_STOP_OPT)) {
        exit(service_stop());
    }

    for (int i = 1; i < argc; ++i) {
        char *opt = argv[i];

        if ((string_equals(opt, DEBUG_VERBOSE_OPT_LONG)) ||
            (string_equals(opt, DEBUG_VERBOSE_OPT_SHRT))) {
            g_verbose = true;
        } else if ((string_equals(opt, CONFIG_OPT_LONG)) ||
                   (string_equals(opt, CONFIG_OPT_SHRT))) {
            char *val = i < argc - 1 ? argv[++i] : NULL;
            if (!val) error("yabai: option '%s|%s' requires an argument!\n", CONFIG_OPT_LONG, CONFIG_OPT_SHRT);
            snprintf(g_config_file, sizeof(g_config_file), "%s", val);
        } else {
            error("yabai: '%s' is not a valid option!\n", opt);
        }
    }
}

#ifndef TESTS
static bool window_manager_inventory_on_event_loop(void *context)
{
    (void) context;
    window_manager_init(&g_window_manager);
    space_manager_begin(&g_space_manager);
    window_manager_begin(&g_space_manager, &g_window_manager);
    return true;
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        parse_arguments(argc, argv);
    }

    if (is_root()) {
        require("yabai: running as root is not allowed! abort..\n");
    }

    if (!ax_privilege()) {
        require("yabai: could not access accessibility features! abort..\n");
    }

    if (!(SLSGetSpaceManagementMode(SLSMainConnectionID()) == 1)) {
        require("yabai: 'display has separate spaces' is disabled! abort..\n");
    }

    if (!ts_init(MEGABYTES(8))) {
        error("yabai: could not allocate temporary storage! abort..\n");
    }

    if (!memory_pool_init(&g_signal_storage, KILOBYTES(256))) {
        error("yabai: could not allocate event signal storage! abort..\n");
    }

    if (!configure_settings_and_acquire_lock()) {
        exit(0);
    }

    if (!event_loop_begin(&g_event_loop)) {
        error("yabai: could not start event loop! abort..\n");
    }

    if (!workspace_event_handler_begin(&g_workspace_context)) {
        error("yabai: could not start workspace context! abort..\n");
    }

    if (!process_manager_begin(&g_process_manager)) {
        error("yabai: could not start process manager! abort..\n");
    }

    //
    // NOTE: window_manager_init, space_manager_begin and window_manager_begin write
    // g_window_manager and g_space_manager. Run the initial inventory on the event-loop
    // thread so it is serialized with every other access, and do so before display
    // callbacks, WindowServer notifications or the mouse handler can queue events that
    // reach this state from another thread.
    //
    if (!event_loop_perform_sync(&g_event_loop, window_manager_inventory_on_event_loop, NULL)) {
        error("yabai: could not start window manager! abort..\n");
    }

    if (!display_manager_begin(&g_display_manager)) {
        error("yabai: could not start display manager! abort..\n");
    }

    if (workspace_is_macos_monterey() ||
        workspace_is_macos_ventura() ||
        workspace_is_macos_sonoma() ||
        workspace_is_macos_sequoia() ||
        (workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
        mission_control_observe();

        if (workspace_is_macos_ventura() ||
            workspace_is_macos_sonoma() ||
            workspace_is_macos_sequoia() ||
            (workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
            SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 1327, NULL);
            SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 1328, NULL);
        }
    }

    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 1204, NULL);
    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 808, NULL);
    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 1202, NULL);

    // NOTE: 808 fires only for a re-order among windows already ordered in; a hidden tab coming
    // forward takes the ordered-in transition instead, which posts 815 and a 1325/1326 pair.
    // 816 fires when a window is ordered out (hidden without being destroyed).
    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 815, NULL);
    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 816, NULL);
    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 1325, NULL);
    SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 1326, NULL);

    if (workspace_is_macos_sequoia() || (workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
        SLSRegisterConnectionNotifyProc(g_connection, connection_handler, 804, NULL);
    }

    window_manager_report_untracked_windows(&g_window_manager, NULL, "startup");

    update_window_notifications();
    rfs_observe();
    check_for_newer_build();
    watch_accessibility_access();

    //
    // NOTE: A failure here is not fatal. mouse_handler_begin warns once and keeps retrying in the background.
    // Its thread posts events right away, and the event loop would handle them while the windows and spaces are still
    // being set up here. All other events come from the run loop of this thread.
    //
    mouse_handler_begin(&g_mouse_state, MOUSE_EVENT_MASK);

    if (!message_loop_begin(g_socket_file)) {
        error("yabai: could not start message loop! abort..\n");
    }

    exec_config_file(g_config_file, sizeof(g_config_file));

    [NSApp run];

    return 0;
}
#endif

PROFILER_END_TRANSLATION_UNIT
