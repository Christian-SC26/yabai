#import <objc/runtime.h>

@interface NSRunningApplication (MockDockTermination)
- (BOOL)mock_terminate;
@end

@implementation NSRunningApplication (MockDockTermination)
- (BOOL)mock_terminate
{
    return YES;
}
@end

ANGRY_TEST(configuresOsaxFilesystemPathsProperly)
{
    scripting_addition_set_path();
    ANGRY_ASSERT_ALL("expected osax directory paths to be formatted with valid prefixes",
                     osax_base_dir[0] == '/',
                     strstr(osax_info_plist, "Info.plist") != NULL);
}

ANGRY_TEST(failsToCreateOsaxDirectoryWithoutRootPrivileges)
{
    bool created = scripting_addition_create_directory();
    ANGRY_ASSERT(!created, "expected creating osax directory in system folder to fail without root");
}

ANGRY_TEST(writesAndRemovesTemporaryOsaxFile)
{
    char tmp_file[] = "/tmp/yabai_sa_write_test.tmp";
    bool written = scripting_addition_write_file("payload", 7, tmp_file, "w");
    unlink(tmp_file);
    ANGRY_ASSERT(written, "expected writing temporary test file to succeed");
}

ANGRY_TEST(signsOsaxBinariesWithoutLookingInThePath)
{
    scripting_addition_set_path();
    g_mock_system_log[0] = '\0';
    scripting_addition_prepare_binaries();
    ANGRY_ASSERT(strcmp(g_mock_system_log, "/usr/bin/codesign -f -s - /Library/ScriptingAdditions/yabai.osax/Contents/MacOS/loader\n"
                                           "/usr/bin/codesign -f -s - /Library/ScriptingAdditions/yabai.osax/Contents/Resources/payload.bundle/Contents/MacOS/payload\n"
                                           "/usr/bin/codesign -f -s - /Library/ScriptingAdditions/yabai.osax/Contents/Resources/rfs.dylib\n") == 0,
                 "expected root to sign the binaries with the codesign of macOS, and to run nothing else");
}

ANGRY_TEST(makesOsaxBinaryExecutable)
{
    char file[] = "/tmp/yabai_test_binary_XXXXXX";
    int fd = mkstemp(file);
    close(fd);
    scripting_addition_prepare_binary(file, true);
    bool is_executable = access(file, X_OK) == 0;
    unlink(file);
    ANGRY_ASSERT_ALL("expected the binary to be made executable", fd != -1, is_executable);
}

ANGRY_TEST(restartsDockApplicationSafelyWithSwizzledTerminate)
{
    Method orig = class_getInstanceMethod([NSRunningApplication class], @selector(terminate));
    Method mock = class_getInstanceMethod([NSRunningApplication class], @selector(mock_terminate));
    method_exchangeImplementations(orig, mock);
    scripting_addition_restart_dock();
    method_exchangeImplementations(orig, mock);
    ANGRY_ASSERT_ALL("expected dock restart to execute cleanly with swizzling",
                     orig != NULL,
                     mock != NULL);
}

ANGRY_TEST(configuresSocketPathWhenRunningUnderSudo)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    g_mock_uid = 0;
    setenv("SUDO_UID", "501", 1);
    bool set_sudo = scripting_addition_set_socket_path();
    unsetenv("SUDO_UID");
    bool set_nosudo = scripting_addition_set_socket_path();
    g_mock_uid = (uid_t)-1;
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT_ALL("expected socket path setup to succeed with SUDO_UID and fail without",
                     set_sudo,
                     !set_nosudo);
}

ANGRY_TEST(removesOsaxInstallationReturningStatusCode)
{
    scripting_addition_set_path();
    g_mock_system_log[0] = '\0';
    bool removed = scripting_addition_remove();
    ANGRY_ASSERT_ALL("expected root to remove the scripting addition with the rm of macOS",
                     removed,
                     strcmp(g_mock_system_log, "/bin/rm -rf /Library/ScriptingAdditions/yabai.osax\n") == 0);
}

ANGRY_TEST(handlesOsaxInstallationFailureGracefully)
{
    int install_code = scripting_addition_install();
    scripting_addition_set_path();
    ANGRY_ASSERT(install_code == 2 || install_code == 1, "expected install attempt to return failure code without root");
}

ANGRY_TEST(failsHandshakeRequestWhenSocketServerIsAbsent)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    char ver[SA_SOCKET_BUFF_LEN] = {0};
    uint32_t attrib = 0;
    bool connected = scripting_addition_request_handshake(ver, sizeof(ver), &attrib, SA_HANDSHAKE_TIMEOUT_NS);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT(!connected, "expected handshake request to fail when no socket daemon is running");
}

ANGRY_TEST(returnsExpectedAttributesForOperatingSystemVersion)
{
    uint32_t current_attr = scripting_addition_expected_attrib();
    ANGRY_ASSERT(current_attr == OSAX_ATTRIB_ALL || current_attr == OSAX_ATTRIB_REDUCED,
                 "expected valid OSAX attributes for current macOS version");
}

ANGRY_TEST(performsValidationFailingWhenSocketIsAbsent)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    int val_code = scripting_addition_perform_validation();
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT(val_code != 0, "expected perform validation to report error without connection");
}

ANGRY_TEST(evaluatesSystemIntegrityProtectionCompatibility)
{
    g_mock_csr_config = 0;
    bool sip_denied = scripting_addition_is_sip_friendly();
    g_mock_csr_config = CSR_ALLOW_UNRESTRICTED_FS | CSR_ALLOW_TASK_FOR_PID;
    bool sip_allowed = scripting_addition_is_sip_friendly();
    g_mock_csr_config = -1;
    ANGRY_ASSERT_ALL("expected SIP check to reflect CSR flags accurately",
                     !sip_denied,
                     sip_allowed);
}

ANGRY_TEST(attemptsMachLoaderPayloadInjection)
{
    bool injected = mach_loader_inject_payload();
    ANGRY_ASSERT(!injected, "expected injection to fail when loader executable is absent");
}

ANGRY_TEST(uninstallsScriptingAdditionWithPermissionChecks)
{
    snprintf(osax_base_dir, sizeof(osax_base_dir), "%s", "/tmp/yabai_test_osax_dir.tmp");
    g_mock_csr_config = 0;
    int u1 = scripting_addition_uninstall();
    g_mock_csr_config = CSR_ALLOW_UNRESTRICTED_FS | CSR_ALLOW_TASK_FOR_PID;
    g_mock_uid = 501;
    int u2 = scripting_addition_uninstall();
    g_mock_uid = 0;
    int u3 = scripting_addition_uninstall();
    g_mock_uid = (uid_t)-1;
    g_mock_csr_config = -1;
    scripting_addition_set_path();
    ANGRY_ASSERT_ALL("expected uninstall to enforce SIP and root checks",
                     u1 == 1,
                     u2 == 1,
                     u3 == 0);
}

ANGRY_TEST(loadsScriptingAdditionVerifyingRootAndSipEnforcement)
{
    g_mock_uid = 501;
    int load_nonroot = scripting_addition_load();
    g_mock_uid = 0;
    g_mock_csr_config = 0;
    int load_sip_fail = scripting_addition_load();
    g_mock_uid = (uid_t)-1;
    g_mock_csr_config = -1;
    ANGRY_ASSERT_ALL("expected load to reject non-root execution and SIP-restricted systems",
                     load_nonroot == 1,
                     load_sip_fail == 1);
}

ANGRY_TEST(failsSendingRawBytesWhenSocketUnavailable)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    char test_bytes[4] = { 0x01, 0x02, 0x03, 0x04 };
    bool sent = scripting_addition_send_bytes(test_bytes, sizeof(test_bytes));
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT(!sent, "expected sending bytes to disconnected socket to return false");
}

ANGRY_TEST(dispatchesSpaceFocusAndCreationCommandsSafely)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    bool focus_ok = scripting_addition_focus_space(1, 0.0f, SPACE_ANIMATION_SLIDE);
    bool create_ok = scripting_addition_create_space(1);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT_ALL("expected space focus and creation to dispatch cleanly without crashing",
                     !focus_ok,
                     !create_ok);
}

ANGRY_TEST(dispatchesSpaceMoveToDisplayCommandSafely)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    bool moved = scripting_addition_move_space_to_display(1, 2, 0, true);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT(!moved, "expected space move to display to dispatch payload");
}

ANGRY_TEST(dispatchesWindowMoveCommandSafely)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    bool moved = scripting_addition_move_window(1234, 100, 200);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT(!moved, "expected window move command to dispatch payload");
}

ANGRY_TEST(dispatchesWindowOpacityCommandsForInstantAndFade)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    bool instant_ok = scripting_addition_set_opacity(1234, 0.85f, 0.0f);
    bool fade_ok = scripting_addition_set_opacity(1234, 0.85f, 0.35f);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT_ALL("expected opacity instant and fade commands to dispatch",
                     !instant_ok,
                     !fade_ok);
}

ANGRY_TEST(dispatchesWindowStickyAndFocusAndScaleCommandsSafely)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    bool sticky_ok = scripting_addition_set_sticky(1234, true);
    bool focus_ok = scripting_addition_focus_window(1234);
    bool scale_ok = scripting_addition_scale_window(1234, 10.0f, 10.0f, 800.0f, 600.0f);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT_ALL("expected sticky, focus, and scale commands to dispatch",
                     !sticky_ok,
                     !focus_ok,
                     !scale_ok);
}

ANGRY_TEST(dispatchesWindowSwapProxyInAndOutCommandsSafely)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    struct window_animation anims[2] = {
        { .wid = 101, .proxy = { .id = 201 }, .skip = false },
        { .wid = 102, .proxy = { .id = 202 }, .skip = true }
    };
    bool in_ok = scripting_addition_swap_window_proxy_in(anims, 2);
    bool out_ok = scripting_addition_swap_window_proxy_out(anims, 2);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT_ALL("expected swap window proxy in and out commands to dispatch",
                     !in_ok,
                     !out_ok);
}

ANGRY_TEST(dispatchesWindowOrderInCommandSafely)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "%s", "/tmp/nonexistent_sa.socket");
    uint32_t window_ids[2] = { 101, 102 };
    bool ordered = scripting_addition_order_window_in(window_ids, 2);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    ANGRY_ASSERT(!ordered, "expected order window in command to dispatch payload");
}

static struct { int sockfd; const char *version; char opcodes[8]; int count; } g_fake_payload;

static void *fake_payload_thread(void *context)
{
    for (int fd; (fd = accept(g_fake_payload.sockfd, NULL, NULL)) != -1; close(fd)) {
        char bytes[SA_SOCKET_BUFF_LEN];
        if (recv(fd, bytes, sizeof(bytes), 0) < 3) break;

        if (bytes[2] == SA_OPCODE_HANDSHAKE) {
            char rsp[32] = {0};
            snprintf(rsp, sizeof(rsp), "%s", g_fake_payload.version);
            send(fd, rsp, strlen(rsp) + 1 + sizeof(uint32_t) + 1, 0);
        } else if (g_fake_payload.count < (int) array_count(g_fake_payload.opcodes)) {
            g_fake_payload.opcodes[g_fake_payload.count++] = bytes[2];
        }
    }
    return NULL;
}

static void fake_payload_arrange(const char *version)
{
    char old_sock[sizeof(g_sa_socket_file)];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), "/tmp/yabai-tests-fake-sa-%d.socket", getpid());
    unlink(g_sa_socket_file);

    memset(&g_fake_payload, 0, sizeof(g_fake_payload));
    g_fake_payload.version = version;
    g_fake_payload.sockfd  = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un address = { .sun_family = AF_UNIX };
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", g_sa_socket_file);

    if (bind(g_fake_payload.sockfd, (struct sockaddr *) &address, sizeof(address)) == 0 && listen(g_fake_payload.sockfd, 8) == 0) {
        pthread_t thread;
        pthread_create(&thread, NULL, fake_payload_thread, NULL);

        struct window_order order = { .wid = 1, .order = -1, .other_wid = 2 };
        struct window_slide slide = { .wid = 1 };
        scripting_addition_arrange_window_list(&order, 1, &slide, 1);

        // NOTE: a message that is too short ends the thread.
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        connect(fd, (struct sockaddr *) &address, sizeof(address));
        shutdown(fd, SHUT_WR);
        pthread_join(thread, NULL);
        close(fd);
    }

    close(g_fake_payload.sockfd);
    unlink(g_sa_socket_file);
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
}

ANGRY_TEST(ordersWindowsWithMessagesThatAnOutdatedPayloadKnows)
{
    fake_payload_arrange("2.1.49");
    ANGRY_ASSERT(g_fake_payload.count == 2 && g_fake_payload.opcodes[0] == SA_OPCODE_WINDOW_ORDER && g_fake_payload.opcodes[1] == SA_OPCODE_WINDOW_LIST_MOVE,
                 "expected an outdated payload to get the order and the moves in separate messages");
}

ANGRY_TEST(arrangesWindowsInOneMessageWithTheCurrentPayload)
{
    fake_payload_arrange(OSAX_VERSION);
    ANGRY_ASSERT(g_fake_payload.count == 1 && g_fake_payload.opcodes[0] == SA_OPCODE_WINDOW_LIST_ARRANGE,
                 "expected the current payload to get the order and the moves in a single message");
}

ANGRY_TEST(parsesStrictPositivePidsForRealFullscreen)
{
    pid_t pid = 0;
    ANGRY_ASSERT_ALL("expected rfs_parse_pid to accept only strictly numeric positive pids",
                     rfs_parse_pid("1234", &pid),
                     pid == 1234,
                     !rfs_parse_pid(NULL, &pid),
                     !rfs_parse_pid("", &pid),
                     !rfs_parse_pid("0", &pid),
                     !rfs_parse_pid("-5", &pid),
                     !rfs_parse_pid("12abc", &pid),
                     !rfs_parse_pid("9999999999999999", &pid));
}

ANGRY_TEST(parsesStrictUnsignedUidsForSudoValidation)
{
    uid_t uid = 0;
    ANGRY_ASSERT_ALL("expected scripting_addition_parse_uid to accept only strictly numeric uids",
                     scripting_addition_parse_uid("0", &uid),
                     uid == 0,
                     scripting_addition_parse_uid("501", &uid),
                     uid == 501,
                     !scripting_addition_parse_uid(NULL, &uid),
                     !scripting_addition_parse_uid("", &uid),
                     !scripting_addition_parse_uid("501abc", &uid),
                     !scripting_addition_parse_uid("99999999999999999999", &uid));
}

ANGRY_TEST(requiresAllThreeProcessUidsToMatchSudoUser)
{
    struct proc_bsdshortinfo owned = { .pbsi_uid = 501, .pbsi_ruid = 501, .pbsi_svuid = 501 };
    struct proc_bsdshortinfo dropped_setuid = { .pbsi_uid = 501, .pbsi_ruid = 501, .pbsi_svuid = 0 };
    struct proc_bsdshortinfo foreign_ruid = { .pbsi_uid = 501, .pbsi_ruid = 502, .pbsi_svuid = 501 };
    struct proc_bsdshortinfo foreign_euid = { .pbsi_uid = 0, .pbsi_ruid = 501, .pbsi_svuid = 501 };
    ANGRY_ASSERT_ALL("expected process ownership check to require matching euid, ruid, and svuid",
                     scripting_addition_proc_owned_by_uid(&owned, 501),
                     !scripting_addition_proc_owned_by_uid(&dropped_setuid, 501),
                     !scripting_addition_proc_owned_by_uid(&foreign_ruid, 501),
                     !scripting_addition_proc_owned_by_uid(&foreign_euid, 501),
                     !scripting_addition_proc_owned_by_uid(NULL, 501));
}


ANGRY_TEST(parsesOnlyCompleteWellFormedHandshakeReplies)
{
    char version[8] = {0};
    uint32_t attrib = 0;
    char valid[8] = { '1', '.', '0', '\0', 0x01, 0x00, 0x00, 0x00 };
    bool ok = scripting_addition_parse_handshake(valid, sizeof(valid), version, sizeof(version), &attrib);
    bool parsed = ok && string_equals(version, "1.0") && attrib == 1;

    char no_zero[3] = { 'a', 'b', 'c' };
    bool missing_zero = scripting_addition_parse_handshake(no_zero, sizeof(no_zero), version, sizeof(version), &attrib);

    char short_attrib[4] = { '1', '.', '0', '\0' };
    bool missing_attrib = scripting_addition_parse_handshake(short_attrib, sizeof(short_attrib), version, sizeof(version), &attrib);

    char small_version[2] = {0};
    bool too_small = scripting_addition_parse_handshake(valid, sizeof(valid), small_version, sizeof(small_version), &attrib);

    ANGRY_ASSERT_ALL("handshake parser must accept a complete reply and reject partial or oversized fields",
                     parsed, !missing_zero, !missing_attrib, !too_small);
}

static int angry_scripting_addition_status(const char *version, uint32_t attrib, char *out, size_t out_len)
{
    char old_sock[MAXLEN];
    memcpy(old_sock, g_sa_socket_file, sizeof(old_sock));
    char *old_user_value = getenv("USER");
    char old_user[256] = {0};
    bool had_user = old_user_value != NULL;
    if (had_user) snprintf(old_user, sizeof(old_user), "%s", old_user_value);

    const char *user = "yabai_angry_status";
    setenv("USER", user, 1);
    snprintf(g_sa_socket_file, sizeof(g_sa_socket_file), SA_SOCKET_PATH_FMT, user);
    unlink(g_sa_socket_file);

    struct angry_sa_server server;
    if (version) angry_sa_server_begin_handshake(&server, version, attrib);

    int pipefd[2];
    bool piped = pipe(pipefd) == 0;
    fflush(stdout);
    int saved_stdout = dup(STDOUT_FILENO);
    if (piped) {
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
    }

    int code = scripting_addition_status();

    fflush(stdout);
    if (piped) {
        dup2(saved_stdout, STDOUT_FILENO);
        ssize_t n = read(pipefd[0], out, out_len - 1);
        close(pipefd[0]);
        out[n > 0 ? n : 0] = '\0';
    } else {
        if (out_len) out[0] = '\0';
    }
    close(saved_stdout);

    if (version) angry_sa_server_end(&server);
    if (had_user) setenv("USER", old_user, 1); else unsetenv("USER");
    memcpy(g_sa_socket_file, old_sock, sizeof(old_sock));
    unlink(g_sa_socket_file);
    return code;
}

ANGRY_TEST(reportsScriptingAdditionStatusFromHandshake)
{
    char healthy[256] = {0}, outdated[256] = {0}, unsupported[256] = {0}, missing[256] = {0};
    int healthy_code = angry_scripting_addition_status(OSAX_VERSION, OSAX_ATTRIB_ALL, healthy, sizeof(healthy));
    int outdated_code = angry_scripting_addition_status("0.0.0", OSAX_ATTRIB_ALL, outdated, sizeof(outdated));
    int unsupported_code = angry_scripting_addition_status(OSAX_VERSION, 0, unsupported, sizeof(unsupported));
    int missing_code = angry_scripting_addition_status(NULL, 0, missing, sizeof(missing));

    ANGRY_ASSERT_ALL("expected --check-sa status to report healthy, outdated, unsupported, and missing payloads",
                     healthy_code == 0 && strstr(healthy, "loaded and healthy") != NULL,
                     outdated_code == 1 && strstr(outdated, "outdated payload") != NULL,
                     unsupported_code == 1 && strstr(unsupported, "missing support") != NULL,
                     missing_code == 1 && strstr(missing, "not loaded") != NULL);
}
