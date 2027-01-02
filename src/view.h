#ifndef VIEW_H
#define VIEW_H

#define AX_ABS(a, b) (((a) - (b) < 0) ? (((a) - (b)) * -1) : ((a) - (b)))
#define AX_DIFF(a, b) (AX_ABS(a, b) >= 1.5f)

#define SPACE_PROPERTY_LIST \
    SPACE_PROPERTY_ENTRY("id",                   SPACE_PROPERTY_ID,            0x001) \
    SPACE_PROPERTY_ENTRY("uuid",                 SPACE_PROPERTY_UUID,          0x002) \
    SPACE_PROPERTY_ENTRY("index",                SPACE_PROPERTY_INDEX,         0x004) \
    SPACE_PROPERTY_ENTRY("label",                SPACE_PROPERTY_LABEL,         0x008) \
    SPACE_PROPERTY_ENTRY("type",                 SPACE_PROPERTY_TYPE,          0x010) \
    SPACE_PROPERTY_ENTRY("display",              SPACE_PROPERTY_DISPLAY,       0x020) \
    SPACE_PROPERTY_ENTRY("windows",              SPACE_PROPERTY_WINDOWS,       0x040) \
    SPACE_PROPERTY_ENTRY("first-window",         SPACE_PROPERTY_FIRST_WINDOW,  0x080) \
    SPACE_PROPERTY_ENTRY("last-window",          SPACE_PROPERTY_LAST_WINDOW,   0x100) \
    SPACE_PROPERTY_ENTRY("has-focus",            SPACE_PROPERTY_HAS_FOCUS,     0x200) \
    SPACE_PROPERTY_ENTRY("is-visible",           SPACE_PROPERTY_IS_VISIBLE,    0x400) \
    SPACE_PROPERTY_ENTRY("is-native-fullscreen", SPACE_PROPERTY_IS_FULLSCREEN, 0x800)

enum space_property
{
#define SPACE_PROPERTY_ENTRY(n, p, v) p = v,
    SPACE_PROPERTY_LIST
#undef SPACE_PROPERTY_ENTRY
};

static uint64_t space_property_val[] =
{
#define SPACE_PROPERTY_ENTRY(n, p, v) p,
    SPACE_PROPERTY_LIST
#undef SPACE_PROPERTY_ENTRY
};

static char *space_property_str[] =
{
#define SPACE_PROPERTY_ENTRY(n, p, v) n,
    SPACE_PROPERTY_LIST
#undef SPACE_PROPERTY_ENTRY
};

struct area
{
    float x;
    float y;
    float w;
    float h;
};

struct window;
struct window_capture
{
    struct window *window;
    float x, y, w, h;
};

//
// NOTE: scroll and accordion. x, y is where the window is, and goes from (from_x, from_y) to (to_x, to_y).
// It is then placed at (end_x, end_y), which only differs for a column that is parked once it is out of view.
//

struct window_order
{
    uint32_t wid;
    int order; // 1 = above, -1 = below
    uint32_t other_wid;
};

struct window_slide
{
    bool is_jump; // goes to its place without sliding
    bool is_held; // stays at to_x and to_y for the duration, then jumps to end_x and end_y
    uint32_t wid;
    float x, y;
    float from_x, from_y;
    float to_x, to_y;
    float end_x, end_y;
    float w, h;
    uint64_t start;
    float duration; // in seconds, layout_animation_duration if 0

    // NOTE: the center must stay between these if is_bounded (window_slide_bound_x), at every width the window can have.
    bool is_bounded;
    float min_center, max_center;
    float min_w, max_w;
};

//
// NOTE: a window that gets another size takes a moment to do so, and macOS goes by the size it has. Its center has to
// stay on the display with either one, or it is moved to the space of the display next to it.
//
static inline float window_slide_bound_x(struct window_slide *slide, float x, float current_w)
{
    if (!slide->is_bounded) return x;
    x = min(x, floorf(slide->max_center - 0.5f * max(slide->max_w, current_w)) - 1.0f);
    x = max(x, ceilf(slide->min_center - 0.5f * min(slide->min_w, current_w)) + 1.0f);
    return x;
}

//
// NOTE: some applications (Gemini) move a window that reaches past the edge of the display back to that edge when it
// gains focus. Tells such a move, which ends exactly at the edge, from one made by the user.
//
static inline bool is_pulled_to_display_edge(CGRect bounds, float placed_x, CGRect frame)
{
    float min_x = CGRectGetMinX(bounds);
    float max_x = CGRectGetMaxX(bounds) - frame.size.width;
    if (placed_x < min_x - 1.0f) return fabs(frame.origin.x - min_x) < 1.0;
    if (placed_x > max_x + 1.0f) return fabs(frame.origin.x - max_x) < 1.0;
    return false;
}

struct window_proxy
{
    uint32_t id;
    CGContextRef context;
    float tx, ty, tw, th;
    CGRect frame;
    int level;
    int sub_level;
    CGImageRef image;
};

struct window_animation
{
    struct window *window;
    uint32_t wid;
    float x, y, w, h;
    int cid;
    struct window_proxy proxy;
    volatile bool skip;
};

struct window_animation_context
{
    int animation_connection;
    int animation_easing;
    float animation_duration;
    uint64_t animation_clock;
    struct window_animation *animation_list;
    int animation_count;
};

struct balance_node
{
    int y_count;
    int x_count;
};

enum window_insertion_point
{
    INSERT_FOCUSED,
    INSERT_FIRST,
    INSERT_LAST
};

static const char *window_insertion_point_str[] =
{
    "focused",
    "first",
    "last"
};

enum window_node_child
{
    CHILD_NONE,
    CHILD_SECOND,
    CHILD_FIRST,
};

static const char *window_node_child_str[] =
{
    "none",
    "second_child",
    "first_child"
};

enum window_node_split
{
    SPLIT_NONE,
    SPLIT_Y,
    SPLIT_X,
    SPLIT_AUTO
};

static const char *window_node_split_str[] =
{
    "none",
    "vertical",
    "horizontal",
    "auto"
};

static const char *auto_balance_str[] = {
    "off",
    "y-axis",
    "x-axis",
    "on"
};

enum split_algorithm
{
    SPLIT_ALGO_LONGEST_SIDE,
    SPLIT_ALGO_SHORTEST_SIDE,
    SPLIT_ALGO_ALTERNATE,
    SPLIT_ALGO_SPIRAL,
    SPLIT_ALGO_DWINDLE,
    SPLIT_ALGO_GOLDEN,
    SPLIT_ALGO_MASTER,
    SPLIT_ALGO_VERTICAL,
    SPLIT_ALGO_HORIZONTAL
};

static const char *split_algorithm_str[] =
{
    "longest_side",
    "shortest_side",
    "alternate_axis",
    "spiral",
    "dwindle",
    "golden",
    "master",
    "vertical",
    "horizontal"
};

enum master_side {
    MASTER_SIDE_LEFT,
    MASTER_SIDE_RIGHT,
    MASTER_SIDE_TOP,
    MASTER_SIDE_BOTTOM,
    MASTER_SIDE_CENTER
};

static const char *master_side_str[] = { "left", "right", "top", "bottom", "center" };


struct feedback_window
{
    uint32_t id;
    uint32_t wid;
    CGContextRef context;
};

#define NODE_MAX_WINDOW_COUNT 32
struct window_node
{
    struct area area;

    //
    // NOTE: scroll and accordion. The area is where the layout shows the node; a window is given the frame
    // in placed, which can reach further (accordion) or be behind another window (is_parked, scroll). A window
    // that has a zoom is a column as wide as the layout (scroll), or covers the layout (is_zoomed) while it is the last
    // one in it that had focus (accordion). A parked window slides to and from parked_x.
    //

    struct area placed;
    bool is_placed;
    bool is_parked;
    float parked_x;
    bool keeps_size; // out of sight behind a zoomed column, no need for the size of its area (scroll)
    bool is_zoomed;
    float min_width;
    float min_height;
    uint32_t order_below;
    bool is_order_forward;
    struct window_node *parent;
    struct window_node *left;
    struct window_node *right;
    struct window_node *zoom;
    uint32_t window_list[NODE_MAX_WINDOW_COUNT];
    uint32_t window_order[NODE_MAX_WINDOW_COUNT];
    int window_count;
    float ratio;
    enum window_node_split split;
    bool split_override;
    enum window_node_child child;
    int insert_dir;
    struct feedback_window feedback_window;
    struct feedback_window stack_indicator;
};

enum view_type
{
    VIEW_DEFAULT,
    VIEW_BSP,
    VIEW_STACK,
    VIEW_FLOAT,
    VIEW_SCROLL,
    VIEW_ACCORDION
};

static const char *view_type_str[] =
{
    "default",
    "bsp",
    "stack",
    "float",
    "scroll",
    "accordion"
};

enum view_flag
{
    VIEW_LAYOUT         = 0x001,
    VIEW_TOP_PADDING    = 0x002,
    VIEW_BOTTOM_PADDING = 0x004,
    VIEW_LEFT_PADDING   = 0x008,
    VIEW_RIGHT_PADDING  = 0x010,
    VIEW_WINDOW_GAP     = 0x020,
    VIEW_AUTO_BALANCE   = 0x040,
    VIEW_ENABLE_PADDING = 0x080,
    VIEW_ENABLE_GAP     = 0x100,
    VIEW_IS_VALID       = 0x200,
    VIEW_IS_DIRTY       = 0x400,
    VIEW_SPLIT_ALGO     = 0x1000,
    VIEW_MASTER_SIDE    = 0x2000,
};

#define SCROLL_MAX_COLUMNS_IN_VIEW 32

struct view
{
    CFStringRef uuid;
    uint64_t sid;
    struct window_node *root;
    uint32_t last_tiled_wid;
    uint32_t last_focused_wid;
    uint32_t previous_focused_wid;
    uint32_t overflow_wid;
    uint32_t insertion_point;
    enum view_type layout;
    int top_padding;
    int bottom_padding;
    int left_padding;
    int right_padding;
    int window_gap;
    uint32_t auto_balance;
    float scroll_offset;
    uint64_t scroll_tracked_time;
    uint64_t scroll_order_hash;
    uint32_t scroll_in_view[SCROLL_MAX_COLUMNS_IN_VIEW]; // scroll: columns in view when windows were last ordered, highest first
    int scroll_in_view_count;
    uint32_t scrolled_window_id; // scroll: the window that had focus when the row was scrolled away from it, 0 = follow focus
    float scroll_settle_duration;
    uint32_t linear_window_id;
    int linear_index;
    uint32_t pending_window_id;
    uint32_t pending_from_id;
    uint64_t pending_time;
    uint32_t uncovered_window_id;
    uint32_t ordered_window_id;
    enum split_algorithm split_algorithm;
    enum master_side master_side;
    bool master_layout_valid;
    uint64_t flags;
};

bool view_keeps_strayed_window(struct view *view, struct window *window);
static inline bool view_is_linear_layout(struct view *view)
{
    return view->layout == VIEW_SCROLL || view->layout == VIEW_ACCORDION;
}

#define view_check_flag(v, x) ((v)->flags  &  (x))
#define view_clear_flag(v, x) ((v)->flags &= ~(x))
#define view_set_flag(v, x)   ((v)->flags |=  (x))

void insert_feedback_show(struct window_node *node);
void insert_feedback_destroy(struct window_node *node);
void insert_feedback_rekey(struct window_node *node);

enum stack_indicator_position
{
    STACK_INDICATOR_TOP,
    STACK_INDICATOR_MIDDLE,
    STACK_INDICATOR_BOTTOM
};

static const char *stack_indicator_position_str[] =
{
    "top",
    "middle",
    "bottom"
};

enum stack_indicator_style
{
    STACK_INDICATOR_STYLE_BAR,
    STACK_INDICATOR_STYLE_ICONS
};

static const char *stack_indicator_style_str[] =
{
    "bar",
    "icons"
};

void stack_indicator_update(struct view *view, struct window_node *node);
void view_update_stack_indicators(struct view *view);
void stack_indicator_destroy(struct window_node *node);

void window_node_flush(struct window_node *node);
void window_node_flush_direct(struct window_node *node);
void window_node_update(struct view *view, struct window_node *node);
bool window_node_contains_window(struct window_node *node, uint32_t window_id);
int window_node_index_of_window(struct window_node *node, uint32_t window_id);
void window_node_swap_window_list(struct window_node *a_node, struct window_node *b_node);
struct window_node *window_node_find_first_leaf(struct window_node *root);
struct window_node *window_node_find_last_leaf(struct window_node *root);
struct window_node *window_node_find_prev_leaf(struct window_node *node);
struct window_node *window_node_find_next_leaf(struct window_node *node);
void window_node_capture_windows(struct window_node *node, struct window_capture **window_list);
static inline bool window_node_is_ancestor_of(const struct window_node *ancestor, const struct window_node *node)
{
    for (; node; node = node->parent) {
        if (node == ancestor) return true;
    }
    return false;
}

struct window_node *view_find_window_node_in_direction(struct view *view, struct window_node *source, int direction);
struct window_node *view_find_window_node(struct view *view, uint32_t window_id);
float window_node_constrain_first_length(float available, float wanted, float min1, float max1, float min2, float max2);
CGSize window_learn_min_size(CGSize learned, float area_w, float area_h, CGSize actual);
void window_node_forget_learned_min_size(struct window_node *node, bool width, bool height);
float window_node_shown_ratio(struct view *view, struct window_node *node);
bool view_size_overflows(struct view *view);
bool window_settle_size(CGSize *requested, CGSize *settled, float area_w, float area_h, CGSize actual);
bool view_swap_node_window(struct view *view, uint32_t old_wid, uint32_t new_wid);
void view_stack_window_node(struct window_node *node, struct window *window);
struct window_node *view_add_window_node_with_insertion_point(struct view *view, struct window *window, uint32_t insertion_point);
struct window_node *view_add_window_node(struct view *view, struct window *window);
struct window_node *view_remove_window_node(struct view *view, struct window *window);
uint32_t *view_find_window_list(struct view *view, int *window_count);
bool view_is_master_layout(struct view *view);
struct window_node *view_master_stack_root(struct view *view);
void view_ensure_master_layout(struct view *view);
void view_reset_split_cache(struct view *view);
void view_set_split_algorithm_override(struct view *view, enum split_algorithm algorithm);
enum master_side view_effective_master_side(struct view *view);
void view_set_master_side_override(struct view *view, enum master_side master_side);
struct window_node *view_master_leaf_node(struct view *view);
bool view_master_is_structural_node(struct view *view, struct window_node *node);
struct window_node *view_find_master_stack_leaf(struct view *view);
void view_rotate_master_stack(struct view *view, int degrees);
void view_mirror_master_stack(struct view *view, enum window_node_split axis);
void view_refresh_master_layout_for_side_change(struct view *view, enum master_side old_side);
void view_balance_window_tree(struct view *view, uint32_t axis_flag);

void view_serialize(FILE *rsp, struct view *view, uint64_t flags);
bool view_is_invalid(struct view *view);
bool view_is_dirty(struct view *view);
void view_flush(struct view *view);
void view_flush_direct(struct view *view);
void view_update(struct view *view);
void view_scroll_by(struct view *view, int columns);
void view_scroll_track(struct view *view, float delta);
bool view_scroll_catch(struct view *view);
uint32_t view_scroll_settle(struct view *view, float velocity);
bool view_scroll_can_track(struct view *view);
int view_accordion_step(struct view *view, int count, uint32_t *window_id);
uint32_t view_accordion_expand(struct view *view, int index, float velocity);
bool view_scroll_resize_column(struct view *view, struct window_node *node, float delta, bool keep_right_edge);
void view_scroll_reset_columns(struct view *view);
void view_scroll_toggle_zoom_peek(struct window_node *node);
void view_scroll_follow_focus(struct view *view);
int view_scroll_columns_in_view(struct view *view, uint32_t *window_list, int max_count);
void view_scroll_toggle_zoom_fullscreen(struct view *view, struct window_node *node);
bool view_scroll_resize_row(struct window_node *node, float delta, bool from_above);
bool view_scroll_nodes_share_column(struct window_node *a, struct window_node *b);
void view_scroll_join_column(struct view *view, uint32_t window_id, uint32_t other_id, bool before);
void view_scroll_leave_column(struct view *view, uint32_t window_id, uint32_t other_id, bool before);
bool view_scroll_toggle_column(struct view *view, uint32_t window_id);
void view_scroll_swap_places(struct window_node *a_node, struct window_node *b_node);
uint32_t view_scroll_column_edge_window(struct view *view, uint32_t window_id, bool last);
bool view_scroll_swap_columns(struct view *view, uint32_t window_id, uint32_t other_id);
bool view_scroll_order_uncovered(struct view *view, struct window_node *node, uint32_t window_id);

static inline struct area window_node_window_area(struct window_node *node)
{
    return node->is_placed ? node->placed : node->area;
}

static inline struct window_node *window_node_shown_zoom(struct window_node *node)
{
    return node->is_placed && !node->is_zoomed ? NULL : node->zoom;
}

struct view *view_create(uint64_t sid);
void view_destroy(struct view *view);
void view_clear(struct view *view);

#endif
