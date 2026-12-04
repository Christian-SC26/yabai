struct rfs_options g_rfs_defaults = { RFS_BAR_HIDE, RFS_BAR_HIDE, RULE_PROP_ON };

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

static bool rfs_amfi_bypass(void)
{
    char bootargs[2048] = {0};
    size_t len = sizeof(bootargs) - 1;
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) != 0) return false;
    return strstr(bootargs, "amfi_get_out_of_my_way=1") || strstr(bootargs, "amfi_get_out_of_my_way=0x1");
}

static char *rfs_unsupported_reason(pid_t pid)
{
    char *reason = NULL;

    @autoreleasepool {
        NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
        NSURL *url = app.bundleURL;
        if (!url) return "it is not an app bundle";

#ifdef __arm64__
        if (app.executableArchitecture == NSBundleExecutableArchitectureX86_64) return "it runs under Rosetta";
#endif

        uint32_t flags = 0;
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

        if (!rfs_signing_allows_payload(flags, rfs_amfi_bypass())) {
            reason = "its code signature only loads libraries signed by its own team (library-validation); "
                     "add amfi_get_out_of_my_way=1 to the boot-args to allow it";
        }
    }

    return reason;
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

static void rfs_send_configuration(struct application *application)
{
    struct rfs_options options = g_rfs_defaults;
    if (application->rfs_options.menubar)  options.menubar  = application->rfs_options.menubar;
    if (application->rfs_options.dock)     options.dock     = application->rfs_options.dock;
    if (application->rfs_options.titlebar) options.titlebar = application->rfs_options.titlebar;

    rfs_post(application->pid, "configure %d %d %d", options.menubar - 1, options.dock - 1, options.titlebar == RULE_PROP_OFF);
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

    rfs_post(application->pid, "hello");

    char cmd[128];
    snprintf(cmd, sizeof(cmd), "sudo -n yabai --load-rfs %d >/dev/null 2>&1; echo $?", application->pid);

    char status[16] = {0};
    FILE *handle = popen(cmd, "r");
    if (handle) {
        fgets(status, sizeof(status), handle);
        pclose(handle);
    }

    if (status[0] != '0' || status[1] != '\n') {
        application->rfs_state = RFS_STATE_FAILED;
        debug("%s: could not load real-fullscreen into %s (%d), exit status %s\n", __FUNCTION__, application->name, application->pid, status);
        return "could not load real-fullscreen into this app: 'sudo yabai --load-rfs <pid>' must be allowed without a password, "
               "and the scripting-addition must be up to date (sudo yabai --load-sa)";
    }

    application->rfs_state = RFS_STATE_LOADING;
    return NULL;
}

char *rfs_toggle_window(struct window *window)
{
    struct application *application = window->application;

    // NOTE: a toggle by hand tries again after a failed load, a rule does not.
    if (application->rfs_state == RFS_STATE_FAILED) application->rfs_state = RFS_STATE_NONE;

    char *error = rfs_load(application);
    if (error) return error;

    if (application->rfs_state == RFS_STATE_LOADED) {
        rfs_post(application->pid, "toggle %d", window->id);
    } else {
        application->rfs_pending_wid = window->id;
    }

    return NULL;
}

void rfs_did_load(pid_t pid)
{
    struct application *application = window_manager_find_application(&g_window_manager, pid);
    if (!application) return;

    debug("%s: real-fullscreen loaded into %s (%d)\n", __FUNCTION__, application->name, pid);
    application->rfs_state = RFS_STATE_LOADED;
    rfs_send_configuration(application);

    if (application->rfs_pending_wid) {
        rfs_post(pid, "toggle %d", application->rfs_pending_wid);
        application->rfs_pending_wid = 0;
    }
}

void rfs_apply_rule_effects(struct application *application, struct rule_effects *effects)
{
    bool changed = false;
    if (effects->rfs_menubar)  { application->rfs_options.menubar  = effects->rfs_menubar;  changed = true; }
    if (effects->rfs_dock)     { application->rfs_options.dock     = effects->rfs_dock;     changed = true; }
    if (effects->rfs_titlebar) { application->rfs_options.titlebar = effects->rfs_titlebar; changed = true; }
    if (effects->real_fullscreen) application->rfs_rule = effects->real_fullscreen;

    if (application->rfs_rule == RULE_PROP_ON && application->rfs_state == RFS_STATE_NONE) {
        char *error = rfs_load(application);
        if (error) debug("%s: %s: %s\n", __FUNCTION__, application->name, error);
    } else if (changed && application->rfs_state == RFS_STATE_LOADED) {
        rfs_send_configuration(application);
    }
}

void rfs_reconfigure_all(void)
{
    table_for (struct application *application, g_window_manager.application, {
        if (application->rfs_state == RFS_STATE_LOADED) rfs_send_configuration(application);
    })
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
