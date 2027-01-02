extern struct event_loop g_event_loop;
extern struct window_manager g_window_manager;
extern volatile bool __pending_gesture;
extern volatile uint64_t __pending_gesture_time;
extern volatile uint64_t __last_gesture_time;

static inline uint8_t mouse_mod_from_cgflags(uint32_t cgflags)
{
    uint8_t flags = 0;

    if ((cgflags & kCGEventFlagMaskAlternate)   == kCGEventFlagMaskAlternate)   flags |= MOUSE_MOD_ALT;
    if ((cgflags & kCGEventFlagMaskShift)       == kCGEventFlagMaskShift)       flags |= MOUSE_MOD_SHIFT;
    if ((cgflags & kCGEventFlagMaskCommand)     == kCGEventFlagMaskCommand)     flags |= MOUSE_MOD_CMD;
    if ((cgflags & kCGEventFlagMaskControl)     == kCGEventFlagMaskControl)     flags |= MOUSE_MOD_CTRL;
    if ((cgflags & kCGEventFlagMaskSecondaryFn) == kCGEventFlagMaskSecondaryFn) flags |= MOUSE_MOD_FN;

    return flags;
}

//
// NOTE: a trackpad scrolls in phases, followed by momentum once the fingers are lifted. What the modifier was at the
// start holds until the end, so that the application never gets a part of a gesture. A wheel has no phases.
//
static bool mouse_scroll_is_consumed(struct mouse_state *mouse_state, uint8_t mod, int64_t phase, int64_t momentum_phase)
{
    bool starts = !momentum_phase && (!phase || phase == kCGScrollPhaseBegan || phase == kCGScrollPhaseMayBegin);

    if (starts) {
        mouse_state->scroll_consumed = mod == __atomic_load_n(&mouse_state->scroll_modifier, __ATOMIC_RELAXED);
        if (phase) mouse_state->scroll_distance = 0.0f;
    }

    return mouse_state->scroll_consumed;
}

//
// NOTE: how far to scroll, down or to the right if positive. The event loop turns this around for vertical scrolling if
// the columns are reversed: down goes to the next column, which is the one to the left then.
//
static float mouse_scroll_delta(struct mouse_state *mouse_state, double dx, double dy, bool is_vertical)
{
    __atomic_store_n(&mouse_state->scroll_is_vertical, is_vertical, __ATOMIC_RELEASE);
    return is_vertical ? -dy : -dx;
}

int mouse_scroll_columns(struct mouse_state *mouse_state, float delta, bool is_continuous)
{
    if (!is_continuous) return (delta > 0.0f) - (delta < 0.0f);

    if (delta * mouse_state->scroll_distance < 0.0f) mouse_state->scroll_distance = 0.0f;
    mouse_state->scroll_distance += delta;

    int columns = mouse_state->scroll_distance / MOUSE_SCROLL_COLUMN_DISTANCE;
    mouse_state->scroll_distance -= columns * MOUSE_SCROLL_COLUMN_DISTANCE;
    return columns;
}

//
// NOTE: when the cursor hits a physical left or right edge of a display, macOS clamps
// its position there while still reporting non-zero kCGMouseEventDeltaX as the user
// keeps pushing into the edge. Returns -1 for a left edge push, +1 for right, or 0.
//
int mouse_edge_push_step(struct mouse_state *ms, CGPoint point, float dx, CGRect bounds, bool has_left_display, bool has_right_display, uint64_t now_ms)
{
    float min_y = bounds.origin.y + MOUSE_EDGE_CORNER_DEADZONE;
    float max_y = bounds.origin.y + bounds.size.height - MOUSE_EDGE_CORNER_DEADZONE;
    if (max_y <= min_y || point.y < min_y || point.y > max_y) {
        ms->edge_side = 0;
        ms->edge_push = 0.0f;
        return 0;
    }

    float left_dist  = point.x - bounds.origin.x;
    float right_dist = (bounds.origin.x + bounds.size.width - 1.0f) - point.x;

    int edge = 0;
    if (!has_left_display && left_dist <= MOUSE_EDGE_MARGIN) {
        edge = -1;
    } else if (!has_right_display && right_dist <= MOUSE_EDGE_MARGIN) {
        edge = 1;
    }

    if (!edge) {
        if (ms->edge_cooldown_side == -1 && left_dist >= MOUSE_EDGE_REARM_DISTANCE) {
            ms->edge_cooldown_side = 0;
            ms->edge_cooldown_until = 0;
        } else if (ms->edge_cooldown_side == 1 && right_dist >= MOUSE_EDGE_REARM_DISTANCE) {
            ms->edge_cooldown_side = 0;
            ms->edge_cooldown_until = 0;
        }
        ms->edge_side = 0;
        ms->edge_push = 0.0f;
        return 0;
    }

    if (ms->edge_cooldown_side == edge && now_ms < ms->edge_cooldown_until) {
        ms->edge_push = 0.0f;
        return 0;
    }

    float push = dx * (float) edge;
    if (push <= 0.0f) {
        if (push < -2.0f) ms->edge_push = 0.0f;
        return 0;
    }

    if (ms->edge_side != edge || (ms->edge_last_time_ms && now_ms > ms->edge_last_time_ms && (float)(now_ms - ms->edge_last_time_ms) > MOUSE_EDGE_PUSH_TIMEOUT_MS)) {
        ms->edge_push = 0.0f;
    }

    ms->edge_side = edge;
    ms->edge_last_time_ms = now_ms;
    ms->edge_push += push;

    if (ms->edge_push >= MOUSE_EDGE_PUSH_THRESHOLD) {
        ms->edge_push = 0.0f;
        ms->edge_cooldown_side = edge;
        ms->edge_cooldown_until = now_ms + (uint64_t) MOUSE_EDGE_COOLDOWN_MS;
        return edge;
    }

    return 0;
}

static void mouse_edge_push_handle(struct mouse_state *mouse_state, CGEventRef event)
{
    CGPoint point = CGEventGetLocation(event);
    float dx = (float) CGEventGetIntegerValueField(event, kCGMouseEventDeltaX);

    uint32_t display_id[16];
    CGRect display_list[array_count(display_id)];
    uint32_t count = 0;
    CGGetActiveDisplayList(array_count(display_id), display_id, &count);

    int cur = -1;
    for (uint32_t i = 0; i < count; ++i) {
        display_list[i] = CGDisplayBounds(display_id[i]);
        if (CGRectContainsPoint(display_list[i], point)) cur = (int) i;
    }
    if (cur < 0) {
        for (uint32_t i = 0; i < count; ++i) {
            CGRect b = display_list[i];
            if (point.x >= b.origin.x && point.x <= b.origin.x + b.size.width &&
                point.y >= b.origin.y && point.y <= b.origin.y + b.size.height) {
                cur = (int) i;
                break;
            }
        }
    }
    if (cur < 0) return;

    CGRect bounds = display_list[cur];
    bool has_left_display  = false;
    bool has_right_display = false;
    for (uint32_t i = 0; i < count; ++i) {
        if ((int) i == cur) continue;
        CGRect other = display_list[i];
        if (point.y < other.origin.y || point.y > other.origin.y + other.size.height) continue;
        if (fabs(CGRectGetMaxX(other) - CGRectGetMinX(bounds)) <= 2.0) has_left_display  = true;
        if (fabs(CGRectGetMinX(other) - CGRectGetMaxX(bounds)) <= 2.0) has_right_display = true;
    }

    uint64_t now_ms = (uint64_t)(((double) read_os_timer() * 1000.0) / (double) read_os_freq());
    int dir = mouse_edge_push_step(mouse_state, point, dx, bounds, has_left_display, has_right_display, now_ms);
    if (dir) {
        event_loop_post(&g_event_loop, MOUSE_EDGE_PUSH, (void *)(uintptr_t) display_id[cur], dir);
    }
}

//
// NOTE: in points per second, over about the last SCROLL_VELOCITY_SECONDS. Events can arrive several at once, so every
// movement counts for what it adds instead of being divided by the time since the one before it.
//
#define SCROLL_VELOCITY_SECONDS 0.04f

static float mouse_scroll_velocity(float velocity, float delta, float dt)
{
    return velocity * expf(-dt / SCROLL_VELOCITY_SECONDS) + delta / SCROLL_VELOCITY_SECONDS;
}

static float mouse_scroll_elapsed(struct mouse_state *mouse_state)
{
    uint64_t now = read_os_timer();
    float result = (float)(now - mouse_state->scroll_time) / (float) read_os_freq();
    mouse_state->scroll_time = now;
    return result;
}

//
// NOTE: a gesture moves the row along with the fingers. The movement adds up until the event loop gets to it, so there
// is one event for it in the queue at most. What macOS adds after the fingers are lifted is not used: the row goes on
// with the velocity it has by then, to the start of a column.
//
static void mouse_scroll_track_begin(struct mouse_state *mouse_state, CGEventRef event)
{
    if (mouse_state->scroll_tracked) return;

    mouse_state->scroll_tracked  = true;
    mouse_state->scroll_total_dx = 0.0f;
    mouse_state->scroll_total_dy = 0.0f;
    mouse_state->scroll_velocity = 0.0f;
    mouse_state->scroll_time     = read_os_timer();
    __atomic_store_n(&mouse_state->scroll_pending_delta, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&mouse_state->scroll_pending, false, __ATOMIC_RELEASE);
    event_loop_post(&g_event_loop, MOUSE_SCROLL_TRACKED, (void *) CFRetain(event), MOUSE_SCROLL_BEGAN);
}

static void mouse_scroll_track(struct mouse_state *mouse_state, double dx, double dy)
{
    if (!mouse_state->scroll_tracked) return;

    mouse_state->scroll_total_dx += fabs(dx);
    mouse_state->scroll_total_dy += fabs(dy);
    bool is_vertical = mouse_state->scroll_total_dy >= mouse_state->scroll_total_dx;

    float delta = mouse_scroll_delta(mouse_state, dx, dy, is_vertical);
    mouse_state->scroll_velocity = mouse_scroll_velocity(mouse_state->scroll_velocity, delta, mouse_scroll_elapsed(mouse_state));
    if (!delta) return;

    __atomic_add_fetch(&mouse_state->scroll_pending_delta, (int) delta, __ATOMIC_ACQ_REL);
    if (!__atomic_exchange_n(&mouse_state->scroll_pending, true, __ATOMIC_ACQ_REL)) {
        event_loop_post(&g_event_loop, MOUSE_SCROLL_TRACKED, NULL, MOUSE_SCROLL_MOVED);
    }
}

static void mouse_scroll_track_end(struct mouse_state *mouse_state)
{
    if (!mouse_state->scroll_tracked) return;

    mouse_state->scroll_tracked = false;
    float velocity = mouse_scroll_velocity(mouse_state->scroll_velocity, 0.0f, mouse_scroll_elapsed(mouse_state));
    event_loop_post(&g_event_loop, MOUSE_SCROLL_TRACKED, (void *)(intptr_t) velocity, MOUSE_SCROLL_ENDED);
}

//
// NOTE: when Accessibility access is taken away from a running yabai, its event tap stays in the
// path of every mouse event and each click waits for the tap to time out. Leave instead: launchd
// starts yabai again, and it waits for access at startup.
//
static void mouse_handler_quit_if_untrusted(struct mouse_state *mouse_state)
{
    if (ax_is_trusted(false)) return;

    CFMachPortRef handle = __atomic_load_n(&mouse_state->handle, __ATOMIC_RELAXED);
    if (handle) CGEventTapEnable(handle, false);

    warn("yabai: accessibility access was revoked! abort..\n");
    exit(EXIT_FAILURE);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wswitch"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static MOUSE_HANDLER(mouse_handler)
{
    struct mouse_state *mouse_state = context;

    switch (type) {
    case kCGEventTapDisabledByTimeout:
    case kCGEventTapDisabledByUserInput: {
        mouse_handler_quit_if_untrusted(mouse_state);
        CFMachPortRef handle = __atomic_load_n(&mouse_state->handle, __ATOMIC_RELAXED);
        if (handle) CGEventTapEnable(handle, true);
    } break;
    case kCGEventLeftMouseDown: {
        extern volatile bool g_mission_control_mouse_clicked;
        if (mission_control_is_active()) {
            __atomic_store_n(&g_mission_control_mouse_clicked, true, __ATOMIC_RELEASE);
        }
        uint8_t mod = mouse_mod_from_cgflags(CGEventGetFlags(event));
        event_loop_post(&g_event_loop, MOUSE_DOWN, (void *) CFRetain(event), mod);

        if (mod == __atomic_load_n(&mouse_state->modifier, __ATOMIC_RELAXED)) {
            if (mouse_state->consume_mouse_click) CFRelease(mouse_state->consumed_event);
            mouse_state->consume_mouse_click = true;
            mouse_state->drag_detected = false;
            mouse_state->consumed_event = (CGEventRef) CFRetain(event);
            return NULL;
        }
    } break;
    case kCGEventRightMouseDown: {
        uint8_t mod = mouse_mod_from_cgflags(CGEventGetFlags(event));
        event_loop_post(&g_event_loop, MOUSE_DOWN, (void *) CFRetain(event), mod);

        if (mod == __atomic_load_n(&mouse_state->modifier, __ATOMIC_RELAXED)) {
            if (mouse_state->consume_mouse_click) CFRelease(mouse_state->consumed_event);
            mouse_state->consume_mouse_click = true;
            mouse_state->drag_detected = false;
            mouse_state->consumed_event = (CGEventRef) CFRetain(event);
            return NULL;
        }
    } break;
    case kCGEventLeftMouseUp:
    case kCGEventRightMouseUp: {
        event_loop_post(&g_event_loop, MOUSE_UP, (void *) CFRetain(event), 0);

        //
        // NOTE: a second consumed mouse down replaces the first, so only the up of
        // the same button ends the consumed click and is posted with its down.
        //

        if (mouse_state->consume_mouse_click && CGEventGetType(mouse_state->consumed_event) + 1 == type) {
            if (!mouse_state->drag_detected) {
                CGEventTapPostEvent(proxy, mouse_state->consumed_event);
                CGEventTapPostEvent(proxy, event);
            }

            mouse_state->drag_detected = false;
            mouse_state->consume_mouse_click = false;
            CFRelease(mouse_state->consumed_event);
            return NULL;
        }
    } break;
    case kCGEventLeftMouseDragged:
    case kCGEventRightMouseDragged: {
        mouse_state->drag_detected = true;
        event_loop_post(&g_event_loop, MOUSE_DRAGGED, (void *) CFRetain(event), 0);
    } break;
    case kCGEventMouseMoved: {
        event_loop_pending_gesture_active();
        uint8_t mod = mouse_mod_from_cgflags(CGEventGetFlags(event));
        if (mod == __atomic_load_n(&mouse_state->modifier, __ATOMIC_RELAXED)) return event;

        if (__atomic_load_n(&mouse_state->edge_switch_enabled, __ATOMIC_RELAXED)) {
            mouse_edge_push_handle(mouse_state, event);
        }

        if (__atomic_load_n(&mouse_state->ffm_enabled, __ATOMIC_RELAXED)) {
            event_loop_post(&g_event_loop, MOUSE_MOVED, (void *) CFRetain(event), mod);
        }
    } break;
    case kCGEventScrollWheel: {
        uint8_t mod = mouse_mod_from_cgflags(CGEventGetFlags(event));
        int64_t phase = CGEventGetIntegerValueField(event, kCGScrollWheelEventScrollPhase);
        int64_t momentum_phase = CGEventGetIntegerValueField(event, kCGScrollWheelEventMomentumPhase);
        if (!mouse_scroll_is_consumed(mouse_state, mod, phase, momentum_phase)) {
            mouse_scroll_track_end(mouse_state);
            return event;
        }
        if (momentum_phase) return NULL;

        // NOTE: a wheel that turns slowly moves by less than a line, which only the fixed point delta shows.
        bool is_continuous = CGEventGetIntegerValueField(event, kCGScrollWheelEventIsContinuous);
        double dx = CGEventGetDoubleValueField(event, is_continuous ? kCGScrollWheelEventPointDeltaAxis2 : kCGScrollWheelEventFixedPtDeltaAxis2);
        double dy = CGEventGetDoubleValueField(event, is_continuous ? kCGScrollWheelEventPointDeltaAxis1 : kCGScrollWheelEventFixedPtDeltaAxis1);

        if (phase) {
            if (phase == kCGScrollPhaseBegan || phase == kCGScrollPhaseMayBegin) mouse_scroll_track_begin(mouse_state, event);
            mouse_scroll_track(mouse_state, dx, dy);
            if (phase == kCGScrollPhaseEnded || phase == kCGScrollPhaseCancelled) mouse_scroll_track_end(mouse_state);
            return NULL;
        }

        float delta = mouse_scroll_delta(mouse_state, dx, dy, fabs(dy) >= fabs(dx));
        int columns = mouse_scroll_columns(mouse_state, delta, is_continuous);
        if (columns) event_loop_post(&g_event_loop, MOUSE_SCROLLED, (void *) CFRetain(event), columns);
        return NULL;
    } break;
    case /* kCGSEventDockControl */ 30: {
        int type = CGEventGetIntegerValueField(event, /* kCGEventGestureHIDType */ 110);
        if (type == /* kIOHIDEventTypeDockSwipe */ 23) {
            int motion = CGEventGetIntegerValueField(event, /* kCGEventGestureSwipeMotion */ 123);
            int phase = CGEventGetIntegerValueField(event, /* kCGEventGesturePhase */ 132);
            bool began = phase == /* kCGSGesturePhaseBegan */ 1;
            bool ended = phase == /* kCGSGesturePhaseEnded */ 4 || phase == /* kCGSGesturePhaseCancelled */ 8;

            if (began && (motion == /* kCGGestureMotionHorizontal */ 1 || motion == /* kCGGestureMotionVertical */ 2)) {
                __atomic_store_n(&__pending_gesture_time, read_os_timer(), __ATOMIC_RELEASE);
                __atomic_store_n(&__pending_gesture, true, __ATOMIC_RELEASE);
                if (motion == /* kCGGestureMotionVertical */ 2) {
                    mission_control_record_state_from_event_tap();
                }
            } else if (ended) {

                //
                // NOTE: End the pending swipe whatever motion its last event reports; it pauses focus
                // follows mouse, and a horizontal swipe does not always end as a horizontal one.
                //

                bool was_pending = __atomic_exchange_n(&__pending_gesture, false, __ATOMIC_ACQ_REL);
                if (was_pending) __atomic_store_n(&__last_gesture_time, read_os_timer(), __ATOMIC_RELEASE);
                if (motion == /* kCGGestureMotionVertical */ 2) {
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.2f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                        event_loop_post(&g_event_loop, MISSION_CONTROL_CHECK_FOR_EXIT, NULL, 0);
                    });
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.5f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                        event_loop_post(&g_event_loop, MISSION_CONTROL_CHECK_FOR_EXIT, NULL, 0);
                    });
                }
            }
        }
    } break;
    }

    return event;
}
#pragma clang diagnostic pop

void mouse_window_info_populate(struct mouse_state *ms, struct mouse_window_info *info)
{
    CGRect frame = ms->window->frame;

    info->dx = frame.origin.x    - ms->window_frame.origin.x;
    info->dy = frame.origin.y    - ms->window_frame.origin.y;
    info->dw = frame.size.width  - ms->window_frame.size.width;
    info->dh = frame.size.height - ms->window_frame.size.height;

    info->changed_x = info->dx != 0.0f;
    info->changed_y = info->dy != 0.0f;
    info->changed_w = info->dw != 0.0f;
    info->changed_h = info->dh != 0.0f;

    info->changed_position = info->changed_x || info->changed_y;
    info->changed_size     = info->changed_w || info->changed_h;
}

bool mouse_gesture_moved(struct mouse_state *ms, CGPoint point)
{
    // down_location follows the cursor during a resize, so it can't tell a click from a drag.
    if (ms->resize_applied) return true;

    double dx = fabs(point.x - ms->origin_location.x);
    double dy = fabs(point.y - ms->origin_location.y);
    return dx >= 3.0f || dy >= 3.0f;
}

enum mouse_drop_action mouse_determine_drop_action(struct mouse_state *ms, struct window_node *src_node, struct window *dst_window, CGPoint point)
{
    CGRect  f    = dst_window->frame;
    CGPoint wp   = { point.x - f.origin.x, point.y - f.origin.y };
    CGRect  c    = {{ 0.25f * f.size.width, 0.25f * f.size.height }, { 0.50f * f.size.width, 0.50f * f.size.height }};
    CGPoint t[3] = {{ 0.0f, 0.0f}, { 0.5f * f.size.width, 0.5f * f.size.height }, { f.size.width, 0.0f }};
    CGPoint r[3] = {{ f.size.width, 0.0f }, { 0.5f * f.size.width, 0.5f * f.size.height }, { f.size.width, f.size.height }};
    CGPoint b[3] = {{ f.size.width, f.size.height }, { 0.5f * f.size.width, 0.5f * f.size.height }, { 0.0f, f.size.height }};
    CGPoint l[3] = {{ 0.0f, f.size.height }, { 0.5f * f.size.width, 0.5f * f.size.height }, { 0.0f, 0.0f }};

    if ((CGRectContainsPoint(c, wp)) && (src_node->window_count == 1)) {
        return ms->drop_action == MOUSE_MODE_STACK ? MOUSE_DROP_ACTION_STACK : MOUSE_DROP_ACTION_SWAP;
    } else if (triangle_contains_point(t, wp)) {
        return MOUSE_DROP_ACTION_WARP_TOP;
    } else if (triangle_contains_point(r, wp)) {
        return MOUSE_DROP_ACTION_WARP_RIGHT;
    } else if (triangle_contains_point(b, wp)) {
        return MOUSE_DROP_ACTION_WARP_BOTTOM;
    } else if (triangle_contains_point(l, wp)) {
        return MOUSE_DROP_ACTION_WARP_LEFT;
    }

    return MOUSE_DROP_ACTION_NONE;
}

void mouse_clear_feedback(struct mouse_state *ms)
{
    if (!ms->feedback_node) return;

    ms->feedback_node->insert_dir = 0;
    insert_feedback_destroy(ms->feedback_node);
}

void mouse_drop_action_stack(struct window_manager *wm, struct view *src_view, struct window *src_window, struct view *dst_view, struct window *dst_window)
{
    //
    // NOTE: a full stack leaves the dragged window in its own node, put back where
    // it was. Untiling the window can free and merge nodes, so look up dst_node
    // again after.
    //

    struct window_node *dst_node = view_find_window_node(dst_view, dst_window->id);
    if (!dst_node) return;

    int stack_count = dst_node->window_count - window_node_contains_window(dst_node, src_window->id);
    if (stack_count >= NODE_MAX_WINDOW_COUNT) {
        struct window_node *src_node = view_find_window_node(src_view, src_window->id);
        if (src_node) window_node_flush(src_node);
        return;
    }

    space_manager_untile_window(src_view, src_window);
    window_manager_remove_managed_window(wm, src_window->id);

    dst_node = view_find_window_node(dst_view, dst_window->id);
    if (dst_node) {
        view_stack_window_node(dst_node, src_window);
        window_manager_add_managed_window(wm, src_window, dst_view);
        window_manager_adjust_layer(src_window, LAYER_BELOW);
        scripting_addition_order_window(src_window->id, 1, dst_node->window_order[1]);

        if (view_is_linear_layout(dst_view)) {
            view_update(dst_view);
            view_flush(dst_view);
            return;
        }

        struct window_node *zoom = window_node_shown_zoom(dst_node);
        if (zoom) {
            window_manager_animate_window((struct window_capture) { .window = src_window, .x = zoom->area.x, .y = zoom->area.y, .w = zoom->area.w, .h = zoom->area.h });
        } else {
            window_manager_animate_window((struct window_capture) { .window = src_window, .x = dst_node->area.x, .y = dst_node->area.y, .w = dst_node->area.w, .h = dst_node->area.h });
        }
    }
}

void mouse_drop_action_swap(struct window_manager *wm, struct view *src_view, struct window_node *src_node, struct window *src_window, struct view *dst_view, struct window_node *dst_node, struct window *dst_window)
{
    bool src_is_insertion_point = window_node_contains_window(src_node, src_view->insertion_point);
    bool dst_is_insertion_point = window_node_contains_window(dst_node, dst_view->insertion_point);
    if (src_is_insertion_point) src_view->insertion_point = dst_window->id;
    if (dst_is_insertion_point) dst_view->insertion_point = src_window->id;

    view_scroll_swap_places(src_node, dst_node);

    if (src_view->sid != dst_view->sid) {
        for (int i = 0; i < src_node->window_count; ++i) {
            window_manager_remove_managed_window(wm, src_node->window_list[i]);
            window_manager_add_managed_window(wm, window_manager_find_window(wm, src_node->window_list[i]), src_view);
        }

        for (int i = 0; i < dst_node->window_count; ++i) {
            window_manager_remove_managed_window(wm, dst_node->window_list[i]);
            window_manager_add_managed_window(wm, window_manager_find_window(wm, dst_node->window_list[i]), dst_view);
        }
    }

    if (view_is_linear_layout(src_view) || view_is_linear_layout(dst_view)) {
        view_update(src_view);
        view_flush(src_view);
        if (dst_view != src_view) {
            view_update(dst_view);
            view_flush(dst_view);
        }
        return;
    }

    struct window_capture *window_list = NULL;
    window_node_capture_windows(src_node, &window_list);
    window_node_capture_windows(dst_node, &window_list);
    window_manager_animate_window_list(window_list, ts_buf_len(window_list));
    view_update_stack_indicators(src_view);
    if (dst_view != src_view) view_update_stack_indicators(dst_view);
}

//
// NOTE: scroll. Dropped on the upper or lower part of a window it goes into the column of that one, above or below it, and
// on the left or right part it gets a column of its own beside it.
//
static void mouse_drop_action_column(struct window_manager *wm, struct view *src_view, struct window *src_window, struct view *dst_view, struct window *dst_window, enum window_node_split split, enum window_node_child child)
{
    if (src_view != dst_view) {
        space_manager_untile_window(src_view, src_window);
        window_manager_remove_managed_window(wm, src_window->id);
        window_manager_purify_window(wm, src_window);
        view_add_window_node_with_insertion_point(dst_view, src_window, dst_window->id);
        window_manager_add_managed_window(wm, src_window, dst_view);
        window_manager_adjust_layer(src_window, LAYER_BELOW);
    }

    bool before = child == CHILD_FIRST;
    if (split == SPLIT_X) {
        view_scroll_join_column(dst_view, src_window->id, dst_window->id, before);
    } else {
        // NOTE: the columns go from right to left if they are reversed.
        view_scroll_leave_column(dst_view, src_window->id, dst_window->id, before != g_window_manager.scroll_reversed);
    }

    view_update(dst_view);
    view_flush(dst_view);
}

void mouse_drop_action_warp(struct window_manager *wm, struct view *src_view, struct window_node *src_node, struct window *src_window, struct view *dst_view, struct window_node *dst_node, struct window *dst_window, enum window_node_split split, enum window_node_child child)
{
    if (dst_view->layout == VIEW_SCROLL) {
        mouse_drop_action_column(wm, src_view, src_window, dst_view, dst_window, split, child);
        return;
    }

    bool same_parent = (src_node->parent && dst_node->parent) &&
                       (src_node->parent == dst_node->parent) &&
                       (src_node->window_count == 1);
    bool master_root = view_is_master_layout(dst_view) && view_master_is_structural_node(dst_view, dst_node->parent);
    bool master_leaf = view_is_master_layout(dst_view) && dst_node == view_master_leaf_node(dst_view);

    if (same_parent) {
        if (dst_node->parent->split == split) {
            mouse_drop_action_swap(wm, src_view, src_node, src_window, dst_view, dst_node, dst_window);
            return;
        }
    } else if (!master_leaf) {
        dst_node->split = split;
        dst_node->split_override = true;
        dst_node->child = child;
    }

    struct window_node *src_node_rm = view_remove_window_node(src_view, src_window);
    window_manager_remove_managed_window(wm, src_window->id);
    window_manager_purify_window(wm, src_window);

    if (same_parent && !master_root) {
        struct window_node *survivor = view_find_window_node(dst_view, dst_window->id);
        if (survivor && !(view_is_master_layout(dst_view) && survivor == view_master_leaf_node(dst_view))) {
            survivor->split = split;
            survivor->split_override = true;
            survivor->child = child;
        }
    }

    struct window_node *src_node_add = view_add_window_node_with_insertion_point(dst_view, src_window, dst_window->id);
    window_manager_add_managed_window(wm, src_window, dst_view);

    if (view_is_linear_layout(src_view) || view_is_linear_layout(dst_view)) {
        view_update(src_view);
        view_flush(src_view);
        if (dst_view != src_view) {
            view_update(dst_view);
            view_flush(dst_view);
        }
        return;
    }

    struct window_capture *window_list = NULL;

    if (src_node_rm) {
        window_node_capture_windows(src_node_rm, &window_list);
    }

    if (src_node_add && !(src_node_rm && window_node_is_ancestor_of(src_node_rm, src_node_add))) {
        window_node_capture_windows(src_node_add, &window_list);
    }

    window_manager_animate_window_list(window_list, ts_buf_len(window_list));
    view_update_stack_indicators(src_view);
    if (dst_view != src_view) view_update_stack_indicators(dst_view);
}

void mouse_drop_no_target(struct space_manager *sm, struct window_manager *wm, struct view *src_view, struct view *dst_view, struct window *window, struct window_node *node)
{
    if (src_view->sid == dst_view->sid) {
        window_node_flush(node);
    } else {
        space_manager_untile_window(src_view, window);
        window_manager_remove_managed_window(wm, window->id);
        window_manager_purify_window(wm, window);

        struct view *view = space_manager_tile_window_on_space(sm, window, dst_view->sid);
        window_manager_add_managed_window(wm, window, view);
    }
}

void mouse_drop_try_adjust_bsp_grid(struct window_manager *wm, struct view *view, struct window *window, struct mouse_window_info *info)
{
    bool success = true;

    if (view->layout == VIEW_SCROLL) {
        // NOTE: the height of a window that is alone in its column is put back.
        int direction = 0;
        if (info->changed_w) direction |= info->changed_x ? HANDLE_LEFT : HANDLE_RIGHT;
        if (info->changed_h) direction |= info->changed_y ? HANDLE_TOP : HANDLE_BOTTOM;
        success = direction &&
                  window_manager_resize_window_relative(wm, window, direction, info->changed_x ? -info->dw : info->dw, info->changed_y ? -info->dh : info->dh, true) == WINDOW_OP_ERROR_SUCCESS;
        goto end;
    }

    if (view->layout != VIEW_BSP) {
        success = false;
        goto end;
    }

    if (info->changed_position) {
        uint8_t direction = 0;
        if (info->changed_x) direction |= HANDLE_LEFT;
        if (info->changed_y) direction |= HANDLE_TOP;
        if (window_manager_resize_window_relative(wm, window, direction, info->dx, info->dy, true) == WINDOW_OP_ERROR_INVALID_DST_NODE) {
            success = false;
        }
    }

    if (info->changed_size) {
        uint8_t direction = 0;
        if (info->changed_w && !info->changed_x) direction |= HANDLE_RIGHT;
        if (info->changed_h && !info->changed_y) direction |= HANDLE_BOTTOM;
        if (window_manager_resize_window_relative(wm, window, direction, info->dw, info->dh, true) == WINDOW_OP_ERROR_INVALID_DST_NODE) {
            success = false;
        }
    }

end:
    if (!success) {
        struct window_node *node = view_find_window_node(view, window->id);
        if (node) window_node_flush(node);
    }
}

void mouse_state_init(struct mouse_state *state)
{
    __atomic_store_n(&state->modifier, MOUSE_MOD_FN, __ATOMIC_RELAXED);
    __atomic_store_n(&state->scroll_modifier, MOUSE_MOD_NONE, __ATOMIC_RELAXED);
    state->action1         = MOUSE_MODE_MOVE;
    state->action2         = MOUSE_MODE_RESIZE;
    state->drop_action     = MOUSE_MODE_SWAP;
    state->bsp_live_resize = true;
}

static void *mouse_handler_thread(void *context)
{
    struct mouse_state *mouse_state = context;

    mouse_state->runloop = (CFRunLoopRef) CFRetain(CFRunLoopGetCurrent());
    CFRunLoopAddSource(mouse_state->runloop, mouse_state->runloop_source, kCFRunLoopCommonModes);
    dispatch_semaphore_signal(mouse_state->ready);
    CFRunLoopRun();

    return NULL;
}

//
// NOTE: Creating an active (kCGEventTapOptionDefault) event tap requires global kTCCServicePostEvent and
// kTCCServiceListenEvent, which macOS grants through full Accessibility access (on macOS 27.3+: System & App
// Protection Override -> Override System Protections / "Control your entire Mac and all apps"; Input Monitoring
// alone is not sufficient). If the tap still cannot be created, keep running without the mouse features instead
// of aborting in a KeepAlive loop and retry in the background. The last requested mask is remembered, so that a
// change to focus_follows_mouse while the tap is missing is applied once it can be created.
//
#define MOUSE_HANDLER_RETRY_INTERVAL 5.0f

static uint32_t mouse_handler_requested_mask;
static bool mouse_handler_retry_scheduled;
static bool mouse_handler_unavailable;

static bool mouse_handler_create(struct mouse_state *mouse_state, uint32_t mask)
{
    mouse_state->handle = CGEventTapCreate(kCGHIDEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault, mask, mouse_handler, mouse_state);
    if (!mouse_state->handle) return false;

    if (!CGEventTapIsEnabled(mouse_state->handle)) {
        CFMachPortInvalidate(mouse_state->handle);
        CFRelease(mouse_state->handle);
        mouse_state->handle = NULL;
        return false;
    }

    mouse_state->runloop_source = CFMachPortCreateRunLoopSource(NULL, mouse_state->handle, 0);
    mouse_state->ready = dispatch_semaphore_create(0);
    pthread_create(&mouse_state->thread, NULL, &mouse_handler_thread, mouse_state);
    dispatch_semaphore_wait(mouse_state->ready, DISPATCH_TIME_FOREVER);
    dispatch_release(mouse_state->ready);

    return true;
}

static void mouse_handler_schedule_retry(void)
{
    if (mouse_handler_retry_scheduled) return;
    mouse_handler_retry_scheduled = true;

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, MOUSE_HANDLER_RETRY_INTERVAL * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, MOUSE_HANDLER_RETRY, NULL, 0);
    });
}

bool mouse_handler_begin(struct mouse_state *mouse_state, uint32_t mask)
{
    mouse_handler_requested_mask = mask;
    if (mouse_state->handle) return true;

    if (mouse_handler_create(mouse_state, mask)) {
        if (mouse_handler_unavailable) {
            mouse_handler_unavailable = false;
            warn("yabai: mouse event tap created, mouse features are now enabled.\n");
        }
        return true;
    }

    if (!mouse_handler_unavailable) {
        mouse_handler_unavailable = true;
        warn("yabai: could not create the mouse event tap (full Accessibility / System & App Protection Override access is required)! "
             "running without mouse features (focus_follows_mouse, scroll_edge_switch, mouse_modifier actions, mouse_scroll_modifier); retrying every %.0fs..\n",
             MOUSE_HANDLER_RETRY_INTERVAL);
    }

    mouse_handler_schedule_retry();
    return false;
}

void mouse_handler_retry(struct mouse_state *mouse_state)
{
    mouse_handler_retry_scheduled = false;
    if (mouse_state->handle) return;

    mouse_handler_begin(mouse_state, mouse_handler_requested_mask);
}

void mouse_handler_end(struct mouse_state *mouse_state)
{
    if (!mouse_state->handle) return;

    //
    // NOTE: Stop the tap thread before invalidating the mach port. Invalidating first
    // removes the source, which lets the thread exit while it is still being used here.
    //

    CGEventTapEnable(mouse_state->handle, false);
    CFRunLoopRemoveSource(mouse_state->runloop, mouse_state->runloop_source, kCFRunLoopCommonModes);
    CFRunLoopStop(mouse_state->runloop);
    pthread_join(mouse_state->thread, NULL);
    CFRelease(mouse_state->runloop);
    mouse_state->runloop = NULL;
    CFMachPortInvalidate(mouse_state->handle);
    CFRelease(mouse_state->runloop_source);
    CFRelease(mouse_state->handle);
    __atomic_store_n(&mouse_state->handle, NULL, __ATOMIC_RELEASE);
}
