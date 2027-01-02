ANGRY_TEST(updatesApplicationOpenMenusCounterAndAdjustsFfm)
{
    struct application app = { .pid = 1001, .is_hidden = false };
    set_open_menus(&app, 1);
    set_open_menus(&app, 0);
    ANGRY_ASSERT(app.open_menus == 0, "expected open menus count to return to zero");
}

ANGRY_TEST(processesWindowDidReceiveFocusUpdatingWindowManagerState)
{
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    uint32_t saved_unseen = g_window_manager.unseen_focused_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint32_t saved_ffm = g_mouse_state.ffm_window_id;
    struct application app = { .pid = getpid() };
    struct window win = { .id = 5555, .application = &app };
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    bool focused = g_window_manager.focused_window_id == 5555;
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.unseen_focused_window_id = saved_unseen;
    g_window_manager.focused_window_psn = saved_psn;
    g_mouse_state.ffm_window_id = saved_ffm;
    ANGRY_ASSERT(focused, "expected window focus to update focused_window_id");
}

ANGRY_TEST(skipsCursorWarpWhenEitherWindowIsIneligible)
{
    bool saved_mff = g_window_manager.enable_mff;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    uint32_t saved_unseen = g_window_manager.unseen_focused_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint32_t saved_ffm = g_mouse_state.ffm_window_id;

    struct application app = { .pid = getpid() };
    uint32_t wid = angry_test_window();
    struct window win = { .id = wid, .application = &app, .is_eligible = true };
    win.frame = (CGRect) { { 0, 0 }, { 100, 100 } };

    g_window_manager.enable_mff = true;
    g_mock_cursor_location_active = true;
    g_mock_cursor_location = (CGPoint) { 1000, 1000 };
    g_window_manager.focused_window_id = 0;
    g_mouse_state.ffm_window_id = 0;

    g_mock_cursor_warp_count = 0;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    bool eligible_warped = g_mock_cursor_warp_count == 1 &&
                           fabs(g_mock_cursor_warp_point.x - 50.0f) < 1.0f &&
                           fabs(g_mock_cursor_warp_point.y - 50.0f) < 1.0f;

    g_window_manager.focused_window_id = 0;
    g_mock_cursor_warp_count = 0;
    win.is_eligible = false;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    bool entering_ineligible_skipped = g_mock_cursor_warp_count == 0;

    struct window prev = { .id = 5555, .application = &app, .is_eligible = false };
    uint64_t sid = window_space(wid);
    angry_place_window(prev.id, sid);
    angry_place_window(wid, sid);
    table_add(&g_window_manager.window, &prev.id, &prev);
    g_window_manager.focused_window_id = prev.id;
    win.is_eligible = true;
    g_mock_cursor_warp_count = 0;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    bool leaving_ineligible_skipped = g_mock_cursor_warp_count == 0;

    prev.is_eligible = true;
    win.is_eligible = true;
    g_window_manager.focused_window_id = prev.id;
    g_mock_cursor_warp_count = 0;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    bool eligible_to_eligible_warped = g_mock_cursor_warp_count == 1;
    table_remove(&g_window_manager.window, &prev.id);

    g_window_manager.enable_mff = saved_mff;
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.unseen_focused_window_id = saved_unseen;
    g_window_manager.focused_window_psn = saved_psn;
    g_mouse_state.ffm_window_id = saved_ffm;

    ANGRY_ASSERT_ALL("focus moves to or from ineligible windows must not warp the cursor",
                     eligible_warped,
                     entering_ineligible_skipped,
                     leaving_ineligible_skipped,
                     eligible_to_eligible_warped);
}

ANGRY_TEST(initializesAndRunsEventLoopThreadProcessingEvents)
{
    struct event_loop loop = {0};
    bool started = event_loop_begin(&loop);
    event_loop_post(&loop, SYSTEM_WOKE, NULL, 0);
    usleep(1000);
    loop.is_running = false;
    dispatch_semaphore_signal(loop.semaphore);
    pthread_join(loop.thread, NULL);
    dispatch_release(loop.semaphore);
    if (loop.pool.memory) munmap(loop.pool.memory, loop.pool.size + getpagesize());
    ANGRY_ASSERT(started, "expected event_loop_begin to spawn worker thread and process event");
}

static int test_event_loop_take_wakeups(struct event_loop *loop)
{
    int wakeups = 0;
    while (dispatch_semaphore_wait(loop->semaphore, DISPATCH_TIME_NOW) == 0) ++wakeups;
    return wakeups;
}

ANGRY_TEST(usesPrivateEventLoopSemaphore)
{
    sem_unlink("yabai_event_loop_semaphore");
    sem_t *named = sem_open("yabai_event_loop_semaphore", O_CREAT | O_EXCL, 0600, 0);
    bool named_created = named != SEM_FAILED;

    struct event_loop loop = {0};
    bool initialized = event_loop_init(&loop);
    bool wakeups_ok = false;
    bool named_unchanged = false;
    bool events_ok = false;
    if (initialized) {
        event_loop_post(&loop, SYSTEM_WOKE, NULL, 0);
        event_loop_post(&loop, SYSTEM_WOKE, NULL, 7);
        wakeups_ok = test_event_loop_take_wakeups(&loop) == 2;
        named_unchanged = named != SEM_FAILED && sem_trywait(named) == -1;
        struct event *first = loop.head->next;
        struct event *second = first ? first->next : NULL;
        events_ok = first && second && first->param1 == 0 && second->param1 == 7;
        dispatch_release(loop.semaphore);
        munmap(loop.pool.memory, loop.pool.size + getpagesize());
    }

    if (named != SEM_FAILED) {
        sem_close(named);
        sem_unlink("yabai_event_loop_semaphore");
    }

    ANGRY_ASSERT_ALL("event loop must wake through a private semaphore and leave the old named one untouched",
                     named_created,
                     initialized,
                     wakeups_ok,
                     named_unchanged,
                     events_ok);
}


struct test_event_loop_sync_state
{
    pthread_t caller;
    bool ran;
    bool on_event_loop_thread;
};

static bool test_event_loop_sync_callback(void *context)
{
    struct test_event_loop_sync_state *state = context;
    ts_alloc_unaligned(128);
    state->ran = true;
    state->on_event_loop_thread = !pthread_equal(pthread_self(), state->caller);
    return true;
}

ANGRY_TEST(performsSyncWorkOnEventLoopThread)
{
    struct event_loop loop = {0};
    bool started = event_loop_begin(&loop);
    struct test_event_loop_sync_state state = { .caller = pthread_self() };
    bool performed = started && event_loop_perform_sync(&loop, test_event_loop_sync_callback, &state);
    bool temp_reset = g_temp_storage.used == 0;
    if (started) {
        loop.is_running = false;
        dispatch_semaphore_signal(loop.semaphore);
        pthread_join(loop.thread, NULL);
        dispatch_release(loop.semaphore);
        munmap(loop.pool.memory, loop.pool.size + getpagesize());
    }
    ANGRY_ASSERT_ALL("event_loop_perform_sync must run work on the event loop thread, flush and reset after it, and return its result",
                     started,
                     performed,
                     state.ran,
                     state.on_event_loop_thread,
                     temp_reset);
}

ANGRY_TEST(refusesSyncWorkWhenEventLoopNotRunning)
{
    struct event_loop loop = {0};
    struct test_event_loop_sync_state state = { .caller = pthread_self() };
    bool performed = event_loop_perform_sync(&loop, test_event_loop_sync_callback, &state);
    ANGRY_ASSERT_ALL("sync work must not run or hang before the event loop starts",
                     !performed,
                     !state.ran);
}

static void *test_event_loop_idle_thread(void *context)
{
    dispatch_semaphore_t release = context;
    dispatch_semaphore_wait(release, DISPATCH_TIME_FOREVER);
    return NULL;
}

ANGRY_TEST(returnsFalseWhenSyncEventCannotBeQueued)
{
    dispatch_semaphore_t release = dispatch_semaphore_create(0);
    pthread_t idle = pthread_self();
    bool thread_started = pthread_create(&idle, NULL, test_event_loop_idle_thread, release) == 0;

    struct event_loop loop = {0};
    memory_pool_init(&loop.pool, KILOBYTES(16));
    loop.head = memory_pool_push(&loop.pool, sizeof(struct event));
    loop.head->next = NULL;
    loop.tail = loop.head;
    loop.semaphore = dispatch_semaphore_create(0);
    loop.thread = idle;
    loop.is_running = true;

    pthread_t saved_mouse_thread = g_mouse_state.thread;
    g_mouse_state.thread = pthread_self();
    int limit = (int)(loop.pool.size / sizeof(struct event)) - 4;
    bool filled = true;
    for (int i = 0; i < limit; ++i) {
        filled &= event_loop_post(&loop, SYSTEM_WOKE, NULL, i);
    }
    bool dropped_reported = !event_loop_post(&loop, SYSTEM_WOKE, NULL, 0);

    struct test_event_loop_sync_state state = { .caller = pthread_self() };
    bool performed = event_loop_perform_sync(&loop, test_event_loop_sync_callback, &state);

    g_mouse_state.thread = saved_mouse_thread;
    if (thread_started) {
        dispatch_semaphore_signal(release);
        pthread_join(idle, NULL);
    }
    dispatch_release(release);
    dispatch_release(loop.semaphore);
    munmap(loop.pool.memory, loop.pool.size + getpagesize());

    ANGRY_ASSERT_ALL("a full queue must report a dropped event and not leave sync waiting forever",
                     thread_started,
                     filled,
                     dropped_reported,
                     !performed,
                     !state.ran);
}

ANGRY_TEST(handlesApplicationLaunchedEventForTerminatedAndRunningProcess)
{
    struct process term_p = { .pid = 9991, .terminated = true, .name = "term" };
    EVENT_HANDLER_APPLICATION_LAUNCHED(&term_p, 0);
    g_mock_dispatch_after = true;
    struct process unlaunched_p = { .pid = 9992, .name = "unlaunched", .ns_application = NULL };
    EVENT_HANDLER_APPLICATION_LAUNCHED(&unlaunched_p, 0);
    g_mock_dispatch_after = false;
    ANGRY_ASSERT(term_p.terminated == true, "expected terminated application to return early");
}

ANGRY_TEST(remembersFrontSwitchOfApplicationNotYetObserved)
{
    struct process p = { .pid = 9994, .name = "front_p" };
    EVENT_HANDLER_APPLICATION_FRONT_SWITCHED(&p, 0);
    bool remembered = window_manager_find_lost_front_switched_event(&g_window_manager, p.pid);
    window_manager_remove_lost_front_switched_event(&g_window_manager, p.pid);
    ANGRY_ASSERT(remembered, "expected the front switch to be kept until the application is observed");
}

ANGRY_TEST(remembersFocusOfWindowNotYetObserved)
{
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    EVENT_HANDLER_WINDOW_FOCUSED((void *)(intptr_t)9996, 0);
    bool remembered = window_manager_find_lost_focused_event(&g_window_manager, 9996);
    window_manager_remove_lost_focused_event(&g_window_manager, 9996);
    g_window_manager.focused_window_request_id = saved_request;
    ANGRY_ASSERT(remembered, "expected the focus event to be kept until the window is observed");
}

ANGRY_TEST(dropsViewOfDestroyedSpace)
{
    uint64_t sid = 0x7E572000ULL;
    space_manager_find_view(&g_space_manager, sid);
    EVENT_HANDLER_SLS_SPACE_DESTROYED((void *)(intptr_t)sid, 0);
    ANGRY_ASSERT(table_find(&g_space_manager.view, &sid) == NULL, "expected the view of a destroyed space to be dropped");
}

ANGRY_TEST(removesWindowDestroyedJustBeforeItsApplication)
{
    pid_t pid = 9971;
    struct process *process = calloc(1, sizeof(struct process));
    process->pid = pid;
    process->name = strdup("quits");
    struct application *app = calloc(1, sizeof(struct application));
    app->pid = pid;
    app->name = process->name;
    app->ref = AXUIElementCreateApplication(getpid());
    table_add(&g_window_manager.application, &pid, app);

    // NOTE: the accessibility notification took the id already, and its event is behind the one of the application.
    struct window *win = calloc(1, sizeof(struct window));
    win->id = 9972;
    win->application = app;
    win->notification = AX_WINDOW_ALL;
    window_manager_add_window(&g_window_manager, win);

    EVENT_HANDLER_APPLICATION_TERMINATED(process, 0);
    bool removed = window_manager_find_window(&g_window_manager, 9972) == NULL;
    bool detached = win->application == NULL && !win->notification;
    EVENT_HANDLER_WINDOW_DESTROYED(win, 0);

    ANGRY_ASSERT(removed && detached, "expected a window with a pending destroyed event to be taken from its application first");
}

ANGRY_TEST(keepsResizeGestureMovedAfterDragReturnsNearOrigin)
{
    struct application app = {0};
    struct window win = { .id = 9988, .application = &app, .frame = {{700,400},{400,300}} };
    win.id_ptr = &win.id;
    CGPoint origin = CGPointMake(1000, 700);
    CGPoint far = CGPointMake(1040, 740);
    CGPoint release = CGPointMake(1001, 701);

    g_mouse_state.window = &win;
    g_mouse_state.window_frame = win.frame;
    g_mouse_state.down_location = origin;
    g_mouse_state.origin_location = origin;
    g_mouse_state.resize_applied = false;
    g_mouse_state.direction = HANDLE_RIGHT | HANDLE_BOTTOM;
    g_mouse_state.current_action = MOUSE_MODE_RESIZE;
    g_mouse_state.last_moved_time = 0;

    EVENT_HANDLER_MOUSE_DRAGGED(CGEventCreateMouseEvent(NULL, kCGEventRightMouseDragged, far, kCGMouseButtonRight), 0);
    g_mouse_state.last_moved_time = 0;
    EVENT_HANDLER_MOUSE_DRAGGED(CGEventCreateMouseEvent(NULL, kCGEventRightMouseDragged, release, kCGMouseButtonRight), 0);
    bool moved = mouse_gesture_moved(&g_mouse_state, release);

    g_mouse_state.window = NULL;
    g_mouse_state.current_action = MOUSE_MODE_NONE;
    ANGRY_ASSERT(moved, "expected a resize released at the last drag position to count as moved, even near its origin");
}

ANGRY_TEST(recordsLastFocusedWindowOnSpaceView)
{
    uint64_t sid = 0x7E575101ULL;
    struct view view = { .sid = sid };
    table_add(&g_space_manager.view, &sid, &view);

    struct application app = { .pid = getpid() };
    struct window win = { .id = 95101, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, sid);

    uint32_t saved_focused = g_window_manager.focused_window_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    uint32_t saved_unseen = g_window_manager.unseen_focused_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;

    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    uint32_t recorded = view.last_focused_wid;

    g_window_manager.focused_window_id = saved_focused;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.unseen_focused_window_id = saved_unseen;
    g_window_manager.focused_window_psn = saved_psn;
    struct view *focus_view = table_find(&g_space_manager.view, &sid);
    bool found = focus_view && focus_view->last_focused_wid == win.id;
    while (table_find(&g_space_manager.view, &sid)) table_remove(&g_space_manager.view, &sid);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected focus to remember the last focused window on its space view", recorded == win.id, found);
}

ANGRY_TEST(restoresRememberedFocusedWindowOnSpace)
{
    uint64_t sid = 0x7E575102ULL;
    struct application app = { .pid = getpid() };
    struct window win = { .id = 95102, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, sid);
    uint32_t saved_focused = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 95103;

    bool restored = window_manager_restore_space_focus(&g_window_manager, sid, win.id, 0);
    bool focused = g_mock_front_process_count > 0 && g_mock_front_process_wid == win.id;
    g_window_manager.focused_window_id = saved_focused;
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected a remembered eligible window on the target space to be focused", restored, focused);
}

ANGRY_TEST(clearsPendingFocusRestoreAfterSpaceChange)
{
    uint64_t saved_current = g_space_manager.current_space_id;
    g_space_manager.current_space_id = 0x7E575104ULL;
    g_space_manager.pending_focus_restore_sid = 0x7E575105ULL;
    g_space_manager.pending_focus_restore_wid = 95105;

    space_did_change_restore_focus();
    uint64_t remaining = g_space_manager.pending_focus_restore_sid;
    uint32_t remaining_wid = g_space_manager.pending_focus_restore_wid;

    g_space_manager.current_space_id = saved_current;
    g_space_manager.pending_focus_restore_sid = 0;
    g_space_manager.pending_focus_restore_wid = 0;

    ANGRY_ASSERT_ALL("expected a pending restore for another space to be dropped",
                     remaining == 0,
                     remaining_wid == 95105);
}


ANGRY_TEST(restoresSourceSpaceLastFocusedWindowAfterMinimize)
{
    uint64_t source_sid = 0x7E579101ULL;
    uint64_t other_sid = 0x7E579102ULL;
    struct application app = { .pid = 95110, .name = "focus_source" };
    struct application other_app = { .pid = 95111, .name = "focus_other" };
    AXUIElementRef mock_ref = (AXUIElementRef) CFSTR("focus-mock");
    struct window source = { .id = 95110, .application = &app, .ref = mock_ref };
    struct window target = { .id = 95111, .application = &app, .ref = mock_ref };
    struct window other = { .id = 95112, .application = &other_app, .ref = mock_ref };
    source.id_ptr = &source.id;

    bool saved_focus_restore = g_space_manager.focus_restore;
    uint32_t saved_focused = g_window_manager.focused_window_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    int saved_minimized_count = g_window_manager.minimized_window_count;
    uint32_t saved_minimized_stack[array_count(g_window_manager.minimized_window_stack)];
    memcpy(saved_minimized_stack, g_window_manager.minimized_window_stack, sizeof(saved_minimized_stack));

    table_add(&g_window_manager.window, &source.id, &source);
    table_add(&g_window_manager.window, &target.id, &target);
    table_add(&g_window_manager.window, &other.id, &other);
    angry_place_window(source.id, source_sid);
    angry_place_window(target.id, source_sid);
    angry_place_window(other.id, other_sid);

    struct view *source_view = space_manager_find_view(&g_space_manager, source_sid);
    struct view *other_view = space_manager_find_view(&g_space_manager, other_sid);

    g_mock_ax_window = mock_ref;
    window_manager_record_last_focused_window(target.id);
    window_manager_record_last_focused_window(other.id);
    g_window_manager.focused_window_id = target.id;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &source);

    g_space_manager.focus_restore = true;
    g_window_manager.last_window_id = other.id;
    g_mock_active_space = other_sid;
    g_mock_front_is_test_process = true;

    EVENT_HANDLER_WINDOW_MINIMIZED(&source, 0);

    uint32_t restored = g_mock_front_process_wid;
    bool minimized = window_check_flag(&source, WINDOW_MINIMIZE);

    g_space_manager.focus_restore = saved_focus_restore;
    g_window_manager.focused_window_id = saved_focused;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.minimized_window_count = saved_minimized_count;
    memcpy(g_window_manager.minimized_window_stack, saved_minimized_stack, sizeof(saved_minimized_stack));
    g_mock_ax_window = NULL;
    table_remove(&g_window_manager.window, &source.id);
    table_remove(&g_window_manager.window, &target.id);
    table_remove(&g_window_manager.window, &other.id);
    table_remove(&g_space_manager.view, &source_sid);
    table_remove(&g_space_manager.view, &other_sid);
    view_destroy(source_view);
    free(source_view);
    view_destroy(other_view);
    free(other_view);
    if (source.role) CFRelease(source.role);
    if (source.subrole) CFRelease(source.subrole);
    if (source.identifier) CFRelease(source.identifier);
    if (source.title) CFRelease(source.title);

    ANGRY_ASSERT_ALL("expected minimizing a window to restore the last focused window of the source space, not the other display space's global last window",
                     minimized,
                     restored == target.id,
                     restored != other.id);
}

ANGRY_TEST(restoresPreviousFocusedWindowAfterDestroyedWindow)
{
    uint64_t source_sid = 0x7E579104ULL;
    uint64_t other_sid = 0x7E579105ULL;
    struct application app = { .pid = 95130, .name = "destroy_source" };
    struct application other_app = { .pid = 95131, .name = "destroy_other" };
    struct window target = { .id = 95131, .application = &app };
    struct window other = { .id = 95132, .application = &other_app };
    struct window *source = calloc(1, sizeof(*source));
    source->id = 95130;
    source->application = &app;
    source->id_ptr = &source->id;

    bool saved_focus_restore = g_space_manager.focus_restore;
    uint32_t saved_focused = g_window_manager.focused_window_id;
    uint32_t saved_last = g_window_manager.last_window_id;

    table_add(&g_window_manager.window, &source->id, source);
    table_add(&g_window_manager.window, &target.id, &target);
    table_add(&g_window_manager.window, &other.id, &other);
    angry_place_window(source->id, source_sid);
    angry_place_window(target.id, source_sid);
    angry_place_window(other.id, other_sid);

    struct view *source_view = space_manager_find_view(&g_space_manager, source_sid);
    struct view *other_view = space_manager_find_view(&g_space_manager, other_sid);

    window_manager_record_last_focused_window(target.id);
    window_manager_record_last_focused_window(other.id);
    g_window_manager.focused_window_id = target.id;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, source);

    g_space_manager.focus_restore = true;
    g_window_manager.last_window_id = other.id;
    g_mock_active_space = other_sid;
    g_mock_front_is_test_process = true;

    EVENT_HANDLER_WINDOW_DESTROYED(source, 0);

    uint32_t restored = g_mock_front_process_wid;
    bool removed = window_manager_find_window(&g_window_manager, 95130) == NULL;

    g_space_manager.focus_restore = saved_focus_restore;
    g_window_manager.focused_window_id = saved_focused;
    g_window_manager.last_window_id = saved_last;
    g_mock_ax_window = NULL;
    table_remove(&g_window_manager.window, &target.id);
    table_remove(&g_window_manager.window, &other.id);
    table_remove(&g_space_manager.view, &source_sid);
    table_remove(&g_space_manager.view, &other_sid);
    view_destroy(source_view);
    free(source_view);
    view_destroy(other_view);
    free(other_view);

    ANGRY_ASSERT_ALL("expected destroying the focused window to restore the previous focused window on the source space",
                     removed,
                     restored == target.id,
                     restored != other.id);
}

ANGRY_TEST(recordsLastFocusedWindowOnTabHandover)
{
    uint64_t sid = 0x7E579103ULL;
    struct application app = { .pid = 95120, .name = "tab_handover" };
    struct window from = { .id = 95120, .application = &app, .opacity = 1.0f };
    struct window to = { .id = 95121, .application = &app, .opacity = 1.0f };
    angry_place_window(from.id, sid);
    angry_place_window(to.id, sid);

    uint32_t saved_focused = g_window_manager.focused_window_id;
    window_manager_record_last_focused_window(from.id);
    g_window_manager.focused_window_id = from.id;
    tabbed_window_hand_over_focus(&from, &to);

    bool handed_over = g_window_manager.focused_window_id == to.id;
    struct view *view = table_find(&g_space_manager.view, &sid);
    bool remembered = view && view->last_focused_wid == to.id && view->previous_focused_wid == from.id;

    g_window_manager.focused_window_id = saved_focused;
    if (view) {
        table_remove(&g_space_manager.view, &sid);
        view_destroy(view);
        free(view);
    }

    ANGRY_ASSERT_ALL("expected a tab handover to record the incoming tab as the space's last focused window",
                     handed_over,
                     remembered);
}

ANGRY_TEST(ignoresFencelessLiveResizeStepAfterSplitHasMoved)
{
    struct application app = {0};
    struct window win = { .id = 9989, .application = &app, .frame = {{0,0},{496,300}} };
    win.id_ptr = &win.id;
    struct window_node root = { .split = SPLIT_Y, .ratio = 0.5f, .area = { 0, 0, 1000, 300 } };
    struct window_node left = { .parent = &root, .area = { 0, 0, 496, 300 }, .window_count = 1 };
    struct window_node right = { .parent = &root, .area = { 504, 0, 496, 300 } };
    left.window_list[0] = win.id;
    root.left = &left;
    root.right = &right;
    struct view view = { .layout = VIEW_BSP, .root = &root };
    table_add(&g_window_manager.managed_window, &win.id, &view);

    bool saved_live_resize = g_mouse_state.bsp_live_resize;
    g_mouse_state.bsp_live_resize = true;
    g_mouse_state.window = &win;
    g_mouse_state.window_frame = win.frame;
    g_mouse_state.down_location = CGPointMake(300, 200);
    g_mouse_state.live_resized = false;
    g_mouse_state.direction = HANDLE_RIGHT | HANDLE_BOTTOM;
    g_mouse_state.current_action = MOUSE_MODE_RESIZE;
    g_mouse_state.last_moved_time = 0;

    EVENT_HANDLER_MOUSE_DRAGGED(CGEventCreateMouseEvent(NULL, kCGEventRightMouseDragged, CGPointMake(340, 220), kCGMouseButtonRight), 0);
    g_mouse_state.last_moved_time = 0;
    EVENT_HANDLER_MOUSE_DRAGGED(CGEventCreateMouseEvent(NULL, kCGEventRightMouseDragged, CGPointMake(340, 270), kCGMouseButtonRight), 0);
    float height = win.frame.size.height;

    g_mouse_state.window = NULL;
    g_mouse_state.live_resized = false;
    g_mouse_state.current_action = MOUSE_MODE_NONE;
    g_mouse_state.bsp_live_resize = saved_live_resize;
    table_remove(&g_window_manager.managed_window, &win.id);
    ANGRY_ASSERT(height == 300.0f, "expected a vertical step with no fence to leave the window alone once the split has moved");
}

ANGRY_TEST(entersShowAllWindowsModeOnMissionControlShowAllWindows)
{
    EVENT_HANDLER_MISSION_CONTROL_SHOW_ALL_WINDOWS(NULL, 0);
    ANGRY_ASSERT(g_mission_control_mode == MISSION_CONTROL_MODE_SHOW_ALL_WINDOWS,
                 "expected Mission Control to be in show-all-windows mode");
}

ANGRY_TEST(entersShowFrontWindowsModeOnMissionControlShowFrontWindows)
{
    EVENT_HANDLER_MISSION_CONTROL_SHOW_FRONT_WINDOWS(NULL, 0);
    ANGRY_ASSERT(g_mission_control_mode == MISSION_CONTROL_MODE_SHOW_FRONT_WINDOWS,
                 "expected Mission Control to be in show-front-windows mode");
}

ANGRY_TEST(entersShowDesktopModeOnMissionControlShowDesktop)
{
    EVENT_HANDLER_MISSION_CONTROL_SHOW_DESKTOP(NULL, 0);
    ANGRY_ASSERT(g_mission_control_mode == MISSION_CONTROL_MODE_SHOW_DESKTOP,
                 "expected Mission Control to be in show-desktop mode");
}

ANGRY_TEST(entersShowModeOnMissionControlEnter)
{
    g_mock_dispatch_after = true;
    EVENT_HANDLER_MISSION_CONTROL_ENTER(NULL, 0);
    ANGRY_ASSERT(g_mission_control_mode == MISSION_CONTROL_MODE_SHOW, "expected Mission Control to be in show mode");
}

ANGRY_TEST(leavesMissionControlModeOnExit)
{
    g_mock_dispatch_after = true;
    g_mission_control_mode = MISSION_CONTROL_MODE_SHOW_DESKTOP;
    EVENT_HANDLER_MISSION_CONTROL_EXIT(NULL, 0);
    ANGRY_ASSERT(g_mission_control_mode == MISSION_CONTROL_MODE_INACTIVE, "expected Mission Control to be inactive after it exits");
}

ANGRY_TEST(countsMenuOpenedByObservedApplication)
{
    struct application app = { .pid = 9983, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    EVENT_HANDLER_MENU_OPENED((void *)(intptr_t)app.pid, 0);
    int opened = app.open_menus;
    EVENT_HANDLER_MENU_CLOSED((void *)(intptr_t)app.pid, 0);
    table_remove(&g_window_manager.application, &app.pid);
    ANGRY_ASSERT(opened == 1, "expected an opened menu to be counted for its application");
}

ANGRY_TEST(countsMenuClosedByObservedApplication)
{
    struct application app = { .pid = 9984, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    EVENT_HANDLER_MENU_OPENED((void *)(intptr_t)app.pid, 0);
    EVENT_HANDLER_MENU_CLOSED((void *)(intptr_t)app.pid, 0);
    table_remove(&g_window_manager.application, &app.pid);
    ANGRY_ASSERT(app.open_menus == 0, "expected a closed menu to be uncounted for its application");
}

ANGRY_TEST(keepsOpenMenuCountUntilMenuWindowSeen)
{
    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    event_loop_reset_open_menus();

    struct application app = { .pid = 9985, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    set_open_menus(&app, 1);

    g_mock_menu_window_list_active = true;
    g_mock_menu_window_count = 0;
    menu_count_check();

    bool kept = app.open_menus == 1 && g_window_manager.ffm_mode == FFM_DISABLED;

    table_remove(&g_window_manager.application, &app.pid);
    event_loop_reset_open_menus();
    g_window_manager.ffm_mode = saved_mode;
    g_mock_menu_window_list_active = false;

    ANGRY_ASSERT(kept, "expected the menu count to stay trusted until a popup-menu window was seen on screen");
}

ANGRY_TEST(discardsStaleOpenMenuCountWhenNoMenuIsOnScreen)
{
    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    event_loop_reset_open_menus();

    struct application app = { .pid = 9986, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    set_open_menus(&app, 1);

    g_mock_menu_window_list_active = true;
    g_mock_menu_window_count = 1;
    menu_count_check();
    bool counted_with_menu = app.open_menus == 1 && g_window_manager.ffm_mode == FFM_DISABLED;

    g_mock_menu_window_count = 0;
    menu_count_check();
    bool rate_limited = app.open_menus == 1;

    menu_check_time = read_os_timer() - read_os_freq();
    menu_count_check();
    bool dropped = app.open_menus == 0 && g_window_manager.ffm_mode == FFM_AUTOFOCUS;

    table_remove(&g_window_manager.application, &app.pid);
    event_loop_reset_open_menus();
    g_window_manager.ffm_mode = saved_mode;
    g_mock_menu_window_list_active = false;

    ANGRY_ASSERT_ALL("expected a stale open menu count to be dropped once no menu is on screen",
                     counted_with_menu,
                     rate_limited,
                     dropped);
}

ANGRY_TEST(resetsMenuObservationBetweenEpisodes)
{
    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    event_loop_reset_open_menus();

    struct application app = { .pid = 9987, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    g_mock_menu_window_list_active = true;
    g_mock_menu_window_count = 1;

    set_open_menus(&app, 1);
    menu_count_check();
    bool first_seen = menu_window_seen && app.open_menus == 1;

    set_open_menus(&app, 0);
    bool reset_after_close = !menu_window_seen && g_window_manager.ffm_mode == FFM_AUTOFOCUS && app.open_menus == 0;

    set_open_menus(&app, 1);
    g_mock_menu_window_count = 0;
    menu_check_time = read_os_timer() - read_os_freq();
    menu_count_check();
    bool kept_new_episode = app.open_menus == 1 && g_window_manager.ffm_mode == FFM_DISABLED && !menu_window_seen;

    table_remove(&g_window_manager.application, &app.pid);
    event_loop_reset_open_menus();
    g_window_manager.ffm_mode = saved_mode;
    g_mock_menu_window_list_active = false;

    ANGRY_ASSERT_ALL("expected the seen flag to reset between menu episodes and keep a new episode before its menu maps",
                     first_seen,
                     reset_after_close,
                     kept_new_episode);
}

ANGRY_TEST(discardsUnobservedOpenMenuCountAfterGrace)
{
    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    event_loop_reset_open_menus();

    struct application app = { .pid = 9988, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    set_open_menus(&app, 1);

    g_mock_menu_window_list_active = true;
    g_mock_menu_window_count = 0;
    menu_open_time = read_os_timer() - read_os_freq() * 4;
    menu_check_time = read_os_timer() - read_os_freq();
    menu_count_check();

    bool dropped = app.open_menus == 0 && g_window_manager.ffm_mode == FFM_AUTOFOCUS && !menu_window_seen;

    table_remove(&g_window_manager.application, &app.pid);
    event_loop_reset_open_menus();
    g_window_manager.ffm_mode = saved_mode;
    g_mock_menu_window_list_active = false;

    ANGRY_ASSERT(dropped, "expected an open menu count with no observed popup to expire instead of staying disabled");
}

ANGRY_TEST(restoresFfmModeWhenMenuResetClearsStaleCount)
{
    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    event_loop_reset_open_menus();

    struct application app = { .pid = 9989, .name = "menu_app" };
    table_add(&g_window_manager.application, &app.pid, &app);
    set_open_menus(&app, 1);
    bool disabled = g_window_manager.ffm_mode == FFM_DISABLED;

    event_loop_reset_open_menus();
    bool restored = g_window_manager.ffm_mode == FFM_AUTOFOCUS && app.open_menus == 0 && open_menus == 0;

    table_remove(&g_window_manager.application, &app.pid);
    event_loop_reset_open_menus();
    g_window_manager.ffm_mode = saved_mode;

    ANGRY_ASSERT_ALL("expected resetting a transient menu pause to restore focus follows mouse mode",
                     disabled,
                     restored);
}

ANGRY_TEST(answersConfigQueryReceivedOnDaemonSocket)
{
    int sv[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    char payload[] = "config\0window_gap\0";
    int len = sizeof(payload);
    write(sv[1], &len, sizeof(int));
    write(sv[1], payload, len);
    EVENT_HANDLER_DAEMON_MESSAGE(NULL, sv[0]);
    char expected[32], answer[32] = {0};
    snprintf(expected, sizeof(expected), "%d\n", g_space_manager.window_gap);
    read(sv[1], answer, sizeof(answer) - 1);
    close(sv[1]);
    ANGRY_ASSERT(strcmp(answer, expected) == 0, "expected the daemon to answer with the configured window gap");
}

//
// NOTE: an application with two native tabs on fake spaces of the main display.
// The shown tab is on a space that is not visible; the hidden tab is ordered
// out, and WindowServer still reports the visible space it was last shown on,
// which is what happens when a tabbed window is moved to another space.
//
struct angry_tabbed_application
{
    struct application app;
    struct window shown, hidden;
    uint64_t visible_sid, other_sid;
    pid_t front_pid, last_front_pid;
    uint32_t focused_wid, last_wid;
    bool skip_animation;
};

static void angry_tabbed_application_begin(struct angry_tabbed_application *t, pid_t pid)
{
    t->visible_sid = 0x7E576001ULL;
    t->other_sid = 0x7E576002ULL;
    g_mock_active_space = t->visible_sid;

    t->app = (struct application) { .pid = pid, .name = "tabbed_app", .psn = { 0, (UInt32) pid }, .ref = AXUIElementCreateApplication(pid) };
    t->shown  = (struct window) { .id = 95001, .application = &t->app };
    t->hidden = (struct window) { .id = 95002, .application = &t->app };
    window_set_flag(&t->hidden, WINDOW_TAB_MEMBER);
    angry_place_window(t->shown.id, t->other_sid);
    angry_place_window(t->hidden.id, t->visible_sid);

    table_add(&g_window_manager.application, &t->app.pid, &t->app);
    table_add(&g_window_manager.window, &t->shown.id, &t->shown);
    table_add(&g_window_manager.window, &t->hidden.id, &t->hidden);

    t->front_pid = g_process_manager.front_pid;
    t->last_front_pid = g_process_manager.last_front_pid;
    t->focused_wid = g_window_manager.focused_window_id;
    t->last_wid = g_window_manager.last_window_id;
    t->skip_animation = g_space_manager.skip_window_focus_animation;

    __atomic_store_n(&__last_empty_space_focus_time, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&__last_gesture_time, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture, false, __ATOMIC_RELEASE);
}

static void angry_tabbed_application_end(struct angry_tabbed_application *t)
{
    table_remove(&g_window_manager.window, &t->shown.id);
    table_remove(&g_window_manager.window, &t->hidden.id);
    table_remove(&g_window_manager.application, &t->app.pid);
    CFRelease(t->app.ref);

    g_process_manager.front_pid = t->front_pid;
    g_process_manager.last_front_pid = t->last_front_pid;
    g_window_manager.focused_window_id = t->focused_wid;
    g_window_manager.last_window_id = t->last_wid;
    g_space_manager.skip_window_focus_animation = t->skip_animation;
}

ANGRY_TEST(followsActivatedApplicationToSpaceOfItsShownTab)
{
    struct angry_tabbed_application t;
    angry_tabbed_application_begin(&t, 9978);
    g_space_manager.skip_window_focus_animation = true;

    struct process process = { .pid = t.app.pid, .name = "tabbed_app", .psn = t.app.psn };
    struct angry_sa_server server;
    angry_sa_server_begin(&server);
    EVENT_HANDLER_APPLICATION_FRONT_SWITCHED(&process, 0);
    angry_sa_server_end(&server);
    angry_tabbed_application_end(&t);

    uint64_t requested = 0;
    angry_sa_unpack(&server, 0, &requested, sizeof(requested));
    ANGRY_ASSERT_ALL("expected yabai to switch to the space of the shown tab, past the hidden tab left on the visible space",
                     angry_sa_opcode(&server) == SA_OPCODE_SPACE_FOCUS,
                     requested == t.other_sid);
}

ANGRY_TEST(handsFocusAwayFromApplicationWhoseOnlyWindowOnSpaceIsHiddenTab)
{
    struct angry_tabbed_application t;
    angry_tabbed_application_begin(&t, getpid());
    GetCurrentProcess(&t.app.psn);
    g_mock_front_is_test_process = true;

    EVENT_HANDLER_SPACE_CHANGED(NULL, 0);
    angry_tabbed_application_end(&t);

    ANGRY_ASSERT_ALL("expected focus to leave an application that shows nothing on the new space",
                     g_mock_front_process_count == 1,
                     g_mock_front_process_wid == 0);
}

ANGRY_TEST(followsApplicationRunningUnderDebuggerToSpaceOfItsWindow)
{
    uint32_t wid = angry_test_window();
    uint64_t other_sid = 0x7E577002ULL;
    g_mock_active_space = 0x7E577001ULL;
    angry_place_window(wid, other_sid);

    bool skip_animation = g_space_manager.skip_window_focus_animation;
    g_space_manager.skip_window_focus_animation = true;
    __atomic_store_n(&__last_empty_space_focus_time, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&__last_gesture_time, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture, false, __ATOMIC_RELEASE);

    ProcessSerialNumber psn;
    GetCurrentProcess(&psn);
    int connection = 0;
    SLSGetConnectionIDForPSN(g_connection, &psn, &connection);

    struct angry_sa_server server;
    angry_sa_server_begin(&server);
    EVENT_HANDLER_DEBUGGED_APPLICATION_FRONT_SWITCHED((void *)(intptr_t) getpid(), connection);
    angry_sa_server_end(&server);
    g_space_manager.skip_window_focus_animation = skip_animation;

    uint64_t requested = 0;
    angry_sa_unpack(&server, 0, &requested, sizeof(requested));
    ANGRY_ASSERT_ALL("expected an application under a debugger to be followed to the space of its window without asking it anything",
                     angry_sa_opcode(&server) == SA_OPCODE_SPACE_FOCUS,
                     requested == other_sid);
}

ANGRY_TEST(keepsUserSpaceSwitchAndHandsFocusOnSpaceChangedRightAfterMissionControlExit)
{
    struct angry_tabbed_application t;
    angry_tabbed_application_begin(&t, getpid());
    GetCurrentProcess(&t.app.psn);
    g_mock_front_is_test_process = true;

    uint64_t saved_current = g_space_manager.current_space_id;
    uint64_t saved_last = g_space_manager.last_space_id;
    g_space_manager.current_space_id = t.other_sid;
    __atomic_store_n(&g_mission_control_prev_sid, t.other_sid, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mission_control_mouse_clicked, false, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mission_control_exit_time, read_os_timer() - 50000000ULL, __ATOMIC_RELEASE);
    mission_control_note_user_space_focus();

    EVENT_HANDLER_SPACE_CHANGED(NULL, 0);

    uint64_t new_current = g_space_manager.current_space_id;
    g_space_manager.current_space_id = saved_current;
    g_space_manager.last_space_id = saved_last;
    angry_tabbed_application_end(&t);

    ANGRY_ASSERT_ALL("expected SPACE_CHANGED right after Mission Control exit to keep a user space switch and hand focus away from an off-space app",
                     new_current == t.visible_sid,
                     g_mock_event_post_count == 0,
                     g_mock_front_process_count == 1,
                     g_mock_front_process_wid == 0);
}

static uint32_t angry_front_switch_in_mission_control(uint32_t prev_wid, bool clicked)
{
    struct application prev_app = { .pid = 99961, .name = "prev" };
    struct application next_app = { .pid = 99962, .name = "next" };
    struct window prev_win = { .id = prev_wid, .application = &prev_app };
    struct process next_process = { .pid = next_app.pid, .name = "next" };
    table_add(&g_window_manager.application, &prev_app.pid, &prev_app);
    table_add(&g_window_manager.application, &next_app.pid, &next_app);
    table_add(&g_window_manager.window, &prev_win.id, &prev_win);

    g_mock_dock_window_layer18 = true;
    g_mock_ax_read = true;
    g_mission_control_mode = MISSION_CONTROL_MODE_SHOW;
    __atomic_store_n(&g_mission_control_prev_pid, prev_app.pid, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mission_control_prev_wid, prev_win.id, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mission_control_mouse_clicked, clicked, __ATOMIC_RELEASE);

    EVENT_HANDLER_APPLICATION_FRONT_SWITCHED(&next_process, 0);

    table_remove(&g_window_manager.window, &prev_win.id);
    table_remove(&g_window_manager.application, &next_app.pid);
    table_remove(&g_window_manager.application, &prev_app.pid);
    return g_mock_front_process_wid;
}

ANGRY_TEST(revertsActivationInMissionControlWithoutClick)
{
    uint32_t front_wid = angry_front_switch_in_mission_control(99963, false);
    ANGRY_ASSERT(front_wid == 99963, "expected an activation without a click to put the previous window back in front");
}

ANGRY_TEST(keepsActivationInMissionControlAfterClick)
{
    angry_front_switch_in_mission_control(99963, true);
    ANGRY_ASSERT(g_mock_front_process_count == 0, "expected the activation of a clicked window to be kept");
}

ANGRY_TEST(ignoresDuplicateMissionControlExitAfterUserSpaceSwitch)
{
    g_mock_dispatch_after = true;
    g_mock_active_space = 0x7E578002ULL;
    g_mission_control_mode = MISSION_CONTROL_MODE_INACTIVE;
    __atomic_store_n(&g_mission_control_prev_sid, 0x7E578001ULL, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mission_control_mouse_clicked, false, __ATOMIC_RELEASE);

    uint64_t exit_before = read_os_timer() - 50000000ULL;
    __atomic_store_n(&g_mission_control_exit_time, exit_before, __ATOMIC_RELEASE);
    mission_control_note_user_space_focus();

    EVENT_HANDLER_MISSION_CONTROL_EXIT(NULL, 0);

    ANGRY_ASSERT_ALL("expected a duplicate MISSION_CONTROL_EXIT after a user space switch to keep exit_time and skip restoring prev_sid",
                     __atomic_load_n(&g_mission_control_exit_time, __ATOMIC_ACQUIRE) == exit_before,
                     mission_control_user_focused_space_since_exit(),
                     g_mock_event_post_count == 0);
}

ANGRY_TEST(untilesOrderedOutWindowOnSlsWindowHidden)
{
    uint64_t sid = 0x7E578010ULL;
    g_mock_active_space = sid;
    struct application app = { .pid = 4420 };
    struct window win = { .id = 94020, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_set_window_ordered_in(win.id, 0);

    EVENT_HANDLER_SLS_WINDOW_HIDDEN((void *)(intptr_t) win.id, 0);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) != NULL;
    bool still_tracked = window_manager_find_window(&g_window_manager, win.id) != NULL;
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected SLS_WINDOW_HIDDEN for an ordered-out window to untile it without dropping it",
                     !still_managed,
                     still_tracked,
                     root.window_count == 0);
}

ANGRY_TEST(defersSlsWindowHiddenWithNativeTabsSoTheNewTabCanTakeTheNode)
{
    uint64_t sid = 0x7E578016ULL;
    g_mock_active_space = sid;
    struct application app = { .pid = 4426 };
    struct window win = { .id = 94026, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    bool native_tabs = g_window_manager.window_native_tabs;
    g_window_manager.window_native_tabs = true;
    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_set_window_ordered_in(win.id, 0);

    EVENT_HANDLER_SLS_WINDOW_HIDDEN((void *)(intptr_t) win.id, 0);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    g_window_manager.window_native_tabs = native_tabs;

    ANGRY_ASSERT_ALL("expected the first SLS_WINDOW_HIDDEN with window_native_tabs to keep the node for the incoming tab",
                     still_managed,
                     root.window_count == 1);
}

ANGRY_TEST(untilesOrderedOutWindowOnDeferredSlsWindowHiddenWithNativeTabs)
{
    uint64_t sid = 0x7E578017ULL;
    g_mock_active_space = sid;
    struct application app = { .pid = 4427 };
    struct window win = { .id = 94027, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    bool native_tabs = g_window_manager.window_native_tabs;
    g_window_manager.window_native_tabs = true;
    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_set_window_ordered_in(win.id, 0);

    EVENT_HANDLER_SLS_WINDOW_HIDDEN((void *)(intptr_t) win.id, 1);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) != NULL;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    g_window_manager.window_native_tabs = native_tabs;

    ANGRY_ASSERT_ALL("expected the deferred SLS_WINDOW_HIDDEN to untile a window that is still ordered out",
                     !still_managed,
                     root.window_count == 0);
}

ANGRY_TEST(ignoresSlsWindowHiddenForHiddenTab)
{
    uint64_t sid = 0x7E578018ULL;
    g_mock_active_space = sid;
    struct application app = { .pid = 4428 };
    struct window win = { .id = 94028, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    window_set_flag(&win, WINDOW_TAB_MEMBER);
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_set_window_ordered_in(win.id, 0);

    EVENT_HANDLER_SLS_WINDOW_HIDDEN((void *)(intptr_t) win.id, 1);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected SLS_WINDOW_HIDDEN to leave a hidden tab to the tab handover",
                     still_managed,
                     root.window_count == 1);
}

ANGRY_TEST(ignoresSlsWindowHiddenOnInvisibleSpace)
{
    uint64_t sid = 0x7E578014ULL;
    g_mock_active_space = 0x7E578015ULL;
    struct application app = { .pid = 4424 };
    struct window win = { .id = 94024, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_set_window_ordered_in(win.id, 0);

    EVENT_HANDLER_SLS_WINDOW_HIDDEN((void *)(intptr_t) win.id, 0);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected SLS_WINDOW_HIDDEN on an invisible space to leave the layout untouched",
                     still_managed,
                     root.window_count == 1);
}

ANGRY_TEST(ignoresSlsWindowHiddenWhileWindowIsStillOrderedIn)
{
    uint64_t sid = 0x7E578011ULL;
    struct application app = { .pid = 4421 };
    struct window win = { .id = 94021, .application = &app, .is_root = true };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_set_window_ordered_in(win.id, 1);

    EVENT_HANDLER_SLS_WINDOW_HIDDEN((void *)(intptr_t) win.id, 0);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected stale SLS_WINDOW_HIDDEN to keep a window that is ordered in",
                     still_managed,
                     root.window_count == 1);
}

ANGRY_TEST(retilesOrderedInWindowOnSlsWindowVisible)
{
    uint64_t sid = 0x7E578012ULL;
    g_mock_active_space = 0x7E578013ULL;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    view_clear(view);

    struct application app = { .pid = 4422 };
    struct window win = { .id = 94022, .application = &app, .is_root = true };
    win.frame = (CGRect) { { 0, 0 }, { 100, 100 } };
    win.id_ptr = &win.id;
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);

    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, sid);
    angry_set_window_ordered_in(win.id, 1);

    EVENT_HANDLER_SLS_WINDOW_VISIBLE((void *)(intptr_t) win.id, 0);

    bool managed_on_view = window_manager_find_managed_window(&g_window_manager, &win) == view;
    bool in_tree = view_find_window_node(view, win.id) != NULL;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    view_clear(view);

    ANGRY_ASSERT_ALL("expected SLS_WINDOW_VISIBLE for an unmanaged ordered-in window to tile it again",
                     managed_on_view,
                     in_tree);
}

ANGRY_TEST(tilesUnmanagedWindowWhenResizeGrowsFromZeroArea)
{
    uint64_t sid = 0x7E578014ULL;
    g_mock_active_space = sid;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    view_clear(view);

    struct application app = { .pid = 4423, .name = "Test", .is_hidden = false };
    struct window win = { .id = 94024, .application = &app, .is_root = true,
                          .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.frame = (CGRect) { { 0, 0 }, { 0, 0 } };
    win.id_ptr = &win.id;
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);

    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, sid);
    g_mock_ax_read = true;
    g_mock_ax_frame = (CGRect) { { 50, 30 }, { 400, 300 } };

    EVENT_HANDLER_WINDOW_RESIZED((void *)(intptr_t) win.id, 0);

    bool managed_on_view = window_manager_find_managed_window(&g_window_manager, &win) == view;
    bool in_tree = view_find_window_node(view, win.id) != NULL;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    view_clear(view);
    g_mock_ax_read = false;
    g_mock_ax_frame = CGRectZero;

    ANGRY_ASSERT_ALL("expected a resize that grows a zero-area window to tile it",
                     managed_on_view,
                     in_tree);
}

ANGRY_TEST(doesNotReplayLostFocusSupersededByNewerFocus)
{
    struct application app = { .pid = getpid() };
    struct window win = { .id = 94060, .application = &app };
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    uint32_t saved_unseen = g_window_manager.unseen_focused_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint32_t saved_ffm = g_mouse_state.ffm_window_id;
    g_window_manager.focused_window_id = 0;
    g_window_manager.focused_window_request_id = 0;
    g_window_manager.last_window_id = 0;
    g_window_manager.unseen_focused_window_id = 0;
    g_window_manager.focused_window_psn = (ProcessSerialNumber) { 0, 0 };
    g_mouse_state.ffm_window_id = 0;

    window_manager_add_lost_focused_event(&g_window_manager, 94061);
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &win);
    struct event *before = g_event_loop.tail;
    window_manager_replay_lost_focused_event(&g_window_manager, 94061);
    bool stale_skipped = g_event_loop.tail == before;
    bool stale_removed = table_find(&g_window_manager.window_lost_focused_event, &(uint32_t) { 94061 }) == NULL;

    window_manager_add_lost_focused_event(&g_window_manager, 94062);
    window_manager_replay_lost_focused_event(&g_window_manager, 94062);
    bool current_replayed = g_event_loop.tail != before &&
                            g_event_loop.tail->type == WINDOW_FOCUSED &&
                            g_event_loop.tail->param1 == WINDOW_FOCUS_REPLAY &&
                            g_event_loop.tail->context == (void *)(intptr_t) 94062;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.unseen_focused_window_id = saved_unseen;
    g_window_manager.focused_window_psn = saved_psn;
    g_mouse_state.ffm_window_id = saved_ffm;

    ANGRY_ASSERT_ALL("lost focus superseded by newer focus must not replay",
                     stale_skipped,
                     stale_removed,
                     current_replayed);
}

ANGRY_TEST(rejectsQueuedLostFocusReplayAfterNewerFocus)
{
    uint64_t sid = 0x7E578016ULL;
    g_mock_active_space = sid;
    uint64_t saved_space = g_space_manager.current_space_id;
    g_space_manager.current_space_id = sid;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_FLOAT;

    struct application app = { .pid = getpid() };
    GetCurrentProcess(&app.psn);
    g_mock_front_is_test_process = true;
    struct window old = { .id = 94070, .application = &app };
    struct window newer = { .id = 94071, .application = &app };
    old.id_ptr = &old.id;
    newer.id_ptr = &newer.id;
    table_add(&g_window_manager.window, &old.id, &old);
    table_add(&g_window_manager.window, &newer.id, &newer);
    angry_place_window(old.id, sid);
    angry_place_window(newer.id, sid);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    uint32_t saved_unseen = g_window_manager.unseen_focused_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint32_t saved_ffm = g_mouse_state.ffm_window_id;
    g_window_manager.focused_window_id = 0;
    g_window_manager.focused_window_request_id = 0;
    g_window_manager.last_window_id = 0;
    g_window_manager.unseen_focused_window_id = 0;
    g_window_manager.focused_window_psn = (ProcessSerialNumber) { 0, 0 };
    g_mouse_state.ffm_window_id = 0;

    window_manager_add_lost_focused_event(&g_window_manager, old.id);
    event_loop_post(&g_event_loop, WINDOW_FOCUSED, (void *)(intptr_t) newer.id, 0);
    struct event *newer_event = g_event_loop.tail;
    window_manager_replay_lost_focused_event(&g_window_manager, old.id);
    struct event *replay_event = g_event_loop.tail;
    bool queued_order = newer_event != replay_event &&
                        newer_event->type == WINDOW_FOCUSED && newer_event->param1 == 0 &&
                        replay_event->type == WINDOW_FOCUSED && replay_event->param1 == WINDOW_FOCUS_REPLAY &&
                        (uint32_t)(intptr_t) replay_event->context == old.id;

    EVENT_HANDLER_WINDOW_FOCUSED(newer_event->context, newer_event->param1);
    bool newer_focused = g_window_manager.focused_window_id == newer.id &&
                         g_window_manager.focused_window_request_id == newer.id;
    EVENT_HANDLER_WINDOW_FOCUSED(replay_event->context, replay_event->param1);
    bool replay_ignored = g_window_manager.focused_window_id == newer.id &&
                          g_window_manager.focused_window_request_id == newer.id;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.unseen_focused_window_id = saved_unseen;
    g_window_manager.focused_window_psn = saved_psn;
    g_mouse_state.ffm_window_id = saved_ffm;
    g_space_manager.current_space_id = saved_space;
    g_mock_front_is_test_process = false;
    table_remove(&g_window_manager.managed_window, &newer.id);
    table_remove(&g_window_manager.managed_window, &old.id);
    table_remove(&g_window_manager.window, &newer.id);
    table_remove(&g_window_manager.window, &old.id);
    view_clear(view);

    ANGRY_ASSERT_ALL("expected queued lost focus replay to lose to the newer focus event",
                     queued_order,
                     newer_focused,
                     replay_ignored);
}

ANGRY_TEST(rejectsQueuedLostFocusReplayAfterNewerFocusDeferredToUnseenSpace)
{
    uint64_t visible_sid = 0x7E578017ULL;
    uint64_t hidden_sid = 0x7E578018ULL;
    g_mock_active_space = visible_sid;
    uint64_t saved_space = g_space_manager.current_space_id;
    g_space_manager.current_space_id = visible_sid;
    struct view *view = space_manager_find_view(&g_space_manager, visible_sid);
    view->layout = VIEW_FLOAT;

    struct application app = { .pid = getpid() };
    GetCurrentProcess(&app.psn);
    g_mock_front_is_test_process = true;
    struct window old = { .id = 94072, .application = &app };
    struct window newer = { .id = 94073, .application = &app };
    old.id_ptr = &old.id;
    newer.id_ptr = &newer.id;
    table_add(&g_window_manager.window, &old.id, &old);
    table_add(&g_window_manager.window, &newer.id, &newer);
    angry_place_window(old.id, visible_sid);
    angry_place_window(newer.id, hidden_sid);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    uint32_t saved_unseen = g_window_manager.unseen_focused_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint32_t saved_ffm = g_mouse_state.ffm_window_id;
    g_window_manager.focused_window_id = 0;
    g_window_manager.focused_window_request_id = 0;
    g_window_manager.last_window_id = 0;
    g_window_manager.unseen_focused_window_id = 0;
    g_window_manager.focused_window_psn = (ProcessSerialNumber) { 0, 0 };
    g_mouse_state.ffm_window_id = 0;

    window_manager_add_lost_focused_event(&g_window_manager, old.id);
    event_loop_post(&g_event_loop, WINDOW_FOCUSED, (void *)(intptr_t) newer.id, 0);
    struct event *newer_event = g_event_loop.tail;
    window_manager_replay_lost_focused_event(&g_window_manager, old.id);
    struct event *replay_event = g_event_loop.tail;
    bool queued_order = newer_event != replay_event &&
                        newer_event->type == WINDOW_FOCUSED && newer_event->param1 == 0 &&
                        replay_event->type == WINDOW_FOCUSED && replay_event->param1 == WINDOW_FOCUS_REPLAY &&
                        (uint32_t)(intptr_t) replay_event->context == old.id;

    EVENT_HANDLER_WINDOW_FOCUSED(newer_event->context, newer_event->param1);
    bool newer_deferred = g_window_manager.unseen_focused_window_id == newer.id &&
                          g_window_manager.focused_window_request_id == newer.id &&
                          g_window_manager.focused_window_id == 0;
    EVENT_HANDLER_WINDOW_FOCUSED(replay_event->context, replay_event->param1);
    bool replay_ignored = g_window_manager.focused_window_id == 0 &&
                          g_window_manager.unseen_focused_window_id == newer.id &&
                          g_window_manager.focused_window_request_id == newer.id;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.unseen_focused_window_id = saved_unseen;
    g_window_manager.focused_window_psn = saved_psn;
    g_mouse_state.ffm_window_id = saved_ffm;
    g_space_manager.current_space_id = saved_space;
    g_mock_front_is_test_process = false;
    table_remove(&g_window_manager.managed_window, &newer.id);
    table_remove(&g_window_manager.managed_window, &old.id);
    table_remove(&g_window_manager.window, &newer.id);
    table_remove(&g_window_manager.window, &old.id);
    view_clear(view);

    ANGRY_ASSERT_ALL("expected newer focus deferred to an unseen space to beat queued lost focus replay",
                     queued_order,
                     newer_deferred,
                     replay_ignored);
}

ANGRY_TEST(postsVisibilityEventsFromConnectionHandlerWithoutNativeTabs)
{
    bool saved_tabs = g_window_manager.window_native_tabs;
    g_window_manager.window_native_tabs = false;
    uint32_t wid = 94023;

    connection_handler(816, &wid, sizeof(wid), NULL, 0);
    enum event_type hidden_type = angry_last_posted_event()->type;
    uint32_t hidden_wid = (uint32_t)(intptr_t)angry_last_posted_event()->context;

    connection_handler(815, &wid, sizeof(wid), NULL, 0);
    enum event_type visible_type = angry_last_posted_event()->type;
    uint32_t visible_wid = (uint32_t)(intptr_t)angry_last_posted_event()->context;

    g_window_manager.window_native_tabs = saved_tabs;

    ANGRY_ASSERT_ALL("expected connection_handler to post SLS_WINDOW_HIDDEN and SLS_WINDOW_VISIBLE even when window_native_tabs is off",
                     hidden_type == SLS_WINDOW_HIDDEN,
                     hidden_wid == wid,
                     visible_type == SLS_WINDOW_VISIBLE,
                     visible_wid == wid);
}

ANGRY_TEST(raisesFocusedWindowInStackBeforeLayout)
{
    struct application app = { .pid = 4494 };
    struct window top   = { .id = 94098, .application = &app };
    struct window below = { .id = 94099, .application = &app };
    struct window_node root = { .window_count = 2, .window_list = { top.id, below.id }, .window_order = { top.id, below.id } };
    struct view view = { .sid = 0x7E575098ULL, .layout = VIEW_ACCORDION, .root = &root };
    g_mock_active_space = view.sid;
    table_add(&g_window_manager.window, &top.id, &top);
    table_add(&g_window_manager.window, &below.id, &below);
    table_add(&g_window_manager.managed_window, &below.id, &view);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last  = g_window_manager.last_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    g_window_manager.focused_window_id = top.id;
    g_linear_order_failed = false;
    g_linear_order_list   = NULL;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &below);
    struct window_order order = ts_buf_len(g_linear_order_list) ? g_linear_order_list[0] : (struct window_order) {0};
    g_linear_order_list = NULL;

    g_window_manager.focused_window_id  = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id     = saved_last;
    g_window_manager.focused_window_psn = saved_psn;
    table_remove(&g_window_manager.managed_window, &below.id);
    table_remove(&g_window_manager.window, &below.id);
    table_remove(&g_window_manager.window, &top.id);
    ANGRY_ASSERT_ALL("expected the layout to put the window that lost focus behind the one that gained it",
                     root.window_order[0] == below.id,
                     order.wid == top.id,
                     order.other_wid == below.id);
}

ANGRY_TEST(relayoutsAccordionWhenWindowReceivesFocus)
{
    struct application app = { .pid = 4493 };
    struct window first  = { .id = 94096, .application = &app };
    struct window second = { .id = 94097, .application = &app };
    struct window_node root = {0};
    struct window_node a = { .parent = &root, .window_count = 1, .window_list = { first.id },  .window_order = { first.id } };
    struct window_node b = { .parent = &root, .window_count = 1, .window_list = { second.id }, .window_order = { second.id } };
    root.left  = &a;
    root.right = &b;
    struct view view = { .sid = 0x7E575096ULL, .layout = VIEW_ACCORDION, .root = &root };
    table_add(&g_window_manager.managed_window, &second.id, &view);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last  = g_window_manager.last_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    g_window_manager.focused_window_id = first.id;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &second);

    g_window_manager.focused_window_id  = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id     = saved_last;
    g_window_manager.focused_window_psn = saved_psn;
    table_remove(&g_window_manager.managed_window, &second.id);
    ANGRY_ASSERT_ALL("expected the window that gained focus to be the expanded one of the accordion",
                     view.linear_window_id == second.id,
                     b.area.h > a.area.h);
}

static struct window angry_make_ffm_window(uint32_t id, struct application *app)
{
    return (struct window) { .id = id, .application = app, .is_root = true, .is_eligible = true, .rule_flags = WINDOW_RULE_MANAGED };
}

static CGEventRef angry_make_mouse_event(CGEventType type, CGPoint point)
{
    return CGEventCreateMouseEvent(NULL, type, point, kCGMouseButtonLeft);
}

ANGRY_TEST(focusesWindowImmediatelyWhenFocusFollowsMouseDelayIsZero)
{
    struct application app = { .pid = 4501 };
    struct window a = angry_make_ffm_window(94101, &app);
    struct window b = angry_make_ffm_window(94102, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.0f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_window_at_point_active = true;
    g_mock_window_at_point_wid = b.id;

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t ffm_wid = g_mouse_state.ffm_window_id;
    uint32_t pending = g_mouse_state.ffm_pending_window_id;
    uint32_t focused = g_mock_front_process_wid;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected zero delay to focus hovered window immediately",
                     ffm_wid == b.id,
                     focused == b.id,
                     pending == 0);
}

ANGRY_TEST(dropsStalePendingFocusRequestAfterTimeout)
{
    struct application app = { .pid = 4508 };
    struct window a = angry_make_ffm_window(94116, &app);
    struct window b = angry_make_ffm_window(94117, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.0f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mouse_state.ffm_window_id = a.id;
    g_mouse_state.ffm_time = read_os_timer() - read_os_freq() * 2;
    g_mock_window_at_point_active = true;
    g_mock_window_at_point_wid = b.id;

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t ffm_wid = g_mouse_state.ffm_window_id;
    uint32_t focused = g_mock_front_process_wid;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected a focus request that never completed to be dropped so hover focus can proceed",
                     ffm_wid == b.id,
                     focused == b.id);
}

ANGRY_TEST(dropsStalePendingGestureAfterTimeout)
{
    struct application app = { .pid = 4509 };
    struct window a = angry_make_ffm_window(94118, &app);
    struct window b = angry_make_ffm_window(94119, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.0f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    __atomic_store_n(&__pending_gesture, true, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture_time, read_os_timer() - read_os_freq() * 4, __ATOMIC_RELEASE);
    g_mock_window_at_point_active = true;
    g_mock_window_at_point_wid = b.id;

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t ffm_wid = g_mouse_state.ffm_window_id;
    uint32_t focused = g_mock_front_process_wid;
    bool still_pending = __atomic_load_n(&__pending_gesture, __ATOMIC_ACQUIRE);

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    __atomic_store_n(&__pending_gesture_time, 0, __ATOMIC_RELEASE);
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected a trackpad swipe that never reported its end to be dropped so hover focus can proceed",
                     !still_pending,
                     ffm_wid == b.id,
                     focused == b.id);
}

ANGRY_TEST(defersWindowFocusUntilHoverDelayExpires)
{
    struct application app = { .pid = 4502 };
    struct window a = angry_make_ffm_window(94103, &app);
    struct window b = angry_make_ffm_window(94104, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.2f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_dispatch_after = true;
    g_mock_window_at_point_active = true;
    g_mock_window_at_point_wid = b.id;
    g_mock_cursor_location_active = true;
    g_mock_cursor_location = CGPointMake(200, 200);

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    int count_before = g_mock_front_process_count;
    uint32_t pending_before = g_mouse_state.ffm_pending_window_id;
    enum event_type posted_type = angry_last_posted_event()->type;
    int posted_gen = angry_last_posted_event()->param1;

    EVENT_HANDLER_MOUSE_FFM_DELAY(NULL, posted_gen);
    uint32_t focused_after = g_mock_front_process_wid;
    uint32_t ffm_wid_after = g_mouse_state.ffm_window_id;
    uint32_t pending_after = g_mouse_state.ffm_pending_window_id;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected non-zero delay to defer focus until MOUSE_FFM_DELAY fires",
                     count_before == 0,
                     pending_before == b.id,
                     posted_type == MOUSE_FFM_DELAY,
                     focused_after == b.id,
                     ffm_wid_after == b.id,
                     pending_after == 0);
}

ANGRY_TEST(keepsPendingHoverTimerWhenMovingInsideSameWindow)
{
    struct application app = { .pid = 4503 };
    struct window a = angry_make_ffm_window(94105, &app);
    struct window b = angry_make_ffm_window(94106, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.2f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_dispatch_after = true;
    g_mock_window_at_point_active = true;
    g_mock_window_at_point_wid = b.id;

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    int gen1 = g_mouse_state.ffm_pending_generation;
    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(215, 210)), 0);
    int gen2 = g_mouse_state.ffm_pending_generation;
    int schedules = g_mock_dispatch_after_count;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected mouse motion within the same pending window to keep the existing hover timer",
                     gen1 == gen2,
                     schedules == 1);
}

ANGRY_TEST(resetsPendingHoverTimerWhenMovingToDifferentWindow)
{
    struct application app = { .pid = 4504 };
    struct window a = angry_make_ffm_window(94107, &app);
    struct window b = angry_make_ffm_window(94108, &app);
    struct window c = angry_make_ffm_window(94109, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);
    table_add(&g_window_manager.window, &c.id, &c);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.2f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_dispatch_after = true;
    g_mock_window_at_point_active = true;
    g_mock_cursor_location_active = true;
    g_mock_cursor_location = CGPointMake(300, 200);

    g_mock_window_at_point_wid = b.id;
    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    int gen_b = g_mouse_state.ffm_pending_generation;

    g_mock_window_at_point_wid = c.id;
    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(300, 200)), 0);
    int gen_c = g_mouse_state.ffm_pending_generation;

    EVENT_HANDLER_MOUSE_FFM_DELAY(NULL, gen_b);
    int count_after_stale = g_mock_front_process_count;

    EVENT_HANDLER_MOUSE_FFM_DELAY(NULL, gen_c);
    uint32_t focused_after_c = g_mock_front_process_wid;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &c.id);
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected moving onto a new window to invalidate the previous timer and focus the new target",
                     gen_b != gen_c,
                     count_after_stale == 0,
                     focused_after_c == c.id);
}

ANGRY_TEST(cancelsPendingHoverWhenMovingBackToFocusedWindow)
{
    struct application app = { .pid = 4505 };
    struct window a = angry_make_ffm_window(94110, &app);
    struct window b = angry_make_ffm_window(94111, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.2f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_dispatch_after = true;
    g_mock_window_at_point_active = true;
    g_mock_cursor_location_active = true;
    g_mock_cursor_location = CGPointMake(100, 100);

    g_mock_window_at_point_wid = b.id;
    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t pending_before = g_mouse_state.ffm_pending_window_id;
    int gen_b = g_mouse_state.ffm_pending_generation;

    g_mock_window_at_point_wid = a.id;
    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(100, 100)), 0);
    uint32_t pending_after_return = g_mouse_state.ffm_pending_window_id;

    EVENT_HANDLER_MOUSE_FFM_DELAY(NULL, gen_b);
    int focus_count = g_mock_front_process_count;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected returning to the focused window to cancel the pending hover focus",
                     pending_before == b.id,
                     pending_after_return == 0,
                     focus_count == 0);
}

ANGRY_TEST(skipsDelayedFocusWhenCursorLeftTargetBeforeTimerFired)
{
    struct application app = { .pid = 4506 };
    struct window a = angry_make_ffm_window(94112, &app);
    struct window b = angry_make_ffm_window(94113, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.2f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_dispatch_after = true;
    g_mock_window_at_point_active = true;
    g_mock_cursor_location_active = true;
    g_mock_cursor_location = CGPointMake(100, 100);

    g_mock_window_at_point_wid = b.id;
    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t pending_before = g_mouse_state.ffm_pending_window_id;
    int gen_b = g_mouse_state.ffm_pending_generation;

    // Simulate cursor leaving target window without delivering a MOUSE_MOVED event.
    g_mock_window_at_point_wid = a.id;
    EVENT_HANDLER_MOUSE_FFM_DELAY(NULL, gen_b);
    int focus_count = g_mock_front_process_count;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected MOUSE_FFM_DELAY to skip focus when cursor is no longer over target window",
                     pending_before == b.id,
                     focus_count == 0);
}

ANGRY_TEST(cancelsPendingHoverOnMouseDownAndFocusChange)
{
    struct application app = { .pid = 4507 };
    struct window a = angry_make_ffm_window(94114, &app);
    struct window b = angry_make_ffm_window(94115, &app);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);

    enum ffm_mode saved_mode = g_window_manager.ffm_mode;
    float saved_delay = g_window_manager.ffm_delay;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    uint32_t saved_last = g_window_manager.last_window_id;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint64_t saved_gesture = __last_gesture_time;

    g_window_manager.ffm_mode = FFM_AUTOFOCUS;
    g_window_manager.ffm_delay = 0.2f;
    g_window_manager.focused_window_id = a.id;
    __last_gesture_time = 0;
    g_mock_dispatch_after = true;
    g_mock_window_at_point_active = true;
    g_mock_window_at_point_wid = b.id;

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t pending_before_down = g_mouse_state.ffm_pending_window_id;
    EVENT_HANDLER_MOUSE_DOWN(angry_make_mouse_event(kCGEventLeftMouseDown, CGPointMake(200, 200)), 0);
    uint32_t pending_after_down = g_mouse_state.ffm_pending_window_id;
    g_mouse_state.window = NULL;

    EVENT_HANDLER_MOUSE_MOVED(angry_make_mouse_event(kCGEventMouseMoved, CGPointMake(200, 200)), 0);
    uint32_t pending_before_focus = g_mouse_state.ffm_pending_window_id;
    window_did_receive_focus(&g_window_manager, &g_mouse_state, &a);
    uint32_t pending_after_focus = g_mouse_state.ffm_pending_window_id;

    g_window_manager.ffm_mode = saved_mode;
    g_window_manager.ffm_delay = saved_delay;
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.focused_window_request_id = saved_request;
    g_window_manager.last_window_id = saved_last;
    g_window_manager.focused_window_psn = saved_psn;
    __last_gesture_time = saved_gesture;
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &a.id);

    ANGRY_ASSERT_ALL("expected mouse click and focus change to cancel pending hover focus",
                     pending_before_down == b.id,
                     pending_after_down == 0,
                     pending_before_focus == b.id,
                     pending_after_focus == 0);
}

ANGRY_TEST(switchesScrollColumnOnMouseEdgePush)
{
    uint32_t did = display_manager_main_display_id();
    uint64_t sid = display_space_id(did);
    struct view *existing_view = space_manager_find_view(&g_space_manager, sid);

    struct application app = { .pid = 4508 };
    struct window left_w  = angry_make_ffm_window(94120, &app);
    struct window right_w = angry_make_ffm_window(94121, &app);
    struct window_node root = { .split = SPLIT_Y, .area = { 0, 0, 1512, 982 } };
    struct window_node a = { .parent = &root, .area = { 0, 0, 1512, 982 }, .window_count = 1, .window_list = { left_w.id }, .window_order = { left_w.id }, .zoom = &root };
    struct window_node b = { .parent = &root, .area = { 1524, 0, 756, 982 }, .window_count = 1, .window_list = { right_w.id }, .window_order = { right_w.id } };
    root.left = &a;
    root.right = &b;

    struct view view = { .sid = sid, .layout = VIEW_SCROLL, .root = &root };
    if (existing_view) table_remove(&g_space_manager.view, &sid);
    table_add(&g_space_manager.view, &sid, &view);
    table_add(&g_window_manager.window, &left_w.id, &left_w);
    table_add(&g_window_manager.window, &right_w.id, &right_w);
    table_add(&g_window_manager.managed_window, &left_w.id, &view);
    table_add(&g_window_manager.managed_window, &right_w.id, &view);

    bool saved_edge = g_window_manager.scroll_edge_switch;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.scroll_edge_switch = true;
    g_window_manager.focused_window_id = left_w.id;

    EVENT_HANDLER_MOUSE_EDGE_PUSH((void *)(uintptr_t) did, 1);
    uint32_t after_right_push = g_mock_front_process_wid;

    g_window_manager.focused_window_id = right_w.id;
    EVENT_HANDLER_MOUSE_EDGE_PUSH((void *)(uintptr_t) did, -1);
    uint32_t after_left_push = g_mock_front_process_wid;

    // Does nothing when disabled.
    g_mock_front_process_count = 0;
    g_window_manager.scroll_edge_switch = false;
    EVENT_HANDLER_MOUSE_EDGE_PUSH((void *)(uintptr_t) did, -1);
    int count_when_disabled = g_mock_front_process_count;

    g_window_manager.scroll_edge_switch = saved_edge;
    g_window_manager.focused_window_id = saved_focus;
    table_remove(&g_window_manager.managed_window, &right_w.id);
    table_remove(&g_window_manager.managed_window, &left_w.id);
    table_remove(&g_window_manager.window, &right_w.id);
    table_remove(&g_window_manager.window, &left_w.id);
    table_remove(&g_space_manager.view, &sid);
    if (existing_view) table_add(&g_space_manager.view, &sid, existing_view);

    ANGRY_ASSERT_ALL("expected MOUSE_EDGE_PUSH to switch scroll columns east and west when enabled",
                     after_right_push == right_w.id,
                     after_left_push == left_w.id,
                     count_when_disabled == 0);
}

ANGRY_TEST(clearsPendingSynthesizedGestureOnSpaceChanged)
{
    __atomic_store_n(&__pending_synthesized_gesture_expiry, 12345, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);
    EVENT_HANDLER_SPACE_CHANGED(NULL, 0);
    ANGRY_ASSERT_ALL("SPACE_CHANGED must release the synthesized gesture wait and expiry",
                     !__pending_synthesized_gesture,
                     __pending_synthesized_gesture_expiry == 0);
}
