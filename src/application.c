extern struct event_loop g_event_loop;
extern volatile bool __pending_window_focus;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
static OBSERVER_CALLBACK(application_notification_handler)
{
    if (CFEqual(notification, kAXCreatedNotification)) {
        //
        // NOTE: Asking the application for the window id blocks until it answers or the
        // AX timeout expires. Keep that off the event loop so a busy application creating
        // many elements cannot hold up commands and space changes.
        //
        CFRetain(element);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            uint32_t window_id = ax_window_id(element);
            if (window_id) {
                event_loop_post(&g_event_loop, WINDOW_CREATED, (void *) element, (int) window_id);
            } else {
                CFRelease(element);
            }
        });
    } else if (CFEqual(notification, kAXFocusedWindowChangedNotification)) {
        __atomic_store_n(&__pending_window_focus, true, __ATOMIC_RELEASE);
        event_loop_post(&g_event_loop, WINDOW_FOCUSED, (void *)(intptr_t) ax_window_id(element), 0);
    } else if (CFEqual(notification, ax_application_notification[AX_APPLICATION_WINDOW_FOCUSED_TAB_INDEX])) {
        event_loop_post(&g_event_loop, TABBED_WINDOW_FOCUSED, (void *) CFRetain(element), (int) ax_window_id(element));
    } else if (CFEqual(notification, kAXWindowMovedNotification)) {
        event_loop_post(&g_event_loop, WINDOW_MOVED, (void *)(intptr_t) ax_window_id(element), 0);
    } else if (CFEqual(notification, kAXWindowResizedNotification)) {
        event_loop_post(&g_event_loop, WINDOW_RESIZED, (void *)(intptr_t) ax_window_id(element), 0);
    } else if (CFEqual(notification, kAXTitleChangedNotification)) {
        event_loop_post(&g_event_loop, WINDOW_TITLE_CHANGED, (void *)(intptr_t) ax_window_id(element), 0);
    } else if (CFEqual(notification, kAXMenuOpenedNotification)) {
        event_loop_post(&g_event_loop, MENU_OPENED, (void *)(intptr_t)((struct application *) context)->pid, 0);
    } else if (CFEqual(notification, kAXMenuClosedNotification)) {
        event_loop_post(&g_event_loop, MENU_CLOSED, (void *)(intptr_t)((struct application *) context)->pid, 0);
    } else if (CFEqual(notification, kAXWindowMiniaturizedNotification)) {
        event_loop_post(&g_event_loop, WINDOW_MINIMIZED, context, 0);
    } else if (CFEqual(notification, kAXWindowDeminiaturizedNotification)) {
        event_loop_post(&g_event_loop, WINDOW_DEMINIMIZED, context, 0);
    } else if (CFEqual(notification, kAXUIElementDestroyedNotification)) {
        struct window *window = context;

        //
        // NOTE(asmvik): Flag events that are already queued, but not yet processed,
        // so that they will be ignored; the memory we allocated is still valid and will
        // be freed when this event is handled.
        //

        if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, NULL)) return;

        event_loop_post(&g_event_loop, WINDOW_DESTROYED, window, 0);
    }
}
#pragma clang diagnostic pop

bool application_observe(struct application *application)
{
    if (AXObserverCreate(application->pid, application_notification_handler, &application->observer_ref) == kAXErrorSuccess) {
        for (int i = 0; i < array_count(ax_application_notification); ++i) {
            AXError result = AXObserverAddNotification(application->observer_ref, application->ref, ax_application_notification[i], application);
            if (result == kAXErrorSuccess || result == kAXErrorNotificationAlreadyRegistered) {
                application->notification |= 1 << i;
            } else {
                debug("%s: error '%s' for application '%s' and notification '%s'\n", __FUNCTION__, ax_error_str[-result], application->name, ax_application_notification_str[i]);

                //
                // NOTE: an application that hangs lets every request run into the timeout, and all other events wait
                // for it. It has to be observed again later anyway, so do not ask for the remaining notifications.
                //

                if (result == kAXErrorCannotComplete) {
                    application->ax_retry = true;
                    break;
                }
            }
        }

        application->is_observing = true;
        CFRunLoopAddSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(application->observer_ref), kCFRunLoopDefaultMode);
    }

    return (application->notification & AX_APPLICATION_ALL) == AX_APPLICATION_ALL;
}

void application_unobserve(struct application *application)
{
    if (application->is_observing) {
        for (int i = 0; i < array_count(ax_application_notification); ++i) {
            if (!(application->notification & (1 << i))) continue;

            AXObserverRemoveNotification(application->observer_ref, application->ref, ax_application_notification[i]);
            application->notification &= ~(1 << i);
        }

        application->is_observing = false;
        CFRunLoopSourceInvalidate(AXObserverGetRunLoopSource(application->observer_ref));
        CFRelease(application->observer_ref);
    }
}

uint32_t application_main_window(struct application *application)
{
    CFTypeRef window_ref = NULL;
    AXUIElementCopyAttributeValue(application->ref, kAXMainWindowAttribute, &window_ref);
    if (!window_ref) return 0;

    uint32_t window_id = ax_window_id(window_ref);
    CFRelease(window_ref);

    return window_id;
}

uint32_t application_focused_window(struct application *application)
{
    CFTypeRef window_ref = NULL;
    AXUIElementCopyAttributeValue(application->ref, kAXFocusedWindowAttribute, &window_ref);
    if (!window_ref) return 0;

    uint32_t window_id = ax_window_id(window_ref);
    CFRelease(window_ref);

    return window_id;
}

bool application_is_frontmost(struct application *application)
{
    ProcessSerialNumber psn = {0};
    _SLPSGetFrontProcess(&psn);
    return psn_equals(&psn, &application->psn);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
bool application_is_hidden(struct application *application)
{
    return IsProcessVisible(&application->psn) == 0;
}
#pragma clang diagnostic pop

CFArrayRef application_window_list(struct application *application)
{
    CFTypeRef window_list_ref = NULL;
    AXUIElementCopyAttributeValue(application->ref, kAXWindowsAttribute, &window_list_ref);
    return window_list_ref;
}

struct application *application_create(struct process *process)
{
    struct application *application = malloc(sizeof(struct application));
    memset(application, 0, sizeof(struct application));

    application->ref = AXUIElementCreateApplication(process->pid);
    application->psn = process->psn;
    application->pid = process->pid;
    application->name = process->name;
    application->is_hidden = application_is_hidden(application);
    SLSGetConnectionIDForPSN(g_connection, &application->psn, &application->connection);

    return application;
}

CGImageRef application_icon(struct application *application)
{
    if (!application) return NULL;
    if (application->icon_loaded) return application->icon;

    if (application->pid <= 0) {
        application->icon_loaded = true;
        return NULL;
    }

    //
    // NOTE: An application that is still launching may not be known to
    // NSRunningApplication yet, or may not have an icon to give. Only a loaded
    // icon is cached, so a later redraw of the stack indicator tries again
    // instead of showing the fallback marker for the life of the application.
    //

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSRunningApplication *running = [NSRunningApplication runningApplicationWithProcessIdentifier:application->pid];
    NSImage *image = running ? [running icon] : nil;
    if (image) {
        NSRect rect = NSMakeRect(0, 0, 64, 64);
        CGImageRef cg = [image CGImageForProposedRect:&rect context:nil hints:nil];
        if (cg) {
            application->icon = CGImageRetain(cg);
            application->icon_loaded = true;
        }
    }
    [pool drain];

    return application->icon;
}

void application_destroy(struct application *application)
{
    if (application->icon) CGImageRelease(application->icon);
    CFRelease(application->ref);
    free(application);
}
