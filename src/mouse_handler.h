#ifndef MOUSE_H
#define MOUSE_H

#define MOUSE_EVENT_MASK_FFM (1 << kCGEventMouseMoved) | \
                             (1 << kCGEventLeftMouseDown) | \
                             (1 << kCGEventLeftMouseUp) | \
                             (1 << kCGEventLeftMouseDragged) | \
                             (1 << kCGEventRightMouseDown) | \
                             (1 << kCGEventRightMouseUp) | \
                             (1 << kCGEventRightMouseDragged) | \
                             (1 << /* kCGSEventDockControl */ 30)

#define MOUSE_EVENT_MASK     (1 << kCGEventLeftMouseDown) | \
                             (1 << kCGEventLeftMouseUp) | \
                             (1 << kCGEventLeftMouseDragged) | \
                             (1 << kCGEventRightMouseDown) | \
                             (1 << kCGEventRightMouseUp) | \
                             (1 << kCGEventRightMouseDragged) | \
                             (1 << /* kCGSEventDockControl */ 30)

// NOTE: only asked for while mouse_scroll_modifier is set, so that scrolling does not pass through yabai otherwise.
#define MOUSE_EVENT_MASK_SCROLL (1 << kCGEventScrollWheel)

// NOTE: how far a mouse without gestures, or a trackpad without the scripting-addition, scrolls to go by one column.
#define MOUSE_SCROLL_COLUMN_DISTANCE 150.0f

// NOTE: screen edge push detection for switching scroll columns without leaving the mouse.
#define MOUSE_EDGE_MARGIN            2.0f
#define MOUSE_EDGE_CORNER_DEADZONE   48.0f
#define MOUSE_EDGE_PUSH_THRESHOLD    60.0f
#define MOUSE_EDGE_PUSH_TIMEOUT_MS   250.0f
#define MOUSE_EDGE_REARM_DISTANCE    24.0f
#define MOUSE_EDGE_COOLDOWN_MS       350.0f

#define MOUSE_HANDLER(name) CGEventRef name(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void *context)

enum mouse_scroll_phase
{
    MOUSE_SCROLL_BEGAN,
    MOUSE_SCROLL_MOVED,
    MOUSE_SCROLL_ENDED
};

enum mouse_drop_action
{
    MOUSE_DROP_ACTION_NONE,
    MOUSE_DROP_ACTION_STACK,
    MOUSE_DROP_ACTION_SWAP,
    MOUSE_DROP_ACTION_WARP_TOP,
    MOUSE_DROP_ACTION_WARP_RIGHT,
    MOUSE_DROP_ACTION_WARP_BOTTOM,
    MOUSE_DROP_ACTION_WARP_LEFT
};

enum mouse_mod
{
    MOUSE_MOD_NONE  = 0x01,
    MOUSE_MOD_ALT   = 0x02,
    MOUSE_MOD_SHIFT = 0x04,
    MOUSE_MOD_CMD   = 0x08,
    MOUSE_MOD_CTRL  = 0x10,
    MOUSE_MOD_FN    = 0x20
};

enum mouse_mode
{
    MOUSE_MODE_NONE,
    MOUSE_MODE_MOVE,
    MOUSE_MODE_RESIZE,
    MOUSE_MODE_SWAP,
    MOUSE_MODE_STACK
};

struct mouse_window_info
{
    float dx, dy, dw, dh;
    bool changed_x, changed_y;
    bool changed_w, changed_h;
    bool changed_position;
    bool changed_size;
};

struct mouse_state
{
    CFMachPortRef handle;
    CFRunLoopSourceRef runloop_source;
    CFRunLoopRef runloop;
    pthread_t thread;
    dispatch_semaphore_t ready;
    bool consume_mouse_click;
    bool drag_detected;
    CGEventRef consumed_event;
    enum mouse_mode action1;
    enum mouse_mode action2;
    uint8_t modifier;
    uint8_t scroll_modifier;
    volatile bool ffm_enabled;
    volatile bool edge_switch_enabled;
    int edge_side;
    float edge_push;
    uint64_t edge_last_time_ms;
    int edge_cooldown_side;
    uint64_t edge_cooldown_until;
    bool scroll_consumed;
    float scroll_distance;
    bool scroll_tracked;
    bool scroll_is_vertical;
    float scroll_total_dx, scroll_total_dy;
    float scroll_velocity;
    uint64_t scroll_time;
    int scroll_pending_delta;
    bool scroll_pending;
    enum mouse_mode drop_action;
    enum mouse_mode current_action;
    bool left_button_down;
    CGPoint down_location;
    CGPoint origin_location;
    uint64_t last_moved_time;
    struct window *window;
    CGRect window_frame;
    uint32_t ffm_window_id;
    uint64_t ffm_time;
    uint32_t ffm_pending_window_id;
    uint32_t ffm_pending_display_id;
    int ffm_pending_generation;
    uint8_t direction;
    bool live_resized;
    bool resize_applied;
    bool bsp_live_resize;
    struct window_node *feedback_node;
};

static char *mouse_mod_str[] =
{
    [MOUSE_MOD_NONE]  = "none",
    [MOUSE_MOD_ALT]   = "alt",
    [MOUSE_MOD_SHIFT] = "shift",
    [MOUSE_MOD_CMD]   = "cmd",
    [MOUSE_MOD_CTRL]  = "ctrl",
    [MOUSE_MOD_FN]    = "fn",
};

static char *mouse_mode_str[] =
{
    [MOUSE_MODE_NONE]   = "none",
    [MOUSE_MODE_MOVE]   = "move",
    [MOUSE_MODE_RESIZE] = "resize",
    [MOUSE_MODE_SWAP]   = "swap",
    [MOUSE_MODE_STACK]  = "stack"
};

void mouse_window_info_populate(struct mouse_state *ms, struct mouse_window_info *info);
bool mouse_gesture_moved(struct mouse_state *ms, CGPoint point);
enum mouse_drop_action mouse_determine_drop_action(struct mouse_state *ms, struct window_node *src_node, struct window *dst_window, CGPoint point);
void mouse_clear_feedback(struct mouse_state *ms);
void mouse_drop_action_stack(struct window_manager *wm, struct view *src_view, struct window *src_window, struct view *dst_view, struct window *dst_window);
void mouse_drop_action_swap(struct window_manager *wm, struct view *src_view, struct window_node *src_node, struct window *src_window, struct view *dst_view, struct window_node *dst_node, struct window *dst_window);
void mouse_drop_action_warp(struct window_manager *wm, struct view *src_view, struct window_node *src_node, struct window *src_window, struct view *dst_view, struct window_node *dst_node, struct window *dst_window, enum window_node_split split, enum window_node_child child);
void mouse_drop_no_target(struct space_manager *sm, struct window_manager *wm, struct view *src_view, struct view *dst_view, struct window *window, struct window_node *node);
void mouse_drop_try_adjust_bsp_grid(struct window_manager *wm, struct view *view, struct window *window, struct mouse_window_info *info);

int mouse_scroll_columns(struct mouse_state *mouse_state, float delta, bool is_continuous);
int mouse_edge_push_step(struct mouse_state *ms, CGPoint point, float dx, CGRect bounds, bool has_left_display, bool has_right_display, uint64_t now_ms);
void mouse_state_init(struct mouse_state *mouse_state);
bool mouse_handler_begin(struct mouse_state *mouse_state, uint32_t mask);
void mouse_handler_end(struct mouse_state *mouse_state);
void mouse_handler_retry(struct mouse_state *mouse_state);

#endif
