extern struct event_loop g_event_loop;
extern struct process_manager g_process_manager;
extern struct display_manager g_display_manager;
extern struct space_manager g_space_manager;
extern struct window_manager g_window_manager;
extern struct mouse_state g_mouse_state;
extern enum mission_control_mode g_mission_control_mode;
extern int g_connection;
extern void *g_workspace_context;
extern int g_layer_below_window_level;
volatile bool __pending_window_focus;
volatile bool __pending_gesture;
volatile bool __pending_synthesized_gesture;
volatile uint64_t __pending_synthesized_gesture_expiry;
volatile uint64_t __pending_gesture_time;
volatile uint64_t __last_gesture_time;
volatile uint64_t __last_cmd_tab_time;
volatile uint64_t __last_space_change_time;
volatile uint64_t __last_empty_space_focus_time;

void update_window_notifications(void)
{
    int window_count = 0;
    int capacity = g_window_manager.window.count + 64;
    uint32_t *window_list = malloc(sizeof(uint32_t) * capacity);
    if (!window_list) return;

    // NOTE(asmvik): Subscribe to all windows for window_destroyed, ordered, and visibility notifications
    table_for (struct window *window, g_window_manager.window, {
        if (window_count < capacity) {
            window_list[window_count++] = window->id;
        }
    })

    SLSRequestNotificationsForWindows(g_connection, window_list, window_count);
    free(window_list);
}

static enum ffm_mode ffm_value;
static int open_menus;
static bool menu_window_seen;
static uint64_t menu_check_time;
static uint64_t menu_open_time;

#define MENU_UNOBSERVED_TIMEOUT_MS 3000.0f

//
// NOTE: Menus are counted per application, because an application that terminates
// while one of its menus is open never sends kAXMenuClosedNotification. Its menus
// are released on termination, so focus_follows_mouse does not stay disabled.
//

static void set_open_menus(struct application *application, int count)
{
    int previous = open_menus;
    open_menus += count - application->open_menus;
    application->open_menus = count;
    if (open_menus < 0) open_menus = 0;

    if (previous == 0 && open_menus > 0) {
        ffm_value = g_window_manager.ffm_mode;
        g_window_manager.ffm_mode = FFM_DISABLED;
        event_loop_cancel_ffm_delay();
        menu_window_seen = false;
        menu_open_time = read_os_timer();
    } else if (previous > 0 && open_menus == 0) {
        g_window_manager.ffm_mode = ffm_value;
        menu_window_seen = false;
        menu_open_time = 0;
    }
}

static bool menu_window_is_on_screen(void)
{
    int menu_level = CGWindowLevelForKey(kCGPopUpMenuWindowLevelKey);
    CFArrayRef window_list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
    if (!window_list) return true;

    bool found = false;
    for (int i = 0; i < CFArrayGetCount(window_list); ++i) {
        CFDictionaryRef dictionary = CFArrayGetValueAtIndex(window_list, i);
        CFNumberRef layer_ref = CFDictionaryGetValue(dictionary, kCGWindowLayer);
        if (!layer_ref) continue;

        int layer = 0;
        CFNumberGetValue(layer_ref, kCFNumberIntType, &layer);
        if (layer == menu_level) {
            found = true;
            break;
        }
    }

    CFRelease(window_list);
    return found;
}

//
// NOTE: An application that hangs or stays alive with a menu open may never send
// kAXMenuClosedNotification, which would leave focus_follows_mouse disabled. While a menu
// is counted open, look at the WindowServer at most twice a second for a popup-menu window
// and discard the count when none is on screen.
//

static void menu_count_check(void)
{
    if (open_menus <= 0) return;

    uint64_t now = read_os_timer();
    if (menu_check_time && ((float) (now - menu_check_time)) * (1000.0f / (float) read_os_freq()) < 500.0f) return;
    menu_check_time = now;

    if (menu_window_is_on_screen()) {
        if (!menu_window_seen) {
            menu_window_seen = true;
            debug("%s: open menus show up at window level %d; stale menu counts will be dropped\n", __FUNCTION__, CGWindowLevelForKey(kCGPopUpMenuWindowLevelKey));
        }
        return;
    }

    if (!menu_window_seen) {
        float dt = ((float) (now - menu_open_time)) * (1000.0f / (float) read_os_freq());
        if (dt < MENU_UNOBSERVED_TIMEOUT_MS) return;
        debug("%s: no popup-menu window seen for open menu count %d after %.1fs; discarding stale count\n", __FUNCTION__, open_menus, dt / 1000.0f);
    } else {
        debug("%s: no menu on screen, discarding stale open menu count %d\n", __FUNCTION__, open_menus);
    }

    table_for (struct application *application, g_window_manager.application, {
        application->open_menus = 0;
    })
    open_menus = 0;
    menu_window_seen = false;
    menu_open_time = 0;
    if (g_window_manager.ffm_mode == FFM_DISABLED) g_window_manager.ffm_mode = ffm_value;
}

void event_loop_reset_open_menus(void)
{
    if (open_menus > 0 && g_window_manager.ffm_mode == FFM_DISABLED) {
        g_window_manager.ffm_mode = ffm_value;
    }
    table_for (struct application *application, g_window_manager.application, {
        application->open_menus = 0;
    })
    open_menus = 0;
    menu_window_seen = false;
    menu_open_time = 0;
    menu_check_time = 0;
}

void event_loop_cancel_ffm_delay(void)
{
    if (!g_mouse_state.ffm_pending_window_id && !g_mouse_state.ffm_pending_display_id) return;

    g_mouse_state.ffm_pending_window_id = 0;
    g_mouse_state.ffm_pending_display_id = 0;
    g_mouse_state.ffm_pending_generation = (int)((uint32_t)g_mouse_state.ffm_pending_generation + 1);
}

bool event_loop_pending_gesture_active(void)
{
    if (!__atomic_load_n(&__pending_gesture, __ATOMIC_RELAXED)) return false;

    uint64_t pending_time = __atomic_load_n(&__pending_gesture_time, __ATOMIC_RELAXED);
    float dt = ((float) read_os_timer() - pending_time) * (1000.0f / (float) read_os_freq());
    if (dt < 3000.0f) return true;

    debug("%s: trackpad swipe never reported its end; dropping it\n", __FUNCTION__);
    __atomic_store_n(&__pending_gesture, false, __ATOMIC_RELEASE);
    return false;
}

// NOTE: tabs of one group share a frame, and a window of the same application in the same frame that
// loses focus to another is the tab being hidden. Its opacity is what shows for a moment when it is
// selected again, since WindowServer drops alpha changes while it is hidden, so it must not be dimmed.
static bool window_is_outgoing_tab(struct window *outgoing, struct window *incoming)
{
    if (!g_window_manager.window_native_tabs) return false;
    if (outgoing->application != incoming->application) return false;

    CGRect a = {}, b = {};
    SLSGetWindowBounds(g_connection, outgoing->id, &a);
    SLSGetWindowBounds(g_connection, incoming->id, &b);

    return fabs(a.origin.x - b.origin.x) < 2.0 && fabs(a.origin.y - b.origin.y) < 2.0 &&
           fabs(a.size.width - b.size.width) < 2.0 && fabs(a.size.height - b.size.height) < 2.0;
}

static void window_did_receive_focus(struct window_manager *wm, struct mouse_state *ms, struct window *window)
{
    struct window *focused_window = window_manager_find_window(wm, wm->focused_window_id);
    if (focused_window && focused_window != window && window_space(focused_window->id) == window_space(window->id) &&
        !window_is_outgoing_tab(focused_window, window)) {
        window_manager_set_window_opacity(wm, focused_window, g_window_manager.normal_window_opacity);
    }

    window_manager_set_window_opacity(wm, window, wm->active_window_opacity);

    struct view *view = window_manager_find_managed_window(wm, window);
    bool is_linear = view && view_is_linear_layout(view);
    bool eligible_warp = window->is_eligible && (!focused_window || focused_window->is_eligible);
    bool center_mouse = wm->focused_window_id != window->id && ms->ffm_window_id != window->id && eligible_warp;

    // NOTE: the scroll and accordion layouts move the window now that it has focus, so the mouse waits for that.
    if (center_mouse && !is_linear) window_manager_center_mouse(wm, window);

    if (wm->focused_window_id != window->id) {
        wm->last_window_id = wm->focused_window_id;
    }

    wm->focused_window_id = window->id;
    wm->focused_window_request_id = window->id;
    wm->unseen_focused_window_id = 0;
    wm->focused_window_psn = window->application->psn;
    ms->ffm_window_id = 0;
    event_loop_cancel_ffm_delay();

    window_manager_record_last_focused_window(window->id);

    window_manager_relayer_on_focus(wm, window);

    // NOTE: A stack that loses focus turns its indicator grey.
    if (focused_window && focused_window != window) {
        struct view *focused_view = window_manager_find_managed_window(wm, focused_window);
        struct window_node *focused_node = focused_view ? view_find_window_node(focused_view, focused_window->id) : NULL;
        if (focused_node) stack_indicator_update(focused_view, focused_node);
    }

    if (!view) return;

    //
    // NOTE: the scroll and accordion layouts depend on which window has focus. This runs for every way a
    // window gains it: activating an application whose focused window stays the same sends no WINDOW_FOCUSED.
    // It can also run again for a window that has focus already, after the row was scrolled away from it.
    //

    // NOTE: the window comes to the top of its stack first, or the layout would put it behind the one that was there.
    struct window_node *node = view_find_window_node(view, window->id);
    for (int i = 1; node && i < node->window_count; ++i) {
        if (node->window_order[i] != window->id) continue;

        memmove(node->window_order + 1, node->window_order, sizeof(uint32_t) * i);
        node->window_order[0] = window->id;
        insert_feedback_rekey(node);

        break;
    }

    if (is_linear) {
        if (focused_window != window) view_scroll_follow_focus(view);
        view_update(view);
        view_flush(view);
        if (center_mouse) window_manager_center_mouse(wm, window);
    }

    if (node && node->window_count > 1) stack_indicator_update(view, node);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
static EVENT_HANDLER(APPLICATION_FRONT_SWITCHED);

static EVENT_HANDLER(APPLICATION_LAUNCHED)
{
    struct process *process = context;

    if (__atomic_load_n(&process->terminated, __ATOMIC_RELAXED)) {
        debug("%s: %s (%d) terminated during launch\n", __FUNCTION__, process->name, process->pid);
        window_manager_remove_lost_front_switched_event(&g_window_manager, process->pid);
        return;
    }

    if (!__atomic_load_n(&process->ns_application, __ATOMIC_RELAXED)) {
        debug("%s: %s (%d) missing ns_application. fetching..\n", __FUNCTION__, process->name, process->pid);
        __atomic_store_n(&process->ns_application, workspace_application_create_running_ns_application(process), __ATOMIC_RELEASE);

        if (!__atomic_load_n(&process->ns_application, __ATOMIC_RELAXED)) {
            debug("%s: %s (%d) unable to fetch ns_application..\n", __FUNCTION__, process->name, process->pid);

            __block ProcessSerialNumber psn = process->psn;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.1f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                struct process *_process = process_manager_find_process(&g_process_manager, &psn);
                if (_process) event_loop_post(&g_event_loop, APPLICATION_LAUNCHED, _process, 0);
            });

            return;
        }
    }

    if (!workspace_application_is_finished_launching(process)) {
        debug("%s: %s (%d) is not finished launching, subscribing to finishedLaunching changes\n", __FUNCTION__, process->name, process->pid);
        workspace_application_observe_finished_launching(g_workspace_context, process);

        //
        // NOTE(asmvik): Do this again in case of race-conditions between the previous check and key-value observation subscription.
        // Not actually sure if this can happen in practice..
        //

        if (workspace_application_is_finished_launching(process)) {
            @try {
                NSRunningApplication *application = __atomic_load_n(&process->ns_application, __ATOMIC_RELAXED);
                if (application && [application observationInfo]) {
                    [application removeObserver:g_workspace_context forKeyPath:@"finishedLaunching" context:process];
                }
            } @catch (NSException * __unused exception) {}
        } else { return; }
    }

    if (!workspace_application_is_observable(process)) {
        debug("%s: %s (%d) is not observable, subscribing to activationPolicy changes\n", __FUNCTION__, process->name, process->pid);
        workspace_application_observe_activation_policy(g_workspace_context, process);

        //
        // NOTE(asmvik): Do this again in case of race-conditions between the previous check and key-value observation subscription.
        // Not actually sure if this can happen in practice..
        //

        if (workspace_application_is_observable(process)) {
            @try {
                NSRunningApplication *application = __atomic_load_n(&process->ns_application, __ATOMIC_RELAXED);
                if (application && [application observationInfo]) {
                    [application removeObserver:g_workspace_context forKeyPath:@"activationPolicy" context:process];
                }
            } @catch (NSException * __unused exception) {}
        } else { return; }
    }

    //
    // NOTE(asmvik): If we somehow receive a duplicate launched event due to the subscription-timing-mess above,
    // simply ignore the event..
    //

    struct application *application = window_manager_find_application(&g_window_manager, process->pid);
    if (application) { return; } else { application = application_create(process); }

    if (!application_observe(application)) {
        bool ax_retry = application->ax_retry;

        application_unobserve(application);
        application_destroy(application);
        debug("%s: could not observe notifications for %s (%d) (%d)\n", __FUNCTION__, process->name, process->pid, ax_retry);

        uint64_t retry_delay = ax_retry ? process_ax_retry(process) : 0;
        if (retry_delay) {
            __block ProcessSerialNumber psn = process->psn;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, retry_delay), dispatch_get_main_queue(), ^{
                struct process *_process = process_manager_find_process(&g_process_manager, &psn);
                if (_process) event_loop_post(&g_event_loop, APPLICATION_LAUNCHED, _process, 0);
            });
        } else if (ax_retry) {
            debug("%s: giving up on %s (%d) after %d retries\n", __FUNCTION__, process->name, process->pid, process->ax_retry_count);
        }

        return;
    }

    bool recovering = process->recovering;
    if (recovering) process->recovering = false;
    process->ax_retry_count = 0;

    //
    // NOTE: handle a front switch that came too early at the end of this event instead of posting it again, as the event
    // that frees the process may be in the queue already.
    //

    bool lost_front_switched = window_manager_find_lost_front_switched_event(&g_window_manager, process->pid);
    if (lost_front_switched) window_manager_remove_lost_front_switched_event(&g_window_manager, process->pid);

    debug("%s: %s (%d)\n", __FUNCTION__, process->name, process->pid);
    window_manager_add_application(&g_window_manager, application);

    if (recovering) {
        window_manager_add_existing_application_windows(&g_space_manager, &g_window_manager, application, -1);
        if (g_window_manager.window_native_tabs) {
            window_manager_add_existing_application_tabs(&g_space_manager, &g_window_manager, application);
        }

        int display_count;
        uint32_t *display_list = display_manager_active_display_list(&display_count);
        for (int i = 0; display_list && i < display_count; ++i) {
            uint64_t sid = display_space_id(display_list[i]);
            if (sid && space_is_user(sid)) {
                window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, sid);
            }
        }

        update_window_notifications();
        if (lost_front_switched) EVENT_HANDLER_APPLICATION_FRONT_SWITCHED(process, 0);
        return;
    }

    event_signal_push(SIGNAL_APPLICATION_LAUNCHED, application);

    int window_count;
    struct window **window_list = window_manager_add_application_windows(&g_space_manager, &g_window_manager, application, &window_count);

    //
    // NOTE: The AX API only returns windows on visible spaces. An application that restores its windows on
    // an inactive space while launching (e.g. relaunch after an update) would otherwise never have them tracked.
    //

    window_manager_add_existing_application_windows(&g_space_manager, &g_window_manager, application, -1);
    uint32_t prev_window_id = g_window_manager.focused_window_id;

    uint64_t sid;
    bool default_origin = g_window_manager.window_origin_mode == WINDOW_ORIGIN_DEFAULT;

    if (!default_origin) {
        if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_FOCUSED) {
            sid = g_space_manager.current_space_id;
        } else /* if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_CURSOR) */ {
            sid = space_manager_cursor_space();
        }
    }

    int view_count = 0;
    struct view **view_list = ts_alloc_list(struct view *, window_count);

    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_list[i];

        if (window_manager_should_manage_window(window) &&
            !window_check_flag(window, WINDOW_TAB_MEMBER) &&
            !window_manager_find_managed_window(&g_window_manager, window)) {
            if (default_origin) sid = window_space(window->id);

            struct view *view = space_manager_find_view(&g_space_manager, sid);
            if (view->layout != VIEW_FLOAT) {
                //
                // @cleanup
                //
                // :AXBatching
                //
                // NOTE(asmvik): Batch all operations and mark the view as dirty so that we can perform a single flush,
                // making sure that each window is only moved and resized a single time, when the final layout has been computed.
                // This is necessary to make sure that we do not call the AX API for each modification to the tree.
                //

                window_manager_adjust_layer(window, LAYER_BELOW);
                view_add_window_node_with_insertion_point(view, window, prev_window_id);
                window_manager_add_managed_window(&g_window_manager, window, view);

                view_set_flag(view, VIEW_IS_DIRTY);
                view_list[view_count++] = view;

                prev_window_id = window->id;
            }
        }

        if (window_manager_is_window_eligible(window)) {
            event_signal_push(SIGNAL_WINDOW_CREATED, window);
        }
    }

    //
    // @cleanup
    //
    // :AXBatching
    //
    // NOTE(asmvik): Flush previously batched operations if the view is marked as dirty.
    // This is necessary to make sure that we do not call the AX API for each modification to the tree.
    //

    for (int i = 0; i < view_count; ++i) {
        struct view *view = view_list[i];
        if (!space_is_visible(view->sid)) continue;
        if (!view_is_dirty(view))         continue;

        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    }

    update_window_notifications();
    if (lost_front_switched) EVENT_HANDLER_APPLICATION_FRONT_SWITCHED(process, 0);
}

static uint64_t focus_restore_source_space(uint32_t wid)
{
    struct window *window = wid ? window_manager_find_window(&g_window_manager, wid) : NULL;
    if (window) {
        uint64_t sid = window_space(window->id);
        if (sid) return sid;
    }

    return space_manager_active_space();
}

static void restore_focus_on_space(uint64_t sid, uint32_t outgoing_wid)
{
    if (!sid) return;

    uint32_t wid = window_manager_focus_restore_wid(sid, outgoing_wid);
    window_manager_restore_space_focus(&g_window_manager, sid, wid, 0);
}

static EVENT_HANDLER(APPLICATION_TERMINATED)
{
    struct process *process = context;

    struct application *application = window_manager_find_application(&g_window_manager, process->pid);

    if (!application) {
        debug("%s: %s (%d) (not observed)\n", __FUNCTION__, process->name, process->pid);
        goto out;
    }

    debug("%s: %s (%d)\n", __FUNCTION__, process->name, process->pid);

    bool restore_focus = g_space_manager.focus_restore &&
                         (g_process_manager.front_pid == process->pid ||
                         (g_process_manager.last_front_pid == process->pid && !g_window_manager.focused_window_id));
    uint32_t restore_wid = restore_focus ? g_window_manager.focused_window_id : 0;
    uint64_t restore_sid = restore_focus ? focus_restore_source_space(restore_wid) : 0;

    event_signal_push(SIGNAL_APPLICATION_TERMINATED, application);
    set_open_menus(application, 0);
    window_manager_remove_application(&g_window_manager, application->pid);

    for (int i = 0; i < buf_len(g_window_manager.applications_to_refresh);) {
        if (application == g_window_manager.applications_to_refresh[i]) {
            buf_del(g_window_manager.applications_to_refresh, i);
        } else {
            ++i;
        }
    }

    int window_count;
    struct window **window_list = window_manager_find_application_windows(&g_window_manager, application, &window_count);

    int view_count = 0;
    struct view **view_list = ts_alloc_list(struct view *, window_count);

    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_list[i];

        //
        // NOTE: a window that was destroyed before its application has a WINDOW_DESTROYED event in the queue behind this
        // one. Everything that needs the application has to happen here, so that event only frees the window.
        //

        bool is_destroy_pending = !__sync_bool_compare_and_swap(&window->id_ptr, &window->id, NULL);
        rfs_did_destroy_window(window);

        struct view *view = window_manager_find_managed_window(&g_window_manager, window);
        if (view) {

            //
            // @cleanup
            //
            // :AXBatching
            //
            // NOTE(asmvik): Batch all operations and mark the view as dirty so that we can perform a single flush,
            // making sure that each window is only moved and resized a single time, when the final layout has been computed.
            // This is necessary to make sure that we do not call the AX API for each modification to the tree.
            //

            view_remove_window_node(view, window);
            window_manager_remove_managed_window(&g_window_manager, window->id);

            view_set_flag(view, VIEW_IS_DIRTY);
            view_list[view_count++] = view;
        }

        if (g_mouse_state.window == window) g_mouse_state.window = NULL;
        if (g_mouse_state.ffm_window_id == window->id) g_mouse_state.ffm_window_id = 0;
        if (g_mouse_state.ffm_pending_window_id == window->id) event_loop_cancel_ffm_delay();

        if (window->is_eligible) {
            event_signal_push(SIGNAL_WINDOW_DESTROYED, window);
        }

        window_manager_remove_scratchpad_for_window(&g_window_manager, window, false);
        window_manager_remove_window(&g_window_manager, window->id);
        window_unobserve(window);

        if (is_destroy_pending) {
            window->application = NULL;
        } else {
            window_destroy(window);
        }
    }

    application_unobserve(application);
    application_destroy(application);

    //
    // @cleanup
    //
    // :AXBatching
    //
    // NOTE(asmvik): Flush previously batched operations if the view is marked as dirty.
    // This is necessary to make sure that we do not call the AX API for each modification to the tree.
    //

    for (int i = 0; i < view_count; ++i) {
        struct view *view = view_list[i];
        if (!space_is_visible(view->sid)) continue;
        if (!view_is_dirty(view))         continue;

        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    }

    if (restore_focus) restore_focus_on_space(restore_sid, restore_wid);

    update_window_notifications();

out:
    process_destroy(process);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
//
// NOTE: Move to the space of an application that was activated while none of its windows are on screen.
// The accessibility element is optional: a process running under a debugger is never sent accessibility
// requests, as one that is stopped at a breakpoint would block the event loop.
//
static struct { uint64_t target_sid; uint64_t time; } g_last_follow_to_space;

static void application_follow_to_space(uint64_t target_sid, ProcessSerialNumber psn, AXUIElementRef ref)
{
    uint64_t now = read_os_timer();

    bool gesture_in_progress = event_loop_pending_gesture_active();
    uint64_t last_gesture_time = __atomic_load_n(&__last_gesture_time, __ATOMIC_RELAXED);
    uint64_t dt_gesture_ms = (now > last_gesture_time) ? (now - last_gesture_time) / 1000000ULL : 0;
    bool in_mc = mission_control_is_active();

    //
    // NOTE: When we move to an empty space, the system activates the next application in its
    // activation order. That is not a user request to visit that application, so stay on the empty space.
    //

    uint64_t last_empty_focus_time = __atomic_load_n(&__last_empty_space_focus_time, __ATOMIC_RELAXED);
    uint64_t dt_empty_focus_ms = (now > last_empty_focus_time) ? (now - last_empty_focus_time) / 1000000ULL : 0;

    if (dt_empty_focus_ms < 400) {
        debug("%s: suppressing space switch to %lld after focusing an empty space (dt=%llums)\n",
              __FUNCTION__, target_sid, dt_empty_focus_ms);
    } else if (in_mc || gesture_in_progress || dt_gesture_ms < 400) {
        debug("%s: suppressing space switch to %lld during %s (in_prog=%d, dt=%llums, mc=%d)\n",
              __FUNCTION__, target_sid, in_mc ? "mission control" : "trackpad gesture", gesture_in_progress, dt_gesture_ms, in_mc);
    } else {
        uint64_t dt_ms = (now > g_last_follow_to_space.time) ? (now - g_last_follow_to_space.time) / 1000000ULL : 0;
        if (target_sid == g_last_follow_to_space.target_sid && dt_ms < 250) {
            debug("%s: suppressing duplicate space switch to %lld (dt=%llums)\n", __FUNCTION__, target_sid, dt_ms);
        } else if (target_sid != g_last_follow_to_space.target_sid && dt_ms < 200) {
            debug("%s: rate-limiting rapid space switch to %lld (dt=%llums < 200ms)\n", __FUNCTION__, target_sid, dt_ms);
        } else {
            g_last_follow_to_space.target_sid = target_sid;
            g_last_follow_to_space.time = now;
            __atomic_store_n(&__last_space_change_time, now, __ATOMIC_RELEASE);

            uint64_t last_cmd_tab_time = __atomic_load_n(&__last_cmd_tab_time, __ATOMIC_RELAXED);
            float dt = ((float) now - last_cmd_tab_time) * (1000.0f / (float)read_os_freq());
            if (dt > 1500.0f && ref) {
                CFTypeRef dummy = NULL;
                AXUIElementCopyAttributeValue(ref, CFSTR("__fence"), &dummy);
            }

            SLSSpaceSetFrontPSN(g_connection, target_sid, psn);
            space_manager_focus_space(target_sid);
        }
    }
}

static EVENT_HANDLER(APPLICATION_FRONT_SWITCHED)
{
    struct process *process = context;
    struct application *application = window_manager_find_application(&g_window_manager, process->pid);

    if (!application) {
        window_manager_add_lost_front_switched_event(&g_window_manager, process->pid);
        return;
    }

    if (mission_control_is_active()) {
        //
        // NOTE: When Mission Control opens, macOS 27.2 activates an application on another space by itself, and
        // Mission Control then shows that space. Hovering a window also activates it. Activations that do not match
        // the window under the cursor (the window a gesture would select) are not the user's doing, so put the
        // application that Mission Control was opened from back in front. A click selects a window as well,
        // but its activation arrives while Mission Control is closing, when the window may not be found under the
        // cursor any more, so an activation after a click is never undone.
        //

        pid_t prev_pid = __atomic_load_n(&g_mission_control_prev_pid, __ATOMIC_RELAXED);
        uint32_t prev_wid = __atomic_load_n(&g_mission_control_prev_wid, __ATOMIC_RELAXED);
        uint64_t prev_sid = __atomic_load_n(&g_mission_control_prev_sid, __ATOMIC_RELAXED);
        int reverted = __atomic_load_n(&g_mission_control_reverted_activations, __ATOMIC_RELAXED);
        bool mouse_clicked = __atomic_load_n(&g_mission_control_mouse_clicked, __ATOMIC_RELAXED);

        if (!mouse_clicked && prev_pid && process->pid != prev_pid && reverted < 3) {
            CGEventRef cursor_event = CGEventCreate(NULL);
            CGPoint cursor = CGEventGetLocation(cursor_event);
            CFRelease(cursor_event);

            uint64_t shown_sid = display_space_id(display_manager_point_display_id(cursor));
            struct window *hover_window = window_manager_find_window(&g_window_manager, workspace_mission_control_window_at_point(cursor, shown_sid));
            bool cursor_moved = __atomic_load_n(&g_mission_control_cursor_moved, __ATOMIC_RELAXED);
            bool hovered = hover_window && hover_window->application->pid == process->pid && (window_space(hover_window->id) == prev_sid || cursor_moved);

            struct window *prev_window = window_manager_find_window(&g_window_manager, prev_wid);
            if (!hovered && prev_window) {
                debug("%s: %s (%d) activated during mission control without being under the cursor, reactivating %s..\n",
                      __FUNCTION__, process->name, process->pid, prev_window->application->name);
                __atomic_store_n(&g_mission_control_reverted_activations, reverted + 1, __ATOMIC_RELEASE);
                _SLPSSetFrontProcessWithOptions(&prev_window->application->psn, prev_window->id, kCPSUserGenerated);
                return;
            }
        }

        debug("%s: %s (%d) front switched during mission control, ignoring..\n", __FUNCTION__, process->name, process->pid);
        return;
    }

    uint64_t now = read_os_timer();
    uint64_t last_mc_exit = __atomic_load_n(&g_mission_control_exit_time, __ATOMIC_RELAXED);
    uint64_t dt_mc_exit_ms = (now > last_mc_exit) ? (now - last_mc_exit) / 1000000ULL : 0;
    bool mouse_clicked = __atomic_load_n(&g_mission_control_mouse_clicked, __ATOMIC_RELAXED);
    uint32_t prev_wid = __atomic_load_n(&g_mission_control_prev_wid, __ATOMIC_RELAXED);
    uint64_t prev_sid = __atomic_load_n(&g_mission_control_prev_sid, __ATOMIC_RELAXED);
    pid_t prev_pid = __atomic_load_n(&g_mission_control_prev_pid, __ATOMIC_RELAXED);

    if (dt_mc_exit_ms < 600 && !mouse_clicked && !mission_control_user_focused_space_since_exit()) {
        if (prev_pid && process->pid == prev_pid) {
            debug("%s: %s (%d) matches prev_pid, allowing restoration after mission control exit..\n", __FUNCTION__, process->name, process->pid);
        } else {
            struct window *restore_win = NULL;
            if (prev_wid) {
                restore_win = window_manager_find_window(&g_window_manager, prev_wid);

                //
                // NOTE: the previous application can have no window on the previous space -- the user went there
                // without activating anything. Putting it in front of that space makes the space hand focus back to
                // its own top window, which is suppressed again here, and the two keep reordering windows across
                // spaces until one of them leaves a window ordered in on a space it does not belong to.
                //

                if (restore_win && prev_sid && window_space(restore_win->id) != prev_sid && !window_is_sticky(restore_win->id)) {
                    restore_win = NULL;
                }
            }
            if (!restore_win && prev_sid) {
                restore_win = window_manager_find_window_on_space_by_rank_filtering_window(&g_window_manager, prev_sid, 1, 0);
            }

            if (restore_win && restore_win->application->pid == process->pid) {
                debug("%s: %s (%d) owns the top window of space %lld, allowing front switch after mission control exit..\n",
                      __FUNCTION__, process->name, process->pid, prev_sid);
                goto allow;
            }

            debug("%s: %s (%d) spurious front switch after mission control cancellation (prev_pid=%d), suppressing..\n",
                  __FUNCTION__, process->name, process->pid, prev_pid);

            if (restore_win) {
                debug("%s: forcing front process back to %s (%d) on space %lld\n",
                      __FUNCTION__, restore_win->application->name, restore_win->id, prev_sid);
                SLSSpaceSetFrontPSN(g_connection, prev_sid, restore_win->application->psn);
                window_manager_focus_window_with_raise(&restore_win->application->psn, restore_win->id, restore_win->ref);
                g_process_manager.last_front_pid = g_process_manager.front_pid;
                g_process_manager.front_pid = restore_win->application->pid;
                g_window_manager.last_window_id = g_window_manager.focused_window_id;
                g_window_manager.focused_window_id = restore_win->id;
                g_window_manager.focused_window_request_id = restore_win->id;
                g_window_manager.focused_window_psn = restore_win->application->psn;
                window_manager_record_last_focused_window(restore_win->id);
                window_manager_relayer_on_focus(&g_window_manager, restore_win);
            } else {
                _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
            }
            return;
        }
    }

allow:
    (void) 0;
    int before_window_count = g_window_manager.window.count;

    for (int i = 0; i < buf_len(g_window_manager.applications_to_refresh); ++i) {
        if (application == g_window_manager.applications_to_refresh[i]) {
            debug("%s: %s has windows that are not yet resolved\n", __FUNCTION__, application->name);
            window_manager_add_existing_application_windows(&g_space_manager, &g_window_manager, application, i);
            break;
        }
    }

    // NOTE: a window can appear without yabai seeing kAXWindowCreated, such as one that was
    // ordered out while yabai captured the application at startup; capture it on the next switch.
    // The AX probe can block while the application is busy, so do it at most once a second.
    uint64_t check_at = read_os_timer();
    bool check_untracked = !application->untracked_checked_at || (check_at - application->untracked_checked_at) >= read_os_freq();
    if (check_untracked) {
        application->untracked_checked_at = check_at;
        window_manager_add_untracked_application_windows(&g_space_manager, &g_window_manager, application);
    }

    if (g_window_manager.window.count != before_window_count) {
        // NOTE: a captured window can belong to another display's visible space, which this
        // handler does not validate; do it here so the window does not keep a stale frame.
        int display_count;
        uint32_t *display_list = display_manager_active_display_list(&display_count);
        for (int i = 0; display_list && i < display_count; ++i) {
            uint64_t sid = display_space_id(display_list[i]);
            if (sid && sid != g_space_manager.current_space_id && space_is_user(sid)) {
                window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, sid);
            }
        }
    }

    window_manager_report_untracked_windows(&g_window_manager, application, "front switched");

    uint32_t active_did = display_manager_active_display_id();
    uint64_t active_sid = display_space_id(active_did);

    int win_count = 0;
    struct window **win_list = window_manager_find_application_windows(&g_window_manager, application, &win_count);
    struct window *visible_win = NULL;
    bool focused_on_visible_space = false;

    //
    // NOTE: A hidden native tab is ordered out, and WindowServer keeps reporting the space it was last shown on,
    // even after its group has moved to another space. It says nothing about where the application is, so only
    // the windows that are actually shown are considered when deciding whether to follow the application.
    //

    for (int w = 0; w < win_count; ++w) {
        struct window *win = win_list[w];
        if (window_check_flag(win, WINDOW_TAB_MEMBER)) continue;
        if (window_check_flag(win, WINDOW_STICKY) || window_is_sticky(win->id)) {
            focused_on_visible_space = true;
            if (!visible_win) visible_win = win;
            break;
        }
        uint64_t w_sid = window_space(win->id);
        if (w_sid && space_is_visible(w_sid)) {
            focused_on_visible_space = true;
            if (!visible_win || w_sid == active_sid) {
                visible_win = win;
            }
        }
    }

    if (g_space_manager.skip_window_focus_animation) {
        uint64_t target_sid = 0;

        if (!focused_on_visible_space) {
            uint32_t focused_wid = application_focused_window(application);
            if (focused_wid) {
                if (window_is_sticky(focused_wid)) {
                    focused_on_visible_space = true;
                } else {
                    uint64_t focused_sid = window_space(focused_wid);
                    if (focused_sid) {
                        if (space_is_visible(focused_sid)) {
                            focused_on_visible_space = true;
                        } else {
                            target_sid = focused_sid;
                        }
                    }
                }
            }

            if (!target_sid && win_count > 0) {
                for (int w = 0; w < win_count; ++w) {
                    if (window_check_flag(win_list[w], WINDOW_TAB_MEMBER)) continue;
                    if (!window_is_sticky(win_list[w]->id) && !window_check_flag(win_list[w], WINDOW_STICKY)) {
                        uint64_t w_sid = window_space(win_list[w]->id);
                        if (w_sid) {
                            target_sid = w_sid;
                            break;
                        }
                    }
                }
            }

            if (!target_sid && application->connection > 0) {
                target_sid = process_manager_active_space_for_psn(application->connection);
            }

            if (!focused_on_visible_space && target_sid && !space_is_visible(target_sid)) {
                application_follow_to_space(target_sid, process->psn, application->ref);
            }
        }
    }

    struct application *deactivated_application = window_manager_find_application(&g_window_manager, g_process_manager.front_pid);
    if (deactivated_application) event_signal_push(SIGNAL_APPLICATION_DEACTIVATED, deactivated_application);

    debug("%s: %s (%d)\n", __FUNCTION__, process->name, process->pid);
    event_signal_push(SIGNAL_APPLICATION_ACTIVATED, application);
    g_process_manager.switch_event_time = GetCurrentEventTime();
    g_process_manager.last_front_pid = g_process_manager.front_pid;
    g_process_manager.front_pid = process->pid;
    event_signal_push(SIGNAL_APPLICATION_FRONT_SWITCHED, NULL);
    uint32_t application_focused_window_id = application_focused_window(application);
    struct window *window = window_manager_find_window(&g_window_manager, application_focused_window_id);

    if (visible_win) {
        if (!window || !space_is_visible(window_space(window->id))) {
            window = visible_win;
        }
    } else if (!window && win_count > 0) {
        for (int w = 0; w < win_count; ++w) {
            if (window_check_flag(win_list[w], WINDOW_TAB_MEMBER)) continue;
            uint64_t sid = window_space(win_list[w]->id);
            if (space_is_visible(sid) || window_is_sticky(win_list[w]->id) || window_check_flag(win_list[w], WINDOW_STICKY)) {
                window = win_list[w];
                break;
            }
        }
    }

    if (!window) {
        if (dt_mc_exit_ms < 800 && !mission_control_user_focused_space_since_exit()) {
            struct window *curr_win = window_manager_find_window_on_space_by_rank_filtering_window(&g_window_manager, g_space_manager.current_space_id, 1, 0);
            if (curr_win) {
                debug("%s: suppressing front switch to %s with no windows on current space %lld, restoring %s %d\n",
                      __FUNCTION__, application->name, g_space_manager.current_space_id, curr_win->application->name, curr_win->id);
                SLSSpaceSetFrontPSN(g_connection, g_space_manager.current_space_id, curr_win->application->psn);
                window_manager_focus_window_with_raise(&curr_win->application->psn, curr_win->id, curr_win->ref);
                g_process_manager.last_front_pid = g_process_manager.front_pid;
                g_process_manager.front_pid = curr_win->application->pid;
                g_window_manager.last_window_id = g_window_manager.focused_window_id;
                g_window_manager.focused_window_id = curr_win->id;
                g_window_manager.focused_window_request_id = curr_win->id;
                g_window_manager.focused_window_psn = curr_win->application->psn;
                window_manager_record_last_focused_window(curr_win->id);
                window_manager_relayer_on_focus(&g_window_manager, curr_win);
                return;
            } else {
                _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
                return;
            }
        }

        struct window *focused_window = window_manager_find_window(&g_window_manager, g_window_manager.focused_window_id);
        if (focused_window) {
            window_manager_set_window_opacity(&g_window_manager, focused_window, g_window_manager.normal_window_opacity);
        }

        g_window_manager.last_window_id = g_window_manager.focused_window_id;
        g_window_manager.focused_window_id = 0;
        g_window_manager.focused_window_request_id = 0;
        g_window_manager.focused_window_psn = application->psn;
        g_mouse_state.ffm_window_id = 0;
        event_loop_cancel_ffm_delay();
        window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, g_space_manager.current_space_id);
        return;
    }

    window_did_receive_focus(&g_window_manager, &g_mouse_state, window);
    event_signal_push(SIGNAL_WINDOW_FOCUSED, window);
    __atomic_store_n(&__pending_window_focus, false, __ATOMIC_RELEASE);
    window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, g_space_manager.current_space_id);
}
#pragma clang diagnostic pop

static EVENT_HANDLER(DEBUGGED_APPLICATION_FRONT_SWITCHED)
{
    pid_t pid = (pid_t)(intptr_t) context;
    int connection = param1;

    if (!g_space_manager.skip_window_focus_animation) return;

    uint64_t now = read_os_timer();
    uint64_t last_mc_exit = __atomic_load_n(&g_mission_control_exit_time, __ATOMIC_RELAXED);
    uint64_t dt_mc_exit_ms = (now > last_mc_exit) ? (now - last_mc_exit) / 1000000ULL : 0;
    if (dt_mc_exit_ms < 600 && !mission_control_user_focused_space_since_exit()) {
        debug("%s: %d front switched right after mission control, ignoring..\n", __FUNCTION__, pid);
        return;
    }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    ProcessSerialNumber psn = {0};
    if (GetProcessForPID(pid, &psn) != noErr) return;
#pragma clang diagnostic pop

    uint64_t sid = process_manager_active_space_for_psn(connection);
    if (!sid || space_is_visible(sid)) return;

    debug("%s: %d is running under a debugger, following it to space %lld\n", __FUNCTION__, pid, sid);
    application_follow_to_space(sid, psn, NULL);
}

static EVENT_HANDLER(APPLICATION_VISIBLE)
{
    struct application *application = window_manager_find_application(&g_window_manager, (pid_t)(intptr_t) context);
    if (!application) return;

    debug("%s: %s\n", __FUNCTION__, application->name);
    application->is_hidden = false;

    int window_count;
    struct window **window_list = window_manager_find_application_windows(&g_window_manager, application, &window_count);
    uint32_t prev_window_id = g_window_manager.last_window_id;

    int view_count = 0;
    struct view **view_list = ts_alloc_list(struct view *, window_count);

    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_list[i];

        if (window_manager_should_manage_window(window) &&
            !window_check_flag(window, WINDOW_TAB_MEMBER) &&
            !window_manager_find_managed_window(&g_window_manager, window)) {
            struct view *view = space_manager_find_view(&g_space_manager, window_space(window->id));
            if (view->layout == VIEW_FLOAT) continue;

            //
            // @cleanup
            //
            // :AXBatching
            //
            // NOTE(asmvik): Batch all operations and mark the view as dirty so that we can perform a single flush,
            // making sure that each window is only moved and resized a single time, when the final layout has been computed.
            // This is necessary to make sure that we do not call the AX API for each modification to the tree.
            //

            window_manager_adjust_layer(window, LAYER_BELOW);
            view_add_window_node_with_insertion_point(view, window, prev_window_id);
            window_manager_add_managed_window(&g_window_manager, window, view);

            view_set_flag(view, VIEW_IS_DIRTY);
            view_list[view_count++] = view;

            prev_window_id = window->id;
        }
    }

    //
    // @cleanup
    //
    // :AXBatching
    //
    // NOTE(asmvik): Flush previously batched operations if the view is marked as dirty.
    // This is necessary to make sure that we do not call the AX API for each modification to the tree.
    //

    for (int i = 0; i < view_count; ++i) {
        struct view *view = view_list[i];
        if (!space_is_visible(view->sid)) continue;
        if (!view_is_dirty(view))         continue;

        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    }

    event_signal_push(SIGNAL_APPLICATION_VISIBLE, application);
}

static EVENT_HANDLER(APPLICATION_HIDDEN)
{
    struct application *application = window_manager_find_application(&g_window_manager, (pid_t)(intptr_t) context);
    if (!application) return;

    debug("%s: %s\n", __FUNCTION__, application->name);

    bool restore_focus = g_space_manager.focus_restore &&
                         (g_process_manager.front_pid == application->pid ||
                         (g_process_manager.last_front_pid == application->pid && !g_window_manager.focused_window_id));
    uint32_t restore_wid = restore_focus ? g_window_manager.focused_window_id : 0;
    uint64_t restore_sid = restore_focus ? focus_restore_source_space(restore_wid) : 0;
    application->is_hidden = true;

    int window_count;
    struct window **window_list = window_manager_find_application_windows(&g_window_manager, application, &window_count);

    int view_count = 0;
    struct view **view_list = ts_alloc_list(struct view *, window_count);

    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_list[i];

        struct view *view = window_manager_find_managed_window(&g_window_manager, window);
        if (view) {

            //
            // @cleanup
            //
            // :AXBatching
            //
            // NOTE(asmvik): Batch all operations and mark the view as dirty so that we can perform a single flush,
            // making sure that each window is only moved and resized a single time, when the final layout has been computed.
            // This is necessary to make sure that we do not call the AX API for each modification to the tree.
            //

            window_manager_adjust_layer(window, LAYER_NORMAL);
            view_remove_window_node(view, window);
            window_manager_remove_managed_window(&g_window_manager, window->id);
            window_manager_purify_window(&g_window_manager, window);

            view_set_flag(view, VIEW_IS_DIRTY);
            view_list[view_count++] = view;
        }
    }

    //
    // @cleanup
    //
    // :AXBatching
    //
    // NOTE(asmvik): Flush previously batched operations if the view is marked as dirty.
    // This is necessary to make sure that we do not call the AX API for each modification to the tree.
    //

    for (int i = 0; i < view_count; ++i) {
        struct view *view = view_list[i];
        if (!space_is_visible(view->sid)) continue;
        if (!view_is_dirty(view))         continue;

        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    }

    if (restore_focus) restore_focus_on_space(restore_sid, restore_wid);

    event_signal_push(SIGNAL_APPLICATION_HIDDEN, application);
}

static bool tabbed_window_swap(struct view *view, struct window *a, struct window *b);

#define TAB_SWITCH_PAIR_MS 250.0f
#define TAB_ORDERED_OUT_SLOTS 8

// NOTE: deduped by wid -- an open menu repeats the removal for its own untracked wid and would
// otherwise flush the entry the create reads back.
static struct {
    uint32_t wid[TAB_ORDERED_OUT_SLOTS];
    uint64_t time[TAB_ORDERED_OUT_SLOTS];
    int index;
} g_tab_ordered_out;

static void tab_ordered_out_record(uint32_t wid)
{
    for (int i = 0; i < TAB_ORDERED_OUT_SLOTS; ++i) {
        if (g_tab_ordered_out.wid[i] != wid) continue;
        g_tab_ordered_out.time[i] = read_os_timer();
        return;
    }

    g_tab_ordered_out.wid[g_tab_ordered_out.index] = wid;
    g_tab_ordered_out.time[g_tab_ordered_out.index] = read_os_timer();
    g_tab_ordered_out.index = (g_tab_ordered_out.index + 1) % TAB_ORDERED_OUT_SLOTS;
}

// NOTE: a recent removal alone cannot refuse the tile -- a new window of an app that posts the create
// before the space add is not ordered in either, and gets no 815 to recover on.
static bool tabbed_window_adopt_hidden(struct window *window)
{
    if (!g_window_manager.window_native_tabs) return false;

    uint64_t now = read_os_timer();

    for (int i = 0; i < TAB_ORDERED_OUT_SLOTS; ++i) {
        if (g_tab_ordered_out.wid[i] != window->id) continue;
        if (((float)(now - g_tab_ordered_out.time[i])) * (1000.0f / (float) read_os_freq()) >= TAB_SWITCH_PAIR_MS) return false;

        uint8_t ordered_in = 0;
        SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
        if (ordered_in) return false;

        window_set_flag(window, WINDOW_TAB_MEMBER);
        return true;
    }

    return false;
}

// NOTE: WindowServer drops an alpha change for a window that is ordered out, so a hidden tab keeps the
// opacity it had when it was hidden -- through window_opacity off and through focus moving elsewhere.
// Whatever it should have now is applied when it is shown again.
static void tabbed_window_sync_opacity(struct window *window)
{
    float opacity = window->opacity;
    if (opacity == 0.0f) {
        if (!g_window_manager.enable_window_opacity) {
            opacity = 1.0f;
        } else if (window->id == g_window_manager.focused_window_id) {
            opacity = g_window_manager.active_window_opacity;
        } else {
            opacity = g_window_manager.normal_window_opacity;
        }
    }

    if (fabsf(window_opacity(window->id) - opacity) > 0.001f) {
        window_manager_set_opacity(&g_window_manager, window, opacity);
    }
}

// NOTE: the incoming tab's own focus event names a window that is not tracked yet and is dropped, so
// the handover is the only place that sees focus move -- it has to carry the opacity along, or the new
// tab keeps the normal_window_opacity it was given when it was created. The outgoing tab is left alone:
// it is about to be hidden, and the opacity it keeps is what shows for a moment when it is selected again.
static void tabbed_window_hand_over_focus(struct window *from, struct window *to)
{
    if (g_window_manager.focused_window_id == from->id) {
        g_window_manager.focused_window_id = to->id;
        g_window_manager.focused_window_request_id = to->id;
        window_manager_record_last_focused_window(to->id);
    }

    tabbed_window_sync_opacity(to);
}

// NOTE: a floating group has no node to swap, so the state has to move to the tab that took over.
static void tabbed_window_hand_over_float(struct window *from, struct window *to)
{
    window_manager_hand_over_float(from, to);

    // NOTE: same as a swap -- the next tab pairs against the focused window.
    tabbed_window_hand_over_focus(from, to);
    if (g_window_manager.focused_window_id == to->id) {
        window_manager_relayer_on_focus(&g_window_manager, to);
    }
}

static uint64_t created_window_space(struct window *window)
{
    if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_DEFAULT) {
        return window_space(window->id);
    } else if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_FOCUSED) {
        return g_space_manager.current_space_id;
    } else /* if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_CURSOR) */ {
        return space_manager_cursor_space();
    }
}

static void tile_created_window_on_space(struct window *window, uint64_t sid)
{
    // NOTE: After a drag, the window usually has focus. Place it next to the window that had focus before.
    uint32_t insertion_point = g_window_manager.focused_window_id == window->id ? g_window_manager.last_window_id : 0;

    struct view *view = space_manager_tile_window_on_space_with_insertion_point(&g_space_manager, window, sid, insertion_point);
    window_manager_add_managed_window(&g_window_manager, window, view);
}

static void tile_windows_created_during_drag(void)
{
    table_for (struct window *window, g_window_manager.window, {
        if (window_check_flag(window, WINDOW_TILE_ON_MOUSE_UP)) {
            window_clear_flag(window, WINDOW_TILE_ON_MOUSE_UP);

            // NOTE: The window can be floating, minimized or tiled since it was created.
            if (window_manager_should_manage_window(window) &&
                !window_check_flag(window, WINDOW_TAB_MEMBER) &&
                !window_manager_find_managed_window(&g_window_manager, window)) {
                tile_created_window_on_space(window, created_window_space(window));
            }
        }
    })
}

static EVENT_HANDLER(WINDOW_CREATED)
{
    uint32_t window_id = (uint32_t) param1;
    if (!window_id) { CFRelease(context); return; }

    struct window *existing_window = window_manager_find_window(&g_window_manager, window_id);
    if (existing_window) { CFRelease(context); return; }

    pid_t window_pid = ax_window_pid(context);
    if (!window_pid) { CFRelease(context); return; }

    struct application *application = window_manager_find_application(&g_window_manager, window_pid);
    if (!application) { CFRelease(context); return; }

    struct window *window = window_manager_create_and_add_window(&g_space_manager, &g_window_manager, application, context, window_id, true);
    if (!window) return;

    window_manager_remove_used_one_shot_rules(&g_window_manager);

    uint64_t sid = 0;

    if (window_manager_should_manage_window(window) && !window_manager_find_managed_window(&g_window_manager, window) &&
        !tabbed_window_adopt_hidden(window)) {
        // NOTE: a new window whose same-app predecessor just left the space is that group's incoming
        // tab, and nothing else names the group -- the 1325/1326 pair cannot swap it because the
        // incoming window is not tracked until this event, so the predecessor is the only signal.
        uint32_t prev = g_window_manager.focused_window_id;
        struct window *a = prev && prev != window->id ? window_manager_find_window(&g_window_manager, prev) : NULL;
        struct view *tab_view = g_window_manager.window_native_tabs && a && a->application == window->application
                                  ? window_manager_find_managed_window(&g_window_manager, a) : NULL;

        uint8_t prev_ordered_in = 1;
        if (tab_view) SLSWindowIsOrderedIn(g_connection, a->id, &prev_ordered_in);

        // NOTE: the predecessor usually leaves the space after this event, which would tile the new
        // tab until the 1325/1326 pair undoes it. A tab bar alone proves nothing, as it can be shown on
        // a standalone window, but a bar with a second tab does -- even in a burst of new tabs.
        bool swapped = tab_view && tab_view->layout != VIEW_FLOAT &&
                       (!prev_ordered_in || window_ax_tab_count(window) > 1) &&
                       tabbed_window_swap(tab_view, a, window);

        bool floated = !swapped && g_window_manager.window_native_tabs &&
                       a && a->application == window->application && window_check_flag(a, WINDOW_FLOAT) &&
                       window_ax_tab_count(window) > 1;
        if (floated) tabbed_window_hand_over_float(a, window);

        if (!swapped && !floated) {
            if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_DEFAULT) {
                // NOTE: a window is on no space yet at this event, and window_space then guesses the
                // active space of a display resolved from unsettled bounds -- the predecessor names
                // the space the window is about to land on, so prefer it while the query is empty.
                int space_count = 0;
                if (tab_view) window_space_list(window->id, &space_count);
                sid = tab_view && !space_count ? tab_view->sid : window_space(window->id);
            } else if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_FOCUSED) {
                sid = g_space_manager.current_space_id;
            } else /* if (g_window_manager.window_origin_mode == WINDOW_ORIGIN_CURSOR) */ {
                sid = space_manager_cursor_space();
            }

            //
            // NOTE: The user can drag the new window, e.g. a tab that leaves a browser window. A tile would
            // move the window away from the cursor. left_button_down follows the event queue, so MOUSE_UP is
            // still to come. The button state covers a MOUSE_UP that was lost.
            //
            if (g_mouse_state.left_button_down && CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, kCGMouseButtonLeft)) {
                window_set_flag(window, WINDOW_TILE_ON_MOUSE_UP);
            } else {
                tile_created_window_on_space(window, sid);
            }
        }
    }

    if (window_manager_is_window_eligible(window)) {
        rfs_did_create_window(window, sid);
        event_signal_push(SIGNAL_WINDOW_CREATED, window);
    }

    update_window_notifications();
}

static struct {
    pid_t pid;
    uint64_t time;
    bool capture_float;
} g_tab_closed_float;

#define TAB_PROMOTE_MS 50.0f

static struct {
    uint32_t wid;
    uint64_t time;
} g_tab_promoted;

static EVENT_HANDLER(WINDOW_DESTROYED)
{
    struct window *window = context;
    if (!window || window->id == 0) {
        debug("%s: window has already been destroyed, ignoring event..\n", __FUNCTION__);
        return;
    }

    if (!window->application) {
        debug("%s: %d was removed with its application\n", __FUNCTION__, window->id);
        window_destroy(window);
        return;
    }

    rfs_did_destroy_window(window);

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);

    bool restore_focus = g_space_manager.focus_restore && window->id == g_window_manager.focused_window_id;
    uint32_t restore_wid = restore_focus ? window->id : 0;
    uint64_t restore_sid = restore_focus ? focus_restore_source_space(restore_wid) : 0;

    struct view *view = window_manager_find_managed_window(&g_window_manager, window);

    // NOTE: the 1325/1326 pair normally hands the node to the successor tab before this event, but the
    // pair and the destroy come from different sources -- keep the handover for when the destroy wins.
    if (view && view->layout != VIEW_FLOAT && g_tab_promoted.wid && g_tab_promoted.wid != window->id) {
        float dt = ((float)(read_os_timer() - g_tab_promoted.time)) * (1000.0f / (float) read_os_freq());
        struct window *heir = dt < TAB_PROMOTE_MS ? window_manager_find_window(&g_window_manager, g_tab_promoted.wid) : NULL;

        if (heir && heir->application == window->application && tabbed_window_swap(view, window, heir)) {
            g_tab_promoted.wid = 0;
            view = NULL;
        }
    }

    if (view) {
        space_manager_untile_window(view, window);
        window_manager_remove_managed_window(&g_window_manager, window->id);
    } else if (g_window_manager.window_native_tabs && window_check_flag(window, WINDOW_FLOAT)) {
        g_tab_closed_float.pid = window->application->pid;
        g_tab_closed_float.time = read_os_timer();
        g_tab_closed_float.capture_float = window_check_flag(window, WINDOW_FLOAT_CAPTURE);
    }

    if (g_mouse_state.window == window) g_mouse_state.window = NULL;
    if (g_mouse_state.ffm_window_id == window->id) g_mouse_state.ffm_window_id = 0;
    if (g_mouse_state.ffm_pending_window_id == window->id) event_loop_cancel_ffm_delay();

    if (window->is_eligible) {
        event_signal_push(SIGNAL_WINDOW_DESTROYED, window);
    }

    struct application *application = window->application;

    window_manager_remove_scratchpad_for_window(&g_window_manager, window, false);
    window_manager_remove_window(&g_window_manager, window->id);
    window_manager_add_lingering_float_window(&g_window_manager, window);
    window_unobserve(window);
    window_destroy(window);

    if (restore_focus) restore_focus_on_space(restore_sid, restore_wid);

    update_window_notifications();

    window_manager_report_untracked_windows(&g_window_manager, application, "window destroyed");
}

// NOTE: window_space reports a space for a hidden tab, so ordered-in is the only reliable test for one.
// Moving a tab out to its own window posts no create and no 1326 -- 815 is the only signal it happened.
static bool tabbed_window_follow_float(struct window *window)
{
    // NOTE: the tab comes forward after the destroy when the floating tab was closed.
    if (g_tab_closed_float.pid == window->application->pid) {
        float dt = ((float)(read_os_timer() - g_tab_closed_float.time)) * (1000.0f / (float) read_os_freq());
        bool capture_float = g_tab_closed_float.capture_float;
        g_tab_closed_float.pid = 0;
        g_tab_closed_float.capture_float = false;

        if (dt < TAB_SWITCH_PAIR_MS) {
            window_clear_flag(window, WINDOW_FLOAT_CAPTURE);
            if (capture_float) window_set_flag(window, WINDOW_FLOAT_CAPTURE);
            window_set_flag(window, WINDOW_FLOAT);
            window_clear_flag(window, WINDOW_TAB_MEMBER);
            return true;
        }
    }

    struct window *prev = window_manager_find_window(&g_window_manager, g_window_manager.last_window_id);
    if (!prev || prev == window || prev->application != window->application) return false;
    if (!window_check_flag(prev, WINDOW_FLOAT)) return false;

    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, prev->id, &ordered_in);
    if (ordered_in) return false;

    tabbed_window_hand_over_float(prev, window);
    return true;
}

static void tabbed_window_promote(struct window *window)
{
    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
    if (!ordered_in) return;

    uint64_t sid = window_space(window->id);
    if (!sid) return;

    // NOTE: keep the flag on a window that cannot be managed yet -- a seeded tab reads its eligibility
    // while ordered out, and clearing here would strand it with neither a node nor a later promote.
    if (!window_manager_should_manage_window(window)) return;
    if (tabbed_window_follow_float(window)) return;

    window_clear_flag(window, WINDOW_TAB_MEMBER);
    if (window_manager_find_managed_window(&g_window_manager, window)) return;

    struct view *view = space_manager_tile_window_on_space(&g_space_manager, window, sid);
    window_manager_add_managed_window(&g_window_manager, window, view);
    tabbed_window_sync_opacity(window);
}

// NOTE: merging windows into one group orders each of them out and drops it from the space with no pair
// and no destroy, so a managed window that is no longer ordered in has become a hidden tab and must give
// up its node -- never the focused one, which is the group they merge into and the tab a switch replaces.
static void tabbed_window_demote(struct window *window)
{
    if (g_window_manager.focused_window_id == window->id) return;

    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
    if (ordered_in) return;

    struct view *view = window_manager_find_managed_window(&g_window_manager, window);
    if (!view || view->layout == VIEW_FLOAT) return;

    space_manager_untile_window(view, window);
    window_manager_remove_managed_window(&g_window_manager, window->id);
    window_set_flag(window, WINDOW_TAB_MEMBER);
}

static EVENT_HANDLER(WINDOW_FOCUSED)
{
    __atomic_store_n(&__pending_window_focus, false, __ATOMIC_RELEASE);
    uint32_t window_id = (uint32_t)(intptr_t) context;

    if (param1 == WINDOW_FOCUS_REPLAY && g_window_manager.focused_window_request_id != window_id) {
        debug("%s: %d lost focus to a newer request, ignoring replay..\n", __FUNCTION__, window_id);
        return;
    }

    struct window *window = window_manager_find_window(&g_window_manager, window_id);
    if (!window) {
        window_manager_add_lost_focused_event(&g_window_manager, window_id);
        return;
    }

    window_manager_remove_lost_focused_event(&g_window_manager, window->id);

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, window_id);
        return;
    }

    // Some applications hide a window on close and show it again under the same id with a new AX element.
    // Listing the windows of an application is slow, so only do it when the element we have is no longer valid.
    if (window_ax_reference_is_invalid(window) && window_refresh_ax_reference(window)) {
        struct view *view = window_manager_find_managed_window(&g_window_manager, window);
        struct window_node *node = view ? view_find_window_node(view, window->id) : NULL;
        if (node) window_node_flush(node);
    }

    if (window_check_flag(window, WINDOW_MINIMIZE)) {
        window_manager_add_lost_focused_event(&g_window_manager, window->id);
        return;
    }

    if (!application_is_frontmost(window->application)) {
        return;
    }

    if (mission_control_is_active()) {
        debug("%s: %s %d received focus during mission control, ignoring..\n", __FUNCTION__, window->application->name, window->id);
        return;
    }

    uint64_t now = read_os_timer();
    uint64_t last_mc_exit = __atomic_load_n(&g_mission_control_exit_time, __ATOMIC_RELAXED);
    uint64_t dt_mc_exit_ms = (now > last_mc_exit) ? (now - last_mc_exit) / 1000000ULL : 0;
    bool mouse_clicked = __atomic_load_n(&g_mission_control_mouse_clicked, __ATOMIC_RELAXED);
    uint32_t prev_wid = __atomic_load_n(&g_mission_control_prev_wid, __ATOMIC_RELAXED);

    if (dt_mc_exit_ms < 600 && !mouse_clicked && !mission_control_user_focused_space_since_exit()) {
        if (prev_wid && window->id != prev_wid) {
            debug("%s: %s %d received focus after mission control cancellation (prev_wid=%d), ignoring..\n",
                  __FUNCTION__, window->application->name, window->id, prev_wid);
            return;
        }
    }

    // NOTE: the tab a swap demoted can still have a plain focus event in flight; letting it land points
    // focused_window_id at a window with no node, and every later tab pairs against that and opens a
    // second one. A hidden tab is never ordered in, so it cannot legitimately hold focus.
    if (param1 != WINDOW_FOCUS_FROM_TAB && window_check_flag(window, WINDOW_TAB_MEMBER)) {
        uint8_t ordered_in = 0;
        SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
        if (!ordered_in) return;

        tabbed_window_promote(window);
    }

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);

    bool is_sticky = window_check_flag(window, WINDOW_STICKY) || window_is_sticky(window->id);
    uint64_t sid = window_space(window->id);

    if (!is_sticky && sid && !space_is_visible(sid)) {
        debug("%s: %s %d is on invisible space %lld, skipping focus assignment\n", __FUNCTION__, window->application->name, window->id, sid);
        g_window_manager.focused_window_request_id = window->id;
        g_window_manager.unseen_focused_window_id = window->id;
        return;
    }

    window_did_receive_focus(&g_window_manager, &g_mouse_state, window);
    rfs_did_focus_window(window);
    event_signal_push(SIGNAL_WINDOW_FOCUSED, window);
    window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, g_space_manager.current_space_id);
}

static bool tabbed_window_swap(struct view *view, struct window *a, struct window *b)
{
    struct view *b_view = window_manager_find_managed_window(&g_window_manager, b);
    if ((b_view && b_view != view) ||
        !window_manager_should_manage_window(b) ||
        !view_find_window_node(view, a->id)) {
        debug("%s: %s %d -> %d rejected\n", __FUNCTION__, b->application->name, a->id, b->id);
        return false;
    }

    // NOTE: Finder posts kAXFocusedWindowChanged for a tabbed window, which AppKit suppresses
    // everywhere else, so the incoming tab may already be tiled by the time the pair lands.
    if (b_view) {
        space_manager_untile_window(view, b);
        window_manager_remove_managed_window(&g_window_manager, b->id);
    }

    if (!view_swap_node_window(view, a->id, b->id)) {
        debug("%s: %s %d -> %d rejected\n", __FUNCTION__, b->application->name, a->id, b->id);
        return false;
    }

    window_manager_adjust_layer(a, LAYER_NORMAL);
    window_manager_remove_managed_window(&g_window_manager, a->id);
    window_manager_adjust_layer(b, LAYER_BELOW);
    window_manager_add_managed_window(&g_window_manager, b, view);
    window_set_flag(a, WINDOW_TAB_MEMBER);
    window_clear_flag(b, WINDOW_TAB_MEMBER);

    // NOTE: the create path pairs a new tab against the focused window, so focus has to follow the swap
    // or the next new tab in that group pairs against a demoted window and opens a second node.
    tabbed_window_hand_over_focus(a, b);

    // NOTE: not window_node_flush; that animates the incoming tab in from the frame it kept while hidden.
    struct window_node *node = view_find_window_node(view, b->id);
    struct window_node *zoom = window_node_shown_zoom(node);
    struct area area = zoom ? zoom->area : node->area;
    window_manager_set_window_frame(b, area.x, area.y, area.w, area.h);

    debug("%s: %s %d -> %d\n", __FUNCTION__, b->application->name, a->id, b->id);
    return true;
}

// NOTE: AppKit posts this instead of kAXFocusedWindowChanged for a tabbed window and names only the
// INCOMING tab; the outgoing one is named by the 1325/1326 pair, which is where the node swap happens.
// An unknown wid is a window still being created -- adopting it here would starve WINDOW_CREATED.
static EVENT_HANDLER(TABBED_WINDOW_FOCUSED)
{
    uint32_t wid = (uint32_t) param1;
    CFRelease(context);

    if (!g_window_manager.window_native_tabs) return;

    debug("%s: %d\n", __FUNCTION__, wid);

    if (!window_manager_find_window(&g_window_manager, wid)) return;

    g_tab_promoted.wid = wid;
    g_tab_promoted.time = read_os_timer();

    event_loop_post(&g_event_loop, WINDOW_FOCUSED, (void *)(intptr_t) wid, WINDOW_FOCUS_FROM_TAB);
}

static EVENT_HANDLER(WINDOW_MOVED)
{
    uint32_t window_id = (uint32_t)(intptr_t) context;
    struct window *window = window_manager_find_window(&g_window_manager, window_id);
    if (!window) return;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, window_id);
        return;
    }

    if (window->application->is_hidden) {
        debug("%s: %d was moved while the application is hidden, ignoring event..\n", __FUNCTION__, window_id);
        return;
    }

    // NOTE: scroll and accordion move windows step by step; where they end up is already known.
    if (window_manager_is_window_sliding(window->id)) return;

    CGPoint new_origin = window_ax_origin(window);
    if (CGPointEqualToPoint(new_origin, window->frame.origin)) {
        debug("%s:DEBOUNCED %s %d\n", __FUNCTION__, window->application->name, window->id);
        return;
    }

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);
    event_signal_push(SIGNAL_WINDOW_MOVED, window);
    bool windowed_fullscreen = CGRectEqualToRect(window->windowed_frame, window->frame);
    window->frame.origin = new_origin;

    if (!windowed_fullscreen) {
        window_clear_flag(window, WINDOW_WINDOWED);

        if (g_mouse_state.window != window && window_manager_check_real_fullscreen(&g_window_manager, window)) return;

        if (!g_mouse_state.window || g_mouse_state.window != window) {
            struct view *view = window_manager_find_managed_window(&g_window_manager, window);
            if (view) {
                struct window_node *node = view_find_window_node(view, window->id);
                struct window_node *zoom = node ? window_node_shown_zoom(node) : NULL;
                if (node && (AX_DIFF(window_node_window_area(node).x, new_origin.x) ||
                             AX_DIFF(window_node_window_area(node).y, new_origin.y))
                         &&
                   (!zoom || AX_DIFF(zoom->area.x, new_origin.x) ||
                             AX_DIFF(zoom->area.y, new_origin.y))) {
                    if (space_is_visible(view->sid)) {
                        window_node_flush(node);
                    } else {
                        view_set_flag(view, VIEW_IS_DIRTY);
                    }
                }
            }
        }
    }
}

static EVENT_HANDLER(WINDOW_RESIZED)
{
    uint32_t window_id = (uint32_t)(intptr_t) context;
    struct window *window = window_manager_find_window(&g_window_manager, window_id);
    if (!window) return;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, window_id);
        return;
    }

    if (window->application->is_hidden) {
        debug("%s: %d was resized while the application is hidden, ignoring event..\n", __FUNCTION__, window_id);
        return;
    }

    CGRect new_frame = window_ax_frame(window);
    bool was_fullscreen = window_check_flag(window, WINDOW_FULLSCREEN);
    bool is_fullscreen = window_is_fullscreen(window);

    if (was_fullscreen == is_fullscreen && CGRectEqualToRect(new_frame, window->frame)) {
        debug("%s:DEBOUNCED %s %d\n", __FUNCTION__, window->application->name, window->id);
        return;
    }

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);
    event_signal_push(SIGNAL_WINDOW_RESIZED, window);

    if (is_fullscreen) {
        window_set_flag(window, WINDOW_FULLSCREEN);
    } else {
        window_clear_flag(window, WINDOW_FULLSCREEN);
    }

    if (!was_fullscreen && is_fullscreen) {
        if (window_ax_can_move(window)) {
            window_set_flag(window, WINDOW_MOVABLE);
        } else {
            window_clear_flag(window, WINDOW_MOVABLE);
        }

        if (window_ax_can_resize(window)) {
            window_set_flag(window, WINDOW_RESIZABLE);
        } else {
            window_clear_flag(window, WINDOW_RESIZABLE);
        }

        if (window->role) CFRelease(window->role);
        window->role = window_ax_role(window);

        if (window->subrole) CFRelease(window->subrole);
        window->subrole = window_ax_subrole(window);

        if (window->identifier) CFRelease(window->identifier);
        window->identifier = window_ax_identifier(window);

        window->frame = new_frame;

        struct view *view = window_manager_find_managed_window(&g_window_manager, window);
        if (view) {
            space_manager_untile_window(view, window);
            window_manager_remove_managed_window(&g_window_manager, window->id);
            window_manager_purify_window(&g_window_manager, window);
        }
    } else if (was_fullscreen && !is_fullscreen) {
        window_manager_wait_for_native_fullscreen_transition(window);

        int attempts = 0;
        while (!window_ax_can_move(window) && attempts++ < 15) {
            usleep(20000);
        }

        if (window_ax_can_move(window)) {
            window_set_flag(window, WINDOW_MOVABLE);
        } else {
            window_clear_flag(window, WINDOW_MOVABLE);
        }

        if (window_ax_can_resize(window)) {
            window_set_flag(window, WINDOW_RESIZABLE);
        } else {
            window_clear_flag(window, WINDOW_RESIZABLE);
        }

        if (window->role) CFRelease(window->role);
        window->role = window_ax_role(window);

        if (window->subrole) CFRelease(window->subrole);
        window->subrole = window_ax_subrole(window);

        if (window->identifier) CFRelease(window->identifier);
        window->identifier = window_ax_identifier(window);

        window->frame = window_ax_frame(window);

        uint64_t sid = window_space(window->id);
        if (!sid || !space_is_user(sid)) {
            sid = space_manager_active_space();
        }

        if (window_manager_should_manage_window(window)) {
            struct view *view = window_manager_find_managed_window(&g_window_manager, window);
            if (!view) {
                view = space_manager_tile_window_on_space(&g_space_manager, window, sid);
                window_manager_add_managed_window(&g_window_manager, window, view);
            }

            if (view && view->layout != VIEW_FLOAT) {
                view_update(view);
                if (space_is_visible(view->sid)) {
                    window_node_flush(view->root);
                    view_clear_flag(view, VIEW_IS_DIRTY);
                } else {
                    view_set_flag(view, VIEW_IS_DIRTY);
                }
            }
        }
    } else if (!was_fullscreen == !is_fullscreen) {
        bool windowed_fullscreen = CGRectEqualToRect(window->windowed_frame, window->frame);
        window->frame = new_frame;

        if (!window_manager_find_managed_window(&g_window_manager, window) &&
            !window_check_flag(window, WINDOW_TAB_MEMBER) &&
            window_manager_should_manage_window(window)) {
            uint64_t sid = window_space(window->id);
            if (!sid || !space_is_user(sid)) sid = space_manager_active_space();
            if (sid) {
                struct view *view = space_manager_tile_window_on_space(&g_space_manager, window, sid);
                window_manager_add_managed_window(&g_window_manager, window, view);
            }
        }

        if (g_mouse_state.current_action == MOUSE_MODE_MOVE && g_mouse_state.window == window) {
            g_mouse_state.window_frame.size = g_mouse_state.window->frame.size;
        }

        if (!windowed_fullscreen) {
            window_clear_flag(window, WINDOW_WINDOWED);

            if (g_mouse_state.window != window && window_manager_check_real_fullscreen(&g_window_manager, window)) return;

            if (!g_mouse_state.window || g_mouse_state.window != window) {
                struct view *view = window_manager_find_managed_window(&g_window_manager, window);
                if (view) {
                    struct window_node *node = view_find_window_node(view, window->id);
                    struct window_node *zoom = node ? window_node_shown_zoom(node) : NULL;
                    if (node && (AX_DIFF(window_node_window_area(node).x, new_frame.origin.x)   ||
                                 AX_DIFF(window_node_window_area(node).y, new_frame.origin.y)   ||
                                 AX_DIFF(window_node_window_area(node).w, new_frame.size.width) ||
                                 AX_DIFF(window_node_window_area(node).h, new_frame.size.height))
                             &&
                       (!zoom || AX_DIFF(zoom->area.x, new_frame.origin.x)   ||
                                 AX_DIFF(zoom->area.y, new_frame.origin.y)   ||
                                 AX_DIFF(zoom->area.w, new_frame.size.width) ||
                                 AX_DIFF(zoom->area.h, new_frame.size.height))) {
                        //
                        // NOTE: with window_size_constraints, a window that left its area on its own may have new
                        // limits (a new window applying its min size, a tab bar shown), so lay the tree out again.
                        //
                        if (g_space_manager.window_size_constraints && g_space_manager.window_size_learning &&
                            !node->zoom && view->layout == VIEW_BSP) {
                            CGSize learned = window_learn_min_size(window->learned_min_size, node->area.w, node->area.h, new_frame.size);
                            if (!CGSizeEqualToSize(learned, window->learned_min_size)) {
                                debug("%s: %s %d learned min size %.0fx%.0f (area %.0fx%.0f, frame %.0fx%.0f)\n", __FUNCTION__,
                                      window->application->name, window->id, learned.width, learned.height,
                                      node->area.w, node->area.h, new_frame.size.width, new_frame.size.height);
                                window->learned_min_size = learned;
                                event_loop_post(&g_event_loop, WINDOW_SIZE_LEARNED, (void *)(intptr_t) window->id, 0);
                            }
                        }

                        if (g_space_manager.window_size_constraints) window_node_update(view, node);

                        if (space_is_visible(view->sid)) {
                            window_node_flush(node);
                        } else {
                            view_set_flag(view, VIEW_IS_DIRTY);
                        }
                    }
                }
            }
        }
    }
}

static EVENT_HANDLER(WINDOW_MINIMIZED)
{
    struct window *window = context;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, window->id);
        return;
    }

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);
    bool restore_focus = g_space_manager.focus_restore && window->id == g_window_manager.focused_window_id;
    uint64_t restore_sid = restore_focus ? focus_restore_source_space(window->id) : 0;
    window_set_flag(window, WINDOW_MINIMIZE);
        window_manager_push_minimized_window(&g_window_manager, window->id);

    if (window_ax_can_move(window)) {
        window_set_flag(window, WINDOW_MOVABLE);
    } else {
        window_clear_flag(window, WINDOW_MOVABLE);
    }

    if (window_ax_can_resize(window)) {
        window_set_flag(window, WINDOW_RESIZABLE);
    } else {
        window_clear_flag(window, WINDOW_RESIZABLE);
    }

    if (window->role) CFRelease(window->role);
    window->role = window_ax_role(window);

    if (window->subrole) CFRelease(window->subrole);
    window->subrole = window_ax_subrole(window);

    if (window->identifier) CFRelease(window->identifier);
    window->identifier = window_ax_identifier(window);

    if (window->id == g_window_manager.last_window_id) {
        g_window_manager.last_window_id = g_window_manager.focused_window_id;
    }

    struct view *view = window_manager_find_managed_window(&g_window_manager, window);
    if (view) {
        space_manager_untile_window(view, window);
        window_manager_remove_managed_window(&g_window_manager, window->id);
        window_manager_purify_window(&g_window_manager, window);
    }

    if (restore_focus) restore_focus_on_space(restore_sid, window->id);

    event_signal_push(SIGNAL_WINDOW_MINIMIZED, window);
}

static EVENT_HANDLER(WINDOW_DEMINIMIZED)
{
    struct window *window = context;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, window->id);
        window_manager_remove_lost_focused_event(&g_window_manager, window->id);
        return;
    }

    window_clear_flag(window, WINDOW_MINIMIZE);

    if (window_ax_can_move(window)) {
        window_set_flag(window, WINDOW_MOVABLE);
    } else {
        window_clear_flag(window, WINDOW_MOVABLE);
    }

    if (window_ax_can_resize(window)) {
        window_set_flag(window, WINDOW_RESIZABLE);
    } else {
        window_clear_flag(window, WINDOW_RESIZABLE);
    }

    if (window->role) CFRelease(window->role);
    window->role = window_ax_role(window);

    if (window->subrole) CFRelease(window->subrole);
    window->subrole = window_ax_subrole(window);

    if (window->identifier) CFRelease(window->identifier);
    window->identifier = window_ax_identifier(window);

    uint64_t sid = space_manager_active_space();
    if (space_manager_is_window_on_space(sid, window)) {
        debug("%s: window %s %d is deminimized on active space\n", __FUNCTION__, window->application->name, window->id);
        if (window_manager_should_manage_window(window) &&
            !window_check_flag(window, WINDOW_TAB_MEMBER) &&
            !window_manager_find_managed_window(&g_window_manager, window)) {
            struct window *last_window = window_manager_find_window(&g_window_manager, g_window_manager.last_window_id);
            uint32_t insertion_point = last_window && last_window->application->pid != window->application->pid ? last_window->id : 0;
            struct view *view = space_manager_tile_window_on_space_with_insertion_point(&g_space_manager, window, sid, insertion_point);
            window_manager_add_managed_window(&g_window_manager, window, view);
        }
    } else {
        debug("%s: window %s %d is deminimized on inactive space\n", __FUNCTION__, window->application->name, window->id);
    }

    bool lost_focused = window_manager_find_lost_focused_event(&g_window_manager, window->id);
    window_manager_remove_lost_focused_event(&g_window_manager, window->id);
    if (lost_focused) {
        event_loop_post(&g_event_loop, WINDOW_FOCUSED, (void *)(intptr_t) window->id, WINDOW_FOCUS_REPLAY);
    }

    event_signal_push(SIGNAL_WINDOW_DEMINIMIZED, window);
}

static EVENT_HANDLER(WINDOW_TITLE_CHANGED)
{
    uint32_t window_id = (uint32_t)(intptr_t) context;
    struct window *window = window_manager_find_window(&g_window_manager, window_id);
    if (!window) return;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, window_id);
        return;
    }

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);

    if (window->title) CFRelease(window->title);

    window->title = window_title(window);

    event_signal_push(SIGNAL_WINDOW_TITLE_CHANGED, window);
}

static EVENT_HANDLER(SLS_WINDOW_ORDERED)
{
    uint32_t wid = (uint64_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, wid);
    struct window_node *node = table_find(&g_window_manager.insert_feedback, &wid);
    if (node) SLSOrderWindow(g_connection, node->feedback_window.id, 1, node->window_order[0]);
}

static bool window_has_native_tab_group(struct window *window)
{
    if (!g_window_manager.window_native_tabs) return false;

    int app_window_count = 0;
    table_for (struct window *it, g_window_manager.window, {
        if (it->application == window->application && ++app_window_count > 1) {
            return window_ax_tab_count(window) > 1;
        }
    })

    return false;
}

static EVENT_HANDLER(SLS_WINDOW_VISIBLE)
{
    uint32_t wid = (uint64_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, wid);

    struct window *window = window_manager_find_window(&g_window_manager, wid);
    if (!window) return;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, wid);
        return;
    }

    if (g_window_manager.window_native_tabs && window_check_flag(window, WINDOW_TAB_MEMBER)) {
        tabbed_window_promote(window);
        return;
    }

    if (mission_control_is_active()) return;
    if (window_check_flag(window, WINDOW_FULLSCREEN) || window_check_flag(window, WINDOW_TAB_MEMBER)) return;
    if (window_manager_find_managed_window(&g_window_manager, window)) return;

    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
    if (!ordered_in) return;

    if (!window_manager_should_manage_window(window)) return;
    if (window_has_native_tab_group(window)) return;

    uint64_t sid = window_space(window->id);
    if (!sid || !space_is_user(sid)) return;

    struct view *view = space_manager_tile_window_on_space(&g_space_manager, window, sid);
    window_manager_add_managed_window(&g_window_manager, window, view);
}

static EVENT_HANDLER(SLS_WINDOW_HIDDEN)
{
    uint32_t wid = (uint64_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, wid);

    if (mission_control_is_active()) return;

    struct window *window = window_manager_find_window(&g_window_manager, wid);
    if (!window) return;

    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, &window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, wid);
        return;
    }

    if (window_check_flag(window, WINDOW_TAB_MEMBER)) return;

    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
    if (ordered_in) return;

    //
    // NOTE: with window_native_tabs, the outgoing tab of cmd + t or of a tab switch is ordered out before the
    // AX event of the incoming tab arrives, and WINDOW_CREATED hands the node of that predecessor to the new
    // tab. Untiling the predecessor here first leaves no node to hand over: the new tab is tiled as a new
    // window and the layout reflows twice, which flickers. The tab group can not be told apart yet either,
    // as yabai may not know the second tab. Decide once the handover had its chance: by then the outgoing
    // tab is a WINDOW_TAB_MEMBER, and a window that is still managed and ordered out was really hidden.
    //
    if (g_window_manager.window_native_tabs && !param1) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.3f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            event_loop_post(&g_event_loop, SLS_WINDOW_HIDDEN, (void *)(intptr_t) wid, 1);
        });
        return;
    }

    if (window_has_native_tab_group(window)) return;

    struct view *view = window_manager_find_managed_window(&g_window_manager, window);
    if (!view || !space_is_visible(view->sid)) return;

    if (window->id == g_window_manager.last_window_id) {
        g_window_manager.last_window_id = g_window_manager.focused_window_id;
    }

    space_manager_untile_window(view, window);
    window_manager_remove_managed_window(&g_window_manager, window->id);
    window_manager_purify_window(&g_window_manager, window);
}

static struct {
    uint32_t wid;
    uint64_t time;
} g_tab_ordered_in;

static EVENT_HANDLER(SLS_ADDED_TO_SPACE)
{
    if (!g_window_manager.window_native_tabs) return;

    uint32_t wid = (uint64_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, wid);

    // NOTE: tearing a tab out puts an untracked drag proxy on the space between the pair, and stashing
    // it would shadow the tab actually coming forward -- only a tracked window can be the incoming one.
    if (!window_manager_find_window(&g_window_manager, wid)) return;

    g_tab_ordered_in.wid = wid;
    g_tab_ordered_in.time = read_os_timer();
}

// NOTE: a hidden tab coming forward is the one thing that pairs a space add with a space removal, but
// both notifications are noisy alone -- a tooltip adds and removes the same wid, a closing window
// repeats the removal -- so the pair is only a tab switch when it names two known windows of one app.
static EVENT_HANDLER(SLS_REMOVED_FROM_SPACE)
{
    if (!g_window_manager.window_native_tabs) return;

    uint32_t wid = (uint64_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, wid);

    struct window *a = window_manager_find_window(&g_window_manager, wid);
    if (!a) {
        tab_ordered_out_record(wid);
        return;
    }

    uint32_t incoming = g_tab_ordered_in.wid;
    if (incoming && incoming != wid) {
        float dt = ((float)(read_os_timer() - g_tab_ordered_in.time)) * (1000.0f / (float) read_os_freq());
        struct window *b = dt < TAB_SWITCH_PAIR_MS ? window_manager_find_window(&g_window_manager, incoming) : NULL;
        struct view *view = b && b->application == a->application
                              ? window_manager_find_managed_window(&g_window_manager, a) : NULL;

        if (view && view->layout != VIEW_FLOAT) {
            g_tab_ordered_in.wid = 0;
            if (tabbed_window_swap(view, a, b)) return;
        }
    }

    tabbed_window_demote(a);
}

static EVENT_HANDLER(SLS_WINDOW_DESTROYED)
{
    uint32_t wid = (uint64_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, wid);

    struct window *window = window_manager_find_window(&g_window_manager, wid);
    if (!window) return;

    // NOTE: take the window, so that the accessibility notification can not post an event for it that arrives after the free.
    if (!__sync_bool_compare_and_swap(&window->id_ptr, &window->id, NULL)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, wid);
        return;
    }

    EVENT_HANDLER_WINDOW_DESTROYED(window, 0);
}

static EVENT_HANDLER(SLS_SPACE_CREATED)
{
    uint64_t sid = (uint64_t)(intptr_t) context;
    int type = SLSSpaceGetType(g_connection, sid);

    if (type == 0 || type == 4) {
        debug("%s: %lld, %d\n", __FUNCTION__, sid, type);
        space_manager_find_view(&g_space_manager, sid);
        event_signal_push(SIGNAL_SPACE_CREATED, context);
    }
}

static EVENT_HANDLER(SLS_SPACE_DESTROYED)
{
    uint64_t sid = (uint64_t)(intptr_t) context;
    struct view *view = table_find(&g_space_manager.view, &sid);
    if (view) {
        debug("%s: %lld\n", __FUNCTION__, sid);
        space_manager_remove_label_for_space(&g_space_manager, sid);
        table_remove(&g_space_manager.view, &sid);
        view_destroy(view);
        free(view);
        event_signal_push(SIGNAL_SPACE_DESTROYED, context);

        if (space_is_user(g_space_manager.current_space_id)) {
            window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, g_space_manager.current_space_id);
        }
    }
}

static void space_did_change_restore_focus(void)
{
    uint64_t sid = g_space_manager.pending_focus_restore_sid;
    if (!sid) return;

    g_space_manager.pending_focus_restore_sid = 0;
    if (sid == g_space_manager.current_space_id) {
        window_manager_restore_space_focus(&g_window_manager, sid, g_space_manager.pending_focus_restore_wid, 0);
    }
}

static EVENT_HANDLER(SPACE_CHANGED)
{
    space_manager_pending_synthesized_gesture_release();
    if (mission_control_is_active()) {
        debug("%s: space changed during mission control, ignoring..\n", __FUNCTION__);
        return;
    }

    uint64_t now = read_os_timer();
    uint64_t last_mc_exit = __atomic_load_n(&g_mission_control_exit_time, __ATOMIC_RELAXED);
    uint64_t dt_mc_exit_ms = (now > last_mc_exit) ? (now - last_mc_exit) / 1000000ULL : 0;
    bool mouse_clicked = __atomic_load_n(&g_mission_control_mouse_clicked, __ATOMIC_RELAXED);
    uint64_t prev_sid = __atomic_load_n(&g_mission_control_prev_sid, __ATOMIC_RELAXED);

    if (dt_mc_exit_ms < 400 && !mouse_clicked && !mission_control_user_focused_space_since_exit()) {
        uint64_t active_sid = space_manager_active_space();
        if (prev_sid && active_sid != prev_sid) {
            debug("%s: space changed to %lld after mission control cancellation, restoring prev_sid %lld..\n",
                  __FUNCTION__, active_sid, prev_sid);
            space_manager_focus_space(prev_sid);
            return;
        }
    }

    __atomic_store_n(&__last_space_change_time, now, __ATOMIC_RELEASE);
    g_space_manager.last_space_id = g_space_manager.current_space_id;
    g_space_manager.current_space_id = space_manager_active_space();
    event_loop_cancel_ffm_delay();

    if (g_window_manager.menubar_opacity != 1.0f) {
        float alpha = space_is_fullscreen(g_space_manager.current_space_id) ? 1.0f : g_window_manager.menubar_opacity;
        SLSSetMenuBarInsetAndAlpha(g_connection, 0, 1, alpha);
    }

    debug("%s: %lld\n", __FUNCTION__, g_space_manager.current_space_id);
    struct view *view = space_manager_find_view(&g_space_manager, g_space_manager.current_space_id);

    window_manager_move_hidden_float_windows_to_visible_space(&g_window_manager);

    if (space_manager_refresh_application_windows(&g_space_manager)) {
        struct window *focused_window = window_manager_focused_window(&g_window_manager);
        if (focused_window && window_manager_find_lost_focused_event(&g_window_manager, focused_window->id)) {
            window_did_receive_focus(&g_window_manager, &g_mouse_state, focused_window);
            window_manager_remove_lost_focused_event(&g_window_manager, focused_window->id);
        }
    }

    window_manager_report_untracked_windows(&g_window_manager, NULL, "space changed");
    window_manager_report_leaked_windows("space changed");

    if (!mission_control_is_active() && space_is_user(g_space_manager.current_space_id)) {
        window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, g_space_manager.current_space_id);

        if (view_is_invalid(view)) {
            view_update(view);
        }

        if (view_is_dirty(view)) {
            window_node_flush(view->root);
            view_clear_flag(view, VIEW_IS_DIRTY);
        }

        // NOTE: A stack indicator can only be created while its space is showing.
        view_update_stack_indicators(view);

        //
        // NOTE: focusing a window on another space reports the window before the space, and it was skipped then. No other
        // event follows, and commands and layouts would go by the window from the previous space.
        //
        uint32_t unseen_id = g_window_manager.unseen_focused_window_id;
        g_window_manager.unseen_focused_window_id = 0;
        struct window *unseen = unseen_id ? window_manager_find_window(&g_window_manager, unseen_id) : NULL;
        if (unseen && space_is_visible(window_space(unseen->id)) && application_is_frontmost(unseen->application) && application_focused_window(unseen->application) == unseen->id) {
            debug("%s: %s %d has focus\n", __FUNCTION__, unseen->application->name, unseen->id);
            window_did_receive_focus(&g_window_manager, &g_mouse_state, unseen);
            rfs_did_focus_window(unseen);
            event_signal_push(SIGNAL_WINDOW_FOCUSED, unseen);
        }

        //
        // NOTE: Switching spaces through the scripting-addition (space --focus) does not make the Dock activate
        // an application on the new space, so the previous front process stays active while all of its windows
        // are on another space. Activating that application again (e.g. through an app-hotkey) is then a no-op
        // for the WindowServer: no front-switched event is sent, and we never get to move to its space.
        // Hand focus to the top window of the new space, the same way a native space switch would.
        //

        if (dt_mc_exit_ms >= 800 || mission_control_user_focused_space_since_exit()) {
            struct application *front_application = window_manager_focused_application(&g_window_manager);
            if (front_application) {
                bool has_visible_window = false;
                int win_count = 0;
                struct window **win_list = window_manager_find_application_windows(&g_window_manager, front_application, &win_count);

                for (int w = 0; w < win_count; ++w) {
                    struct window *win = win_list[w];
                    if (window_check_flag(win, WINDOW_TAB_MEMBER)) continue;
                    if (window_check_flag(win, WINDOW_STICKY) || window_is_sticky(win->id) || space_is_visible(window_space(win->id))) {
                        has_visible_window = true;
                        break;
                    }
                }

                if (!has_visible_window) {
                    struct window *top_window = window_manager_find_window_on_space_by_rank_filtering_window(&g_window_manager, g_space_manager.current_space_id, 1, 0);
                    if (top_window) {
                        debug("%s: front process %s has no windows on visible spaces, focusing %s %d\n",
                              __FUNCTION__, front_application->name, top_window->application->name, top_window->id);
                        window_manager_focus_window_with_raise(&top_window->application->psn, top_window->id, top_window->ref);
                    } else if (!psn_equals(&front_application->psn, &g_process_manager.finder_psn)) {
                        debug("%s: front process %s has no windows on visible spaces, activating finder\n", __FUNCTION__, front_application->name);
                        __atomic_store_n(&__last_empty_space_focus_time, read_os_timer(), __ATOMIC_RELEASE);
                        _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
                    }
                }
            }
        }
    }

    space_did_change_restore_focus();
    event_signal_push(SIGNAL_SPACE_CHANGED, NULL);
}

static EVENT_HANDLER(DISPLAY_CHANGED)
{
    uint32_t new_did = display_manager_active_display_id();
    if (!new_did) return;

    if (g_display_manager.current_display_id == new_did) {
        debug("%s: newly activated display %d was already active (%d)! ignoring event..\n", __FUNCTION__, g_display_manager.current_display_id, new_did);
        return;
    }

    __atomic_store_n(&__last_space_change_time, read_os_timer(), __ATOMIC_RELEASE);
    g_display_manager.last_display_id = g_display_manager.current_display_id;
    g_display_manager.current_display_id = new_did;
    event_loop_cancel_ffm_delay();

    g_space_manager.last_space_id = g_space_manager.current_space_id;
    g_space_manager.current_space_id = display_space_id(g_display_manager.current_display_id);

    uint32_t expected_display_id = space_display_id(g_space_manager.current_space_id);
    if (g_display_manager.current_display_id != expected_display_id) {
        debug("%s: %d %lld did not match %d! ignoring event..\n", __FUNCTION__, g_display_manager.current_display_id, g_space_manager.current_space_id, expected_display_id);
        return;
    }

    if (g_window_manager.menubar_opacity != 1.0f) {
        float alpha = space_is_fullscreen(g_space_manager.current_space_id) ? 1.0f : g_window_manager.menubar_opacity;
        SLSSetMenuBarInsetAndAlpha(g_connection, 0, 1, alpha);
    }

    debug("%s: %d %lld\n", __FUNCTION__, g_display_manager.current_display_id, g_space_manager.current_space_id);
    struct view *view = space_manager_find_view(&g_space_manager, g_space_manager.current_space_id);

    if (space_manager_refresh_application_windows(&g_space_manager)) {
        struct window *focused_window = window_manager_focused_window(&g_window_manager);
        if (focused_window && window_manager_find_lost_focused_event(&g_window_manager, focused_window->id)) {
            window_did_receive_focus(&g_window_manager, &g_mouse_state, focused_window);
            window_manager_remove_lost_focused_event(&g_window_manager, focused_window->id);
        }
    }

    if (!mission_control_is_active() && space_is_user(g_space_manager.current_space_id)) {
        window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, g_space_manager.current_space_id);

        if (view_is_invalid(view)) {
            view_update(view);
        }

        if (view_is_dirty(view)) {
            window_node_flush(view->root);
            view_clear_flag(view, VIEW_IS_DIRTY);
        }
    }

    space_did_change_restore_focus();
    event_signal_push(SIGNAL_DISPLAY_CHANGED, NULL);
}

static EVENT_HANDLER(DISPLAY_ADDED)
{
    uint32_t did = (uint32_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, did);
    space_manager_handle_display_add(&g_space_manager, did);
    window_manager_handle_display_add_and_remove(&g_space_manager, &g_window_manager, did);
    event_signal_push(SIGNAL_DISPLAY_ADDED, context);
}

static EVENT_HANDLER(DISPLAY_REMOVED)
{
    uint32_t did = (uint32_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, did);
    display_manager_remove_label_for_display(&g_display_manager, did);
    window_manager_handle_display_add_and_remove(&g_space_manager, &g_window_manager, display_manager_main_display_id());
    event_signal_push(SIGNAL_DISPLAY_REMOVED, context);
}

static EVENT_HANDLER(DISPLAY_MOVED)
{
    uint32_t did = (uint32_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, did);
    space_manager_mark_spaces_invalid(&g_space_manager);
    event_signal_push(SIGNAL_DISPLAY_MOVED, context);
}

static EVENT_HANDLER(DISPLAY_RESIZED)
{
    uint32_t did = (uint32_t)(intptr_t) context;
    debug("%s: %d\n", __FUNCTION__, did);
    space_manager_mark_spaces_invalid_for_display(&g_space_manager, did);
    event_signal_push(SIGNAL_DISPLAY_RESIZED, context);
}

static EVENT_HANDLER(MOUSE_DOWN)
{
    if (CGEventGetType(context) == kCGEventLeftMouseDown) g_mouse_state.left_button_down = true;

    event_loop_cancel_ffm_delay();
    if (mission_control_is_active())                     goto out;
    if (g_mouse_state.current_action != MOUSE_MODE_NONE) goto out;

    CGPoint point = CGEventGetLocation(context);
    debug("%s: %.2f, %.2f\n", __FUNCTION__, point.x, point.y);

    struct window *window = window_manager_find_window_at_point(&g_window_manager, point);
    if (!window || window_check_flag(window, WINDOW_FULLSCREEN)) goto out;

    g_mouse_state.window = window;
    g_mouse_state.window_frame = g_mouse_state.window->frame;
    g_mouse_state.down_location = point;
    g_mouse_state.origin_location = point;
    g_mouse_state.resize_applied = false;
    g_mouse_state.direction = 0;

    int64_t button = CGEventGetIntegerValueField(context, kCGMouseEventButtonNumber);
    uint8_t mod = (uint8_t) param1;

    if (button == kCGMouseButtonLeft && g_mouse_state.modifier == mod) {
        g_mouse_state.current_action = g_mouse_state.action1;
    } else if (button == kCGMouseButtonRight && g_mouse_state.modifier == mod) {
        g_mouse_state.current_action = g_mouse_state.action2;
    }

    if (g_mouse_state.current_action == MOUSE_MODE_RESIZE) {
        g_mouse_state.live_resized = false;
        CGPoint frame_mid = { CGRectGetMidX(g_mouse_state.window_frame), CGRectGetMidY(g_mouse_state.window_frame) };
        if (point.x < frame_mid.x) g_mouse_state.direction |= HANDLE_LEFT;
        if (point.y < frame_mid.y) g_mouse_state.direction |= HANDLE_TOP;
        if (point.x > frame_mid.x) g_mouse_state.direction |= HANDLE_RIGHT;
        if (point.y > frame_mid.y) g_mouse_state.direction |= HANDLE_BOTTOM;
    }

out:
    CFRelease(context);
}

static EVENT_HANDLER(MOUSE_UP)
{
    mouse_clear_feedback(&g_mouse_state);

    if (mission_control_is_active()) goto err;
    if (!g_mouse_state.window)       goto res;

    if (!__sync_bool_compare_and_swap(&g_mouse_state.window->id_ptr, &g_mouse_state.window->id, &g_mouse_state.window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, g_mouse_state.window->id);
        goto err;
    }

    if (window_check_flag(g_mouse_state.window, WINDOW_FULLSCREEN)) {
        debug("%s: %d is transitioning into native-fullscreen mode, ignoring event..\n", __FUNCTION__, g_mouse_state.window->id);
        goto err;
    }

    CGPoint point = CGEventGetLocation(context);
    debug("%s: %.2f, %.2f\n", __FUNCTION__, point.x, point.y);

    struct view *src_view = window_manager_find_managed_window(&g_window_manager, g_mouse_state.window);
    if (!src_view) goto err;

    struct mouse_window_info info;
    mouse_window_info_populate(&g_mouse_state, &info);

    bool cursor_moved = mouse_gesture_moved(&g_mouse_state, point);

    if (cursor_moved && info.changed_position && !info.changed_size) {
        uint64_t cursor_sid = display_space_id(display_manager_point_display_id(point));
        struct view *dst_view = space_manager_find_view(&g_space_manager, cursor_sid);

        struct window *window = window_manager_find_window_at_point_filtering_window(&g_window_manager, point, g_mouse_state.window->id);
        if (!window) window = window_manager_find_window_at_point(&g_window_manager, point);
        if (window == g_mouse_state.window) window = NULL;

        struct window_node *a_node = view_find_window_node(src_view, g_mouse_state.window->id);
        struct window_node *b_node = window ? view_find_window_node(dst_view, window->id) : NULL;

        if (a_node && b_node && a_node != b_node) {
            mouse_clear_feedback(&g_mouse_state);

            enum mouse_drop_action drop_action = mouse_determine_drop_action(&g_mouse_state, a_node, window, point);
            switch (drop_action) {
            case MOUSE_DROP_ACTION_STACK: {
                mouse_drop_action_stack(&g_window_manager, src_view, g_mouse_state.window, dst_view, window);
            } break;
            case MOUSE_DROP_ACTION_SWAP: {
                mouse_drop_action_swap(&g_window_manager, src_view, a_node, g_mouse_state.window, dst_view, b_node, window);
            } break;
            case MOUSE_DROP_ACTION_WARP_TOP: {
                mouse_drop_action_warp(&g_window_manager, src_view, a_node, g_mouse_state.window, dst_view, b_node, window, SPLIT_X, CHILD_FIRST);
            } break;
            case MOUSE_DROP_ACTION_WARP_RIGHT: {
                mouse_drop_action_warp(&g_window_manager, src_view, a_node, g_mouse_state.window, dst_view, b_node, window, SPLIT_Y, CHILD_SECOND);
            } break;
            case MOUSE_DROP_ACTION_WARP_BOTTOM: {
                mouse_drop_action_warp(&g_window_manager, src_view, a_node, g_mouse_state.window, dst_view, b_node, window, SPLIT_X, CHILD_SECOND);
            } break;
            case MOUSE_DROP_ACTION_WARP_LEFT: {
                mouse_drop_action_warp(&g_window_manager, src_view, a_node, g_mouse_state.window, dst_view, b_node, window, SPLIT_Y, CHILD_FIRST);
            } break;
            case MOUSE_DROP_ACTION_NONE: {
                /* silence compiler warning.. */
            } break;
            }
        } else if (a_node) {
            mouse_drop_no_target(&g_space_manager, &g_window_manager, src_view, dst_view, g_mouse_state.window, a_node);
        }
    } else {
        //
        // NOTE: The window can be on another space without a change of position, for example when the
        // user holds it and changes space. Move it to the view of that space.
        //

        uint64_t window_sid = window_space(g_mouse_state.window->id);
        if (window_sid && window_sid != src_view->sid) {
            struct view *dst_view = space_manager_find_view(&g_space_manager, window_sid);
            mouse_drop_no_target(&g_space_manager, &g_window_manager, src_view, dst_view, g_mouse_state.window, NULL);
        } else if (cursor_moved && (info.changed_position || info.changed_size)) {
            if (!g_mouse_state.live_resized) {
                mouse_drop_try_adjust_bsp_grid(&g_window_manager, src_view, g_mouse_state.window, &info);
            }
        }
    }

    //
    // NOTE: a live resize lays the windows out without reading their frames back, and forgets the min sizes
    // learned under the split it moves (window_size_learning). Lay them out once more now that the mouse is up,
    // so a window that refused its smaller tile has its min size learned again instead of overlapping.
    //
    if (g_mouse_state.live_resized && src_view->layout == VIEW_BSP &&
        g_space_manager.window_size_constraints && g_space_manager.window_size_learning) {
        window_node_flush(src_view->root);
    }

err:
    g_mouse_state.window = NULL;
res:
    mouse_clear_feedback(&g_mouse_state);

    g_mouse_state.live_resized = false;
    g_mouse_state.current_action = MOUSE_MODE_NONE;

    if (CGEventGetType(context) == kCGEventLeftMouseUp) {
        g_mouse_state.left_button_down = false;
        tile_windows_created_during_drag();
    }

    CFRelease(context);
}

static EVENT_HANDLER(MOUSE_DRAGGED)
{
    if (mission_control_is_active()) goto out;
    if (!g_mouse_state.window)       goto out;

    if (!__sync_bool_compare_and_swap(&g_mouse_state.window->id_ptr, &g_mouse_state.window->id, &g_mouse_state.window->id)) {
        debug("%s: %d has been marked invalid by the system, ignoring event..\n", __FUNCTION__, g_mouse_state.window->id);
        g_mouse_state.window = NULL;
        g_mouse_state.current_action = MOUSE_MODE_NONE;
        CFRelease(context);
        return;
    }

    CGPoint point = CGEventGetLocation(context);
    debug("%s: %.2f, %.2f\n", __FUNCTION__, point.x, point.y);

    if (g_mouse_state.current_action == MOUSE_MODE_MOVE) {
        CGPoint new_point = { g_mouse_state.window_frame.origin.x + (point.x - g_mouse_state.down_location.x),
                              g_mouse_state.window_frame.origin.y + (point.y - g_mouse_state.down_location.y) };

        uint32_t did = display_manager_point_display_id(new_point);
        if (did) {
            CGRect bounds = display_bounds_constrained(did, false);
            if (new_point.y < bounds.origin.y) new_point.y = bounds.origin.y;
        }

        if (!scripting_addition_move_window(g_mouse_state.window->id, new_point.x, new_point.y)) {
            window_manager_move_window(g_mouse_state.window, new_point.x, new_point.y);
        }
    } else if (g_mouse_state.current_action == MOUSE_MODE_RESIZE) {
        struct view *view = window_manager_find_managed_window(&g_window_manager, g_mouse_state.window);
        bool is_bsp_live = g_mouse_state.bsp_live_resize && view && view->layout == VIEW_BSP;

        uint64_t event_time = read_os_timer();
        float dt = (float)(event_time - g_mouse_state.last_moved_time) * (1000.0f / (float)read_os_freq());
        float min_dt = is_bsp_live ? 33.0f : 16.0f;
        if (dt < min_dt) goto out;

        int dx = point.x - g_mouse_state.down_location.x;
        int dy = point.y - g_mouse_state.down_location.y;
        if (abs(dx) < 2 && abs(dy) < 2) goto out;

        if (is_bsp_live) {
            uint8_t direction = 0;
            if (dx != 0) {
                if (g_mouse_state.direction & HANDLE_LEFT)  direction |= HANDLE_LEFT;
                if (g_mouse_state.direction & HANDLE_RIGHT) direction |= HANDLE_RIGHT;
            }
            if (dy != 0) {
                if (g_mouse_state.direction & HANDLE_TOP)    direction |= HANDLE_TOP;
                if (g_mouse_state.direction & HANDLE_BOTTOM) direction |= HANDLE_BOTTOM;
            }

            if (direction != 0) {
                enum window_op_error err = window_manager_resize_window_relative(&g_window_manager, g_mouse_state.window, direction, dx, dy, false);
                if (err == WINDOW_OP_ERROR_SUCCESS) {
                    g_mouse_state.live_resized = true;
                } else if (!g_mouse_state.live_resized) {
                    // Once a split has moved, the release skips the BSP adjustment, so nothing would undo this resize.
                    window_manager_resize_window_relative_internal(g_mouse_state.window, g_mouse_state.window->frame, g_mouse_state.direction, dx, dy, false);
                }
            }
        } else {
            window_manager_resize_window_relative_internal(g_mouse_state.window, g_mouse_state.window->frame, g_mouse_state.direction, dx, dy, false);
        }

        // NOTE: the window moves by whole points, so keep the rest of the way for the next step.
        g_mouse_state.last_moved_time = event_time;
        g_mouse_state.down_location.x += dx;
        g_mouse_state.down_location.y += dy;
        g_mouse_state.resize_applied = true;
        goto out;
    }

    struct view *src_view = window_manager_find_managed_window(&g_window_manager, g_mouse_state.window);
    if (!src_view) goto out;

    struct mouse_window_info info;
    mouse_window_info_populate(&g_mouse_state, &info);

    if (info.changed_position && !info.changed_size) {
        uint64_t cursor_sid = display_space_id(display_manager_point_display_id(point));
        struct view *dst_view = space_manager_find_view(&g_space_manager, cursor_sid);

        struct window *window = window_manager_find_window_at_point_filtering_window(&g_window_manager, point, g_mouse_state.window->id);
        if (!window) window = window_manager_find_window_at_point(&g_window_manager, point);
        if (window == g_mouse_state.window) window = NULL;

        struct window_node *a_node = view_find_window_node(src_view, g_mouse_state.window->id);
        struct window_node *b_node = window ? view_find_window_node(dst_view, window->id) : NULL;

        if (a_node && b_node && a_node != b_node) {
            if (g_mouse_state.feedback_node != b_node) mouse_clear_feedback(&g_mouse_state);

            int insert_dir = 0;
            enum mouse_drop_action drop_action = mouse_determine_drop_action(&g_mouse_state, a_node, window, point);
            switch (drop_action) {
            case MOUSE_DROP_ACTION_STACK: {
                insert_dir = STACK;
            } break;
            case MOUSE_DROP_ACTION_SWAP: {
                insert_dir = STACK;
            } break;
            case MOUSE_DROP_ACTION_WARP_TOP: {
                insert_dir = DIR_NORTH;
            } break;
            case MOUSE_DROP_ACTION_WARP_RIGHT: {
                insert_dir = DIR_EAST;
            } break;
            case MOUSE_DROP_ACTION_WARP_BOTTOM: {
                insert_dir = DIR_SOUTH;
            } break;
            case MOUSE_DROP_ACTION_WARP_LEFT: {
                insert_dir = DIR_WEST;
            } break;
            case MOUSE_DROP_ACTION_NONE: {
                /* silence compiler warning.. */
            } break;
            }

            //
            // NOTE: a space with the stack layout always stacks the dropped window
            // onto its root node, regardless of which edge was targeted, so the
            // feedback should cover the entire node instead of suggesting a split.
            //

            if (insert_dir && dst_view->layout == VIEW_STACK) {
                insert_dir = STACK;
            }

            if (b_node->insert_dir != insert_dir) {
                b_node->insert_dir = insert_dir;
                insert_feedback_show(b_node);
                g_mouse_state.feedback_node = b_node;
            }
        } else if (!b_node) {
            mouse_clear_feedback(&g_mouse_state);
        }
    }

out:
    CFRelease(context);
}

static struct view *mouse_scroll_view_at_point(CGPoint point)
{
    if (mission_control_is_active())                     return NULL;
    if (g_mouse_state.current_action != MOUSE_MODE_NONE) return NULL;

    uint32_t did = display_manager_point_display_id(point);
    uint64_t sid = did ? display_space_id(did) : 0;
    if (!sid || !space_is_user(sid)) return NULL;

    struct view *view = space_manager_find_view(&g_space_manager, sid);
    return view_is_linear_layout(view) ? view : NULL;
}

static int mouse_scroll_direction(struct view *view)
{
    bool is_vertical = __atomic_load_n(&g_mouse_state.scroll_is_vertical, __ATOMIC_ACQUIRE);
    return view->layout == VIEW_SCROLL && is_vertical && g_window_manager.scroll_reversed ? -1 : 1;
}

//
// NOTE: by one column, or in an accordion to the next window, which gains focus if the expanded one has it.
//
static void mouse_scroll_step(struct view *view, int count, bool can_slide)
{
    if (view->layout == VIEW_SCROLL) {
        view_scroll_by(view, count);
        view_flush(view);
        return;
    }

    uint32_t window_id;
    int index = view_accordion_step(view, count, &window_id);
    struct window *window = window_manager_find_window(&g_window_manager, window_id);
    if (!window || window_id == view->linear_window_id) return;

    if (can_slide) {
        // NOTE: puts the windows in the order they slide over each other in, where they are.
        view_scroll_catch(view);
        view_scroll_track(view, 0);
        view_flush(view);

        window_id = view_accordion_expand(view, index, 0);
        view_flush(view);
        if (window_id) window_manager_focus_window_without_raise(&window->application->psn, window_id);
    } else if (view_find_window_node(view, g_window_manager.focused_window_id)) {
        window_manager_focus_window_with_raise(&window->application->psn, window_id, window->ref);
    } else {
        view_accordion_expand(view, index, 0);
        view_flush(view);
    }
}

static EVENT_HANDLER(MOUSE_SCROLLED)
{
    event_loop_cancel_ffm_delay();
    CGPoint point = CGEventGetLocation(context);
    debug("%s: %.2f, %.2f, %d\n", __FUNCTION__, point.x, point.y, param1);

    struct view *view = mouse_scroll_view_at_point(point);
    if (view) {
        bool can_slide = view_scroll_can_track(view) && scripting_addition_move_window_list(NULL, 0);
        mouse_scroll_step(view, param1 * mouse_scroll_direction(view), can_slide);
    }

    CFRelease(context);
}

//
// NOTE: only the scripting-addition can move windows as fast as the fingers do. Without it the row goes by one column at
// a time.
//
static EVENT_HANDLER(MOUSE_SCROLL_TRACKED)
{
    static uint64_t sid;
    static bool is_moved;
    static bool is_stepped;

    if (param1 == MOUSE_SCROLL_BEGAN) {
        event_loop_cancel_ffm_delay();
        CGPoint point = CGEventGetLocation(context);
        debug("%s: %.2f, %.2f\n", __FUNCTION__, point.x, point.y);
        CFRelease(context);

        struct view *view = mouse_scroll_view_at_point(point);
        sid = view ? view->sid : 0;
        if (!view) return;

        g_mouse_state.scroll_distance = 0.0f;
        is_stepped = !view_scroll_can_track(view) || !scripting_addition_move_window_list(NULL, 0);
        is_moved   = !is_stepped && view_scroll_catch(view);
        if (is_moved) view_flush(view);
        return;
    }

    int delta = 0;
    if (param1 == MOUSE_SCROLL_MOVED) {
        __atomic_store_n(&g_mouse_state.scroll_pending, false, __ATOMIC_RELEASE);
        delta = __atomic_exchange_n(&g_mouse_state.scroll_pending_delta, 0, __ATOMIC_ACQ_REL);
    }

    struct view *view = sid ? space_manager_find_view(&g_space_manager, sid) : NULL;
    if (!view || !view_is_linear_layout(view)) return;
    delta *= mouse_scroll_direction(view);

    if (param1 == MOUSE_SCROLL_ENDED) {
        float velocity = (float)(intptr_t) context * mouse_scroll_direction(view);
        debug("%s: ended with %.0f points per second\n", __FUNCTION__, velocity);

        sid = 0;
        if (!is_moved) return;
        uint32_t window_id = view_scroll_settle(view, velocity);
        view_flush(view);

        struct window *window = window_id ? window_manager_find_window(&g_window_manager, window_id) : NULL;
        if (window) window_manager_focus_window_without_raise(&window->application->psn, window_id);
        return;
    } else if (is_stepped) {
        int columns = mouse_scroll_columns(&g_mouse_state, delta, true);
        if (columns) mouse_scroll_step(view, columns, false);
        return;
    } else {
        if (!delta) return;
        is_moved = true;
        view_scroll_track(view, delta);
    }

    view_flush(view);
}

static bool ffm_can_focus(void)
{
    menu_count_check();
    event_loop_pending_gesture_active();

    if (g_window_manager.ffm_mode == FFM_DISABLED) return false;
    if (mission_control_is_active())               return false;

    //
    // NOTE: A focus request pauses focus follows mouse until the window reports focus. If that never
    // arrives (for example the window moved to another space), give up on it instead of staying paused.
    //

    if (g_mouse_state.ffm_window_id) {
        float dt_focus = ((float) read_os_timer() - g_mouse_state.ffm_time) * (1000.0f / (float) read_os_freq());
        if (dt_focus < 1000.0f) return false;
        debug("%s: focus request for %d never completed; dropping it\n", __FUNCTION__, g_mouse_state.ffm_window_id);
        g_mouse_state.ffm_window_id = 0;
    }

    if (g_mouse_state.current_action != MOUSE_MODE_NONE) return false;

    if (event_loop_pending_gesture_active()) return false;

    uint64_t last_gesture_time = __atomic_load_n(&__last_gesture_time, __ATOMIC_RELAXED);
    float dt = ((float) read_os_timer() - last_gesture_time) * (1000.0f / (float)read_os_freq());
    if (dt < 1250.0f) return false;

    //
    // NOTE: the window that gained focus is still on its way to the mouse (mouse_follows_focus), and the one that is there
    // now would take focus back.
    //
    if (window_manager_is_window_sliding(g_window_manager.focused_window_id)) return false;

    struct window *focused_window = window_manager_find_window(&g_window_manager, g_window_manager.focused_window_id);
    if (focused_window && window_check_rule_flag(focused_window, WINDOW_RULE_FFM) && !window_check_rule_flag(focused_window, WINDOW_RULE_FFM_VALUE)) return false;

    return true;
}

static bool ffm_window_is_target(struct window *window)
{
    if (window->id == g_window_manager.focused_window_id) return false;
    if (!window_manager_is_window_eligible(window))       return false;
    if (window_check_rule_flag(window, WINDOW_RULE_FFM) && !window_check_rule_flag(window, WINDOW_RULE_FFM_VALUE)) return false;

    return true;
}

static void ffm_focus_window(struct window *window)
{
    if (g_window_manager.ffm_mode == FFM_AUTOFOCUS) {

        //
        // NOTE(asmvik): Look for a window with role AXSheet or AXDrawer
        // and forward focus to it because we are not allowed to focus the main
        // window in these cases.
        //

        CFArrayRef window_list = SLSCopyAssociatedWindows(g_connection, window->id);
        if (window_list) {
            int window_count = CFArrayGetCount(window_list);

            uint32_t child_wid;
            for (int i = 0; i < window_count; ++i) {
                CFNumberGetValue(CFArrayGetValueAtIndex(window_list, i), kCFNumberSInt32Type, &child_wid);
                struct window *child = window_manager_find_window(&g_window_manager, child_wid);
                if (!child) continue;

                CFTypeRef role = window_role(child);
                if (!role) continue;

                bool valid = CFEqual(role, kAXSheetRole) || CFEqual(role, kAXDrawerRole);
                if (valid) {
                    window = child;
                    break;
                }
            }

            CFRelease(window_list);
        }

        window_manager_focus_window_without_raise(&window->application->psn, window->id);
        g_mouse_state.ffm_window_id = window->id;
        g_mouse_state.ffm_time = read_os_timer();
    } else if (g_window_manager.ffm_mode == FFM_AUTORAISE) {

        //
        // NOTE(asmvik): If any **floating** window would be fully occluded by
        // autoraising the window below the cursor we do not actually perform the
        // focus change, as it is likely that the user is trying to reach for the
        // smaller window that sits on top of the window we would otherwise raise.
        //

        bool occludes_window = false;

        int window_count;
        uint32_t *window_list = space_window_list(g_space_manager.current_space_id, &window_count, false);

        if (window_list) {
            for (int i = 0; i < window_count; ++i) {
                uint32_t wid = window_list[i];
                if (wid == window->id) break;

                struct window *sub_window = window_manager_find_window(&g_window_manager, wid);
                if (!sub_window) continue;

                if (!window_check_flag(sub_window, WINDOW_FLOAT))                     continue;
                if (window_level(window->id) != window_level(sub_window->id))         continue;
                if (window_sub_level(window->id) != window_sub_level(sub_window->id)) continue;

                if (CGRectContainsRect(window->frame, sub_window->frame)) {
                    occludes_window = true;
                    break;
                }
            }
        }

        if (!occludes_window) {
            window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);
            g_mouse_state.ffm_window_id = window->id;
            g_mouse_state.ffm_time = read_os_timer();
        }
    }
}

static void ffm_focus_display_at_point(uint32_t cursor_did, CGPoint point)
{
    uint32_t wid = display_manager_focus_display_with_window_at_point(point);
    if (!wid) display_manager_set_active_display_id(cursor_did);
    g_mouse_state.ffm_window_id = wid;
    g_mouse_state.ffm_time = read_os_timer();
}

static void ffm_schedule_delay(uint32_t wid, uint32_t did)
{
    if (g_mouse_state.ffm_pending_window_id == wid && g_mouse_state.ffm_pending_display_id == did) return;

    g_mouse_state.ffm_pending_window_id = wid;
    g_mouse_state.ffm_pending_display_id = did;
    int generation = (int)((uint32_t)g_mouse_state.ffm_pending_generation + 1);
    g_mouse_state.ffm_pending_generation = generation;

    double delay_ns = (double)g_window_manager.ffm_delay * (double)NSEC_PER_SEC;
    int64_t delta = delay_ns >= (double)(INT64_MAX / 2) ? (INT64_MAX / 2) : (int64_t)delay_ns;

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, delta), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, MOUSE_FFM_DELAY, NULL, generation);
    });
}

static EVENT_HANDLER(MOUSE_MOVED)
{
    if (!ffm_can_focus()) {
        event_loop_cancel_ffm_delay();
        goto out;
    }

    CGPoint point = CGEventGetLocation(context);
    struct window *window = window_manager_find_window_at_point(&g_window_manager, point);

    if (window) {
        if (!ffm_window_is_target(window)) {
            event_loop_cancel_ffm_delay();
            goto out;
        }

        if (g_window_manager.ffm_delay > 0.0f) {
            ffm_schedule_delay(window->id, 0);
        } else {
            ffm_focus_window(window);
        }
    } else {
        uint32_t cursor_did = display_manager_point_display_id(point);
        if (g_display_manager.current_display_id == cursor_did) {
            event_loop_cancel_ffm_delay();
            goto out;
        }

        CGRect bounds = display_bounds_constrained(cursor_did, false);
        if (!cgrect_contains_point(bounds, point)) {
            event_loop_cancel_ffm_delay();
            goto out;
        }

        if (g_window_manager.ffm_delay > 0.0f) {
            ffm_schedule_delay(0, cursor_did);
        } else {
            ffm_focus_display_at_point(cursor_did, point);
        }
    }

out:
    CFRelease(context);
}

static EVENT_HANDLER(MOUSE_FFM_DELAY)
{
    if (param1 != g_mouse_state.ffm_pending_generation) return;
    if (!g_mouse_state.ffm_pending_window_id && !g_mouse_state.ffm_pending_display_id) return;

    uint32_t pending_wid = g_mouse_state.ffm_pending_window_id;
    uint32_t pending_did = g_mouse_state.ffm_pending_display_id;
    g_mouse_state.ffm_pending_window_id = 0;
    g_mouse_state.ffm_pending_display_id = 0;

    if (!ffm_can_focus()) return;

    CGPoint point;
    SLSGetCurrentCursorLocation(g_connection, &point);

    struct window *window = window_manager_find_window_at_point(&g_window_manager, point);
    if (window) {
        if (window->id != pending_wid) return;
        if (!ffm_window_is_target(window)) return;
        ffm_focus_window(window);
    } else if (pending_did) {
        uint32_t cursor_did = display_manager_point_display_id(point);
        if (cursor_did != pending_did) return;
        if (g_display_manager.current_display_id == cursor_did) return;

        CGRect bounds = display_bounds_constrained(cursor_did, false);
        if (!cgrect_contains_point(bounds, point)) return;

        ffm_focus_display_at_point(cursor_did, point);
    }
}

static EVENT_HANDLER(MOUSE_EDGE_PUSH)
{
    if (!g_window_manager.scroll_edge_switch) return;
    if (mission_control_is_active())          return;
    if (g_mouse_state.current_action != MOUSE_MODE_NONE) return;
    if (open_menus > 0)                       return;
    if (event_loop_pending_gesture_active()) return;
    if (window_manager_is_window_sliding(g_window_manager.focused_window_id)) return;

    int dir = param1;
    if (dir != -1 && dir != 1) return;

    uint32_t did = (uint32_t)(uintptr_t) context;
    uint64_t sid = did ? display_space_id(did) : 0;
    if (!sid || !space_is_user(sid)) return;

    struct view *view = space_manager_find_view(&g_space_manager, sid);
    if (!view || view->layout != VIEW_SCROLL || !view->root) return;

    event_loop_cancel_ffm_delay();

    struct window *focused = window_manager_find_window(&g_window_manager, g_window_manager.focused_window_id);
    if (focused && window_manager_find_managed_window(&g_window_manager, focused) == view) {
        struct window *target = window_manager_find_closest_managed_window_in_direction(&g_window_manager, focused, dir < 0 ? DIR_WEST : DIR_EAST);
        if (target) {
            window_manager_focus_window_with_raise(&target->application->psn, target->id, target->ref);
        }
    } else {
        view_scroll_by(view, dir);
        view_flush(view);
    }
}

static EVENT_HANDLER(MISSION_CONTROL_SHOW_ALL_WINDOWS)
{
    debug("%s:\n", __FUNCTION__);
    event_loop_cancel_ffm_delay();
    mission_control_record_state();
    g_mission_control_mode = MISSION_CONTROL_MODE_SHOW_ALL_WINDOWS;
    space_manager_update_stack_indicators(&g_space_manager);
    event_signal_push(SIGNAL_MISSION_CONTROL_ENTER, (void*)(uintptr_t)g_mission_control_mode);
}

static EVENT_HANDLER(MISSION_CONTROL_SHOW_FRONT_WINDOWS)
{
    debug("%s:\n", __FUNCTION__);
    event_loop_cancel_ffm_delay();
    mission_control_record_state();
    g_mission_control_mode = MISSION_CONTROL_MODE_SHOW_FRONT_WINDOWS;
    space_manager_update_stack_indicators(&g_space_manager);
    event_signal_push(SIGNAL_MISSION_CONTROL_ENTER, (void*)(uintptr_t)g_mission_control_mode);
}

static EVENT_HANDLER(MISSION_CONTROL_SHOW_DESKTOP)
{
    debug("%s:\n", __FUNCTION__);
    event_loop_cancel_ffm_delay();
    mission_control_record_state();
    g_mission_control_mode = MISSION_CONTROL_MODE_SHOW_DESKTOP;
    space_manager_update_stack_indicators(&g_space_manager);
    event_signal_push(SIGNAL_MISSION_CONTROL_ENTER, (void*)(uintptr_t)g_mission_control_mode);
}

static EVENT_HANDLER(MISSION_CONTROL_ENTER)
{
    debug("%s:\n", __FUNCTION__);
    event_loop_cancel_ffm_delay();
    mission_control_record_state();
    g_mission_control_mode = MISSION_CONTROL_MODE_SHOW;
    space_manager_update_stack_indicators(&g_space_manager);

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.1f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, MISSION_CONTROL_CHECK_FOR_EXIT, NULL, 0);
    });

    event_signal_push(SIGNAL_MISSION_CONTROL_ENTER, (void*)(uintptr_t)g_mission_control_mode);
}

static EVENT_HANDLER(WINDOW_SIZE_LEARNED)
{
    uint32_t wid = (uint32_t)(intptr_t) context;

    struct window *window = window_manager_find_window(&g_window_manager, wid);
    if (!window) return;

    struct view *view = window_manager_find_managed_window(&g_window_manager, window);
    if (!view || (view->layout != VIEW_BSP && !view_is_linear_layout(view))) return;
    if (g_mouse_state.window == window && view_is_linear_layout(view)) return;

    view_update(view);
    if (space_is_visible(view->sid)) {
        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }

    space_manager_check_size_overflow(&g_space_manager, view, window);
}

static EVENT_HANDLER(WINDOW_SIZE_LIMITS_CHECK)
{
    space_manager_check_size_limits(&g_space_manager, (uint32_t)(intptr_t) context, param1);
}

static EVENT_HANDLER(MOUSE_HANDLER_RETRY)
{
    mouse_handler_retry(&g_mouse_state);
}

static EVENT_HANDLER(MISSION_CONTROL_CHECK_FOR_EXIT)
{
    if (workspace_is_macos_monterey() ||
        workspace_is_macos_ventura() ||
        workspace_is_macos_sonoma() ||
        workspace_is_macos_sequoia() ||
        (workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
        //
        // NOTE: The Dock does not always report that Mission Control closed (e.g. when cancelled with escape),
        // and mission_control_is_active() only checks the window list when an event asks for it. Until then
        // every application activation is ignored as happening inside Mission Control, and we stay on the
        // space that Mission Control previewed. Keep checking, so that the exit is posted as soon as it closes.
        //

        //
        // NOTE: Also posted after a vertical swipe, to notice that Mission Control opened without waiting for an event.
        //

        if (g_mission_control_mode == MISSION_CONTROL_MODE_INACTIVE) {
            mission_control_is_active();
            return;
        }

        //
        // NOTE: Several checks can be scheduled at once (enter event, swipe), keep only one of them polling.
        //

        static uint64_t last_poll_time;
        uint64_t poll_time = read_os_timer();
        if (poll_time > last_poll_time && (poll_time - last_poll_time) / 1000000ULL < 80) return;
        last_poll_time = poll_time;

        //
        // NOTE: Remember the window under the cursor, so that leaving Mission Control with a gesture can select it.
        //

        CGEventRef cursor_event = CGEventCreate(NULL);
        CGPoint cursor = CGEventGetLocation(cursor_event);
        CFRelease(cursor_event);

        //
        // NOTE: The thumbnails start moving away as soon as the closing gesture begins, while the cursor stays put.
        // Keep the window found at this cursor position instead of replacing it with whatever is there by then.
        //

        static CGPoint hover_cursor;
        float dx = cursor.x - g_mission_control_enter_cursor.x;
        float dy = cursor.y - g_mission_control_enter_cursor.y;
        float hx = cursor.x - hover_cursor.x;
        float hy = cursor.y - hover_cursor.y;
        uint32_t last_hover_wid = __atomic_load_n(&g_mission_control_hover_wid, __ATOMIC_RELAXED);

        if (dx*dx + dy*dy >= 20.0f*20.0f) {
            __atomic_store_n(&g_mission_control_cursor_moved, true, __ATOMIC_RELEASE);
        }

        if (!last_hover_wid || hx*hx + hy*hy >= 4.0f*4.0f) {
            uint64_t shown_sid = display_space_id(display_manager_point_display_id(cursor));
            uint32_t hover_wid = workspace_mission_control_window_at_point(cursor, shown_sid);
            if (hover_wid != last_hover_wid) {
                debug("%s: window under the cursor %d\n", __FUNCTION__, hover_wid);
            }
            __atomic_store_n(&g_mission_control_hover_wid, hover_wid, __ATOMIC_RELEASE);
            hover_cursor = cursor;
        }

        mission_control_is_active();
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.1f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            event_loop_post(&g_event_loop, MISSION_CONTROL_CHECK_FOR_EXIT, NULL, 0);
        });
        return;
    }

    if (!mission_control_is_active()) return;

    CFArrayRef window_list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, 0);
    int window_count = CFArrayGetCount(window_list);
    bool found = false;

    for (int i = 0; i < window_count; ++i) {
        CFDictionaryRef dictionary = CFArrayGetValueAtIndex(window_list, i);

        CFStringRef name = CFDictionaryGetValue(dictionary, kCGWindowName);
        if (name) continue;

        CFStringRef owner = CFDictionaryGetValue(dictionary, kCGWindowOwnerName);
        if (!owner) continue;

        CFNumberRef layer_ref = CFDictionaryGetValue(dictionary, kCGWindowLayer);
        if (!layer_ref) continue;

        uint64_t layer = 0;
        CFNumberGetValue(layer_ref, CFNumberGetType(layer_ref), &layer);
        if (layer != 18) continue;

        if (CFEqual(CFSTR("Dock"), owner)) {
            found = true;
            break;
        }
    }

    if (found) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.1f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            event_loop_post(&g_event_loop, MISSION_CONTROL_CHECK_FOR_EXIT, NULL, 0);
        });
    } else {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.0f), dispatch_get_main_queue(), ^{
            event_loop_post(&g_event_loop, MISSION_CONTROL_EXIT, NULL, 0);
        });
    }

    CFRelease(window_list);
}

static EVENT_HANDLER(FOCUS_SYNC)
{
    if (mission_control_is_active()) return;

    struct window *window = window_manager_focused_window(&g_window_manager);
    if (!window) return;

    if (window->id != g_window_manager.focused_window_id) {
        debug("%s: %s %d has focus, but was not seen gaining it\n", __FUNCTION__, window->application->name, window->id);
        window_did_receive_focus(&g_window_manager, &g_mouse_state, window);
        event_signal_push(SIGNAL_WINDOW_FOCUSED, window);
    }
}

//
// NOTE: macOS can still change the focus shortly after Mission Control was closed, so this runs once more then.
//
static EVENT_HANDLER(MISSION_CONTROL_RESTORE_FOCUS)
{
    if (g_mission_control_mode != MISSION_CONTROL_MODE_INACTIVE) return;

    uint32_t prev_wid = __atomic_load_n(&g_mission_control_prev_wid, __ATOMIC_RELAXED);
    uint64_t prev_sid = __atomic_load_n(&g_mission_control_prev_sid, __ATOMIC_RELAXED);
    bool mouse_clicked = __atomic_load_n(&g_mission_control_mouse_clicked, __ATOMIC_RELAXED);

    if (mission_control_user_focused_space_since_exit()) return;

    uint64_t current_sid = space_manager_active_space();
    uint64_t now = read_os_timer();
    uint64_t last_gesture_time = __atomic_load_n(&__last_gesture_time, __ATOMIC_RELAXED);
    uint64_t dt_gesture_ms = (now > last_gesture_time) ? (now - last_gesture_time) / 1000000ULL : 0;
    bool exited_via_gesture = dt_gesture_ms < 800 || event_loop_pending_gesture_active();
    bool is_cancellation = !mouse_clicked;

    //
    // NOTE: A click in Mission Control selects a window, also one on the current space. Only restore the
    // previous window when Mission Control was cancelled (escape, gesture or hotkey without a click).
    //

    if (prev_sid && is_cancellation) {
        if (current_sid != prev_sid) {
            debug("%s: returning from previewed space %lld to original space %lld (gesture=%d, clicked=%d)\n",
                  __FUNCTION__, current_sid, prev_sid, exited_via_gesture, mouse_clicked);
            space_manager_focus_space(prev_sid);
            current_sid = prev_sid;
        }

        struct view *view = space_manager_find_view(&g_space_manager, current_sid);
        if (view_is_invalid(view)) {
            view_update(view);
        }

        struct window *restore_window = NULL;
        if (prev_wid) {
            struct window *prev_window = window_manager_find_window(&g_window_manager, prev_wid);
            if (prev_window && !window_check_flag(prev_window, WINDOW_MINIMIZE)) {
                uint64_t win_sid = window_space(prev_window->id);
                if (win_sid == current_sid || window_is_sticky(prev_window->id)) {
                    restore_window = prev_window;
                }
            }
        }

        if (!restore_window) {
            restore_window = window_manager_find_window_on_space_by_rank_filtering_window(&g_window_manager, current_sid, 1, 0);
        }

        if (restore_window) {
            debug("%s: restoring focus to previous window %s %d on space %lld\n", __FUNCTION__, restore_window->application->name, restore_window->id, current_sid);
            // NOTE: read before the raise, which can already change what the application reports.
            uint32_t old_key_ids[2] = {
                application_focused_window(restore_window->application),
                psn_equals(&g_window_manager.focused_window_psn, &restore_window->application->psn) ? g_window_manager.focused_window_id : 0
            };

            SLSSpaceSetFrontPSN(g_connection, current_sid, restore_window->application->psn);
            window_manager_focus_window_with_raise(&restore_window->application->psn, restore_window->id, restore_window->ref);

            //
            // NOTE: Only escape hands the key window back by itself. After a gesture the application is
            // in front, but without a key window, so the keyboard reaches nothing until the next click.
            //

            window_manager_transfer_key_window(&restore_window->application->psn, restore_window->id, old_key_ids);

            g_process_manager.last_front_pid = g_process_manager.front_pid;
            g_process_manager.front_pid = restore_window->application->pid;
            g_window_manager.last_window_id = g_window_manager.focused_window_id;
            g_window_manager.focused_window_id = restore_window->id;
            g_window_manager.focused_window_request_id = restore_window->id;
            g_window_manager.focused_window_psn = restore_window->application->psn;
            window_manager_record_last_focused_window(restore_window->id);
            window_manager_relayer_on_focus(&g_window_manager, restore_window);
            event_signal_push(SIGNAL_WINDOW_FOCUSED, restore_window);
        } else {
            _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
        }
    }
}

static EVENT_HANDLER(MISSION_CONTROL_EXIT)
{
    debug("%s:\n", __FUNCTION__);

    if (g_mission_control_mode == MISSION_CONTROL_MODE_INACTIVE && mission_control_user_focused_space_since_exit()) {
        debug("%s: ignoring duplicate exit after user space switch..\n", __FUNCTION__);
        return;
    }

    uint64_t exit_now = read_os_timer();
    __atomic_store_n(&g_mission_control_exit_time, exit_now, __ATOMIC_RELEASE);

    if (g_window_manager.menubar_opacity != 1.0f) {
        float alpha = space_is_fullscreen(g_space_manager.current_space_id) ? 1.0f : g_window_manager.menubar_opacity;
        SLSSetMenuBarInsetAndAlpha(g_connection, 0, 1, alpha);
    }

    if (g_mission_control_mode == MISSION_CONTROL_MODE_SHOW || g_mission_control_mode == MISSION_CONTROL_MODE_SHOW_ALL_WINDOWS) {
        window_manager_correct_for_mission_control_changes(&g_space_manager, &g_window_manager);
    }

    event_signal_push(SIGNAL_MISSION_CONTROL_EXIT, (void*)(uintptr_t)g_mission_control_mode);
    g_mission_control_mode = MISSION_CONTROL_MODE_INACTIVE;
    space_manager_update_stack_indicators(&g_space_manager);
    extern volatile bool g_mission_control_posted_exit;
    __atomic_store_n(&g_mission_control_posted_exit, false, __ATOMIC_RELEASE);

    bool mouse_clicked = __atomic_load_n(&g_mission_control_mouse_clicked, __ATOMIC_RELAXED);

    //
    // NOTE: Leaving Mission Control with a gesture while the cursor is on a window selects that window,
    // instead of returning to the window that was focused before Mission Control. Escape still cancels.
    //

    uint32_t hover_wid = __atomic_load_n(&g_mission_control_hover_wid, __ATOMIC_RELAXED);
    __atomic_store_n(&g_mission_control_hover_wid, 0, __ATOMIC_RELEASE);

    uint64_t exit_gesture_time = __atomic_load_n(&__last_gesture_time, __ATOMIC_RELAXED);
    uint64_t dt_exit_gesture_ms = (exit_now > exit_gesture_time) ? (exit_now - exit_gesture_time) / 1000000ULL : 0;
    bool exit_via_gesture = dt_exit_gesture_ms < 800 || event_loop_pending_gesture_active();

    //
    // When Mission Control opens, macOS may show another space by itself. A window on that space under a resting
    // cursor is not a choice the user made, so windows on other spaces need the cursor to have moved.
    //

    if (!mouse_clicked && exit_via_gesture && hover_wid && hover_wid != __atomic_load_n(&g_mission_control_prev_wid, __ATOMIC_RELAXED)) {
        struct window *hover_window = window_manager_find_window(&g_window_manager, hover_wid);
        uint64_t hover_sid = hover_window ? window_space(hover_window->id) : 0;
        bool cursor_moved = __atomic_load_n(&g_mission_control_cursor_moved, __ATOMIC_RELAXED);
        bool on_prev_space = hover_sid == __atomic_load_n(&g_mission_control_prev_sid, __ATOMIC_RELAXED);

        if (hover_window && hover_sid && space_is_user(hover_sid) && (on_prev_space || cursor_moved)) {
            debug("%s: selecting window %s %d on space %lld under the cursor\n", __FUNCTION__, hover_window->application->name, hover_window->id, hover_sid);
            __atomic_store_n(&g_mission_control_prev_wid, hover_window->id, __ATOMIC_RELEASE);
            __atomic_store_n(&g_mission_control_prev_pid, hover_window->application->pid, __ATOMIC_RELEASE);
            __atomic_store_n(&g_mission_control_prev_sid, hover_sid, __ATOMIC_RELEASE);
        }
    }

    EVENT_HANDLER_MISSION_CONTROL_RESTORE_FOCUS(NULL, 0);

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.15f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, MISSION_CONTROL_RESTORE_FOCUS, NULL, 0);
    });

    //
    // NOTE: When a window was clicked in Mission Control, the space change to its space arrived while Mission Control
    // was still active and was ignored. Process it now, so that the current space is not left stale.
    //

    if (mouse_clicked && space_manager_active_space() != g_space_manager.current_space_id) {
        event_loop_post(&g_event_loop, SPACE_CHANGED, NULL, 0);
    }

    //
    // NOTE: Focus changes made inside Mission Control are ignored, so a window picked there (another window
    // of the same stack, say) may never reach window_did_receive_focus. Check which window has focus once
    // Mission Control has closed, and again after its own focus restoring is done.
    //

    event_loop_post(&g_event_loop, FOCUS_SYNC, NULL, 0);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.3f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, FOCUS_SYNC, NULL, 0);
    });

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.6f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        // NOTE: opened again in the meantime, which still goes by this state.
        if (g_mission_control_mode != MISSION_CONTROL_MODE_INACTIVE) return;
        if (__atomic_load_n(&g_mission_control_exit_time, __ATOMIC_ACQUIRE) != exit_now) return;

        __atomic_store_n(&g_mission_control_prev_wid, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_mission_control_prev_sid, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_mission_control_prev_pid, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_mission_control_mouse_clicked, false, __ATOMIC_RELEASE);
    });
}

static EVENT_HANDLER(DOCK_DID_RESTART)
{
    debug("%s:\n", __FUNCTION__);

    if (workspace_is_macos_monterey() ||
        workspace_is_macos_ventura() ||
        workspace_is_macos_sonoma() ||
        workspace_is_macos_sequoia() ||
        (workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
        mission_control_unobserve();
        mission_control_observe();
    }

    event_signal_push(SIGNAL_DOCK_DID_RESTART, NULL);
}

static EVENT_HANDLER(MENU_OPENED)
{
    struct application *application = window_manager_find_application(&g_window_manager, (pid_t)(intptr_t) context);
    if (!application) return;

    debug("%s: %s (%d)\n", __FUNCTION__, application->name, application->pid);
    set_open_menus(application, application->open_menus + 1);
}

static EVENT_HANDLER(MENU_CLOSED)
{
    struct application *application = window_manager_find_application(&g_window_manager, (pid_t)(intptr_t) context);
    if (!application || !application->open_menus) return;

    debug("%s: %s (%d)\n", __FUNCTION__, application->name, application->pid);
    set_open_menus(application, application->open_menus - 1);
}

static EVENT_HANDLER(MENU_BAR_HIDDEN_CHANGED)
{
    debug("%s:\n", __FUNCTION__);
    space_manager_mark_spaces_invalid(&g_space_manager);
    event_signal_push(SIGNAL_MENU_BAR_HIDDEN_CHANGED, NULL);
}

static EVENT_HANDLER(DOCK_DID_CHANGE_PREF)
{
    debug("%s:\n", __FUNCTION__);
    space_manager_mark_spaces_invalid(&g_space_manager);
    event_signal_push(SIGNAL_DOCK_DID_CHANGE_PREF, NULL);
}

static EVENT_HANDLER(RFS_LOAD_RESULT)
{
    rfs_did_finish_load(context);
    free(context);
}

static EVENT_HANDLER(RFS_LOADED)
{
    rfs_did_load((pid_t)(intptr_t) context);
}

static EVENT_HANDLER(SYSTEM_WOKE)
{
    debug("%s:\n", __FUNCTION__);

    struct window *focused_window = window_manager_find_window(&g_window_manager, g_window_manager.focused_window_id);
    if (focused_window) {
        window_manager_set_window_opacity(&g_window_manager, focused_window, g_window_manager.active_window_opacity);
        window_manager_center_mouse(&g_window_manager, focused_window);
    }

    event_signal_push(SIGNAL_SYSTEM_WOKE, NULL);
}

#define DAEMON_MESSAGE_MAX_LENGTH (1 << 20)

//
// NOTE: Everything we do here holds the event loop. A client sends its whole
// request right after connecting and reads the reply until we close, so we
// give reading the request and writing the reply one second each, in total
// rather than per call. A client that stalls, trickles its request or stops
// reading a long reply loses its request or the rest of its reply, instead of
// holding every other event until it exits.
//
#define DAEMON_MESSAGE_TIMEOUT_MS 1000

// A blocking send waits until the whole buffer is queued, MSG_DONTWAIT or not,
// so the connection itself is made non-blocking; poll does the waiting.
static void daemon_message_set_nonblocking(int sockfd)
{
    int flags = fcntl(sockfd, F_GETFL);
    if (flags != -1) fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);
}

// Waits until the socket is ready for `events` or the deadline passes.
static bool daemon_message_wait(int sockfd, short events, uint64_t deadline)
{
    for (;;) {
        uint64_t now = read_os_timer();
        if (now >= deadline) return false;

        struct pollfd ready = { .fd = sockfd, .events = events };
        int timeout = (int) ((deadline - now + 999999) / 1000000);
        int result = poll(&ready, 1, timeout);

        if (result > 0) return true;
        if (result == -1 && errno != EINTR) return false;
    }
}

static bool daemon_message_receive(int sockfd, void *bytes, int length, uint64_t deadline)
{
    int received = 0;

    while (received < length) {
        if (!daemon_message_wait(sockfd, POLLIN, deadline)) return false;

        ssize_t count = recv(sockfd, (char *) bytes + received, length - received, 0);
        if (count > 0) {
            received += (int) count;
        } else if (count == 0 || (errno != EAGAIN && errno != EINTR)) {
            return false;
        }
    }

    return true;
}

static char *daemon_message_read(int sockfd, int timeout_ms)
{
    uint64_t deadline = read_os_timer() + (uint64_t) timeout_ms * 1000000;
    int bytes_to_read = 0;

    daemon_message_set_nonblocking(sockfd);
    if (!daemon_message_receive(sockfd, &bytes_to_read, sizeof(int), deadline)) return NULL;
    if (bytes_to_read < 2 || bytes_to_read > DAEMON_MESSAGE_MAX_LENGTH) return NULL;

    char *message = ts_alloc_unaligned(bytes_to_read + 2);
    if (!daemon_message_receive(sockfd, message, bytes_to_read, deadline)) return NULL;

    message[bytes_to_read] = '\0';
    message[bytes_to_read+1] = '\0';
    return message;
}

// A client that has already gone fails the send without raising SIGPIPE,
// even in a process that does not ignore it.
static bool daemon_message_reply(int sockfd, const char *bytes, size_t length, int timeout_ms)
{
    uint64_t deadline = read_os_timer() + (uint64_t) timeout_ms * 1000000;
    daemon_message_set_nonblocking(sockfd);

    size_t sent = 0;
    while (sent < length) {
        if (!daemon_message_wait(sockfd, POLLOUT, deadline)) return false;

        ssize_t count = send(sockfd, bytes + sent, length - sent, MSG_NOSIGNAL);
        if (count > 0) {
            sent += (size_t) count;
        } else if (count == 0 || (errno != EAGAIN && errno != EINTR)) {
            return false;
        }
    }

    return true;
}

static EVENT_HANDLER(DAEMON_MESSAGE)
{
    TIME_FUNCTION;

    char *message = daemon_message_read(param1, DAEMON_MESSAGE_TIMEOUT_MS);
    if (message) {
        char *response = NULL;
        size_t response_size = 0;
        FILE *rsp = open_memstream(&response, &response_size);

        if (rsp) {
            debug_message(__FUNCTION__, message);
            handle_message(rsp, message);
            fclose(rsp);

            daemon_message_reply(param1, response, response_size, DAEMON_MESSAGE_TIMEOUT_MS);
        }

        free(response);
    }

    socket_close(param1);
}
#pragma clang diagnostic pop

struct event_loop_sync_context
{
    bool (*function)(void *);
    void *context;
    bool result;
    dispatch_semaphore_t completion;
};

static EVENT_HANDLER(EVENT_LOOP_SYNC)
{
    (void) context;
    (void) param1;
}

static void *event_loop_run(void *context)
{
    struct event *head, *next;
    struct event_loop *event_loop = context;

    while (event_loop->is_running) {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

        for (;;) {
            profile_begin();

            do {
                head = __atomic_load_n(&event_loop->head, __ATOMIC_RELAXED);
                next = __atomic_load_n(&head->next, __ATOMIC_RELAXED);
                if (!next) goto empty;
            } while (!__sync_bool_compare_and_swap(&event_loop->head, head, next));
            __atomic_sub_fetch(&event_loop->count, 1, __ATOMIC_RELEASE);

            enum event_type type = __atomic_load_n(&next->type, __ATOMIC_RELAXED);
            struct event_loop_sync_context *sync = type == EVENT_LOOP_SYNC
                                                  ? __atomic_load_n(&next->context, __ATOMIC_RELAXED)
                                                  : NULL;
            if (type == MOUSE_DRAGGED || type == MOUSE_MOVED) {
                struct event *peek;
                while ((peek = __atomic_load_n(&next->next, __ATOMIC_RELAXED)) != NULL) {
                    if (__atomic_load_n(&peek->type, __ATOMIC_RELAXED) != type) break;
                    if (!__sync_bool_compare_and_swap(&event_loop->head, next, peek)) break;
                    __atomic_sub_fetch(&event_loop->count, 1, __ATOMIC_RELEASE);
                    void *old_context = __atomic_load_n(&next->context, __ATOMIC_RELAXED);
                    if (old_context) CFRelease(old_context);
                    next = peek;
                }
            }

            switch (type) {
#define EVENT_TYPE_ENTRY(value) case value: EVENT_HANDLER_##value(__atomic_load_n(&next->context, __ATOMIC_RELAXED), __atomic_load_n(&next->param1, __ATOMIC_RELAXED)); break;
                EVENT_TYPE_LIST
#undef EVENT_TYPE_ENTRY
            }

            if (sync) {
                sync->result = sync->function(sync->context);
            }

            event_signal_flush();
            ts_reset();

            profile_end_and_print();

            if (sync) {
                dispatch_semaphore_signal(sync->completion);
            }
        }

empty:
        [pool drain];
        dispatch_semaphore_wait(event_loop->semaphore, DISPATCH_TIME_FOREVER);
    }

    return NULL;
}

//
// NOTE: events live in a ring of fixed slots that memory_pool_push hands out in
// turn, and the ring wraps around without knowing which slots the event loop has
// not handled yet. Every event takes a slot from count before it is pushed and
// gives it back once the event loop moves past it, so a full ring never reuses
// the slot of a waiting event. The slot of the event the event loop moved past
// last, and the slack where the ring wraps, are kept free.
//
// When the ring is full a poster waits for room, except on the event loop
// thread, which would wait for itself, and on the event tap thread, which the
// event loop joins when the mouse handler is restarted. There the event is
// dropped; the mouse events posted from the event tap give their retained event
// back, other contexts are given up.
//

static bool event_loop_take_slot(struct event_loop *event_loop)
{
    uint64_t limit = event_loop->pool.size / sizeof(struct event) - 4;
    pthread_t self = pthread_self();
    bool can_wait = !pthread_equal(self, event_loop->thread) && !pthread_equal(self, g_mouse_state.thread);

    for (;;) {
        uint64_t count = __atomic_load_n(&event_loop->count, __ATOMIC_ACQUIRE);
        if (count < limit) {
            if (__sync_bool_compare_and_swap(&event_loop->count, count, count + 1)) return true;
            continue;
        }

        if (!can_wait) return false;
        usleep(1000);
    }
}

bool event_loop_post(struct event_loop *event_loop, enum event_type type, void *context, int param1)
{
    bool success;
    struct event *tail, *new_tail;

    if (!event_loop_take_slot(event_loop)) {
        debug("%s: event queue is full, dropping event %d..\n", __FUNCTION__, type);
        if (context && (type == MOUSE_DOWN || type == MOUSE_UP || type == MOUSE_DRAGGED || type == MOUSE_MOVED || type == MOUSE_SCROLLED ||
                        (type == MOUSE_SCROLL_TRACKED && param1 == MOUSE_SCROLL_BEGAN))) CFRelease(context);
        else if (context && type == RFS_LOAD_RESULT) free(context);
        return false;
    }

    new_tail = memory_pool_push(&event_loop->pool, sizeof(struct event));
    __atomic_store_n(&new_tail->type, type, __ATOMIC_RELEASE);
    __atomic_store_n(&new_tail->param1, param1, __ATOMIC_RELEASE);
    __atomic_store_n(&new_tail->context, context, __ATOMIC_RELEASE);
    __atomic_store_n(&new_tail->next, NULL, __ATOMIC_RELEASE);
    __asm__ __volatile__ ("" ::: "memory");

    do {
        tail = __atomic_load_n(&event_loop->tail, __ATOMIC_RELAXED);
        success = __sync_bool_compare_and_swap(&tail->next, NULL, new_tail);
    } while (!success);
    __sync_bool_compare_and_swap(&event_loop->tail, tail, new_tail);

    dispatch_semaphore_signal(event_loop->semaphore);
    return true;
}

bool event_loop_perform_sync(struct event_loop *event_loop, bool (*function)(void *), void *context)
{
    if (pthread_equal(pthread_self(), event_loop->thread)) return function(context);
    if (!event_loop->is_running) return false;

    struct event_loop_sync_context sync = {
        .function = function,
        .context = context,
        .result = false,
        .completion = dispatch_semaphore_create(0),
    };
    if (!sync.completion) return false;

    if (!event_loop_post(event_loop, EVENT_LOOP_SYNC, &sync, 0)) {
        dispatch_release(sync.completion);
        return false;
    }

    dispatch_semaphore_wait(sync.completion, DISPATCH_TIME_FOREVER);
    dispatch_release(sync.completion);

    return sync.result;
}

// The wake-ups go through a semaphore of this process alone. A named one
// lives in a namespace every local account shares: a process that opened the
// name first could take our wake-ups, or keep us from starting.
static bool event_loop_init(struct event_loop *event_loop)
{
    if (!memory_pool_init(&event_loop->pool, KILOBYTES(512))) return false;

    event_loop->semaphore = dispatch_semaphore_create(0);
    if (!event_loop->semaphore) return false;

    event_loop->head = memory_pool_push(&event_loop->pool, sizeof(struct event));
    event_loop->head->next = NULL;
    event_loop->tail = event_loop->head;

    return true;
}

bool event_loop_begin(struct event_loop *event_loop)
{
    if (!event_loop_init(event_loop)) return false;

    event_loop->is_running = true;
    if (pthread_create(&event_loop->thread, NULL, &event_loop_run, event_loop) != 0) {
        event_loop->is_running = false;
        return false;
    }

    return true;
}
