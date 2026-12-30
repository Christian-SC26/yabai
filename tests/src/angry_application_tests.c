#include <ApplicationServices/ApplicationServices.h>
#include <unistd.h>
#include "../../src/application.h"

ANGRY_TEST(createsApplicationInstanceFromCurrentProcess) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    bool ok = ANGRY_ALL(app != NULL, app->pid == pid, app->ref != NULL);
    application_destroy(app);
    ANGRY_ASSERT(ok, "application_create failed to instantiate application from current process");
}

ANGRY_TEST(reportsTestProcessAsNotFrontmost) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    bool is_front = application_is_frontmost(app);
    application_destroy(app);
    ANGRY_ASSERT(!is_front, "expected the test process, which never activates, not to be frontmost");
}

ANGRY_TEST(reportsTestProcessAsNotHidden) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    bool hidden = application_is_hidden(app);
    application_destroy(app);
    ANGRY_ASSERT(!hidden, "expected the test process not to be hidden");
}

ANGRY_TEST(listsNoWindowsForApplicationWithoutWindows) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    CFArrayRef list = application_window_list(app);
    int count = list ? CFArrayGetCount(list) : 0;
    if (list) CFRelease(list);
    application_destroy(app);
    ANGRY_ASSERT(count == 0, "expected no windows for the test process");
}

ANGRY_TEST(reportsNoMainWindowForApplicationWithoutWindows) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    uint32_t wid = application_main_window(app);
    application_destroy(app);
    ANGRY_ASSERT(wid == 0, "expected no main window for the test process");
}

ANGRY_TEST(reportsNoFocusedWindowForApplicationWithoutWindows) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    uint32_t wid = application_focused_window(app);
    application_destroy(app);
    ANGRY_ASSERT(wid == 0, "expected no focused window for the test process");
}

ANGRY_TEST(observesEveryNotificationOfApplication) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    bool observed = application_observe(app);
    application_unobserve(app);
    application_destroy(app);
    ANGRY_ASSERT(observed, "expected every accessibility notification of the application to be observed");
}

ANGRY_TEST(stopsObservingApplicationOnUnobserve) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    application_observe(app);
    application_unobserve(app);
    bool observing = app->is_observing;
    application_destroy(app);
    ANGRY_ASSERT(!observing, "expected the application to be no longer observed");
}

ANGRY_TEST(postsWindowCreatedEventForCreatedNotification) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    g_mock_ax_window = ref;
    CFIndex retain_count = CFGetRetainCount(ref);
    application_notification_handler(NULL, ref, kAXCreatedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = e->type == WINDOW_CREATED && e->param1 == 94091 &&
                  e->context == (void *) ref && CFGetRetainCount(ref) == retain_count + 1;
    g_mock_ax_window = NULL;
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window created event retaining its element and carrying its window id");
}

ANGRY_TEST(postsWindowCreatedBeforeLaterNotificationsForSameWindow) {
    struct application app = { .pid = 4321 };
    AXUIElementRef first = AXUIElementCreateApplication(app.pid);
    AXUIElementRef second = AXUIElementCreateApplication(app.pid + 1);
    g_mock_ax_window = first;
    struct event *before = g_event_loop.tail;
    application_notification_handler(NULL, first, kAXCreatedNotification, &app);
    application_notification_handler(NULL, second, kAXCreatedNotification, &app);
    application_notification_handler(NULL, first, kAXWindowResizedNotification, &app);
    struct event *created_first = before->next;
    struct event *created_second = created_first ? created_first->next : NULL;
    struct event *resized_first = created_second ? created_second->next : NULL;
    bool ordered = ANGRY_ALL(created_first && created_first->type == WINDOW_CREATED && created_first->param1 == 94091,
                             created_second && created_second->type == WINDOW_CREATED && created_second->param1 == 94092,
                             resized_first && resized_first->type == WINDOW_RESIZED && (uint32_t)(intptr_t) resized_first->context == 94091);
    g_mock_ax_window = NULL;
    CFRelease(first);
    CFRelease(second);
    ANGRY_ASSERT(ordered, "expected window creation to keep notification order for each window");
}

ANGRY_TEST(ignoresCreatedNotificationWithoutWindowID) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    g_mock_ax_window = ref;
    g_mock_ax_window_id_zero = true;
    struct event *before = g_event_loop.tail;
    CFIndex retain_count = CFGetRetainCount(ref);
    application_notification_handler(NULL, ref, kAXCreatedNotification, &app);
    bool unchanged = g_event_loop.tail == before && CFGetRetainCount(ref) == retain_count;
    g_mock_ax_window = NULL;
    g_mock_ax_window_id_zero = false;
    CFRelease(ref);
    ANGRY_ASSERT(unchanged, "created notifications without a usable window id must be dropped without retaining the element");
}

ANGRY_TEST(postsWindowFocusedEventForFocusedWindowChange) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXFocusedWindowChangedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = e->type == WINDOW_FOCUSED;
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window focused event to be posted");
}

ANGRY_TEST(postsWindowMovedEventForMovedNotification) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXWindowMovedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = e->type == WINDOW_MOVED;
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window moved event to be posted");
}

ANGRY_TEST(postsWindowResizedEventForResizedNotification) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXWindowResizedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = e->type == WINDOW_RESIZED;
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window resized event to be posted");
}

ANGRY_TEST(postsWindowTitleChangedEventForTitleNotification) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXTitleChangedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = e->type == WINDOW_TITLE_CHANGED;
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window title changed event to be posted");
}

ANGRY_TEST(postsMenuOpenedEventCarryingApplicationPid) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXMenuOpenedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = ANGRY_ALL(e->type == MENU_OPENED, (pid_t)(intptr_t)e->context == app.pid);
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a menu opened event for the application to be posted");
}

ANGRY_TEST(postsMenuClosedEventCarryingApplicationPid) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXMenuClosedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = ANGRY_ALL(e->type == MENU_CLOSED, (pid_t)(intptr_t)e->context == app.pid);
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a menu closed event for the application to be posted");
}

ANGRY_TEST(postsWindowMinimizedEventCarryingContext) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXWindowMiniaturizedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = ANGRY_ALL(e->type == WINDOW_MINIMIZED, e->context == &app);
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window minimized event to be posted");
}

ANGRY_TEST(postsWindowDeminimizedEventCarryingContext) {
    struct application app = { .pid = 4321 };
    AXUIElementRef ref = AXUIElementCreateApplication(app.pid);
    application_notification_handler(NULL, ref, kAXWindowDeminiaturizedNotification, &app);
    struct event *e = angry_last_posted_event();
    bool posted = ANGRY_ALL(e->type == WINDOW_DEMINIMIZED, e->context == &app);
    CFRelease(ref);
    ANGRY_ASSERT(posted, "expected a window deminimized event to be posted");
}

ANGRY_TEST(dispatchesNotificationHandlerForWindowDestroyedNotification) {
    pid_t pid = getpid();
    ProcessSerialNumber psn = {0};
    GetProcessForPID(pid, &psn);
    struct process proc = { .pid = pid, .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    struct window win = { .id = 707 };
    win.id_ptr = &win.id;
    application_notification_handler(NULL, app->ref, kAXUIElementDestroyedNotification, &win);
    application_destroy(app);
    ANGRY_ASSERT(win.id_ptr == NULL, "application_notification_handler failed to nullify window id pointer");
}

ANGRY_TEST(returnsNullIconForNullOrInvalidApplicationPid) {
    struct application app = { .pid = -1 };
    CGImageRef null_icon = application_icon(NULL);
    CGImageRef invalid_icon = application_icon(&app);
    ANGRY_ASSERT_ALL("application_icon must return NULL and mark loaded for invalid pids",
                     null_icon == NULL,
                     invalid_icon == NULL,
                     app.icon_loaded);
}

ANGRY_TEST(retriesIconLoadAfterApplicationWasNotYetRunning) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSArray *finders = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.finder"];
    pid_t finder_pid = [finders count] > 0 ? [finders[0] processIdentifier] : 0;
    [pool drain];

    // NOTE: no process can have this pid, as macOS caps pids far below it.
    struct application app = { .pid = 0x7ffffff0 };
    CGImageRef missing = application_icon(&app);
    bool retried_flag = !app.icon_loaded;

    app.pid = finder_pid;
    CGImageRef loaded = application_icon(&app);
    bool ok = ANGRY_ALL(finder_pid > 0,
                        missing == NULL,
                        retried_flag,
                        loaded != NULL,
                        app.icon_loaded);
    if (app.icon) CGImageRelease(app.icon);
    ANGRY_ASSERT(ok, "application_icon must not cache a failed load, so a later call can still load the icon");
}

ANGRY_TEST(loadsAndCachesApplicationIconForRunningGuiProcess) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSArray *finders = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.finder"];
    pid_t finder_pid = [finders count] > 0 ? [finders[0] processIdentifier] : 0;
    [pool drain];

    struct process proc = { .pid = finder_pid, .name = "Finder" };
    struct application *app = application_create(&proc);
    CGImageRef first = application_icon(app);
    CGImageRef second = application_icon(app);
    bool ok = ANGRY_ALL(finder_pid > 0,
                        first != NULL,
                        first == second,
                        app->icon_loaded,
                        CGImageGetWidth(first) > 0,
                        CGImageGetHeight(first) > 0);
    application_destroy(app);
    ANGRY_ASSERT(ok, "application_icon must load and cache a non-empty CGImage for a running GUI application");
}
