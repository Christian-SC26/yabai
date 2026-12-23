struct rfs_defaults g_rfs_defaults = { RFS_BAR_HIDE, RFS_BAR_HIDE, RULE_PROP_ON };
enum rfs_new_window g_rfs_new_window = RFS_NEW_WINDOW_LEGACY;

static char *rfs_bar_str[] = { "", "hide", "hover", "show" };

int rfs_bar_from_string(char *value)
{
    for (int bar = RFS_BAR_HIDE; bar <= RFS_BAR_SHOW; ++bar) {
        if (string_equals(value, rfs_bar_str[bar])) return bar;
    }
    return RFS_BAR_UNSET;
}

char *rfs_bar_to_string(int bar)
{
    return rfs_bar_str[bar >= RFS_BAR_HIDE && bar <= RFS_BAR_SHOW ? bar : RFS_BAR_UNSET];
}

//
// NOTE: the same test as `rfs check`: an app whose signature only loads libraries signed by its own
// team (library-validation, or restrict) refuses the payload unless AMFI is told to stay out of the way.
//
bool rfs_signing_allows_payload(uint32_t flags, bool amfi_bypass)
{
    return amfi_bypass || !(flags & (kSecCodeSignatureLibraryValidation | kSecCodeSignatureRestrict));
}

enum rfs_check_status rfs_classify_signing(uint32_t flags, bool is_rosetta, bool amfi_bypass, bool *has_library_validation)
{
    bool restricted = (flags & (kSecCodeSignatureLibraryValidation | kSecCodeSignatureRestrict)) != 0;
    if (has_library_validation) *has_library_validation = restricted;
    if (is_rosetta) return RFS_CHECK_ROSETTA;
    if (restricted && !amfi_bypass) return RFS_CHECK_NEEDS_AMFI_BYPASS;
    return RFS_CHECK_OK;
}

static bool rfs_amfi_bypass(void)
{
    char bootargs[2048] = {0};
    size_t len = sizeof(bootargs) - 1;
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) != 0) return false;
    return strstr(bootargs, "amfi_get_out_of_my_way=1") || strstr(bootargs, "amfi_get_out_of_my_way=0x1");
}

static bool rfs_app_is_rosetta(NSRunningApplication *app)
{
#ifdef __arm64__
    return app && app.executableArchitecture == NSBundleExecutableArchitectureX86_64;
#else
    (void) app;
    return false;
#endif
}

static uint32_t rfs_code_signing_flags(NSURL *url)
{
    uint32_t flags = 0;
    if (!url) return flags;

    SecStaticCodeRef code = NULL;
    if (SecStaticCodeCreateWithPath((CFURLRef) url, kSecCSDefaultFlags, &code) == errSecSuccess) {
        CFDictionaryRef info = NULL;
        if (SecCodeCopySigningInformation(code, kSecCSSigningInformation, &info) == errSecSuccess && info) {
            CFNumberRef number = CFDictionaryGetValue(info, kSecCodeInfoFlags);
            if (number) CFNumberGetValue(number, kCFNumberSInt32Type, &flags);
            CFRelease(info);
        }
        CFRelease(code);
    }
    return flags;
}

static char *rfs_unsupported_reason(pid_t pid)
{
    char *reason = NULL;

    @autoreleasepool {
        NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
        NSURL *url = app.bundleURL;
        if (!url) return "it is not an app bundle";

        uint32_t flags = rfs_code_signing_flags(url);
        enum rfs_check_status status = rfs_classify_signing(flags, rfs_app_is_rosetta(app), rfs_amfi_bypass(), NULL);
        if (status == RFS_CHECK_ROSETTA) {
            reason = "it runs under Rosetta";
        } else if (status == RFS_CHECK_NEEDS_AMFI_BYPASS) {
            reason = "its code signature only loads libraries signed by its own team (library-validation); "
                     "add amfi_get_out_of_my_way=1 to the boot-args to allow it";
        }
    }

    return reason;
}

static bool rfs_parse_pid(const char *target, pid_t *out_pid)
{
    if (!target || !*target) return false;
    for (const char *p = target; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
    }
    long value = strtol(target, NULL, 10);
    if (value <= 0 || value > INT_MAX) return false;
    *out_pid = (pid_t) value;
    return true;
}

static NSString *rfs_app_display_name(NSRunningApplication *app, NSURL *url, const char *fallback)
{
    if (app && app.localizedName.length > 0) return app.localizedName;
    if (url) {
        NSString *name = url.lastPathComponent.stringByDeletingPathExtension;
        if (name.length > 0) return name;
    }
    return fallback ? [NSString stringWithUTF8String:fallback] : @"(unknown)";
}

static NSURL *rfs_find_bundle_by_name(NSString *name)
{
    NSString *bundle_name = [name hasSuffix:@".app"] ? name : [name stringByAppendingString:@".app"];
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray<NSString *> *dirs = @[
        @"/Applications",
        @"/System/Applications",
        @"/System/Applications/Utilities",
        @"/System/Library/CoreServices",
        [@"~/Applications" stringByExpandingTildeInPath]
    ];

    for (NSString *dir in dirs) {
        NSString *path = [dir stringByAppendingPathComponent:bundle_name];
        if ([fm fileExistsAtPath:path]) return [NSURL fileURLWithPath:path];
    }
    return nil;
}

static int rfs_check_one(FILE *out, FILE *err, const char *target, bool amfi_bypass)
{
    NSRunningApplication *matched_app = nil;
    NSURL *url = nil;
    NSArray<NSRunningApplication *> *running = [[NSWorkspace sharedWorkspace] runningApplications];

    pid_t pid = 0;
    if (rfs_parse_pid(target, &pid)) {
        matched_app = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
        if (!matched_app) {
            fprintf(err, "yabai: no running app with pid %d\n", pid);
            return 1;
        }
        url = matched_app.bundleURL;
    } else {
        NSString *raw = [NSString stringWithUTF8String:target];
        NSString *expanded = [raw stringByExpandingTildeInPath];
        if ([raw containsString:@"/"] || ([raw hasSuffix:@".app"] && [[NSFileManager defaultManager] fileExistsAtPath:expanded])) {
            if (![[NSFileManager defaultManager] fileExistsAtPath:expanded]) {
                fprintf(err, "yabai: app not found at '%s'\n", target);
                return 1;
            }
            url = [NSURL fileURLWithPath:expanded];
            NSString *standardized = url.URLByStandardizingPath.path;
            for (NSRunningApplication *app in running) {
                if (app.bundleURL && [app.bundleURL.URLByStandardizingPath.path isEqualToString:standardized]) {
                    matched_app = app;
                    break;
                }
            }
        } else {
            NSString *needle = [raw hasSuffix:@".app"] ? raw.stringByDeletingPathExtension : raw;
            for (int pass = 0; pass < 2 && !matched_app; ++pass) {
                for (NSRunningApplication *app in running) {
                    if (pass == 0 && app.activationPolicy != NSApplicationActivationPolicyRegular) continue;
                    NSString *bundle_stem = app.bundleURL.lastPathComponent.stringByDeletingPathExtension;
                    if ((app.localizedName && [app.localizedName caseInsensitiveCompare:needle] == NSOrderedSame) ||
                        (bundle_stem && [bundle_stem caseInsensitiveCompare:needle] == NSOrderedSame)) {
                        matched_app = app;
                        break;
                    }
                }
            }
            url = matched_app ? matched_app.bundleURL : rfs_find_bundle_by_name(raw);
            if (!matched_app && !url) {
                fprintf(err, "yabai: could not find app '%s'\n", target);
                return 1;
            }
        }
    }

    NSString *name = rfs_app_display_name(matched_app, url, target);
    if (!url) {
        fprintf(out, "%s: unsupported (not an app bundle)\n", name.UTF8String);
        return 1;
    }

    uint32_t flags = rfs_code_signing_flags(url);
    bool lib_val = false;
    enum rfs_check_status status = rfs_classify_signing(flags, rfs_app_is_rosetta(matched_app), amfi_bypass, &lib_val);

    if (status == RFS_CHECK_OK) {
        if (lib_val) {
            fprintf(out, "%s: ready (library-validation bypassed by amfi_get_out_of_my_way=1)\n", name.UTF8String);
        } else {
            fprintf(out, "%s: ready\n", name.UTF8String);
        }
        return 0;
    }
    if (status == RFS_CHECK_NEEDS_AMFI_BYPASS) {
        fprintf(out, "%s: requires amfi_get_out_of_my_way=1 in boot-args (library-validation)\n", name.UTF8String);
        return 1;
    }

    fprintf(out, "%s: unsupported (runs under Rosetta)\n", name.UTF8String);
    return 1;
}

int rfs_check_stream(FILE *out, FILE *err, const char *target)
{
    int result = 0;

    @autoreleasepool {
        bool amfi_bypass = rfs_amfi_bypass();
        if (target) {
            return rfs_check_one(out, err, target, amfi_bypass);
        }

        fprintf(out, "boot-args amfi_get_out_of_my_way=1: %s\n", amfi_bypass ? "set" : "not set");

        NSMutableArray<NSString *> *ready = [NSMutableArray array];
        NSMutableArray<NSString *> *needs_amfi = [NSMutableArray array];
        NSMutableArray<NSString *> *unsupported = [NSMutableArray array];
        NSMutableSet<NSString *> *seen = [NSMutableSet set];

        for (NSRunningApplication *app in [[NSWorkspace sharedWorkspace] runningApplications]) {
            if (app.activationPolicy != NSApplicationActivationPolicyRegular) continue;
            NSURL *url = app.bundleURL;
            if (!url) continue;
            NSString *path = url.URLByStandardizingPath.path;
            if ([seen containsObject:path]) continue;
            [seen addObject:path];

            NSString *name = rfs_app_display_name(app, url, NULL);
            uint32_t flags = rfs_code_signing_flags(url);
            bool lib_val = false;
            enum rfs_check_status status = rfs_classify_signing(flags, rfs_app_is_rosetta(app), amfi_bypass, &lib_val);

            if (status == RFS_CHECK_OK) {
                [ready addObject:lib_val ? [NSString stringWithFormat:@"%@ (library-validation)", name] : name];
            } else if (status == RFS_CHECK_NEEDS_AMFI_BYPASS) {
                [needs_amfi addObject:name];
            } else {
                [unsupported addObject:[NSString stringWithFormat:@"%@ (runs under Rosetta)", name]];
            }
        }

        SEL cmp = @selector(localizedCaseInsensitiveCompare:);
        [ready sortUsingSelector:cmp];
        [needs_amfi sortUsingSelector:cmp];
        [unsupported sortUsingSelector:cmp];

        if (ready.count > 0) {
            fprintf(out, "\nReady:\n");
            for (NSString *entry in ready) fprintf(out, "  %s\n", entry.UTF8String);
        }

        if (needs_amfi.count > 0) {
            fprintf(out, "\nRequires amfi_get_out_of_my_way=1 in boot-args (library-validation):\n");
            for (NSString *entry in needs_amfi) fprintf(out, "  %s\n", entry.UTF8String);
        }

        if (unsupported.count > 0) {
            fprintf(out, "\nUnsupported:\n");
            for (NSString *entry in unsupported) fprintf(out, "  %s\n", entry.UTF8String);
        }
    }

    return result;
}

int rfs_check(const char *target)
{
    return rfs_check_stream(stdout, stderr, target);
}

static void rfs_post(pid_t pid, const char *format, ...)
{
    char command[64];
    va_list args;
    va_start(args, format);
    vsnprintf(command, sizeof(command), format, args);
    va_end(args);

    CFStringRef name = CFStringCreateWithFormat(NULL, NULL, CFSTR(RFS_CHANNEL_FMT), pid);
    CFStringRef object = CFStringCreateWithCString(NULL, command, kCFStringEncodingUTF8);
    CFNotificationCenterPostNotification(CFNotificationCenterGetDistributedCenter(), name, object, NULL, true);
    CFRelease(object);
    CFRelease(name);
}

static void rfs_send_window_configuration(struct window *window);

static void rfs_send_window_configurations(struct application *application)
{
    table_for (struct window *window, g_window_manager.window, {
        if (window->application == application) rfs_send_window_configuration(window);
    })
}

static void rfs_send_configuration(struct application *application)
{
    struct rfs_options options = { g_rfs_defaults.menubar, g_rfs_defaults.dock };
    if (application->rfs_options.menubar) options.menubar = application->rfs_options.menubar;
    if (application->rfs_options.dock)    options.dock    = application->rfs_options.dock;

    rfs_post(application->pid, "configure %d %d %d", options.menubar - 1, options.dock - 1, g_rfs_defaults.titlebar == RULE_PROP_OFF);
}

//
// NOTE: a titlebar rule targets the window it matched; a window without one follows the app default.
//
static void rfs_send_window_configuration(struct window *window)
{
    if (window->rfs_titlebar) {
        rfs_post(window->application->pid, "configure-window %u %d", window->id, window->rfs_titlebar == RULE_PROP_OFF);
    } else {
        rfs_post(window->application->pid, "configure-window %u default", window->id);
    }
}

struct rfs_load_attempt
{
    pid_t pid;
    uint64_t generation;
};

static void rfs_schedule_load_timeout(pid_t pid, uint64_t generation)
{
    if (!g_event_loop.is_running) return;

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        struct rfs_load_result *result = malloc(sizeof(struct rfs_load_result));
        if (!result) return;
        result->pid = pid;
        result->generation = generation;
        result->status = RFS_LOAD_TIMEOUT;
        event_loop_post(&g_event_loop, RFS_LOAD_RESULT, result, 0);
    });
}

static void rfs_schedule_load_start(pid_t pid, uint64_t generation)
{
    if (!g_event_loop.is_running) return;

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        struct rfs_load_result *result = malloc(sizeof(struct rfs_load_result));
        if (!result) return;
        result->pid = pid;
        result->generation = generation;
        result->status = RFS_LOAD_START;
        event_loop_post(&g_event_loop, RFS_LOAD_RESULT, result, 0);
    });
}

static void *rfs_load_worker(void *context)
{
    struct rfs_load_attempt *attempt = context;

    char cmd[128];
    snprintf(cmd, sizeof(cmd), "sudo -n yabai --load-rfs %d >/dev/null 2>&1; echo $?", attempt->pid);

    char status[16] = {0};
    FILE *handle = popen(cmd, "r");
    if (handle) {
        fgets(status, sizeof(status), handle);
        pclose(handle);
    }

    struct rfs_load_result *result = malloc(sizeof(struct rfs_load_result));
    if (result) {
        result->pid = attempt->pid;
        result->generation = attempt->generation;
        result->status = (status[0] == '0' && status[1] == '\n') ? RFS_LOAD_OK : RFS_LOAD_FAILED;
        event_loop_post(&g_event_loop, RFS_LOAD_RESULT, result, 0);
    }

    free(attempt);
    return NULL;
}

static void rfs_start_loader(struct application *application, uint64_t generation)
{
    struct rfs_load_attempt *attempt = malloc(sizeof(struct rfs_load_attempt));
    if (!attempt) {
        application->rfs_state = RFS_STATE_FAILED;
        debug("%s: could not allocate real-fullscreen loader state for %s (%d)\n", __FUNCTION__, application->name, application->pid);
        return;
    }
    attempt->pid = application->pid;
    attempt->generation = generation;

    pthread_t thread;
    int error = pthread_create(&thread, NULL, rfs_load_worker, attempt);
    if (error != 0) {
        free(attempt);
        application->rfs_state = RFS_STATE_FAILED;
        debug("%s: could not start real-fullscreen loader for %s (%d): %s\n", __FUNCTION__, application->name, application->pid, strerror(error));
        return;
    }
    pthread_detach(thread);
}

//
// NOTE: the daemon ignores SIGCHLD, so the exit status of the loader is lost to waitpid; the shell
// prints it instead. A payload that is already loaded (yabai restarted) answers the hello right away.
//
char *rfs_load(struct application *application)
{
    if (application->rfs_rule == RULE_PROP_OFF) return "real-fullscreen is turned off for this app by a rule";
    if (application->rfs_state == RFS_STATE_LOADING || application->rfs_state == RFS_STATE_LOADED) return NULL;
    if (application->rfs_state == RFS_STATE_FAILED) return "real-fullscreen could not be loaded into this app";

    if (application->rfs_support == RFS_SUPPORT_UNKNOWN) {
        application->rfs_reason = rfs_unsupported_reason(application->pid);
        application->rfs_support = application->rfs_reason ? RFS_SUPPORT_NO : RFS_SUPPORT_YES;
    }

    if (application->rfs_support == RFS_SUPPORT_NO) return application->rfs_reason;

    application->rfs_state = RFS_STATE_LOADING;
    uint64_t generation = ++application->rfs_load_generation;
    rfs_post(application->pid, "hello");

    rfs_schedule_load_start(application->pid, generation);
    rfs_schedule_load_timeout(application->pid, generation);

    return NULL;
}

char *rfs_toggle_window(struct window *window)
{
    struct application *application = window->application;
    window->rfs_suspended = false;

    // NOTE: a toggle by hand tries again after a failed load, a rule does not.
    if (application->rfs_state == RFS_STATE_FAILED) application->rfs_state = RFS_STATE_NONE;

    char *error = rfs_load(application);
    if (error) return error;

    if (application->rfs_state == RFS_STATE_LOADED) {
        rfs_post(application->pid, "enable");
        rfs_post(application->pid, "toggle %u", window->id);
    } else {
        application->rfs_pending_wid = window->id;
    }

    return NULL;
}

static void rfs_reset_above_window(struct window *window)
{
    if (!window || !window->rfs_above_wid) return;
    int layer = window->rfs_above_layer;
    window->rfs_above_wid = 0;
    window->rfs_above_layer = LAYER_AUTO;
    window_manager_set_window_layer(window, layer);
}

static void rfs_clear_suspended_windows_for_application(struct application *application)
{
    table_for (struct window *window, g_window_manager.window, {
        if (window->application == application) window->rfs_suspended = false;
    })
}

static void rfs_reset_above_windows_for_application(struct application *application)
{
    table_for (struct window *window, g_window_manager.window, {
        if (!window->rfs_above_wid) continue;
        struct window *rfs_window = window_manager_find_window(&g_window_manager, window->rfs_above_wid);
        if (!rfs_window || rfs_window->application == application) rfs_reset_above_window(window);
    })
}

void rfs_did_leave_real_fullscreen(struct window *window)
{
    if (!window) return;
    table_for (struct window *candidate, g_window_manager.window, {
        if (candidate->rfs_above_wid == window->id) rfs_reset_above_window(candidate);
    })
}

void rfs_did_load(pid_t pid)
{
    struct application *application = window_manager_find_application(&g_window_manager, pid);
    if (!application) return;

    debug("%s: real-fullscreen loaded into %s (%d)\n", __FUNCTION__, application->name, pid);
    application->rfs_state = RFS_STATE_LOADED;
    if (application->rfs_rule == RULE_PROP_OFF) {
        application->rfs_pending_wid = 0;
        rfs_clear_suspended_windows_for_application(application);
        rfs_reset_above_windows_for_application(application);
        rfs_post(pid, "disable");
    } else {
        rfs_post(pid, "enable");
        rfs_send_configuration(application);
        rfs_send_window_configurations(application);

        if (application->rfs_pending_wid) {
            if (window_manager_find_window(&g_window_manager, application->rfs_pending_wid)) {
                rfs_post(pid, "toggle %u", application->rfs_pending_wid);
            }
            application->rfs_pending_wid = 0;
        }
    }
}

void rfs_did_finish_load(struct rfs_load_result *result)
{
    struct application *application = window_manager_find_application(&g_window_manager, result->pid);
    if (!application) return;
    if (result->generation != application->rfs_load_generation) return;
    if (application->rfs_state != RFS_STATE_LOADING) return;

    if (result->status == RFS_LOAD_START) {
        rfs_start_loader(application, result->generation);
        return;
    }

    if (result->status == RFS_LOAD_OK) return;

    application->rfs_state = RFS_STATE_FAILED;
    application->rfs_pending_wid = 0;
    debug("%s: real-fullscreen load %s for %s (%d)\n", __FUNCTION__, result->status == RFS_LOAD_TIMEOUT ? "timed out" : "failed", application->name, application->pid);
}

//
// NOTE: a titlebar rule belongs to the window it matched, so only menubar and dock are app wide.
//
void rfs_apply_window_titlebar(struct window *window, int titlebar, bool one_shot)
{
    if (!window) return;
    one_shot = one_shot && titlebar != RULE_PROP_UD;
    bool changed = window->rfs_titlebar != titlebar;
    if (!changed && window->rfs_titlebar_oneshot == one_shot) return;
    window->rfs_titlebar = titlebar;
    window->rfs_titlebar_oneshot = one_shot;
    if (!changed) return;

    struct application *application = window->application;
    if (application && application->rfs_state == RFS_STATE_LOADED) rfs_send_window_configuration(window);
}

void rfs_apply_rule_effects(struct application *application, struct rule_effects *effects)
{
    bool changed = false;
    if (effects->rfs_menubar)  { application->rfs_options.menubar  = effects->rfs_menubar;  changed = true; }
    if (effects->rfs_dock)     { application->rfs_options.dock     = effects->rfs_dock;     changed = true; }
    if (effects->real_fullscreen) {
        application->rfs_rule = effects->real_fullscreen;
        application->rfs_rule_oneshot = effects->real_fullscreen_oneshot;
    }

    if (application->rfs_rule == RULE_PROP_OFF) {
        application->rfs_pending_wid = 0;
        rfs_clear_suspended_windows_for_application(application);
        rfs_reset_above_windows_for_application(application);
        rfs_post(application->pid, "disable");
        return;
    }

    if (application->rfs_rule == RULE_PROP_ON && application->rfs_state == RFS_STATE_NONE) {
        char *error = rfs_load(application);
        if (error) debug("%s: %s: %s\n", __FUNCTION__, application->name, error);
    } else if (application->rfs_rule == RULE_PROP_ON && application->rfs_state == RFS_STATE_LOADED) {
        rfs_post(application->pid, "enable");
        if (changed) rfs_send_configuration(application);
    } else if (changed && application->rfs_state == RFS_STATE_LOADED) {
        rfs_send_configuration(application);
    }
}

void rfs_recompute_rule_off(void)
{
    table_for (struct application *application, g_window_manager.application, {
        // NOTE: a one-shot rule is gone after its use, so the others say nothing about it.
        if (application->rfs_rule != RULE_PROP_OFF || application->rfs_rule_oneshot) continue;

        bool still_off = false;
        table_for (struct window *window, g_window_manager.window, {
            if (still_off || window->application != application || !window->is_root) continue;
            char *window_title = window_title_ts(window);
            char *window_role = window_role_ts(window);
            char *window_subrole = window_subrole_ts(window);
            for (int i = 0; i < buf_len(g_window_manager.rules); ++i) {
                struct rule *rule = &g_window_manager.rules[i];
                if (rule_check_flag(rule, RULE_ONE_SHOT)) continue;
                if (rule->effects.real_fullscreen != RULE_PROP_OFF) continue;
                if (!window_manager_rule_matches_window(rule, window, window_title, window_role, window_subrole)) continue;
                still_off = true;
                break;
            }
        })

        if (still_off) continue;

        application->rfs_rule = RULE_PROP_UD;
        application->rfs_pending_wid = 0;
        rfs_clear_suspended_windows_for_application(application);
        rfs_post(application->pid, "enable");
        rfs_send_configuration(application);
    })
}

void rfs_recompute_titlebars(void)
{
    table_for (struct window *window, g_window_manager.window, {
        if (!window->is_root) continue;
        char *window_title = window_title_ts(window);
        char *window_role = window_role_ts(window);
        char *window_subrole = window_subrole_ts(window);
        int titlebar = RULE_PROP_UD;

        for (int i = 0; i < buf_len(g_window_manager.rules); ++i) {
            struct rule *rule = &g_window_manager.rules[i];
            if (rule_check_flag(rule, RULE_ONE_SHOT)) continue;
            if (!window_manager_rule_matches_window(rule, window, window_title, window_role, window_subrole)) continue;
            if (rule->effects.rfs_titlebar) titlebar = rule->effects.rfs_titlebar;
        }

        // NOTE: a one-shot titlebar override has no rule left to re-match here, so keep it.
        if (titlebar == RULE_PROP_UD && window->rfs_titlebar_oneshot) continue;
        rfs_apply_window_titlebar(window, titlebar, false);
    })
}

void rfs_reconfigure_all(void)
{
    table_for (struct application *application, g_window_manager.application, {
        if (application->rfs_state == RFS_STATE_LOADED) rfs_send_configuration(application);
    })
}

void rfs_did_focus_window(struct window *window)
{
    if (!window || !window->application) return;
    if (!window->is_root) return;

    // NOTE: an above window only stays there while it has focus.
    table_for (struct window *candidate, g_window_manager.window, {
        if (candidate != window && candidate->rfs_above_wid) rfs_reset_above_window(candidate);
    })

    if (window->rfs_suspended) {
        window->rfs_suspended = false;
        if (!window_check_flag(window, WINDOW_REAL_FULLSCREEN)) rfs_post(window->application->pid, "toggle %u", window->id);
        return;
    }

    if (g_rfs_new_window != RFS_NEW_WINDOW_SUSPEND) return;
    if (window_check_flag(window, WINDOW_REAL_FULLSCREEN) || window_check_flag(window, WINDOW_FLOAT)) return;

    uint64_t focused_space = window_space(window->id);
    table_for (struct window *candidate, g_window_manager.window, {
        if (candidate == window || !window_check_flag(candidate, WINDOW_REAL_FULLSCREEN)) continue;
        struct application *active = candidate->application;
        if (!active || active->rfs_state != RFS_STATE_LOADED || candidate->rfs_suspended) continue;
        if (focused_space && window_space(candidate->id) && focused_space != window_space(candidate->id)) continue;
        candidate->rfs_suspended = true;
        rfs_post(active->pid, "toggle %u", candidate->id);
    })
}

static uint64_t rfs_resolve_created_window_space(struct window *window, uint64_t sid)
{
    if (sid) return sid;
    struct view *view = window_manager_find_managed_window(&g_window_manager, window);
    return view ? view->sid : window_space(window->id);
}

void rfs_did_create_window(struct window *window, uint64_t sid)
{
    if (!window || g_rfs_new_window != RFS_NEW_WINDOW_ABOVE) return;
    if (!window->is_root || window_check_flag(window, WINDOW_REAL_FULLSCREEN) || window_check_flag(window, WINDOW_FLOAT)) return;

    sid = rfs_resolve_created_window_space(window, sid);
    if (!sid) return;

    uint32_t rfs_wid = 0;
    table_for (struct window *candidate, g_window_manager.window, {
        if (candidate == window || !window_check_flag(candidate, WINDOW_REAL_FULLSCREEN)) continue;
        uint64_t rfs_space = window_space(candidate->id);
        if (rfs_space && rfs_space != sid) continue;
        rfs_wid = candidate->id;
        break;
    })
    if (!rfs_wid) return;

    window->rfs_above_layer = window->layer;
    if (!window_manager_set_window_layer(window, LAYER_ABOVE)) {
        window->layer = window->rfs_above_layer;
        return;
    }
    window->rfs_above_wid = rfs_wid;
}

void rfs_did_destroy_window(struct window *window)
{
    if (!window) return;
    if (window->application && window->application->rfs_pending_wid == window->id) window->application->rfs_pending_wid = 0;
    rfs_did_leave_real_fullscreen(window);
}

static void rfs_loaded_handler(CFNotificationCenterRef center, void *observer, CFNotificationName name, const void *object, CFDictionaryRef info)
{
    (void) center; (void) observer; (void) name; (void) info;
    if (!object || CFGetTypeID(object) != CFStringGetTypeID()) return;

    pid_t pid = CFStringGetIntValue(object);
    if (pid > 0) event_loop_post(&g_event_loop, RFS_LOADED, (void *)(intptr_t) pid, 0);
}

void rfs_observe(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(), NULL, rfs_loaded_handler, CFSTR(RFS_LOADED_NOTIFICATION), NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
}
