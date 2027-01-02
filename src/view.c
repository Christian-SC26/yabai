extern int g_connection;
extern struct display_manager g_display_manager;
extern struct space_manager g_space_manager;
extern struct window_manager g_window_manager;
extern struct mouse_state g_mouse_state;
extern struct event_loop g_event_loop;
extern enum mission_control_mode g_mission_control_mode;

#define INSERT_FEEDBACK_WIDTH 2
#define INSERT_FEEDBACK_RADIUS 9
void insert_feedback_show(struct window_node *node)
{
    CFTypeRef frame_region;
    CGRect frame = {{node->area.x, node->area.y},{node->area.w, node->area.h}};
    CGSNewRegionWithRect(&frame, &frame_region);
    frame.origin.x = 0; frame.origin.y = 0;

    if (!node->feedback_window.id) {
        uint64_t tags = (1ULL << 1) | (1ULL << 9);
        CFTypeRef empty_region = CGRegionCreateEmptyRegion();
        SLSNewWindowWithOpaqueShapeAndContext(g_connection, 2, frame_region, empty_region, 13, &tags, 0, 0, 64, &node->feedback_window.id, NULL);
        CFRelease(empty_region);

        sls_window_disable_shadow(node->feedback_window.id);
        SLSSetWindowResolution(g_connection, node->feedback_window.id, 1.0f);
        SLSSetWindowOpacity(g_connection, node->feedback_window.id, 0);
        SLSSetWindowLevel(g_connection, node->feedback_window.id, window_level(node->window_order[0]));
        SLSSetWindowSubLevel(g_connection, node->feedback_window.id, window_sub_level(node->window_order[0]));
        node->feedback_window.context = SLWindowContextCreate(g_connection, node->feedback_window.id, 0);
        CGContextSetLineWidth(node->feedback_window.context, INSERT_FEEDBACK_WIDTH);
        CGContextSetRGBFillColor(node->feedback_window.context,
                                   g_window_manager.insert_feedback_color.r,
                                   g_window_manager.insert_feedback_color.g,
                                   g_window_manager.insert_feedback_color.b,
                                   g_window_manager.insert_feedback_color.a*0.25f);
        CGContextSetRGBStrokeColor(node->feedback_window.context,
                                   g_window_manager.insert_feedback_color.r,
                                   g_window_manager.insert_feedback_color.g,
                                   g_window_manager.insert_feedback_color.b,
                                   g_window_manager.insert_feedback_color.a);
        SLSDisableUpdate(g_connection);
        CGContextClearRect(node->feedback_window.context, frame);
        CGContextFlush(node->feedback_window.context);
        SLSReenableUpdate(g_connection);
        SLSOrderWindow(g_connection, node->feedback_window.id, 1, node->window_order[0]);
        node->feedback_window.wid = node->window_order[0];
        table_add(&g_window_manager.insert_feedback, &node->feedback_window.wid, node);
        if (!workspace_is_macos_sequoia() && !(workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
            update_window_notifications();
        }
    }

    CGFloat clip_x, clip_y, clip_w, clip_h;
    CGFloat midx = CGRectGetMidX(frame);
    CGFloat midy = CGRectGetMidY(frame);

    switch (node->insert_dir) {
    case DIR_NORTH: {
        clip_x = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_y = midy - 0.5f * INSERT_FEEDBACK_WIDTH;
        clip_w = INSERT_FEEDBACK_WIDTH;
        clip_h = INSERT_FEEDBACK_WIDTH;
    } break;
    case DIR_EAST: {
        clip_x = midx - 0.5f * INSERT_FEEDBACK_WIDTH;
        clip_y = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_w = INSERT_FEEDBACK_WIDTH;
        clip_h = INSERT_FEEDBACK_WIDTH;
    } break;
    case DIR_SOUTH: {
        clip_x = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_y = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_w = INSERT_FEEDBACK_WIDTH;
        clip_h = -midy + INSERT_FEEDBACK_WIDTH;
    } break;
    case DIR_WEST: {
        clip_x = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_y = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_w = -midx + INSERT_FEEDBACK_WIDTH;
        clip_h = INSERT_FEEDBACK_WIDTH;
    } break;
    case STACK: {
        clip_x = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_y = -0.5f * INSERT_FEEDBACK_WIDTH;
        clip_w = INSERT_FEEDBACK_WIDTH;
        clip_h = INSERT_FEEDBACK_WIDTH;
    } break;
    }

    CGRect rect = (CGRect) {{ 0.5f*INSERT_FEEDBACK_WIDTH, 0.5f*INSERT_FEEDBACK_WIDTH }, { frame.size.width - INSERT_FEEDBACK_WIDTH, frame.size.height - INSERT_FEEDBACK_WIDTH }};
    CGRect fill = CGRectInset(rect, 0.5f*INSERT_FEEDBACK_WIDTH, 0.5f*INSERT_FEEDBACK_WIDTH);
    CGRect clip = { { rect.origin.x + clip_x, rect.origin.y + clip_y }, { rect.size.width + clip_w, rect.size.height + clip_h } };
    CGPathRef path = CGPathCreateWithRoundedRect(rect, cgrect_clamp_x_radius(rect, INSERT_FEEDBACK_RADIUS), cgrect_clamp_y_radius(rect, INSERT_FEEDBACK_RADIUS), NULL);

    SLSDisableUpdate(g_connection);
    SLSSetWindowShape(g_connection, node->feedback_window.id, 0.0f, 0.0f, frame_region);
    CGContextClearRect(node->feedback_window.context, frame);
    CGContextClipToRect(node->feedback_window.context, clip);
    CGContextFillRect(node->feedback_window.context, fill);
    CGContextAddPath(node->feedback_window.context, path);
    CGContextStrokePath(node->feedback_window.context);
    CGContextResetClip(node->feedback_window.context);
    CGContextFlush(node->feedback_window.context);
    SLSReenableUpdate(g_connection);
    CGPathRelease(path);
    CFRelease(frame_region);
}

//
// NOTE: Call this before a node is freed. It also resets the node that a mouse drag shows
// feedback for, so that the drag does not keep a pointer to freed memory.
//

void insert_feedback_destroy(struct window_node *node)
{
    if (g_mouse_state.feedback_node == node) g_mouse_state.feedback_node = NULL;

    if (node->feedback_window.id) {
        table_remove(&g_window_manager.insert_feedback, &node->feedback_window.wid);

        if (!workspace_is_macos_sequoia() && !(workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
            update_window_notifications();
        }

        SLSOrderWindow(g_connection, node->feedback_window.id, 0, 0);
        CGContextRelease(node->feedback_window.context);
        SLSReleaseWindow(g_connection, node->feedback_window.id);
        memset(&node->feedback_window, 0, sizeof(struct feedback_window));
    }
}

//
// NOTE: insert_feedback maps the front window of a node to the node, so that the
// feedback can be ordered above that window when it moves. The entry is keyed by
// the window the feedback was registered for, kept in feedback_window.wid. Call
// this after the front window of a node with feedback changes, or after its
// feedback moves to another node.
//

void insert_feedback_rekey(struct window_node *node)
{
    if (!node->feedback_window.id) return;

    table_remove(&g_window_manager.insert_feedback, &node->feedback_window.wid);
    node->feedback_window.wid = node->window_order[0];
    table_remove(&g_window_manager.insert_feedback, &node->feedback_window.wid);
    table_add(&g_window_manager.insert_feedback, &node->feedback_window.wid, node);

    SLSSetWindowLevel(g_connection, node->feedback_window.id, window_level(node->window_order[0]));
    SLSSetWindowSubLevel(g_connection, node->feedback_window.id, window_sub_level(node->window_order[0]));
    SLSOrderWindow(g_connection, node->feedback_window.id, 1, node->window_order[0]);

    if (!workspace_is_macos_sequoia() && !(workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
        update_window_notifications();
    }
}

static inline struct area area_from_cgrect(CGRect rect)
{
    return (struct area) { rect.origin.x, rect.origin.y, rect.size.width, rect.size.height };
}

static inline CGPoint area_max_point(struct area area)
{
    return (CGPoint) { area.x + area.w - 1, area.y + area.h - 1 };
}

static inline enum window_node_child window_node_get_child(struct window_node *node)
{
    return node->child != CHILD_NONE ? node->child : g_space_manager.window_placement;
}

static inline enum split_algorithm view_effective_split_algorithm(struct view *view)
{
    return view_check_flag(view, VIEW_SPLIT_ALGO) ? view->split_algorithm : g_space_manager.split_algorithm;
}

bool view_is_master_layout(struct view *view)
{
    return view->layout == VIEW_BSP && view_effective_split_algorithm(view) == SPLIT_ALGO_MASTER;
}

static inline bool window_node_is_leaf(struct window_node *node);

static void view_clear_pending_insertion(struct view *view, struct window_node *node)
{
    if (!node) return;
    insert_feedback_destroy(node);
    node->insert_dir = 0;
    node->split = SPLIT_NONE;
    node->split_override = false;
    node->child = CHILD_NONE;
    if (view && view->insertion_point) {
        for (int i = 0; i < node->window_count; ++i) {
            if (node->window_list[i] == view->insertion_point) {
                view->insertion_point = 0;
                break;
            }
        }
    }
}

static int view_master_leaf_count(struct window_node *node)
{
    if (!node) return 0;
    if (window_node_is_leaf(node)) return 1;
    return view_master_leaf_count(node->left) + view_master_leaf_count(node->right);
}

enum master_side view_effective_master_side(struct view *view)
{
    return (view && view_check_flag(view, VIEW_MASTER_SIDE)) ? view->master_side : g_space_manager.master_side;
}

static bool view_master_center_active(struct view *view)
{
    if (!view_is_master_layout(view) || view_effective_master_side(view) != MASTER_SIDE_CENTER) return false;
    struct window_node *root = view->root;
    if (!root || window_node_is_leaf(root)) return false;
    return view_master_leaf_count(root) >= 3;
}

static enum master_side view_master_shape_side(struct view *view)
{
    enum master_side side = view_effective_master_side(view);
    if (side == MASTER_SIDE_CENTER) return view_master_center_active(view) ? MASTER_SIDE_CENTER : MASTER_SIDE_LEFT;
    return side;
}

bool view_master_is_structural_node(struct view *view, struct window_node *node)
{
    if (!view_is_master_layout(view) || !view->root || !node) return false;
    if (node == view->root) return true;
    if (view_master_center_active(view) && node == view->root->right) return true;
    return false;
}

struct window_node *view_master_leaf_node(struct view *view)
{
    if (!view_is_master_layout(view) || !view->root) return NULL;
    struct window_node *root = view->root;
    if (window_node_is_leaf(root)) return root;
    enum master_side side = view_master_shape_side(view);
    if (side == MASTER_SIDE_CENTER) {
        if (root->right && !window_node_is_leaf(root->right) && root->right->left &&
            window_node_is_leaf(root->right->left)) {
            return root->right->left;
        }
        return (root->left && window_node_is_leaf(root->left)) ? root->left : NULL;
    }
    if (side == MASTER_SIDE_RIGHT || side == MASTER_SIDE_BOTTOM) {
        return (root->right && window_node_is_leaf(root->right)) ? root->right : NULL;
    }
    return (root->left && window_node_is_leaf(root->left)) ? root->left : NULL;
}

static void view_ensure_master_layout_internal(struct view *view, uint32_t master_wid);
static struct window_node *view_master_leaf_for_old_side(struct view *view, enum master_side old_side);
static bool view_tree_contains_pointer(struct window_node *root, struct window_node *target);
static struct window_node *view_expand_center_master_layout(struct view *view, struct window *window);

static inline enum window_node_split window_node_get_split(struct view *view, struct window_node *node)
{
    if (view_is_master_layout(view)) {
        enum master_side side = view_effective_master_side(view);
        if (node == view->root) {
            return (side == MASTER_SIDE_TOP || side == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
        }
        if (view_master_center_active(view) && view->root && node == view->root->right) {
            return SPLIT_Y;
        }
    }
    if (node->split_override && node->split != SPLIT_NONE) return node->split;
    if (view_effective_split_algorithm(view) == SPLIT_ALGO_DWINDLE) {
        return node->area.w > node->area.h ? SPLIT_Y : SPLIT_X;
    }
    if (node->split != SPLIT_NONE) return node->split;

    switch (view_effective_split_algorithm(view)) {
    case SPLIT_ALGO_VERTICAL:
        return SPLIT_Y;
    case SPLIT_ALGO_HORIZONTAL:
        return SPLIT_X;
    case SPLIT_ALGO_SHORTEST_SIDE:
        return node->area.w > node->area.h ? SPLIT_X : SPLIT_Y;
    case SPLIT_ALGO_ALTERNATE:
        if (node->parent && node->parent->split != SPLIT_NONE) {
            return node->parent->split == SPLIT_Y ? SPLIT_X : SPLIT_Y;
        }
        return node->area.w > node->area.h ? SPLIT_Y : SPLIT_X;
    case SPLIT_ALGO_MASTER: {
        enum master_side side = view_effective_master_side(view);
        return (side == MASTER_SIDE_TOP || side == MASTER_SIDE_BOTTOM) ? SPLIT_Y : SPLIT_X;
    }
    case SPLIT_ALGO_DWINDLE:
    case SPLIT_ALGO_SPIRAL:
    case SPLIT_ALGO_GOLDEN:
    case SPLIT_ALGO_LONGEST_SIDE:
    default:
        return node->area.w > node->area.h ? SPLIT_Y : SPLIT_X;
    }
}

static inline float window_node_get_ratio(struct view *view, struct window_node *node)
{
    if (in_range_ii(node->ratio, 0.1f, 0.9f)) return node->ratio;

    if (view_is_master_layout(view)) {
        enum master_side side = view_effective_master_side(view);
        if (view_master_center_active(view)) {
            float m = g_space_manager.split_ratio;
            if (node == view->root) return (1.0f - m) * 0.5f;
            if (view->root && node == view->root->right) return m / (m + (1.0f - m) * 0.5f);
        } else if (node == view->root && (side == MASTER_SIDE_RIGHT || side == MASTER_SIDE_BOTTOM)) {
            return 1.0f - g_space_manager.split_ratio;
        }
        return g_space_manager.split_ratio;
    }
    if (view_effective_split_algorithm(view) == SPLIT_ALGO_GOLDEN) return 0.618f;
    return g_space_manager.split_ratio;
}

static inline int window_node_get_gap(struct view *view)
{
    return view_check_flag(view, VIEW_ENABLE_GAP) ? view->window_gap : 0;
}

static void area_make_pair(enum window_node_split split, int gap, float ratio, struct area *parent_area, struct area *left_area, struct area *right_area)
{
    if (split == SPLIT_Y) {
        *left_area  = *parent_area;
        *right_area = *parent_area;

        float left_width  = (parent_area->w - gap) * ratio;
        float right_width = (parent_area->w - gap) * (1 - ratio);

        left_area->w   = (int)left_width;
        right_area->w  = (int)right_width;
        right_area->x += (int)(left_width + 0.5f) + gap;
    } else {
        *left_area  = *parent_area;
        *right_area = *parent_area;

        float left_width  = (parent_area->h - gap) * ratio;
        float right_width = (parent_area->h - gap) * (1 - ratio);

        left_area->h   = (int)left_width;
        right_area->h  = (int)right_width;
        right_area->y += (int)(left_width + 0.5f) + gap;
    }
}

//
// NOTE: window_size_constraints. A subtree can not be made smaller than the sum of the min sizes along its
// split, nor use more than the sum of the max sizes; across the split it needs the largest min, and can use
// up to the largest max, as the child that can not grow simply does not fill its area. The limits come from
// the WindowServer (window_size_constraints), and a stack needs what every one of its windows needs.
//
static inline bool window_node_is_leaf(struct window_node *node);

struct size_limits
{
    float min_w;
    float min_h;
    float max_w;
    float max_h;
};

static inline float size_limit_max(CGFloat value)
{
    return window_size_is_unlimited(value) ? INFINITY : value;
}

static struct size_limits window_node_size_limits_in_area(struct view *view, struct window_node *node, struct area area)
{
    struct size_limits result = { 0.0f, 0.0f, INFINITY, INFINITY };

    if (window_node_is_leaf(node)) {
        for (int i = 0; i < node->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);

            //
            // NOTE: a window that can not be resized keeps the size it has, but the WindowServer reports no
            // limits for it (0x0 for both), so its own size is both its min and its max. A size it changes to on
            // its own (System Settings switching panes) arrives as a resize event and lays the tree out again.
            //
            if (window && !window_can_resize(window) && !CGRectIsEmpty(window->frame)) {
                result.min_w = max(result.min_w, window->frame.size.width);
                result.min_h = max(result.min_h, window->frame.size.height);
                result.max_w = min(result.max_w, window->frame.size.width);
                result.max_h = min(result.max_h, window->frame.size.height);
                continue;
            }

            CGSize min_size, max_size;
            if (!window_size_constraints(node->window_list[i], &min_size, &max_size)) continue;

            result.min_w = max(result.min_w, min_size.width);
            result.min_h = max(result.min_h, min_size.height);

            if (g_space_manager.window_size_learning && window) {
                result.min_w = max(result.min_w, window->learned_min_size.width);
                result.min_h = max(result.min_h, window->learned_min_size.height);
            }
            result.max_w = min(result.max_w, size_limit_max(max_size.width));
            result.max_h = min(result.max_h, size_limit_max(max_size.height));
        }

        // NOTE: an application can report a max below its min; the min is what it enforces.
        result.max_w = max(result.max_w, result.min_w);
        result.max_h = max(result.max_h, result.min_h);
        return result;
    }

    enum window_node_split split = window_node_get_split(view, node);
    if (view_effective_split_algorithm(view) == SPLIT_ALGO_DWINDLE &&
        !(node->split_override && node->split != SPLIT_NONE)) {
        split = area.w > area.h ? SPLIT_Y : SPLIT_X;
    }
    int gap = window_node_get_gap(view);
    struct area left_area, right_area;
    area_make_pair(split, gap, window_node_get_ratio(view, node), &area, &left_area, &right_area);
    struct size_limits l = window_node_size_limits_in_area(view, node->left, left_area);
    struct size_limits r = window_node_size_limits_in_area(view, node->right, right_area);

    if (split == SPLIT_Y) {
        result.min_w = l.min_w + r.min_w + gap;
        result.max_w = l.max_w + r.max_w + gap;
        result.min_h = max(l.min_h, r.min_h);
        result.max_h = max(l.max_h, r.max_h);
    } else {
        result.min_h = l.min_h + r.min_h + gap;
        result.max_h = l.max_h + r.max_h + gap;
        result.min_w = max(l.min_w, r.min_w);
        result.max_w = max(l.max_w, r.max_w);
    }

    return result;
}

static struct size_limits window_node_size_limits(struct view *view, struct window_node *node)
{
    return window_node_size_limits_in_area(view, node, node->area);
}

//
// NOTE: returns the length of the first child along the split, moved as little as needed from what the ratio
// asks for, so that both children get at least their min and, when the other child can take the rest, no more
// than their max. When the mins do not fit together, both children fall short in proportion to their mins.
//
float window_node_constrain_first_length(float available, float wanted, float min1, float max1, float min2, float max2)
{
    if (min1 + min2 > available) {
        return min1 + min2 > 0.0f ? available * min1 / (min1 + min2) : wanted;
    }

    float lo = max(min1, available - max2);
    float hi = min(max1, available - min2);

    if (lo <= hi) {
        return wanted < lo ? lo : wanted > hi ? hi : wanted;
    }

    //
    // NOTE: both children have a max and together they can not fill the area. Respect the max of the first,
    // the second keeps the rest of the area and its window stays at its own max inside it.
    //
    return wanted < min1 ? min1 : wanted > max1 ? max1 : wanted;
}

//
// NOTE: window_size_learning. Some applications enforce a min size that they never report (Mail lays out its
// sidebar with Auto Layout and reports 0x0), so the only sign of it is a window that stays larger than the area
// it was given. That size is learned as its min. A small overshoot is the window rounding to its own steps (the
// character grid of a terminal), not a min size, so it is ignored. A window that later fits in less than it
// learned has lost that need, and forgets it.
//
#define WINDOW_SIZE_LEARNING_TOLERANCE 24.0f

static float learn_min_length(float learned, float area, float actual)
{
    if (actual > area + WINDOW_SIZE_LEARNING_TOLERANCE) return actual;

    //
    // NOTE: a window that already has a min size can grow past it in small steps, as Mail does while it
    // shows its sidebar; the tolerance would ignore the last of them and leave the window overlapping.
    //
    if (learned > 0.0f && actual > learned + 0.5f && actual > area + 0.5f) return actual;
    if (learned > 0.0f && actual < learned - 0.5f)                         return 0.0f;
    return learned;
}

CGSize window_learn_min_size(CGSize learned, float area_w, float area_h, CGSize actual)
{
    return (CGSize) {
        learn_min_length(learned.width,  area_w, actual.width),
        learn_min_length(learned.height, area_h, actual.height)
    };
}

//
// NOTE: window_size_learning. A min size is only learned from a window that stays larger than its tile, and the
// layout never gives that window less again, so it could never show that it fits in less. A resize asked for by
// the user is that test: forget the learned min of the windows under the split being moved, along its axis. A
// window that still refuses the smaller tile has it learned again from the frame it keeps.
//
void window_node_forget_learned_min_size(struct window_node *node, bool width, bool height)
{
    if (!node) return;

    if (window_node_is_leaf(node)) {
        for (int i = 0; i < node->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
            if (!window) continue;

            if (width)  window->learned_min_size.width  = 0.0f;
            if (height) window->learned_min_size.height = 0.0f;
        }
        return;
    }

    window_node_forget_learned_min_size(node->left,  width, height);
    window_node_forget_learned_min_size(node->right, width, height);
}

//
// NOTE: the ratio of a node is what the user asked for, but while a window holds the split at its min, max or
// step size, the split is shown somewhere else. A resize must start from where the split is shown: started from
// the ratio, any resize that stays on the far side of that limit does not move the split at all.
//
float window_node_shown_ratio(struct view *view, struct window_node *node)
{
    float ratio = window_node_get_ratio(view, node);
    if (!g_space_manager.window_size_constraints && !g_space_manager.window_size_steps) return ratio;
    if (window_node_is_leaf(node)) return ratio;

    bool vertical   = window_node_get_split(view, node) == SPLIT_Y;
    float available = (vertical ? node->area.w : node->area.h) - window_node_get_gap(view);
    if (available <= 0.0f) return ratio;

    // NOTE: an unconstrained split only differs from its ratio by rounding; keep the ratio exactly.
    float first = vertical ? node->left->area.w : node->left->area.h;
    if (fabsf(first - available * ratio) < 1.0f) return ratio;

    return first / available;
}

//
// NOTE: the tree fits when its root needs no more than the area of the space: every split can then give both
// of its children their min size, as the limits of a subtree already add up those of its windows.
//
bool view_size_overflows(struct view *view)
{
    if (!view || view->layout != VIEW_BSP || !view->root) return false;
    if (window_node_is_leaf(view->root) && view->root->window_count == 0) return false;

    struct size_limits limits = window_node_size_limits(view, view->root);
    return limits.min_w > view->root->area.w + 0.5f || limits.min_h > view->root->area.h + 0.5f;
}

//
// NOTE: window_size_steps. Terminals resize in steps of their character grid and round any size they are given
// to the nearest step, a few points off their tile. The size a window settled at for the size it was asked to
// take is remembered, and the next time the layout would ask the same of it, it is given the size it settles
// at right away and its neighbour takes up the difference, so no gap is left and no window overlaps another.
// The step itself is never needed, so this follows font and tab bar changes. A window that later takes the
// size it is given has no step for it, and forgets the pair.
//
static void settle_length(float *requested, float *actual_out, float area, float actual)
{
    float diff = actual - area;

    if (fabsf(diff) <= 0.5f) {
        bool asked_before  = fabsf(area - *requested) <= 1.0f;
        bool given_settled = fabsf(area - *actual_out) <= 1.0f;
        if (*requested > 0.0f && !asked_before && !given_settled) *requested = *actual_out = 0.0f;
        return;
    }

    if (fabsf(diff) <= WINDOW_SIZE_LEARNING_TOLERANCE) {
        *requested  = area;
        *actual_out = actual;
        return;
    }

    *requested = *actual_out = 0.0f;
}

bool window_settle_size(CGSize *requested, CGSize *settled, float area_w, float area_h, CGSize actual)
{
    CGSize old_requested = *requested, old_settled = *settled;

    float rw = requested->width,  aw = settled->width;
    float rh = requested->height, ah = settled->height;
    settle_length(&rw, &aw, area_w, actual.width);
    settle_length(&rh, &ah, area_h, actual.height);

    *requested = (CGSize) { rw, rh };
    *settled   = (CGSize) { aw, ah };
    return !CGSizeEqualToSize(old_requested, *requested) || !CGSizeEqualToSize(old_settled, *settled);
}

static float window_node_settled_length(struct view *view, struct window_node *node, bool vertical, float length)
{
    if (!g_space_manager.window_size_steps) return 0.0f;

    //
    // NOTE: the children of a node split across this axis share its length, as two terminals side by side share
    // their height: the branch settles where the tallest of them does, and a window without steps takes that too.
    //
    if (!window_node_is_leaf(node)) {
        enum window_node_split split = window_node_get_split(view, node);
        bool shared = vertical ? split == SPLIT_X : split == SPLIT_Y;
        if (!shared) return 0.0f;

        float a = window_node_settled_length(view, node->left,  vertical, length);
        float b = window_node_settled_length(view, node->right, vertical, length);
        return max(a, b);
    }

    if (node->window_count != 1) return 0.0f;

    struct window *window = window_manager_find_window(&g_window_manager, node->window_list[0]);
    if (!window) return 0.0f;

    float requested = vertical ? window->step_requested_size.width : window->step_requested_size.height;
    float settled   = vertical ? window->step_actual_size.width    : window->step_actual_size.height;
    if (requested <= 0.0f || fabsf(requested - (int) length) > 1.0f) return 0.0f;

    return settled;
}

static bool area_make_constrained_pair(struct view *view, struct window_node *node, enum window_node_split split, int gap, float ratio)
{
    struct size_limits l = { 0.0f, 0.0f, INFINITY, INFINITY };
    struct size_limits r = { 0.0f, 0.0f, INFINITY, INFINITY };

    struct area left_area, right_area;
    area_make_pair(split, gap, ratio, &node->area, &left_area, &right_area);
    if (g_space_manager.window_size_constraints) {
        l = window_node_size_limits_in_area(view, node->left, left_area);
        r = window_node_size_limits_in_area(view, node->right, right_area);
    }

    bool vertical  = split == SPLIT_Y;
    float extent   = vertical ? node->area.w : node->area.h;
    float available = extent - gap;
    if (available <= 0.0f) return false;

    float wanted = available * ratio;
    float length = vertical
                 ? window_node_constrain_first_length(available, wanted, l.min_w, l.max_w, r.min_w, r.max_w)
                 : window_node_constrain_first_length(available, wanted, l.min_h, l.max_h, r.min_h, r.max_h);

    //
    // NOTE: only one child of the pair may be held to the size it settles at; with both, each would move the
    // split for the other on every pass. Its neighbour must still get its own min size.
    //
    float settled_first  = window_node_settled_length(view, node->left,  vertical, length);
    float settled_second = window_node_settled_length(view, node->right, vertical, available - length);
    float min_first      = vertical ? l.min_w : l.min_h;
    float min_second     = vertical ? r.min_w : r.min_h;

    if (settled_first > 0.0f && settled_second <= 0.0f && available - settled_first >= min_second) {
        length = settled_first;
    } else if (settled_second > 0.0f && settled_first <= 0.0f && available - settled_second >= min_first) {
        length = available - settled_second;
    }

    // NOTE: keep the layout of unconstrained windows exactly as it was, rounding included.
    if (fabsf(length - wanted) < 0.5f) return false;

    int first  = (int) roundf(length);
    int second = (int) available - first;

    node->left->area  = node->area;
    node->right->area = node->area;

    if (vertical) {
        node->left->area.w   = first;
        node->right->area.w  = second;
        node->right->area.x += first + gap;
    } else {
        node->left->area.h   = first;
        node->right->area.h  = second;
        node->right->area.y += first + gap;
    }

    return true;
}

static void area_make_pair_for_node(struct view *view, struct window_node *node)
{
    enum window_node_split split = window_node_get_split(view, node);
    float ratio = window_node_get_ratio(view, node);
    int gap     = window_node_get_gap(view);

    //
    // NOTE: the ratio of the node is kept as it is, so the layout goes back to it once the window that
    // needed more (or less) room is gone, and a resize starts from what the user asked for.
    //
    bool constrained = g_space_manager.window_size_constraints || g_space_manager.window_size_steps;
    if (!constrained || !area_make_constrained_pair(view, node, split, gap, ratio)) {
        area_make_pair(split, gap, ratio, &node->area, &node->left->area, &node->right->area);
    }

    node->split = split;
    node->ratio = ratio;
}

static inline bool window_node_is_occupied(struct window_node *node)
{
    return node->window_count != 0;
}

static inline bool window_node_is_intermediate(struct window_node *node)
{
    return node->parent != NULL;
}

static inline bool window_node_is_leaf(struct window_node *node)
{
    return node && node->left == NULL && node->right == NULL;
}

static inline bool window_node_is_left_child(struct window_node *node)
{
    return node->parent && node->parent->left == node;
}

static inline bool window_node_is_right_child(struct window_node *node)
{
    return node->parent && node->parent->right == node;
}

//
// NOTE: A stack indicator is a thin vertical bar drawn in the left or right padding
// next to a node that holds more than one window: one short segment per window, in
// stack order, white for the focused window and grey for the others. It sits at the
// top, middle or bottom of the node (stack_indicator_position). It follows the
// stack's side: left padding when the node touches the left edge, right padding when
// it touches the right edge (preferring left when it touches both), provided that
// side's padding has room for it. It sits just above ordinary windows, so their
// shadows do not darken it; only a window placed over the padding goes under it.
//

#define STACK_INDICATOR_WIDTH 6.0f
#define STACK_INDICATOR_INACTIVE_WIDTH 4.0f
#define STACK_INDICATOR_SEGMENT 24.0f
#define STACK_INDICATOR_GAP 4.0f
#define STACK_INDICATOR_MIN_PADDING 8

#define STACK_INDICATOR_ICON_MIN_PADDING 16
#define STACK_INDICATOR_ICON_MAX_SIZE 28.0f
#define STACK_INDICATOR_ICON_MARGIN 2.0f
#define STACK_INDICATOR_ICON_GAP 4.0f

static bool window_node_touches_left(struct window_node *node)
{
    for (struct window_node *p = node; p->parent; p = p->parent) {
        if (p->parent->split == SPLIT_Y && p == p->parent->right) return false;
    }
    return true;
}

static bool window_node_touches_right(struct window_node *node)
{
    for (struct window_node *p = node; p->parent; p = p->parent) {
        if (p->parent->split == SPLIT_Y && p == p->parent->left) return false;
    }
    return true;
}

static struct window_node *window_node_find_root(struct window_node *node)
{
    while (node->parent) node = node->parent;
    return node;
}

static struct view *window_node_find_view(struct window_node *node)
{
    if (!window_node_is_leaf(node)) node = window_node_find_first_leaf(node);
    if (!node) return NULL;

    for (int i = 0; i < node->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
        if (!window) continue;

        struct view *view = window_manager_find_managed_window(&g_window_manager, window);
        if (view) return view;
    }

    return NULL;
}

//
// NOTE: Another window zoomed to a parent (or the root) of this node covers it.
// A zoom that is not shown, such as a scroll column that fills the layout instead
// of covering its neighbours, does not.
//

static bool window_node_is_occluded_by_other_zoom(struct view *view, struct window_node *node, struct window_node *ignored)
{
    for (struct window_node *leaf = window_node_find_first_leaf(view->root); leaf; leaf = window_node_find_next_leaf(leaf)) {
        struct window_node *zoom = window_node_shown_zoom(leaf);
        if (leaf == node || leaf == ignored || !zoom) continue;

        for (struct window_node *parent = node->parent; parent; parent = parent->parent) {
            if (zoom == parent) return true;
        }
    }

    return false;
}

static bool window_node_is_occluded_by_zoom(struct view *view, struct window_node *node)
{
    return window_node_is_occluded_by_other_zoom(view, node, NULL);
}

static bool stack_indicator_frame(struct view *view, struct window_node *node, CGRect *frame)
{
    if (!g_window_manager.stack_indicator) return false;
    if (g_mission_control_mode != MISSION_CONTROL_MODE_INACTIVE) return false;
    if (!view || view->layout == VIEW_FLOAT) return false;
    if (!view_check_flag(view, VIEW_ENABLE_PADDING)) return false;
    if (node->window_count < 2) return false;

    struct window_node *zoom = window_node_shown_zoom(node);
    struct window_node *target = zoom ? zoom : node;
    struct area area = target->area;
    if (area.h <= 0) return false;
    if (window_node_is_occluded_by_zoom(view, node)) return false;

    bool icons = g_window_manager.stack_indicator_style == STACK_INDICATOR_STYLE_ICONS;
    int min_padding = icons ? STACK_INDICATOR_ICON_MIN_PADDING : STACK_INDICATOR_MIN_PADDING;

    bool on_left  = window_node_touches_left(target)  && view->left_padding  >= min_padding;
    bool on_right = window_node_touches_right(target) && view->right_padding >= min_padding;
    if (!on_left && !on_right) return false;

    int padding = on_left ? view->left_padding : view->right_padding;
    float w = icons
            ? floorf(fminf((float) padding - STACK_INDICATOR_ICON_MARGIN, STACK_INDICATOR_ICON_MAX_SIZE))
            : STACK_INDICATOR_WIDTH;
    float item_h = icons ? w : STACK_INDICATOR_SEGMENT;
    float gap = icons ? STACK_INDICATOR_ICON_GAP : STACK_INDICATOR_GAP;

    float h = node->window_count * item_h + (node->window_count - 1) * gap;
    if (h > area.h) h = area.h;

    float y = area.y;
    switch (g_window_manager.stack_indicator_position) {
    case STACK_INDICATOR_TOP:    y = area.y;                       break;
    case STACK_INDICATOR_MIDDLE: y = area.y + 0.5f * (area.h - h); break;
    case STACK_INDICATOR_BOTTOM: y = area.y + area.h - h;          break;
    }

    //
    // NOTE: Keep the window on whole points. At a fractional origin (an odd gap
    // left over in the middle position, say) a stray line shows along its edge.
    //

    float x = on_left
            ? view->root->area.x - 0.5f * view->left_padding - 0.5f * w
            : view->root->area.x + view->root->area.w + 0.5f * view->right_padding - 0.5f * w;
    *frame = (CGRect) {{ roundf(x), roundf(y) }, { w, floorf(h) }};
    return true;
}

void stack_indicator_destroy(struct window_node *node)
{
    if (!node->stack_indicator.id) return;

    SLSOrderWindow(g_connection, node->stack_indicator.id, 0, 0);
    CGContextRelease(node->stack_indicator.context);
    SLSReleaseWindow(g_connection, node->stack_indicator.id);
    memset(&node->stack_indicator, 0, sizeof(struct feedback_window));
}

static void stack_indicator_fill_rounded(CGContextRef context, CGRect rect, CGFloat radius, CGFloat r, CGFloat g, CGFloat b, CGFloat a)
{
    CGPathRef path = CGPathCreateWithRoundedRect(rect, cgrect_clamp_x_radius(rect, radius), cgrect_clamp_y_radius(rect, radius), NULL);
    CGContextSetRGBFillColor(context, r, g, b, a);
    CGContextAddPath(context, path);
    CGContextFillPath(context);
    CGPathRelease(path);
}

static void stack_indicator_draw_bar(CGContextRef context, struct window_node *node, CGRect bounds, uint32_t focused)
{
    int count = node->window_count;
    CGFloat segment = (bounds.size.height - STACK_INDICATOR_GAP * (count - 1)) / count;

    for (int i = 0; i < count; ++i) {
        //
        // NOTE: The context has its origin at the bottom-left, so the first window
        // in the stack is drawn at the top.
        //

        //
        // NOTE: The focused window gets a wider, opaque white segment with a faint
        // dark edge, so it stands out on light wallpapers too. The others are
        // narrower, dimmer grey.
        //

        bool is_focused = node->window_list[i] == focused;
        CGFloat width = is_focused ? STACK_INDICATOR_WIDTH : STACK_INDICATOR_INACTIVE_WIDTH;
        CGRect rect = {{ 0.5f * (STACK_INDICATOR_WIDTH - width), bounds.size.height - (i + 1) * segment - i * STACK_INDICATOR_GAP }, { width, segment }};

        if (is_focused) {
            stack_indicator_fill_rounded(context, rect, 0.5f * rect.size.width, 0.0f, 0.0f, 0.0f, 0.35f);
            CGRect inner = CGRectInset(rect, 1.0f, 1.0f);
            stack_indicator_fill_rounded(context, inner, 0.5f * inner.size.width, 1.0f, 1.0f, 1.0f, 1.0f);
        } else {
            stack_indicator_fill_rounded(context, rect, 0.5f * rect.size.width, 0.45f, 0.45f, 0.45f, 0.65f);
        }
    }
}

static void stack_indicator_draw_icons(CGContextRef context, struct window_node *node, CGRect bounds, uint32_t focused)
{
    int count = node->window_count;
    CGFloat slot = (bounds.size.height - STACK_INDICATOR_ICON_GAP * (count - 1)) / count;
    CGFloat size = fminf(bounds.size.width, slot);
    if (size <= 0.0f) return;

    for (int i = 0; i < count; ++i) {
        bool is_focused = node->window_list[i] == focused;
        CGFloat slot_y = bounds.size.height - (i + 1) * slot - i * STACK_INDICATOR_ICON_GAP;
        CGRect box = {{ 0.5f * (bounds.size.width - size), slot_y + 0.5f * (slot - size) }, { size, size }};

        if (is_focused) {
            CGFloat radius = 0.25f * size;
            stack_indicator_fill_rounded(context, box, radius, 0.0f, 0.0f, 0.0f, 0.30f);
            CGRect inner = CGRectInset(box, 1.0f, 1.0f);
            if (inner.size.width > 0.0f && inner.size.height > 0.0f) {
                stack_indicator_fill_rounded(context, inner, 0.25f * inner.size.width, 1.0f, 1.0f, 1.0f, 0.28f);
            }
        }

        CGFloat inset = is_focused ? fmaxf(1.5f, floorf(size * 0.10f)) : fmaxf(2.5f, floorf(size * 0.14f));
        CGRect icon_rect = CGRectInset(box, inset, inset);
        if (icon_rect.size.width < 4.0f || icon_rect.size.height < 4.0f) icon_rect = box;

        struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
        CGImageRef icon = window ? application_icon(window->application) : NULL;

        if (icon) {
            CGContextSaveGState(context);
            CGContextSetAlpha(context, is_focused ? 1.0f : 0.50f);
            CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
            CGContextDrawImage(context, icon_rect, icon);
            CGContextRestoreGState(context);
        } else if (is_focused) {
            stack_indicator_fill_rounded(context, icon_rect, 0.25f * icon_rect.size.width, 1.0f, 1.0f, 1.0f, 1.0f);
        } else {
            stack_indicator_fill_rounded(context, icon_rect, 0.25f * icon_rect.size.width, 0.45f, 0.45f, 0.45f, 0.65f);
        }
    }
}

void stack_indicator_update(struct view *view, struct window_node *node)
{
    if (!view) view = window_node_find_view(node);

    CGRect frame;
    if (!stack_indicator_frame(view, node, &frame)) {
        stack_indicator_destroy(node);
        return;
    }

    CFTypeRef frame_region;
    CGSNewRegionWithRect(&frame, &frame_region);

    if (!node->stack_indicator.id) {
        //
        // NOTE: A new window lands on the active space, so only create it while the
        // space of this view is the one showing.
        //

        if (!space_is_visible(view->sid)) {
            CFRelease(frame_region);
            return;
        }

        uint64_t tags = (1ULL << 1) | (1ULL << 9);
        CFTypeRef empty_region = CGRegionCreateEmptyRegion();
        SLSNewWindowWithOpaqueShapeAndContext(g_connection, 2, frame_region, empty_region, 13, &tags, 0, 0, 64, &node->stack_indicator.id, NULL);
        CFRelease(empty_region);

        sls_window_disable_shadow(node->stack_indicator.id);
        SLSSetWindowResolution(g_connection, node->stack_indicator.id, 2.0f);
        SLSSetWindowOpacity(g_connection, node->stack_indicator.id, 0);
        SLSSetWindowLevel(g_connection, node->stack_indicator.id, CGWindowLevelForKey(kCGNormalWindowLevelKey) + 1);
        node->stack_indicator.context = SLWindowContextCreate(g_connection, node->stack_indicator.id, 0);

        //
        // NOTE: During a space switch the new window can still land on the space we
        // are leaving, so put it on the space of the view explicitly.
        //

        CFArrayRef window_list_ref = cfarray_of_cfnumbers(&node->stack_indicator.id, sizeof(uint32_t), 1, kCFNumberSInt32Type);
        SLSMoveWindowsToManagedSpace(g_connection, window_list_ref, view->sid);
        CFRelease(window_list_ref);

        SLSOrderWindow(g_connection, node->stack_indicator.id, 1, 0);
    }

    //
    // NOTE: Only the focused window is highlighted. A stack without focus is all dimmed.
    //

    uint32_t focused = 0;
    if (window_node_contains_window(node, g_window_manager.focused_window_id)) {
        focused = g_window_manager.focused_window_id;
    }

    CGRect bounds = {{ 0, 0 }, frame.size};

    SLSDisableUpdate(g_connection);
    SLSSetWindowShape(g_connection, node->stack_indicator.id, 0.0f, 0.0f, frame_region);
    CGContextClearRect(node->stack_indicator.context, bounds);

    if (g_window_manager.stack_indicator_style == STACK_INDICATOR_STYLE_ICONS) {
        stack_indicator_draw_icons(node->stack_indicator.context, node, bounds, focused);
    } else {
        stack_indicator_draw_bar(node->stack_indicator.context, node, bounds, focused);
    }

    CGContextFlush(node->stack_indicator.context);
    SLSReenableUpdate(g_connection);
    CFRelease(frame_region);
}

static void window_node_update_stack_indicators(struct view *view, struct window_node *node)
{
    if (window_node_is_leaf(node)) {
        stack_indicator_update(view, node);
    } else {
        stack_indicator_destroy(node);
        window_node_update_stack_indicators(view, node->left);
        window_node_update_stack_indicators(view, node->right);
    }
}

void view_update_stack_indicators(struct view *view)
{
    if (view && view->root) window_node_update_stack_indicators(view, view->root);
}

static void window_node_equalize(struct window_node *node, uint32_t axis_flag)
{
    if (node->left)  window_node_equalize(node->left, axis_flag);
    if (node->right) window_node_equalize(node->right, axis_flag);

    if (window_node_is_leaf(node) ||
        ((axis_flag & SPLIT_Y) && node->split == SPLIT_Y) ||
        ((axis_flag & SPLIT_X) && node->split == SPLIT_X)) {
        node->ratio = 0.0f;
    }
}

static void window_node_reset_split_cache(struct window_node *node)
{
    if (!node) return;
    node->ratio = 0.0f;
    if (window_node_is_leaf(node)) {
        if (!node->insert_dir) {
            node->split = SPLIT_NONE;
            node->split_override = false;
            node->child = CHILD_NONE;
        } else {
            node->split_override = node->split != SPLIT_NONE;
        }
        return;
    }
    node->split = SPLIT_NONE;
    node->split_override = false;
    node->child = CHILD_NONE;
    window_node_reset_split_cache(node->left);
    window_node_reset_split_cache(node->right);
}

void view_reset_split_cache(struct view *view)
{
    if (view->layout == VIEW_BSP) window_node_reset_split_cache(view->root);
}

static inline struct balance_node balance_node_add(struct balance_node a, struct balance_node b)
{
    return (struct balance_node) { a.y_count + b.y_count, a.x_count + b.x_count, };
}

static struct balance_node window_node_balance_internal(struct window_node *node, uint32_t axis_flag, struct window_node *locked)
{
    if (window_node_is_leaf(node)) {
        return (struct balance_node) {
            node->parent ? node->parent->split == SPLIT_Y : 0,
            node->parent ? node->parent->split == SPLIT_X : 0
        };
    }

    struct balance_node left_leafs  = window_node_balance_internal(node->left, axis_flag, locked);
    struct balance_node right_leafs = window_node_balance_internal(node->right, axis_flag, locked);
    struct balance_node total_leafs = balance_node_add(left_leafs, right_leafs);

    if (axis_flag & SPLIT_Y) {
        if (node->split == SPLIT_Y && node != locked) {
            node->ratio = (float) left_leafs.y_count / total_leafs.y_count;
            --total_leafs.y_count;
        }
    }

    if (axis_flag & SPLIT_X) {
        if (node->split == SPLIT_X && node != locked) {
            node->ratio = (float) left_leafs.x_count / total_leafs.x_count;
            --total_leafs.x_count;
        }
    }

    if (node->parent) {
        total_leafs.y_count += node->parent->split == SPLIT_Y;
        total_leafs.x_count += node->parent->split == SPLIT_X;
    }

    return total_leafs;
}

void view_balance_window_tree(struct view *view, uint32_t axis_flag)
{
    struct window_node *locked = view_is_master_layout(view) ? view->root : NULL;
    struct window_node *center_inner = (view_is_master_layout(view) && view_master_center_active(view)) ? view->root->right : NULL;
    float saved_inner_ratio = center_inner ? center_inner->ratio : 0.0f;
    window_node_balance_internal(view->root, axis_flag, locked);
    if (center_inner) center_inner->ratio = saved_inner_ratio;
}

void view_set_split_algorithm_override(struct view *view, enum split_algorithm algorithm)
{
    bool changed = view_effective_split_algorithm(view) != algorithm;
    view_set_flag(view, VIEW_SPLIT_ALGO);
    view->split_algorithm = algorithm;
    if (changed) {
        view->master_layout_valid = false;
        view_reset_split_cache(view);
    }
    view_ensure_master_layout(view);
    view_update(view);
    if (changed && view->auto_balance != SPLIT_NONE) {
        view_balance_window_tree(view, view->auto_balance);
        view_update(view);
    }
    view_flush(view);
}

static void window_node_split(struct view *view, struct window_node *node, struct window *window)
{
    struct window_node *left = malloc(sizeof(struct window_node));
    memset(left, 0, sizeof(struct window_node));

    struct window_node *right = malloc(sizeof(struct window_node));
    memset(right, 0, sizeof(struct window_node));

    // NOTE: The parent of the node can be the root. Then a fullscreen zoom and a parent zoom are the same, so keep the size.
    struct window_node *zoom = !g_space_manager.window_zoom_persist
                             ? NULL
                             : !node->zoom
                             ? NULL
                             : node->zoom == view->root
                             ? view->root
                             : node;

    bool place_new_right = window_node_get_child(node) == CHILD_SECOND;
    if (view_is_master_layout(view) && node == view->root) {
        enum master_side side = view_master_shape_side(view);
        place_new_right = (side != MASTER_SIDE_RIGHT && side != MASTER_SIDE_BOTTOM);
    }

    if (place_new_right) {
        memcpy(left->window_list, node->window_list, sizeof(uint32_t) * node->window_count);
        memcpy(left->window_order, node->window_order, sizeof(uint32_t) * node->window_count);
        left->window_count = node->window_count;
        left->zoom = zoom;

        right->window_list[0] = window->id;
        right->window_order[0] = window->id;
        right->window_count = 1;
    } else {
        memcpy(right->window_list, node->window_list, sizeof(uint32_t) * node->window_count);
        memcpy(right->window_order, node->window_order, sizeof(uint32_t) * node->window_count);
        right->window_count = node->window_count;
        right->zoom = zoom;

        left->window_list[0] = window->id;
        left->window_order[0] = window->id;
        left->window_count = 1;
    }

    left->parent  = node;
    right->parent = node;

    node->window_count = 0;
    node->left  = left;
    node->right = right;
    node->zoom  = NULL;
    node->child = CHILD_NONE;

    if (view_is_linear_layout(view)) return;

    if (g_space_manager.window_size_constraints) {
        window_node_update(view, node);
    } else {
        area_make_pair_for_node(view, node);
    }
}

//
// NOTE: with window_size_constraints, the limits of a window move splits above its own node: a window added
// next to one with a large min size needs room from the whole branch. Updating or flushing only the node that
// changed would leave the rest of the tree laid out for the old limits, so both start from the root instead.
//
static struct window_node *window_node_layout_root(struct window_node *node)
{
    if (!g_space_manager.window_size_constraints) return node;

    while (node->parent) node = node->parent;
    return node;
}

//
// NOTE: a window that is mostly on another display is moved to the space shown there by macOS, so not more than half
// of a window can go past an edge that has a display on the other side. That half does not show on the other display.
//
struct view_neighbors
{
    bool left;
    bool right;
    bool below;
};

struct view_neighbors view_find_neighbors(CGRect bounds, CGRect *display_list, int display_count)
{
    struct view_neighbors result = {0};

    for (int i = 0; i < display_count; ++i) {
        CGRect other = display_list[i];
        if (CGRectEqualToRect(other, bounds)) continue;

        bool beside = CGRectGetMinY(other) < CGRectGetMaxY(bounds) && CGRectGetMaxY(other) > CGRectGetMinY(bounds);
        bool above_or_below = CGRectGetMinX(other) < CGRectGetMaxX(bounds) && CGRectGetMaxX(other) > CGRectGetMinX(bounds);

        if (beside && CGRectGetMidX(other) < CGRectGetMinX(bounds)) result.left = true;
        if (beside && CGRectGetMidX(other) > CGRectGetMaxX(bounds)) result.right = true;
        if (above_or_below && CGRectGetMidY(other) > CGRectGetMaxY(bounds)) result.below = true;
    }

    return result;
}

//
// NOTE: true while fingers move the row. The end of a gesture can get lost, so this does not last without movement.
//
#define SCROLL_TRACKED_MS 1000.0f

static bool view_scroll_is_tracked(struct view *view)
{
    if (!view->scroll_tracked_time) return false;
    float dt = ((float)(read_os_timer() - view->scroll_tracked_time)) * (1000.0f / (float) read_os_freq());
    return dt < SCROLL_TRACKED_MS;
}

static struct view_neighbors view_neighbors(struct view *view)
{
    uint32_t did = view->sid ? space_display_id(view->sid) : 0;
    if (!did) return (struct view_neighbors) {0};

    uint32_t display_id[16];
    CGRect display_list[array_count(display_id)];
    uint32_t count = 0;
    CGGetActiveDisplayList(array_count(display_id), display_id, &count);
    for (uint32_t i = 0; i < count; ++i) display_list[i] = CGDisplayBounds(display_id[i]);

    struct view_neighbors result = view_find_neighbors(CGDisplayBounds(did), display_list, count);

    //
    // NOTE: a window whose center is on no display goes to the main one when it is moved again, and while fingers move
    // the row every window is moved all the time. Treat the outer edges like ones with a display next to them then.
    //
    if (did != CGMainDisplayID() && view_scroll_is_tracked(view)) result.left = result.right = true;

    return result;
}

struct scroll_band
{
    float x;
    float w;
    float inset;
    float max_offset;
};

//
// NOTE: scroll. A leaf is a window, or a stack or a group of tabs, and a column is one leaf or several that follow each
// other and share a column_id, from top to bottom. All windows of a leaf have the same values for their column; a window
// that was not there yet when they were set can lack them, so the first one that has a value counts.
//
static uint32_t window_node_column_id(struct window_node *node)
{
    for (int i = 0; i < node->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
        if (window && window->column_id) return window->column_id;
    }

    return 0;
}

static float window_node_column_height(struct window_node *node)
{
    for (int i = 0; i < node->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
        if (window && window->column_height > 0.0f) return window->column_height;
    }

    return 0.0f;
}

static void window_node_set_column_place(struct window_node *node, uint32_t column_id, float column_height)
{
    for (int i = 0; i < node->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
        if (!window) continue;
        window->column_id     = column_id;
        window->column_height = column_height;
    }
}

static void window_copy_column(struct window *src, struct window *dst)
{
    if (!src || !dst || src == dst) return;

    dst->column_width             = src->column_width;
    dst->column_width_before_zoom = src->column_width_before_zoom;
    dst->is_zoom_peek             = src->is_zoom_peek;
    dst->column_id                = src->column_id;
    dst->column_height            = src->column_height;
}

bool view_scroll_nodes_share_column(struct window_node *a, struct window_node *b)
{
    uint32_t column_id = window_node_column_id(a);
    return column_id && column_id == window_node_column_id(b);
}

static struct window_node *window_node_column_first(struct window_node *node)
{
    for (struct window_node *prev; (prev = window_node_find_prev_leaf(node)) && view_scroll_nodes_share_column(prev, node);) node = prev;
    return node;
}

static struct window_node *window_node_column_last(struct window_node *node)
{
    for (struct window_node *next; (next = window_node_find_next_leaf(node)) && view_scroll_nodes_share_column(next, node);) node = next;
    return node;
}

#define for_each_in_column(node, first) \
    for (struct window_node *node = (first), *node##_end = window_node_find_next_leaf(window_node_column_last(node)); node != node##_end; node = window_node_find_next_leaf(node))

static bool window_node_column_is_zoomed(struct window_node *node)
{
    for_each_in_column(member, window_node_column_first(node)) {
        if (member->zoom) return true;
    }

    return false;
}

//
// NOTE: windows that were in one column and got apart, or whose others are gone, must not become one again when they
// happen to be next to each other later.
//
static void view_scroll_forget_split_columns(struct view *view)
{
    for (struct window_node *first = window_node_find_first_leaf(view->root); first;) {
        struct window_node *last = window_node_column_last(first);
        uint32_t column_id = window_node_column_id(first);

        bool is_known = first == last;
        for (struct window_node *node = window_node_find_first_leaf(view->root); column_id && node != first; node = window_node_find_next_leaf(node)) {
            is_known |= window_node_column_id(node) == column_id;
        }

        struct window_node *next = window_node_find_next_leaf(last);
        for (struct window_node *node = first; column_id && is_known && node != next; node = window_node_find_next_leaf(node)) {
            window_node_set_column_place(node, 0, 0.0f);
        }
        first = next;
    }
}

//
// NOTE: a column is as wide as it was made by hand, or else as scroll_column_width, but never narrower than its
// windows can be: they would reach over the next column. Nothing is taken from the other columns, so this does not
// depend on window_size_constraints. Limits that are not reported are learned when the window is placed.
//
static void view_scroll_min_size(struct view *view, struct window_node *node)
{
    CGSize result = {0};

    for (int i = 0; i < node->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
        if (!window) continue;

        CGSize min_size;
        if (window_size_constraints(window->id, &min_size, NULL)) {
            result.width  = max(result.width,  min_size.width);
            result.height = max(result.height, min_size.height);
        }
        result.width  = max(result.width,  window->learned_min_size.width);
        result.height = max(result.height, window->learned_min_size.height);
    }

    node->min_width  = min(ceilf(result.width), view->root->area.w);
    node->min_height = ceilf(result.height);
}

static float view_scroll_column_width(struct view *view, struct window_node *first, float band_w, int gap)
{
    // NOTE: zoom-fullscreen. The width it had before is still there once the zoom ends.
    if (window_node_column_is_zoomed(first)) return view->root->area.w;

    float ratio = 0.0f;
    float min_width = 1.0f;
    for_each_in_column(node, first) {
        for (int i = 0; i < node->window_count && ratio == 0.0f; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
            if (window) ratio = window->column_width;
        }
        min_width = max(min_width, node->min_width);
    }

    float width;
    if (ratio > 0.0f) {
        width = roundf((band_w + gap) * ratio) - gap;
    } else {
        ratio = in_range_ii(g_window_manager.scroll_column_width, 0.1f, 0.9f) ? g_window_manager.scroll_column_width : 0.5f;
        width = (int)((band_w + gap) * ratio) - gap;
    }

    return max(width, min_width);
}

//
// NOTE: gives every column its width and its place in the row, which starts at 0. Returns the width of the row. Windows
// that are all in one column have the whole area, like a single window.
//
static float view_scroll_measure(struct view *view, float band_w, int gap)
{
    struct window_node *head = window_node_find_first_leaf(view->root);
    bool is_only_column = !window_node_find_next_leaf(window_node_column_last(head));

    float total = -gap;
    for (struct window_node *first = head; first; first = window_node_find_next_leaf(window_node_column_last(first))) {
        if (!window_node_is_occupied(first)) continue;
        first->area.w = is_only_column ? band_w : view_scroll_column_width(view, first, band_w, gap);
        total += first->area.w + gap;
    }

    float x = 0.0f;
    for (struct window_node *first = head; first; first = window_node_find_next_leaf(window_node_column_last(first))) {
        if (!window_node_is_occupied(first)) continue;
        first->area.x = g_window_manager.scroll_reversed ? total - x - first->area.w : x;
        x += first->area.w + gap;

        for_each_in_column(node, first) {
            node->area.x = first->area.x;
            node->area.w = first->area.w;
        }
    }

    return total;
}

//
// NOTE: the windows of a column share its height by their weights. One that can not be as low as its share gets what it
// needs from the others, unless there is not enough for all of them.
//
static void view_scroll_place_rows(struct view *view, struct window_node *first, int gap)
{
    int count = 0;
    float room = view->root->area.h + gap;
    float min_height = 0.0f;
    for_each_in_column(node, first) {
        ++count;
        room -= gap;
        min_height += node->min_height;
        node->area.h = 0.0f;
    }

    bool use_min_height = count > 1 && min_height <= room;
    for (bool is_done = false; !is_done;) {
        is_done = true;

        float free = room, weights = 0.0f;
        for_each_in_column(node, first) {
            float weight = window_node_column_height(node);
            if (node->area.h > 0.0f) free -= node->area.h;
            else                     weights += weight > 0.0f ? weight : 1.0f;
        }

        for_each_in_column(node, first) {
            float weight = window_node_column_height(node);
            float height = free * (weight > 0.0f ? weight : 1.0f) / weights;
            if (use_min_height && node->area.h == 0.0f && height < node->min_height) {
                node->area.h = node->min_height;
                is_done = false;
                break;
            }
        }
        if (!is_done) continue;

        float y = view->root->area.y;
        float end = y + view->root->area.h;
        for_each_in_column(node, first) {
            float weight = window_node_column_height(node);
            if (node->area.h == 0.0f) node->area.h = max(roundf(free * (weight > 0.0f ? weight : 1.0f) / weights), 1.0f);
            if (--count == 0)         node->area.h = max(end - y, 1.0f);
            node->area.y = y;
            y += node->area.h + gap;
        }
    }
}

//
// NOTE: the band is the part of the area where focused columns are shown. When the columns do not fit, it leaves
// room on both sides for a glimpse of the next one. The ratio of a column includes the gap, so that two columns
// of 0.5 fill the band exactly and moving focus between them does not scroll. The area of every column holds its place in the row until view_scroll_apply.
//
static struct scroll_band view_scroll_band(struct view *view)
{
    int gap  = window_node_get_gap(view);
    int peek = g_window_manager.scroll_peek_width;
    struct scroll_band band = { .x = view->root->area.x, .w = view->root->area.w };
    view_scroll_forget_split_columns(view);

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (window_node_is_occupied(node)) view_scroll_min_size(view, node);
    }

    float total = view_scroll_measure(view, band.w, gap);
    if (peek > 0 && total > band.w && band.w > 4 * (peek + gap)) {
        band.inset = peek + gap;
        band.x += band.inset;
        band.w -= 2 * band.inset;
        total   = view_scroll_measure(view, band.w, gap);
    }

    band.max_offset = max(total - band.w, 0);
    return band;
}

static inline void view_place_node(struct window_node *node, struct area placed)
{
    node->placed      = placed;
    node->is_placed   = true;
    node->is_parked   = false;
    node->parked_x    = placed.x;
    node->is_zoomed   = false;
    node->keeps_size  = false;
    node->order_below = 0;
    node->is_order_forward = false;
}

//
// NOTE: macOS keeps a part of every window on the display, so columns that are scrolled out of view would pile
// up at its edges. Park them behind the outermost column that is in view instead. Their area stays where the
// column would be, which is where an animation shows them going. At an edge with another display next to it, a
// column goes past the edge by half of its width at most: it stops there, below the ones in view, and the next one
// shows the part that is not covered.
//
#define SCROLL_MIN_VISIBLE_WIDTH 1.0f

static float view_scroll_stop_x(struct view *view, struct view_neighbors neighbors, struct window_node *node)
{
    bool has_padding = view_check_flag(view, VIEW_ENABLE_PADDING);
    float left  = view->root->area.x - (has_padding ? view->left_padding : 0);
    float right = view->root->area.x + view->root->area.w + (has_padding ? view->right_padding : 0);
    float half  = 0.5f * node->area.w;

    float x = node->area.x;
    if (neighbors.right) x = min(x, floorf(right - half) - 1.0f);
    if (neighbors.left)  x = max(x, ceilf(left - half) + 1.0f);
    return x;
}

//
// NOTE: a wide column that stopped at the edge can still reach past a narrow one in view, and show in the gap beside
// it. Unless it is the next column and there is room to show it, it is parked behind a column in view that is wide
// enough to cover it, or else past the opposite edge if there is no display. It still slides from where it stopped.
//
static void view_scroll_cover(struct view *view, struct view_neighbors neighbors, struct window_node *first, struct window_node *last)
{
    bool has_padding = view_check_flag(view, VIEW_ENABLE_PADDING);
    float left  = view->root->area.x - (has_padding ? view->left_padding : 0);
    float right = view->root->area.x + view->root->area.w + (has_padding ? view->right_padding : 0);
    float first_end = first->area.x + first->area.w;
    float last_end  = last->area.x + last->area.w;

    //
    // NOTE: nothing shows beside a zoomed column that is in its place, so the ones that stopped at an edge go behind it.
    // The zoom can change the width of all columns a little. The ones out of sight do without, so that the zoom changes
    // no other window than its own.
    //
    if (first == last && window_node_column_is_zoomed(first) && fabsf(first->area.x - view->root->area.x) < 1.0f) {
        for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
            if (!window_node_is_occupied(node) || node->area.x == first->area.x) continue;
            if (!node->is_parked) node->parked_x = node->placed.x;
            node->is_parked  = true;
            node->keeps_size = true;
            node->placed.x   = first->area.x;
        }
        return;
    }

    struct window_node *prev = NULL;
    struct window_node *next = NULL;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        if (first->area.x > left && node->area.x < first->area.x && (!prev || node->area.x > prev->area.x)) prev = node;
        if (last_end < right     && node->area.x > last->area.x  && (!next || node->area.x < next->area.x)) next = node;
    }

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node) || node->is_parked) continue;
        if ((prev && node->area.x == prev->area.x) || (next && node->area.x == next->area.x)) continue;

        bool past_last  = node->area.x > last->area.x  && node->placed.x < last->area.x;
        bool past_first = node->area.x < first->area.x && node->placed.x + node->area.w > first_end;
        if (!past_last && !past_first) continue;

        struct window_node *cover = window_node_find_first_leaf(view->root);
        for (; cover; cover = window_node_find_next_leaf(cover)) {
            if (!window_node_is_occupied(cover) || cover->area.x < first->area.x || cover->area.x > last->area.x) continue;
            if (cover->area.w >= node->area.w) break;
        }

        float x;
        if (cover) {
            x = cover->area.x;
        } else if (past_last && !neighbors.left && first->area.x <= left) {
            x = first_end - node->area.w;
        } else if (past_first && !neighbors.right && last_end >= right) {
            x = last->area.x;
        } else {
            continue;
        }

        node->is_parked = true;
        node->parked_x  = node->placed.x;
        node->placed.x  = x;
    }
}

//
// NOTE: the gaps between the windows of a column would show what is parked behind it. Park that behind a single window
// that is in view and large enough instead, or else past an edge without a display. A small part of it stays on the
// display there: applications bring back a window that is off the display, or that has its title bar below it. This only
// works on the main display (view_flush_linear); the gaps show it otherwise.
//
static void view_scroll_hide_from_gaps(struct view *view, struct view_neighbors neighbors)
{
    uint32_t did = view->sid ? space_display_id(view->sid) : 0;
    bool is_main_display = did && did == CGMainDisplayID();

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node) || !node->is_parked) continue;

        bool shows = false;
        struct window_node *cover = NULL;
        for (struct window_node *other = window_node_find_first_leaf(view->root); other; other = window_node_find_next_leaf(other)) {
            if (!window_node_is_occupied(other) || other->is_parked || other->placed.x != other->area.x) continue;

            if (!cover && other->area.w >= node->area.w && other->area.h >= node->area.h) cover = other;
            if (window_node_column_first(other) != window_node_column_last(other)) {
                shows |= node->placed.x < other->area.x + other->area.w && node->placed.x + node->area.w > other->area.x;
            }
        }

        if (!shows) continue;
        if (cover) {
            node->placed.x = cover->area.x;
            node->placed.y = cover->area.y;
        } else if (is_main_display && !neighbors.right) {
            node->placed.x = CGRectGetMaxX(CGDisplayBounds(did)) - SCROLL_MIN_VISIBLE_WIDTH;
        } else if (is_main_display && !neighbors.left) {
            node->placed.x   = CGRectGetMinX(CGDisplayBounds(did)) - node->area.w + SCROLL_MIN_VISIBLE_WIDTH;
            node->keeps_size = false;
        }
    }
}

static void view_scroll_park(struct view *view, struct view_neighbors neighbors)
{
    float left  = view->root->area.x;
    float right = view->root->area.x + view->root->area.w;
    struct window_node *first = NULL;
    struct window_node *last  = NULL;

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;

        float visible = min(node->area.x + node->area.w, right) - max(node->area.x, left);
        bool is_parked = visible < min(SCROLL_MIN_VISIBLE_WIDTH, node->area.w);

        if (view_scroll_stop_x(view, neighbors, node) != node->area.x) continue;

        node->is_parked = is_parked;
        if (is_parked) continue;

        if (!first || node->area.x < first->area.x) first = node;
        if (!last  || node->area.x > last->area.x)  last  = node;
    }

    if (!first) {
        for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
            node->is_parked = false;
            node->placed.x  = view_scroll_stop_x(view, neighbors, node);
        }
        return;
    }

    //
    // NOTE: every column out of view is ordered below the one next to it on the side of the view.
    //
    struct window_node *prev = NULL;
    bool forward = false;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;

        // NOTE: one that is wider than the column it is behind reaches past the edge of the display.
        if (node->area.x < first->area.x) {
            node->placed.x = neighbors.left ? view_scroll_stop_x(view, neighbors, node) : first->area.x + first->area.w - node->area.w;
        } else if (node->area.x > last->area.x) {
            node->placed.x = neighbors.right ? view_scroll_stop_x(view, neighbors, node) : last->area.x;
        }

        if (node->placed.x != node->area.x) {
            if (forward) {
                node->order_below      = prev->window_order[0];
                node->is_order_forward = true;
            }
        } else {
            forward = true;
        }

        if (prev && !forward) prev->order_below = node->window_order[0];
        if (prev && forward && !prev->order_below && prev->placed.x != prev->area.x) {
            prev->order_below = node->window_order[0];
        }

        prev = node;
    }

    view_scroll_cover(view, neighbors, first, last);
    view_scroll_hide_from_gaps(view, neighbors);
}

//
// NOTE: raising the focused window is all that macOS does, which leaves the others in the order they were last
// used. Windows are placed next to one that is ordered already: the ones below a later window from last to first,
// the ones below an earlier window from first to last. Without the scripting-addition windows can not be ordered,
// and a parked column could cover the one it belongs behind.
//
static struct window_order *g_linear_order_list;
static bool g_linear_order_failed;

//
// NOTE: collects what to order, so that it happens together with the moves (view_flush_linear). After the
// scripting-addition could not be reached, every window is ordered on its own to tell whether it can be.
//
static bool view_order_window_below(uint32_t window_id, uint32_t other_id)
{
    if (g_linear_order_failed) return scripting_addition_order_window(window_id, -1, other_id);

    ts_buf_push(g_linear_order_list, ((struct window_order) { .wid = window_id, .order = -1, .other_wid = other_id }));
    return true;
}

static void view_order_linear_window(struct view *view, struct window_node *node, uint32_t lowest_id)
{
    uint32_t below = node->order_below;
    if (lowest_id) {
        struct window_node *next = view_find_window_node(view, below);
        if (next && next->placed.x == next->area.x) below = lowest_id;
    }

    if (!view_order_window_below(node->window_order[0], below) && node->is_parked) {
        node->is_parked = false;
        node->placed.x  = node->parked_x;
        node->placed.y  = node->area.y;
    }
}

//
// NOTE: the columns in view, from the highest to the lowest. The focused one is raised, and so the highest, unless
// it is being uncovered by the others (view_scroll_order_uncovered).
//
// Windows are ordered before they move, so a column that comes into view is still where it was hidden, behind one that
// was in view already. It goes below all of those, or it would show in the place of one of them until it moves. The ones
// that were in view keep their order. They do not cover each other, so it makes no difference which is higher.
//
int view_scroll_columns_in_view(struct view *view, uint32_t *window_list, int max_count)
{
    int count = 0;
    struct window_node *focused = view_find_window_node(view, g_window_manager.focused_window_id);
    if (focused && focused->placed.x != focused->area.x && !focused->is_zoomed) focused = NULL;
    bool is_uncovered = focused && view->uncovered_window_id == g_window_manager.focused_window_id;

    // NOTE: scrolling can bring the focused column back into view, long after it was raised.
    bool is_raised = focused && !is_uncovered;
    if (is_raised && view->ordered_window_id == g_window_manager.focused_window_id) {
        is_raised = false;
        for (int i = 0; i < view->scroll_in_view_count; ++i) {
            is_raised |= window_node_contains_window(focused, view->scroll_in_view[i]);
        }
    }

    if (is_raised) window_list[count++] = focused->window_order[0];

    for (int i = 0; i < view->scroll_in_view_count && count < max_count - 1; ++i) {
        struct window_node *node = view_find_window_node(view, view->scroll_in_view[i]);
        if (!node || node == focused || node->window_order[0] != view->scroll_in_view[i] || node->placed.x != node->area.x) continue;
        window_list[count++] = node->window_order[0];
    }

    int kept_count = count;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node) || node->placed.x != node->area.x) continue;
        if (node == focused && (is_raised || is_uncovered)) continue;

        bool is_kept = false;
        for (int i = 0; i < kept_count; ++i) is_kept |= window_list[i] == node->window_order[0];
        if (!is_kept && count < max_count - 1) window_list[count++] = node->window_order[0];
    }
    if (is_uncovered) window_list[count++] = focused->window_order[0];

    return count;
}

static void view_order_linear_windows_once(struct view *view, uint32_t lowest_id)
{
    for (struct window_node *node = window_node_find_last_leaf(view->root); node; node = window_node_find_prev_leaf(node)) {
        if (window_node_is_occupied(node) && node->order_below && !node->is_order_forward) view_order_linear_window(view, node, lowest_id);
    }

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (window_node_is_occupied(node) && node->order_below && node->is_order_forward) view_order_linear_window(view, node, lowest_id);
    }
}

//
// NOTE: a parked column can be wider than the one it belongs behind and reach under the next ones too, so all of them
// go below every column in view. The order of the windows is not looked up for this: the WindowServer can still
// report the one from before the focused window was raised. Give the columns in view an order of their own instead.
//
static uint64_t view_scroll_order_hash(struct view *view)
{
    uint64_t hash = 14695981039346656037ULL;
#define hash_value(v) hash = (hash ^ (uint64_t)(v)) * 1099511628211ULL
    hash_value(g_window_manager.focused_window_id);
    hash_value(view->uncovered_window_id);
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        hash_value(node->window_order[0]);
        hash_value(node->order_below);
        hash_value((node->placed.x != node->area.x) | node->is_order_forward << 1);
    }
#undef hash_value
    return hash;
}

static void view_order_stacked_windows(struct view *view)
{
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        for (int i = 1; i < node->window_count; ++i) view_order_window_below(node->window_order[i], node->window_order[i - 1]);
    }
}

static void view_order_linear_windows(struct view *view)
{
    if (view->layout != VIEW_SCROLL) {
        view_order_linear_windows_once(view, 0);
        view_order_stacked_windows(view);
        return;
    }

    uint32_t window_list[SCROLL_MAX_COLUMNS_IN_VIEW];
    int count = view_scroll_columns_in_view(view, window_list, array_count(window_list));
    for (int i = 1; i < count; ++i) view_order_window_below(window_list[i], window_list[i - 1]);

    view_order_linear_windows_once(view, count ? window_list[count - 1] : 0);
    view_order_stacked_windows(view);

    memcpy(view->scroll_in_view, window_list, sizeof(uint32_t) * count);
    view->scroll_in_view_count = count;
}

//
// NOTE: a column that stopped at an edge with another display next to it is below the ones in view. Raising it would
// cover them before they move, so it stays there and they uncover it. Returns false if that does not apply.
//
// The focused window can be one that was uncovered itself, and is the lowest of the ones in view then. If there are
// more columns out of view between those and this one, they slide off it as well, so it stays below the nearest.
//
bool view_scroll_order_uncovered(struct view *view, struct window_node *node, uint32_t window_id)
{
    uint32_t window_list[SCROLL_MAX_COLUMNS_IN_VIEW];
    int count = view_scroll_columns_in_view(view, window_list, array_count(window_list));

    view->uncovered_window_id = 0;
    if (node->is_parked && node->parked_x == node->area.x) return false;
    if (node->placed.x == node->area.x) return false;

    struct window_node *focused = view_find_window_node(view, g_window_manager.focused_window_id);
    if (!focused || focused == node || focused->is_zoomed) return false;

    if (!count) return false;

    struct window_node *next = node->order_below ? view_find_window_node(view, node->order_below) : NULL;
    uint32_t below = next && next->placed.x != next->area.x ? node->order_below : window_list[count - 1];
    if (!scripting_addition_order_window(window_id, -1, below)) return false;

    view->uncovered_window_id = window_id;
    return true;
}

static int view_linear_leaf_state(struct view *view, uint32_t window_id, int *index)
{
    int count = 0;
    if (index) *index = -1;

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        if (index && window_node_contains_window(node, window_id)) *index = count;
        ++count;
    }

    return count;
}

//
// NOTE: the window that is expanded or zoomed stays that way while focus is on a window outside of the layout.
// Once it is gone, the window that took its place is used, until one of the layout gains focus.
//
static int view_linear_index(struct view *view)
{
    int index;
    uint32_t window_id = g_window_manager.focused_window_id;

    // NOTE: a window that was scrolled to is expanded before it has focus (view_accordion_expand).
    if (view->pending_window_id) {
        float dt = ((float)(read_os_timer() - view->pending_time)) * (1000.0f / (float) read_os_freq());
        if (window_id == view->pending_from_id && dt < 1000.0f) window_id = view->pending_window_id;
        else view->pending_window_id = 0;
    }

    int count = view_linear_leaf_state(view, window_id, &index);

    if (index < 0) {
        window_id = view->linear_window_id;
        view_linear_leaf_state(view, window_id, &index);
    }

    if (index < 0) return min(view->linear_index, count - 1);

    view->linear_window_id = window_id;
    view->linear_index = index;
    return index;
}

//
// NOTE: a zoomed window covers the accordion, which stays as it is behind it, and goes back to its own place when
// another window of the layout gains focus. Otherwise it would hide the windows that focus moves to and from.
//
static void view_zoom_linear_window(struct view *view, int index)
{
    int i = 0;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node) || i++ != index) continue;
        if (!node->zoom) return;

        view_place_node(node, node->zoom->area);
        node->is_zoomed = true;
        return;
    }
}

static void view_scroll_apply(struct view *view, struct scroll_band band, struct view_neighbors neighbors)
{
    // NOTE: there is no next column to give a glimpse of at the ends, so use that room.
    if (view->scroll_offset >= band.max_offset - band.inset) view->scroll_offset = band.max_offset - band.inset;
    if (view->scroll_offset <= band.inset)                   view->scroll_offset = band.inset;

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        if (node == window_node_column_first(node)) view_scroll_place_rows(view, node, window_node_get_gap(view));
        node->area.x += band.x - view->scroll_offset;
        view_place_node(node, node->area);
        if (node->insert_dir) insert_feedback_show(node);
    }

    view_scroll_park(view, neighbors);
}

//
// NOTE: the row stays where it was scrolled to until another window gains focus, or a command changes the focused one.
// The layout is updated for other reasons as well, such as a window that got its size late, and that must not take the
// row back to the window with focus.
//
static bool view_scroll_is_scrolled_away(struct view *view)
{
    return view->scrolled_window_id && view->scrolled_window_id == g_window_manager.focused_window_id;
}

void view_scroll_follow_focus(struct view *view)
{
    view->scrolled_window_id = 0;
}

static void view_layout_scroll(struct view *view)
{
    if (window_node_is_leaf(view->root)) {
        view_place_node(view->root, view->root->area);
        if (window_node_is_occupied(view->root) && view->root->insert_dir) insert_feedback_show(view->root);
        return;
    }

    if (!view_linear_leaf_state(view, 0, NULL)) return;

    struct view_neighbors neighbors = view_neighbors(view);
    struct scroll_band band = view_scroll_band(view);

    // NOTE: focus can be on a window outside of the layout (a floating one, say); stay where we are then.
    struct window_node *focused = view_find_window_node(view, g_window_manager.focused_window_id);
    if (focused && !view_scroll_is_tracked(view) && !view_scroll_is_scrolled_away(view)) {
        float start  = focused->area.x;
        float excess = focused->area.w - band.w;

        if (excess > 0) {
            // NOTE: wider than the band, so it takes some of the room of the glimpses as well.
            view->scroll_offset = start + 0.5f * excess;
        } else if (start < view->scroll_offset) {
            view->scroll_offset = start;
        } else if (start + excess > view->scroll_offset) {
            view->scroll_offset = start + excess;
        }
    }

    view_scroll_apply(view, band, neighbors);
}

//
// NOTE: the scroll offset that shows a column from its start, or a column wider than the band in the middle, like when it
// gains focus. Not past the ends of the row, as in view_scroll_apply.
//
static float view_scroll_column_offset(struct scroll_band band, struct window_node *node)
{
    float offset = node->area.x + 0.5f * max(node->area.w - band.w, 0.0f);
    return clampf_range(offset, band.inset, max(band.max_offset - band.inset, band.inset));
}

void view_scroll_by(struct view *view, int columns)
{
    if (view->layout != VIEW_SCROLL) return;
    if (window_node_is_leaf(view->root)) return;
    if (!view_linear_leaf_state(view, 0, NULL)) return;

    struct view_neighbors neighbors = view_neighbors(view);
    struct scroll_band band = view_scroll_band(view);
    view->scroll_offset = clampf_range(view->scroll_offset, band.inset, max(band.max_offset - band.inset, band.inset));

    // NOTE: one column at a time, to the start of the next one in that direction.
    for (; columns; columns += columns > 0 ? -1 : 1) {
        float next = columns > 0 ? INFINITY : -INFINITY;
        for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
            if (!window_node_is_occupied(node)) continue;
            float offset = view_scroll_column_offset(band, node);
            if (columns > 0 && offset > view->scroll_offset + 1.0f) next = min(next, offset);
            if (columns < 0 && offset < view->scroll_offset - 1.0f) next = max(next, offset);
        }

        if (isinf(next)) break;
        view->scroll_offset = next;
    }

    view->scrolled_window_id = g_window_manager.focused_window_id;
    view_scroll_apply(view, band, neighbors);
}

static struct window_node *view_linear_node_at(struct view *view, int index);
static void view_accordion_track(struct view *view, float delta);
static bool view_accordion_catch(struct view *view);
static int view_accordion_rest_index(struct view *view, float velocity);

//
// NOTE: moves the row along with the fingers, by any distance.
//
void view_scroll_track(struct view *view, float delta)
{
    if (view->layout == VIEW_ACCORDION) view_accordion_track(view, delta);
    if (view->layout != VIEW_SCROLL) return;
    if (window_node_is_leaf(view->root)) return;
    if (!view_linear_leaf_state(view, 0, NULL)) return;

    view->scroll_tracked_time = read_os_timer();
    struct view_neighbors neighbors = view_neighbors(view);
    struct scroll_band band = view_scroll_band(view);
    view->scroll_offset += delta;
    view->scrolled_window_id = g_window_manager.focused_window_id;
    view_scroll_apply(view, band, neighbors);
}

//
// NOTE: stops a row that is still moving where it is seen. A column that comes from behind another one or from the
// edge has a shorter way than the row, so the one that has the longest way left tells where the row is. Returns false
// if nothing was moving.
//
bool view_scroll_catch(struct view *view)
{
    if (view->layout == VIEW_ACCORDION) return view_accordion_catch(view);
    if (view->layout != VIEW_SCROLL || window_node_is_leaf(view->root)) return false;

    float distance = 0.0f;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node) || node->placed.x != node->area.x) continue;
        if (!window_manager_is_window_sliding(node->window_order[0])) continue;

        CGRect frame;
        if (SLSGetWindowBounds(g_connection, node->window_order[0], &frame) != kCGErrorSuccess) continue;

        float left = node->placed.x - frame.origin.x;
        if (fabsf(left) > fabsf(distance)) distance = left;
    }

    if (fabsf(distance) < 1.0f) return false;
    view_scroll_track(view, distance);
    return true;
}

//
// NOTE: the place where the row comes to rest: the start of the column nearest to where it would roll to with the
// velocity (points per second) it has when the fingers are lifted. A flick goes on by one column at least. Without
// mouse_scroll_snap it rests wherever it rolls to.
//
#define SCROLL_ROLL_SECONDS   0.3f
#define SCROLL_FLICK_VELOCITY 300.0f

static float view_scroll_rest_offset(struct view *view, struct scroll_band band, float velocity)
{
    // NOTE: the ends of the row, as in view_scroll_apply.
    float last_offset = max(band.max_offset - band.inset, band.inset);
    float goal    = view->scroll_offset + velocity * SCROLL_ROLL_SECONDS;
    if (!g_window_manager.mouse_scroll_snap) return clampf_range(roundf(goal), band.inset, last_offset);

    float result  = view->scroll_offset;
    float nearest = INFINITY;

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;

        float offset = view_scroll_column_offset(band, node);

        if (velocity >=  SCROLL_FLICK_VELOCITY && offset <= view->scroll_offset) continue;
        if (velocity <= -SCROLL_FLICK_VELOCITY && offset >= view->scroll_offset) continue;

        float distance = fabsf(offset - goal);
        if (distance < nearest) {
            nearest = distance;
            result  = offset;
        }
    }

    return result;
}

// NOTE: returns the window that should gain focus, or 0 (view_accordion_expand).
uint32_t view_scroll_settle(struct view *view, float velocity)
{
    if (view->layout == VIEW_ACCORDION) return view_accordion_expand(view, view_accordion_rest_index(view, velocity), velocity);

    view->scroll_tracked_time = 0;
    if (view->layout != VIEW_SCROLL) return 0;
    if (window_node_is_leaf(view->root)) return 0;
    if (!view_linear_leaf_state(view, 0, NULL)) return 0;

    struct view_neighbors neighbors = view_neighbors(view);
    struct scroll_band band = view_scroll_band(view);
    float offset   = view_scroll_rest_offset(view, band, velocity);
    float distance = offset - view->scroll_offset;

    // NOTE: a slide starts at three times its average speed (ease-out cubic), so this goes on as fast as the fingers did.
    float max_duration = g_window_manager.mouse_scroll_snap ? 0.5f : 3.0f * SCROLL_ROLL_SECONDS;
    if (distance * velocity > 0.0f) view->scroll_settle_duration = clampf_range(3.0f * distance / velocity, 0.15f, max_duration);

    view->scroll_offset = offset;
    view->scrolled_window_id = g_window_manager.focused_window_id;
    view_scroll_apply(view, band, neighbors);
    return 0;
}

//
// NOTE: only the width of this column changes, the others move over. Whether there is room for a glimpse of the
// next column can change along with it, and with that what the width is a part of, hence the second pass.
//
bool view_scroll_resize_column(struct view *view, struct window_node *node, float delta, bool keep_right_edge)
{
    if (view->layout != VIEW_SCROLL || window_node_is_leaf(view->root)) return false;

    int gap = window_node_get_gap(view);
    struct scroll_band band = view_scroll_band(view);
    float old_width = node->area.w;
    struct window_node *first = window_node_column_first(node);
    for_each_in_column(member, first) member->zoom = NULL;

    for (int pass = 0; pass < 2; ++pass) {
        float ratio = clampf_range((old_width + delta + gap) / (band.w + gap), 0.1f, 1.0f);
        for_each_in_column(member, first) {
            for (int i = 0; i < member->window_count; ++i) {
                struct window *window = window_manager_find_window(&g_window_manager, member->window_list[i]);
                if (!window) continue;

                // NOTE: a window that still refuses to be narrower has its min width learned again.
                if (delta < 0) window->learned_min_size.width = 0;
                window->column_width = ratio;
                window->is_zoom_peek = false;
            }
        }
        band = view_scroll_band(view);
    }

    if (keep_right_edge) view->scroll_offset += node->area.w - old_width;
    return true;
}

//
// NOTE: moves the edge between two windows of a column, the upper or the lower one of the given window. Returns false if
// there is no window on the other side.
//
#define SCROLL_MIN_ROW_HEIGHT 50.0f

bool view_scroll_resize_row(struct window_node *node, float delta, bool from_above)
{
    struct window_node *other = from_above ? window_node_find_prev_leaf(node) : window_node_find_next_leaf(node);
    if (!other || !view_scroll_nodes_share_column(node, other)) return false;

    delta = min(delta, other->area.h - SCROLL_MIN_ROW_HEIGHT);
    delta = max(delta, SCROLL_MIN_ROW_HEIGHT - node->area.h);

    for_each_in_column(member, window_node_column_first(node)) {
        float height = member->area.h + (member == node ? delta : member == other ? -delta : 0.0f);
        window_node_set_column_place(member, window_node_column_id(member), max(height, 1.0f));
    }

    // NOTE: a window that still refuses to be lower has its min height learned again.
    struct window_node *lower = delta < 0 ? node : other;
    for (int i = 0; i < lower->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, lower->window_list[i]);
        if (window) window->learned_min_size.height = 0;
    }

    return true;
}

void view_scroll_toggle_zoom_fullscreen(struct view *view, struct window_node *node)
{
    bool is_zoomed = window_node_column_is_zoomed(node);
    for_each_in_column(member, window_node_column_first(node)) member->zoom = NULL;
    if (!is_zoomed) node->zoom = view->root;
}

//
// NOTE: a column with a width of 1.0 fills the band, which leaves scroll_peek_width at both sides for the next ones. It
// takes the place of zoom-fullscreen, and goes back to the width from before either of them.
//
void view_scroll_toggle_zoom_peek(struct window_node *node)
{
    struct window_node *first = window_node_column_first(node);
    bool is_zoom_peek = window_node_column_is_zoomed(node);

    if (!is_zoom_peek) {
        for (int i = 0; i < node->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
            if (!window) continue;
            is_zoom_peek = !window->is_zoom_peek;
            break;
        }
    }

    for_each_in_column(member, first) {
        member->zoom = NULL;
        for (int i = 0; i < member->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, member->window_list[i]);
            if (!window || window->is_zoom_peek == is_zoom_peek) continue;

            if (is_zoom_peek) window->column_width_before_zoom = window->column_width;
            window->column_width = is_zoom_peek ? 1.0f : window->column_width_before_zoom;
            window->is_zoom_peek = is_zoom_peek;
        }
    }
}

//
// NOTE: moves what is in one leaf to the place right before or after another one. The leaves in between move up by one,
// the tree itself has no meaning in this layout.
//
static void view_linear_move_node(struct view *view, uint32_t window_id, uint32_t other_id, bool before)
{
    int from, to;
    view_linear_leaf_state(view, window_id, &from);
    view_linear_leaf_state(view, other_id, &to);
    if (from < 0 || to < 0 || from == to) return;

    if (before && from < to) --to;
    if (!before && from > to) ++to;

    while (from != to) {
        int next = from < to ? from + 1 : from - 1;
        window_node_swap_window_list(view_linear_node_at(view, from), view_linear_node_at(view, next));
        from = next;
    }
}

void view_scroll_join_column(struct view *view, uint32_t window_id, uint32_t other_id, bool before)
{
    static uint32_t last_column_id;

    struct window_node *node  = view_find_window_node(view, window_id);
    struct window_node *other = view_find_window_node(view, other_id);
    if (!node || !other || node == other) return;

    if (!view_scroll_nodes_share_column(node, other)) {
        uint32_t column_id = window_node_column_id(other);
        if (!column_id) column_id = ++last_column_id;

        // NOTE: the column keeps its width, and its windows share the height equally again.
        node->zoom = NULL;
        for (int i = 0; i < node->window_count; ++i) {
            window_copy_column(window_manager_find_window(&g_window_manager, other->window_order[0]), window_manager_find_window(&g_window_manager, node->window_list[i]));
        }
        for_each_in_column(member, window_node_column_first(other)) window_node_set_column_place(member, column_id, 0.0f);
        window_node_set_column_place(node, column_id, 0.0f);
    }

    view_linear_move_node(view, window_id, other_id, before);
}

//
// NOTE: puts a window in a column of its own, before or after the column of another window.
//
void view_scroll_leave_column(struct view *view, uint32_t window_id, uint32_t other_id, bool before)
{
    struct window_node *node  = view_find_window_node(view, window_id);
    struct window_node *other = view_find_window_node(view, other_id);
    if (!node || !other) return;

    struct window_node *edge = before ? window_node_column_first(other) : window_node_column_last(other);
    uint32_t edge_id = edge->window_order[0];
    window_node_set_column_place(node, 0, 0.0f);
    view_linear_move_node(view, window_id, edge_id, before);
}

//
// NOTE: a window that shares its column gets one of its own behind it. One that is alone joins the column before it, or
// the next one if it is the first. Returns false if there is no other column.
//
bool view_scroll_toggle_column(struct view *view, uint32_t window_id)
{
    struct window_node *node = view_find_window_node(view, window_id);
    if (!node) return false;

    struct window_node *first = window_node_column_first(node);
    struct window_node *last  = window_node_column_last(node);
    if (first != last) {
        view_scroll_leave_column(view, window_id, last->window_order[0], false);
        return true;
    }

    struct window_node *other = window_node_find_prev_leaf(node);
    if (!other) {
        other = window_node_find_next_leaf(node);
        if (other) other = window_node_column_last(other);
    }
    if (!other) return false;

    view_scroll_join_column(view, window_id, other->window_order[0], false);
    return true;
}

//
// NOTE: swaps the windows of two leaves, but not the columns these are in. A column of several windows keeps its width; the
// width of a column of one window goes along with it.
//
void view_scroll_swap_places(struct window_node *a_node, struct window_node *b_node)
{
    uint32_t a_id  = window_node_column_id(a_node);
    uint32_t b_id  = window_node_column_id(b_node);
    float a_height = window_node_column_height(a_node);
    float b_height = window_node_column_height(b_node);

    // NOTE: with the width of the column the zoom stays as well, but a node of another layout never keeps it.
    struct view *a_view = a_id || b_id ? window_node_find_view(window_node_find_root(a_node)) : NULL;
    struct view *b_view = a_view ? window_node_find_view(window_node_find_root(b_node)) : NULL;
    bool keeps_zoom = a_view && b_view && a_view->layout == VIEW_SCROLL && b_view->layout == VIEW_SCROLL;
    struct window_node *a_zoom = a_node->zoom;
    struct window_node *b_zoom = b_node->zoom;

    if (a_id || b_id) {
        struct window *a = window_manager_find_window(&g_window_manager, a_node->window_order[0]);
        struct window *b = window_manager_find_window(&g_window_manager, b_node->window_order[0]);
        struct window a_copy = a ? *a : (struct window) {0};
        struct window b_copy = b ? *b : (struct window) {0};

        for (int i = 0; i < a_node->window_count; ++i) window_copy_column(&b_copy, window_manager_find_window(&g_window_manager, a_node->window_list[i]));
        for (int i = 0; i < b_node->window_count; ++i) window_copy_column(&a_copy, window_manager_find_window(&g_window_manager, b_node->window_list[i]));
    }

    window_node_swap_window_list(a_node, b_node);
    if (keeps_zoom) {
        a_node->zoom = a_zoom;
        b_node->zoom = b_zoom;
    }
    window_node_set_column_place(a_node, a_id, a_height);
    window_node_set_column_place(b_node, b_id, b_height);
}

uint32_t view_scroll_column_edge_window(struct view *view, uint32_t window_id, bool last)
{
    struct window_node *node = view_find_window_node(view, window_id);
    if (!node) return 0;

    return (last ? window_node_column_last(node) : window_node_column_first(node))->window_order[0];
}

//
// NOTE: swaps two columns with all their windows. In the accordion layout every leaf is a column. Width, heights and zoom belong to the windows, so they go along. The
// columns in between stay as they are. Returns false if both windows are in the same column.
//
bool view_scroll_swap_columns(struct view *view, uint32_t window_id, uint32_t other_id)
{
    struct window_node *node  = view_find_window_node(view, window_id);
    struct window_node *other = view_find_window_node(view, other_id);
    if (!node || !other || node == other || view_scroll_nodes_share_column(node, other)) return false;

    int index, other_index;
    view_linear_leaf_state(view, window_id, &index);
    view_linear_leaf_state(view, other_id, &other_index);
    struct window_node *left  = window_node_column_first(index < other_index ? node : other);
    struct window_node *right = window_node_column_first(index < other_index ? other : node);

    // NOTE: the leaves stay where they are and their windows move, so remember the windows.
    uint32_t *left_list = NULL, *right_list = NULL;
    for_each_in_column(member, left)  ts_buf_push(left_list, member->window_order[0]);
    for_each_in_column(member, right) ts_buf_push(right_list, member->window_order[0]);

    struct window_node *before_right = window_node_find_prev_leaf(right);
    uint32_t after_id = before_right == window_node_column_last(left) ? 0 : before_right->window_order[0];

    for (int i = 0; i < ts_buf_len(right_list); ++i) {
        view_linear_move_node(view, right_list[i], left_list[0], true);
    }

    for (int i = 0; after_id && i < ts_buf_len(left_list); ++i) {
        view_linear_move_node(view, left_list[i], after_id, false);
        after_id = left_list[i];
    }

    return true;
}

void view_scroll_reset_columns(struct view *view)
{
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        node->zoom = NULL;
        for (int i = 0; i < node->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
            if (!window) continue;
            window->column_width = 0;
            window->column_height = 0;
            window->is_zoom_peek = false;
        }
    }
}

//
// NOTE: every window but the first one has two places, up in the hand and down past the expanded one, which are the same
// distance (travel) apart. The scroll offset moves them up one after the other: at a multiple of the travel, the window
// with that index is the expanded one.
//
struct accordion_shape
{
    int count;
    int ribbon;
    int gap;
    float expanded;
    float travel;
};

static struct accordion_shape view_accordion_shape(struct view *view)
{
    struct accordion_shape shape = { .count = view_linear_leaf_state(view, 0, NULL) };
    shape.gap    = shape.count > 1 ? window_node_get_gap(view) : 0;
    shape.ribbon = max(g_window_manager.accordion_ribbon_width, 0);

    if (shape.count > 1) {
        int max_ribbon = max((int)((view->root->area.h - shape.gap) / shape.count), 0);
        shape.ribbon = min(shape.ribbon, max_ribbon);
    }

    shape.expanded = view->root->area.h - (shape.count - 1) * shape.ribbon - shape.gap;
    shape.travel   = shape.expanded + shape.gap - shape.ribbon;
    return shape;
}

static float accordion_window_y(struct view *view, struct accordion_shape shape, int index, float offset)
{
    float down = clampf_range(index - offset / shape.travel, 0.0f, 1.0f);
    return view->root->area.y + index * shape.ribbon + (index ? roundf(down * shape.travel) : 0.0f);
}

static struct window_node *view_linear_node_at(struct view *view, int index)
{
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (window_node_is_occupied(node) && index-- == 0) return node;
    }

    return NULL;
}

//
// NOTE: windows go past the bottom edge here. That is not possible with a display below, and on a display other than the
// main one macOS takes a window away that is moved while its center is past the edge. A zoomed window covers the others.
//
bool view_scroll_can_track(struct view *view)
{
    if (view->layout == VIEW_SCROLL) return true;
    if (view->layout != VIEW_ACCORDION || window_node_is_leaf(view->root)) return false;

    uint32_t did = view->sid ? space_display_id(view->sid) : 0;
    if ((did && did != CGMainDisplayID()) || view_neighbors(view).below) return false;

    struct accordion_shape shape = view_accordion_shape(view);
    if (shape.count < 2 || shape.travel < 1.0f) return false;

    struct window_node *node = view_linear_node_at(view, view_linear_index(view));
    return node && !node->zoom;
}

static void view_layout_accordion(struct view *view);
static void view_accordion_track(struct view *view, float delta)
{
    struct accordion_shape shape = view_accordion_shape(view);
    if (shape.count < 2 || shape.travel < 1.0f) return;

    view->scroll_tracked_time = read_os_timer();
    view->scroll_offset = clampf_range(view->scroll_offset + delta, 0.0f, (shape.count - 1) * shape.travel);
    view_layout_accordion(view);
}

//
// NOTE: starts from the expanded window, or from where the windows are seen if they are still moving.
//
static bool view_accordion_catch(struct view *view)
{
    struct accordion_shape shape = view_accordion_shape(view);
    if (shape.count < 2 || shape.travel < 1.0f) return false;

    int index = 0;
    float down = 0.0f;
    bool is_sliding = false;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;

        CGRect frame;
        if (index && SLSGetWindowBounds(g_connection, node->window_order[0], &frame) == kCGErrorSuccess) {
            down += clampf_range((frame.origin.y - accordion_window_y(view, shape, index, INFINITY)) / shape.travel, 0.0f, 1.0f);
        }
        is_sliding |= window_manager_is_window_sliding(node->window_order[0]);
        ++index;
    }

    view->scroll_offset = (is_sliding ? shape.count - 1 - down : view_linear_index(view)) * shape.travel;
    if (is_sliding) view_accordion_track(view, 0.0f);
    return is_sliding;
}

//
// NOTE: the expanded window is the one that has focus, so focus goes along if it is on a window of this layout. The
// windows are in order already and move first: giving focus to a window takes a moment, and raising it would cover the
// window that slides off it. Returns the window that should gain focus, or 0.
//
uint32_t view_accordion_expand(struct view *view, int index, float velocity)
{
    struct accordion_shape shape = view_accordion_shape(view);
    struct window_node *node = view_linear_node_at(view, index);
    view->scroll_tracked_time = 0;
    if (!node) return 0;

    float distance = index * shape.travel - view->scroll_offset;
    if (distance * velocity > 0.0f) view->scroll_settle_duration = clampf_range(3.0f * distance / velocity, 0.15f, 0.5f);

    uint32_t result = 0;
    uint32_t focused_id = g_window_manager.focused_window_id;
    struct window_node *focused = view_find_window_node(view, focused_id);

    view->pending_window_id = 0;
    if (!focused) {
        view->linear_window_id = node->window_order[0];
    } else if (focused != node) {
        result = node->window_order[0];
        view->pending_window_id = result;
        view->pending_from_id   = focused_id;
        view->pending_time      = read_os_timer();
    }

    view_layout_accordion(view);
    return result;
}

static int view_accordion_rest_index(struct view *view, float velocity)
{
    struct accordion_shape shape = view_accordion_shape(view);
    if (shape.count < 2 || shape.travel < 1.0f) return 0;

    float position = view->scroll_offset / shape.travel;
    float goal     = roundf(position + velocity * SCROLL_ROLL_SECONDS / shape.travel);

    if (velocity >=  SCROLL_FLICK_VELOCITY) goal = max(goal, floorf(position) + 1.0f);
    if (velocity <= -SCROLL_FLICK_VELOCITY) goal = min(goal, ceilf(position) - 1.0f);
    return (int) clampf_range(goal, 0.0f, shape.count - 1);
}

//
// NOTE: returns the index of the window that is the given number of windows away, and the window.
//
int view_accordion_step(struct view *view, int count, uint32_t *window_id)
{
    int last  = view_linear_leaf_state(view, 0, NULL) - 1;
    int index = max(min(view_linear_index(view) + count, last), 0);
    struct window_node *node = view_linear_node_at(view, index);
    *window_id = node ? node->window_order[0] : 0;
    return index;
}

static void view_layout_accordion(struct view *view)
{
    if (window_node_is_leaf(view->root) && !window_node_is_occupied(view->root)) return;

    struct accordion_shape shape = view_accordion_shape(view);
    int count  = shape.count;
    int ribbon = shape.ribbon;
    int gap    = shape.gap;
    if (!count) return;
    int focused = view_linear_index(view);
    bool below = view_neighbors(view).below;
    bool is_tracked = view_scroll_is_tracked(view) && count > 1 && shape.travel >= 1.0f && !below;

    //
    // NOTE: every window has the height of the expanded one and lies on top of the previous, like a hand of
    // cards; only their position depends on focus, so changing it moves windows without resizing any. The expanded
    // one is where macOS raised it to, and a gap separates it from the windows that follow.
    //

    float expanded = shape.expanded;
    float y = view->root->area.y;
    struct window_node *prev = NULL;
    int i = 0;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        float h = (count == 1) ? view->root->area.h
                : (i == focused) ? expanded
                : ribbon;
        if (h < 0) h = 0;
        node->area.x = view->root->area.x;
        node->area.y = y;
        node->area.w = view->root->area.w;
        node->area.h = h;
        y += i == focused ? h + gap : h;

        view_place_node(node, (struct area) { node->area.x, node->area.y, node->area.w, max(expanded, h) });
        if (is_tracked) {
            // NOTE: a window that moves up goes over the one before it, also over the expanded one.
            node->placed.y = accordion_window_y(view, shape, i, view->scroll_offset);
            if (prev) prev->order_below = node->window_order[0];
        } else if (below && i > focused) {
            // NOTE: no room past the bottom edge, so it stays behind the expanded window with its lower end visible.
            node->placed.y         = node->area.y + node->area.h - node->placed.h;
            node->order_below      = prev->window_order[0];
            node->is_order_forward = true;
        } else if (prev && i != focused + 1) {
            prev->order_below = node->window_order[0];
        }
        prev = node;

        if (node->insert_dir) insert_feedback_show(node);
        ++i;
    }

    if (!is_tracked) view_zoom_linear_window(view, focused);
}

static void window_node_update_tree(struct view *view, struct window_node *node)
{
    if (window_node_is_leaf(node)) {
        if (node->insert_dir) insert_feedback_show(node);
    } else {
        area_make_pair_for_node(view, node);
        window_node_update_tree(view, node->left);
        window_node_update_tree(view, node->right);
    }
}

void window_node_update(struct view *view, struct window_node *node)
{
    if (view_is_linear_layout(view)) {
        if (view->layout == VIEW_SCROLL) view_layout_scroll(view);
        else view_layout_accordion(view);
        return;
    }
    window_node_update_tree(view, window_node_layout_root(node));
}

//
// NOTE: Drop every window in the tree from the managed table. Tiling moved them
// to the below sub-layer and, with purify, removed their shadow. When they stop
// being tiled for good (untile), undo that like every other untile path does, or
// they stay under every normal window and Dock clicks and cmd-tab can not raise
// them. A bsp/stack view that is cleared is re-tiled right away, so it keeps the
// layer: flipping it for every window would make them flash.
//

static void window_node_unmanage_windows(struct window_node *node, bool untile)
{
    if (node->left)  window_node_unmanage_windows(node->left, untile);
    if (node->right) window_node_unmanage_windows(node->right, untile);

    for (int i = 0; i < node->window_count; ++i) {
        uint32_t wid = node->window_list[i];
        window_manager_remove_managed_window(&g_window_manager, wid);
        if (!untile) continue;

        struct window *window = window_manager_find_window(&g_window_manager, wid);
        if (!window) continue;

        window_manager_adjust_layer(window, LAYER_NORMAL);
        window_manager_purify_window(&g_window_manager, window);
    }
}

static void window_node_destroy(struct window_node *node)
{
    if (node->left)  window_node_destroy(node->left);
    if (node->right) window_node_destroy(node->right);

    for (int i = 0; i < node->window_count; ++i) {
        window_manager_remove_managed_window(&g_window_manager, node->window_list[i]);
    }

    insert_feedback_destroy(node);
    stack_indicator_destroy(node);
    if (g_mouse_state.feedback_node == node) g_mouse_state.feedback_node = NULL;
    free(node);
}

static void window_node_clear_zoom(struct window_node *node)
{
    node->zoom = NULL;

    if (!window_node_is_leaf(node)) {
        window_node_clear_zoom(node->left);
        window_node_clear_zoom(node->right);
    }
}

void window_node_capture_windows(struct window_node *node, struct window_capture **window_list)
{
    if (window_node_is_leaf(node)) {
        for (int i = 0; i < node->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_list[i]);
            if (window) {
                struct area area = node->zoom ? node->zoom->area : window_node_window_area(node);
                ts_buf_push(*window_list, ((struct window_capture) { .window = window, .x = area.x, .y = area.y, .w = area.w, .h = area.h }));
            }
        }
    } else {
        window_node_capture_windows(node->left, window_list);
        window_node_capture_windows(node->right, window_list);
    }
}

//
// NOTE: window_size_learning. A window that is already at its min size and refuses a smaller tile does not
// change size, so no resize event tells us; read the frames back right after they were set instead. The
// layout is redone through an event, as this runs in the middle of whatever is flushing the view.
//
static void window_node_learn_min_sizes(struct view *view, struct window_capture *window_list, int window_count)
{
    if (!view || view->layout != VIEW_BSP) return;

    uint32_t learned_wid = 0;
    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_list[i].window;
        CGRect frame = window_ax_frame(window);
        if (CGRectIsEmpty(frame)) continue;

        // NOTE: a window that refused the frame it was given sends no resize event; keep the frame it really has.
        window->frame = frame;

        if (g_space_manager.window_size_steps &&
            window_settle_size(&window->step_requested_size, &window->step_actual_size, window_list[i].w, window_list[i].h, frame.size)) {
            debug("%s: %s %d settles at %.0fx%.0f when asked for %.0fx%.0f\n", __FUNCTION__, window->application->name, window->id,
                  window->step_actual_size.width, window->step_actual_size.height, window->step_requested_size.width, window->step_requested_size.height);
            learned_wid = window->id;
        }

        if (!g_space_manager.window_size_constraints || !g_space_manager.window_size_learning) continue;

        CGSize learned = window_learn_min_size(window->learned_min_size, window_list[i].w, window_list[i].h, frame.size);
        if (CGSizeEqualToSize(learned, window->learned_min_size)) continue;

        debug("%s: %s %d learned min size %.0fx%.0f (area %.0fx%.0f, frame %.0fx%.0f)\n", __FUNCTION__,
              window->application->name, window->id, learned.width, learned.height,
              window_list[i].w, window_list[i].h, frame.size.width, frame.size.height);
        window->learned_min_size = learned;
        learned_wid = window->id;
    }

    if (learned_wid) event_loop_post(&g_event_loop, WINDOW_SIZE_LEARNED, (void *)(intptr_t) learned_wid, 0);
}

#define WINDOW_PLACED_MAX_ATTEMPTS 3

//
// NOTE: an application can take a moment to resize its window, and one that refuses sends no event, so look again.
//
static void view_schedule_placed_check(uint32_t wid)
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.3f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, WINDOW_SIZE_LEARNED, (void *)(intptr_t) wid, 0);
    });
}

//
// NOTE: the WindowServer applies a new order of windows a few milliseconds after moves that were sent along with it. A
// window that goes behind another one would show on top of it until then, so it stays past the edge for this long.
//
#define WINDOW_HELD_MS 50.0f

static float window_parked_ms(struct window *window)
{
    return ((float)(read_os_timer() - window->parked_time)) * (1000.0f / (float) read_os_freq());
}

static bool window_is_on_other_display(CGRect frame, uint32_t did)
{
    uint32_t other = 0, count = 0;
    CGGetDisplaysWithPoint(CGPointMake(CGRectGetMidX(frame), CGRectGetMidY(frame)), 1, &other, &count);
    return count && other != did;
}

//
// NOTE: an application that is busy gives its window a size late, and can still do so after it was asked for another
// one. All widths it was asked for a moment ago count for where the window can go (window_slide_bound_x). It takes
// less time than view_schedule_placed_check, which then puts the window where it belongs.
//
#define WINDOW_REQUESTED_WIDTH_MS 250.0f
#define WINDOW_STRAYED_MS 1000.0f

static bool window_was_resized_within(struct window *window, float ms)
{
    float dt = ((float)(read_os_timer() - window->requested_time)) * (1000.0f / (float) read_os_freq());
    return window->requested_time && dt < ms;
}

static bool window_has_requested_width(struct window *window)
{
    return window_was_resized_within(window, WINDOW_REQUESTED_WIDTH_MS);
}

//
// NOTE: a window that gets its size later than expected can still end up on the display next to it for a moment. It was
// not moved there by the user, so its view keeps it and puts it back.
//
bool view_keeps_strayed_window(struct view *view, struct window *window)
{
    if (!view_is_linear_layout(view) || window == g_mouse_state.window) return false;
    if (!window_was_resized_within(window, WINDOW_STRAYED_MS)) return false;

    uint64_t sid = window_space(window->id);
    if (!sid || sid == view->sid || !space_is_visible(sid) || !space_is_visible(view->sid)) return false;

    debug("%s: %s %d strayed to space %lld\n", __FUNCTION__, window->application->name, window->id, sid);
    view_schedule_placed_check(window->id);
    return true;
}

static void window_add_requested_width(struct window *window, float width)
{
    bool has_requested = window_has_requested_width(window);
    window->requested_min_w = has_requested ? min(window->requested_min_w, width) : width;
    window->requested_max_w = has_requested ? max(window->requested_max_w, width) : width;
    window->requested_time  = read_os_timer();
}

// NOTE: the room for a glimpse of the next columns is all that a zoom takes from the width of a column, or gives to it.
static bool view_scroll_can_keep_size(struct view *view, struct area area, CGSize size)
{
    float room = 2 * (g_window_manager.scroll_peek_width + window_node_get_gap(view));
    return size.width <= view->root->area.w && fabs(size.width - area.w) <= room && fabs(size.height - area.h) < 1.0;
}

//
// NOTE: the other windows of a stack belong right behind the one on top. They go along with it when it slides, and are put
// there at once otherwise. Left where they were, they would show at a place that another window has by now.
//
static void view_flush_stacked_windows(struct view *view, struct window_node *node, struct area area, CGRect top_frame, struct window_slide *top, bool top_slides, struct window_slide **slide_list)
{
    uint32_t view_did = view->sid ? space_display_id(view->sid) : 0;

    for (int i = 1; i < node->window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, node->window_order[i]);
        if (!window) continue;

        CGRect frame = window->frame;
        SLSGetWindowBounds(g_connection, window->id, &frame);

        bool same_size = fabs(frame.size.width - area.w) < 1.0 && fabs(frame.size.height - area.h) < 1.0;
        if (same_size || window->placed_size.width != area.w || window->placed_size.height != area.h) window->placed_attempts = 0;
        window->placed_size = CGSizeMake(area.w, area.h);

        struct window_slide slide = *top;
        slide.wid = window->id;

        bool is_elsewhere = view_did && window_is_on_other_display(frame, view_did);
        if (is_elsewhere || (!same_size && window->placed_attempts < WINDOW_PLACED_MAX_ATTEMPTS)) {
            float max_x = view->root->area.x + view->root->area.w - area.w;
            float fit_x = max(min(area.x, max_x), view->root->area.x);
            float fit_y = view->layout == VIEW_SCROLL ? node->area.y : view->root->area.y;
            if (slide.is_bounded) fit_x = window_slide_bound_x(&slide, fit_x, frame.size.width);

            window_manager_set_window_frame(window, fit_x, fit_y, area.w, area.h);
            window_add_requested_width(window, area.w);
            if (!is_elsewhere) ++window->placed_attempts;
            if (!same_size) view_schedule_placed_check(window->id);
        }

        if (!top_slides) {
            slide.is_jump = true;
            slide.is_held = false;
        }

        CGPoint place = top_slides ? CGPointMake(area.x, area.y) : top_frame.origin;
        bool in_place = fabs(frame.origin.x - place.x) < 1.0 && fabs(frame.origin.y - place.y) < 1.0;
        if (!in_place || !same_size || is_elsewhere || window->is_parked != node->is_parked) ts_buf_push(*slide_list, slide);

        if (node->is_parked && !window->is_parked) window->parked_time = read_os_timer();
        window->is_parked    = node->is_parked;
        window->parked_x     = node->parked_x;
        window->placed_x     = area.x;
        window->placed_y     = area.y;
        window->frame.origin = CGPointMake(area.x, area.y);
    }
}

//
// NOTE: a change of focus lays out the whole view again, but only moves windows, so the windows themselves are
// moved through the scripting-addition instead of animating a picture of them: they keep their shadow and corners,
// and can go past the edge of the display. A window that is where it should be, or that refused the same size
// before, is left alone.
//
static void view_flush_linear(struct view *view)
{
    struct window_slide *slide_list = NULL;
    uint32_t view_did = view->sid ? space_display_id(view->sid) : 0;

    //
    // NOTE: macOS gives a window that is moved while its center is on no display to the main one, and with that to
    // another space. Every step of a slide is such a move, so on other displays these windows go in a single one.
    //
    bool is_other_display = view_did && view_did != CGMainDisplayID();
    CGRect bounds = view_did ? CGDisplayBounds(view_did) : CGRectNull;
    struct view_neighbors neighbors = view_neighbors(view);

    //
    // NOTE: while fingers move the row the order only changes when a column comes into view or leaves it, and every
    // window follows at once.
    //
    bool is_tracked = view_scroll_is_tracked(view);
    uint64_t order_hash = view_scroll_order_hash(view);
    g_linear_order_list = NULL;
    if (!is_tracked || view->scroll_order_hash != order_hash) view_order_linear_windows(view);
    struct window_order *order_list = g_linear_order_list;
    view->scroll_order_hash = is_tracked ? order_hash : 0;

    float duration = view->scroll_settle_duration;
    view->scroll_settle_duration = 0;

    //
    // NOTE: activating an application can raise its other windows as well, after this. Put them back in order.
    //
    uint32_t focused_id = g_window_manager.focused_window_id;
    if (view->ordered_window_id != focused_id) {
        view->ordered_window_id = focused_id;
        if (view_find_window_node(view, focused_id)) view_schedule_placed_check(focused_id);
    }

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        struct window *window = window_node_is_occupied(node) ? window_manager_find_window(&g_window_manager, node->window_order[0]) : NULL;
        if (!window) continue;

        struct area area = window_node_window_area(node);
        CGRect frame = window->frame;
        SLSGetWindowBounds(g_connection, window->id, &frame);

        //
        // NOTE: the application may have moved the window as it gained focus. It still slides from where it was seen.
        //
        bool is_pulled = view_did && window->placed_size.width && is_pulled_to_display_edge(bounds, window->placed_x, frame);
        float seen_x   = window->placed_x;

        if (node->keeps_size && view_scroll_can_keep_size(view, area, frame.size)) area.w = frame.size.width;

        bool same_size = fabs(frame.size.width - area.w) < 1.0 && fabs(frame.size.height - area.h) < 1.0;
        if (window->placed_size.width != area.w || window->placed_size.height != area.h) {
            window->placed_size     = CGSizeMake(area.w, area.h);
            window->placed_attempts = 0;
        }
        if (same_size) window->placed_attempts = 0;

        struct window_slide slide = {
            .wid        = window->id,
            .duration   = duration,
            .to_x       = node->is_parked ? node->parked_x : area.x,
            .to_y       = node->is_parked ? node->area.y : area.y,
            .end_x      = area.x,
            .end_y      = area.y,
            .w          = area.w,
            .h          = area.h,
            .is_bounded = neighbors.left || neighbors.right,
            .min_center = neighbors.left  ? CGRectGetMinX(bounds) : -INFINITY,
            .max_center = neighbors.right ? CGRectGetMaxX(bounds) : INFINITY,
            .min_w      = area.w,
            .max_w      = area.w
        };

        if (slide.is_bounded && window_has_requested_width(window)) {
            slide.min_w = min(slide.min_w, window->requested_min_w);
            slide.max_w = max(slide.max_w, window->requested_max_w);
            if (window_slide_bound_x(&slide, area.x, area.w) != area.x) view_schedule_placed_check(window->id);
        }

        //
        // NOTE: macOS limits the size of a window to what fits on the display from where the window is, so it is
        // resized at a place where all of it fits, before it goes to its own. A window that comes from another
        // display can still be limited by that one for a moment, so it takes a few attempts to tell that the
        // application does not want the size.
        //
        bool is_elsewhere = view_did && window_is_on_other_display(frame, view_did);
        if (is_elsewhere || (!same_size && window->placed_attempts < WINDOW_PLACED_MAX_ATTEMPTS)) {
            float max_x = view->root->area.x + view->root->area.w - area.w;
            float fit_x = max(min(area.x, max_x), view->root->area.x);
            float fit_y = view->layout == VIEW_SCROLL ? node->area.y : view->root->area.y;

            // NOTE: it is given its size where it is, so it has to be where the center stays on the display with both.
            if (slide.is_bounded && !is_elsewhere) {
                window_manager_cancel_window_slide(window->id);
                SLSGetWindowBounds(g_connection, window->id, &frame);

                fit_x = window_slide_bound_x(&slide, fit_x, frame.size.width);
                if (window_slide_bound_x(&slide, frame.origin.x, frame.size.width) != frame.origin.x) {
                    // NOTE: the application may not know yet where its window is. It ignores a move to where it thinks the
                    // window is, and gives it a size at that place, so both the window and the application are told.
                    slide.x = fit_x;
                    slide.y = fit_y;
                    scripting_addition_move_window_list(&slide, 1);
                    window_manager_move_window(window, slide.x, slide.y);
                }
            }
            window_manager_set_window_frame(window, fit_x, fit_y, area.w, area.h);
            window_add_requested_width(window, area.w);
            if (is_elsewhere) SLSGetWindowBounds(g_connection, window->id, &frame);
            else              ++window->placed_attempts;
            if (!same_size) view_schedule_placed_check(window->id);
        } else if (!same_size && view->layout == VIEW_SCROLL && !node->is_zoomed) {
            // NOTE: it kept its size after every attempt, so make room for it. A window alone in its column has all of the height.
            CGSize learned = window_learn_min_size(window->learned_min_size, area.w, area.h, frame.size);
            if (area.h >= view->root->area.h) learned.height = window->learned_min_size.height;
            if (learned.width > window->learned_min_size.width || learned.height > window->learned_min_size.height) {
                debug("%s: %s %d does not get smaller than %.0f x %.0f\n", __FUNCTION__, window->application->name, window->id, learned.width, learned.height);
                window->learned_min_size.width  = max(window->learned_min_size.width,  learned.width);
                window->learned_min_size.height = max(window->learned_min_size.height, learned.height);
                event_loop_post(&g_event_loop, WINDOW_SIZE_LEARNED, (void *)(intptr_t) window->id, 0);
            }
        }

        slide.from_x = window->is_parked ? window->parked_x : is_pulled ? seen_x : frame.origin.x;
        slide.from_y = window->is_parked ? node->area.y : frame.origin.y;

        // NOTE: one that stays covered must not show while the column that covers it moves.
        slide.is_jump = window->is_parked && node->is_parked && node->parked_x != node->area.x;

        if (is_other_display) {
            float half = 0.5f * area.w;
            float low  = min(slide.from_x, min(slide.to_x, slide.end_x)) + half;
            float high = max(slide.from_x, max(slide.to_x, slide.end_x)) + half;
            slide.is_jump |= low <= CGRectGetMinX(bounds) || high >= CGRectGetMaxX(bounds);
        }

        slide.is_jump |= is_tracked;

        if (node->is_parked && !window->is_parked) window->parked_time = read_os_timer();
        if (node->is_parked && (is_tracked || g_window_manager.layout_animation_duration <= 0.0f) && window_parked_ms(window) < WINDOW_HELD_MS) {
            slide.is_jump  = false;
            slide.is_held  = true;
            slide.duration = (WINDOW_HELD_MS - window_parked_ms(window)) / 1000.0f;

            // NOTE: on other displays it can not go past the edge, so it stays where it is.
            if (is_other_display) {
                slide.to_x = frame.origin.x;
                slide.to_y = frame.origin.y;
            }
        }

        bool same_origin = fabs(frame.origin.x - area.x) < 1.0 && fabs(frame.origin.y - area.y) < 1.0;

        //
        // NOTE: the application moved a window that is out of view. It goes back without a slide, which would show it. One
        // that does so every time is left where it wants to be.
        //
        bool was_there = window->is_parked && node->is_parked && window->parked_x == node->parked_x && window->placed_x == area.x && window->placed_y == area.y;
        if (!was_there || same_origin) window->parked_attempts = 0;
        if (was_there && !same_origin && same_size && !is_elsewhere && !is_tracked && !window_manager_is_window_sliding(window->id)) {
            if (window->parked_attempts >= WINDOW_PLACED_MAX_ATTEMPTS) continue;
            ++window->parked_attempts;
            slide.is_jump = true;
        }

        bool slides = !same_origin || !same_size || is_elsewhere || window->is_parked != node->is_parked || is_tracked;
        if (slides) ts_buf_push(slide_list, slide);
        view_flush_stacked_windows(view, node, area, frame, &slide, slides, &slide_list);

        window->is_parked    = node->is_parked;
        window->parked_x     = node->parked_x;
        window->placed_x     = area.x;
        window->placed_y     = area.y;
        window->frame.origin = CGPointMake(area.x, area.y);
    }

    if (!order_list && !slide_list) return;

    bool result = window_manager_slide_windows(order_list, ts_buf_len(order_list), slide_list, ts_buf_len(slide_list));
    if (result) {
        g_linear_order_failed = false;
        return;
    }

    //
    // NOTE: windows that are not in order would cover each other where they are parked, so none is.
    //
    g_linear_order_failed = true;
    view->scroll_order_hash = 0;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node) || !node->is_parked) continue;

        node->is_parked = false;
        node->placed.x  = node->parked_x;
        node->placed.y  = node->area.y;

        for (int i = 0; i < node->window_count; ++i) {
            struct window *window = window_manager_find_window(&g_window_manager, node->window_order[i]);
            if (!window) continue;

            window->is_parked    = false;
            window->placed_x     = node->placed.x;
            window->placed_y     = node->placed.y;
            window->frame.origin = CGPointMake(node->placed.x, node->placed.y);
        }
    }

    for (int i = 0; i < ts_buf_len(slide_list); ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, slide_list[i].wid);
        window_manager_set_window_frame(window, slide_list[i].to_x, slide_list[i].to_y, slide_list[i].w, slide_list[i].h);
    }
}

void window_node_flush(struct window_node *node)
{
    node = window_node_layout_root(node);

    struct view *view = window_node_find_view(node);
    if (view && view_is_linear_layout(view)) {
        view_flush_linear(view);
        return;
    }

    struct window_capture *window_list = NULL;
    window_node_capture_windows(node, &window_list);
    if (window_list) {
        window_manager_animate_window_list(window_list, ts_buf_len(window_list));

        //
        // NOTE: an animation only moves proxies of the windows; their real frames are set before it starts,
        // so they are read back right away with or without one.
        //
        bool read_back = (g_space_manager.window_size_constraints && g_space_manager.window_size_learning) || g_space_manager.window_size_steps;
        if (read_back) {
            window_node_learn_min_sizes(window_node_find_view(node), window_list, ts_buf_len(window_list));
        }
    }
    window_node_update_stack_indicators(window_node_find_view(node), node);
}

void window_node_flush_direct(struct window_node *node)
{
    node = window_node_layout_root(node);

    struct view *view = window_node_find_view(node);
    if (view && view_is_linear_layout(view)) {
        view_flush_linear(view);
        return;
    }

    struct window_capture *window_list = NULL;
    window_node_capture_windows(node, &window_list);
    if (window_list) {
        int window_count = ts_buf_len(window_list);
        for (int i = 0; i < window_count; ++i) {
            struct window *window = window_list[i].window;
            if (window->frame.origin.x != window_list[i].x ||
                window->frame.origin.y != window_list[i].y ||
                window->frame.size.width != window_list[i].w ||
                window->frame.size.height != window_list[i].h) {
                window_manager_set_window_frame(window, window_list[i].x, window_list[i].y, window_list[i].w, window_list[i].h);
                window->frame = (CGRect){{window_list[i].x, window_list[i].y}, {window_list[i].w, window_list[i].h}};
            }
        }
    }

    window_node_update_stack_indicators(window_node_find_view(node), node);
}

bool window_node_contains_window(struct window_node *node, uint32_t window_id)
{
    for (int i = 0; i < node->window_count; ++i) {
        if (node->window_list[i] == window_id) return true;
    }

    return false;
}

int window_node_index_of_window(struct window_node *node, uint32_t window_id)
{
    for (int i = 0; i < node->window_count; ++i) {
        if (node->window_list[i] == window_id) return i;
    }

    return 0;
}

void window_node_swap_window_list(struct window_node *a_node, struct window_node *b_node)
{
    uint32_t tmp_window_list[NODE_MAX_WINDOW_COUNT];
    uint32_t tmp_window_order[NODE_MAX_WINDOW_COUNT];
    uint32_t tmp_window_count;

    //
    // NOTE: the width of a column goes along with its window, also when it is zoomed. The windows still belong to the view
    // they come from, so look at the views before they change places.
    //

    struct view *a_view = a_node->zoom || b_node->zoom ? window_node_find_view(window_node_find_root(a_node)) : NULL;
    struct view *b_view = a_view ? window_node_find_view(window_node_find_root(b_node)) : NULL;
    bool keeps_zoom = a_view && b_view && a_view->layout == VIEW_SCROLL && b_view->layout == VIEW_SCROLL;
    struct window_node *a_zoom = keeps_zoom && b_node->zoom ? a_view->root : NULL;
    struct window_node *b_zoom = keeps_zoom && a_node->zoom ? b_view->root : NULL;

    memcpy(tmp_window_list, a_node->window_list, sizeof(uint32_t) * a_node->window_count);
    memcpy(tmp_window_order, a_node->window_order, sizeof(uint32_t) * a_node->window_count);
    tmp_window_count = a_node->window_count;

    memcpy(a_node->window_list, b_node->window_list, sizeof(uint32_t) * b_node->window_count);
    memcpy(a_node->window_order, b_node->window_order, sizeof(uint32_t) * b_node->window_count);
    a_node->window_count = b_node->window_count;

    memcpy(b_node->window_list, tmp_window_list, sizeof(uint32_t) * tmp_window_count);
    memcpy(b_node->window_order, tmp_window_order, sizeof(uint32_t) * tmp_window_count);
    b_node->window_count = tmp_window_count;

    a_node->zoom = a_zoom;
    b_node->zoom = b_zoom;

    insert_feedback_rekey(a_node);
    insert_feedback_rekey(b_node);
}

struct window_node *window_node_find_first_leaf(struct window_node *root)
{
    struct window_node *node = root;
    while (node && !window_node_is_leaf(node)) {
        node = node->left;
    }
    return node;
}

struct window_node *window_node_find_last_leaf(struct window_node *root)
{
    struct window_node *node = root;
    while (node && !window_node_is_leaf(node)) {
        node = node->right;
    }
    return node;
}

struct window_node *window_node_find_prev_leaf(struct window_node *node)
{
    if (!node->parent) return NULL;

    if (window_node_is_left_child(node)) {
        return window_node_find_prev_leaf(node->parent);
    }

    if (window_node_is_leaf(node->parent->left)) {
        return node->parent->left;
    }

    return window_node_find_last_leaf(node->parent->left->right);
}

struct window_node *window_node_find_next_leaf(struct window_node *node)
{
    if (!node->parent) return NULL;

    if (window_node_is_right_child(node)) {
        return window_node_find_next_leaf(node->parent);
    }

    if (window_node_is_leaf(node->parent->right)) {
        return node->parent->right;
    }

    return window_node_find_first_leaf(node->parent->right->left);
}

void window_node_rotate(struct window_node *node, int degrees)
{
    if (window_node_is_leaf(node)) return;

    if ((degrees ==  90 && node->split == SPLIT_Y) ||
        (degrees == 270 && node->split == SPLIT_X) ||
        (degrees == 180)) {
        struct window_node *temp = node->left;
        node->left  = node->right;
        node->right = temp;
        node->ratio = 1 - node->ratio;
    }

    if (degrees != 180) {
        if (node->split == SPLIT_X) {
            node->split = SPLIT_Y;
            node->split_override = true;
        } else if (node->split == SPLIT_Y) {
            node->split = SPLIT_X;
            node->split_override = true;
        }
    }

    if (!window_node_is_leaf(node)) {
        window_node_rotate(node->left, degrees);
        window_node_rotate(node->right, degrees);
    }
}

struct window_node *window_node_mirror(struct window_node *node, enum window_node_split axis)
{
    if (!window_node_is_leaf(node)) {
        struct window_node *left = window_node_mirror(node->left, axis);
        struct window_node *right = window_node_mirror(node->right, axis);

        if (node->split == axis) {
            node->left = right;
            node->right = left;
            node->split_override = true;
        }
    }

    return node;
}

struct window_node *window_node_fence(struct window_node *node, int dir)
{
    if (!node) return NULL;

    for (struct window_node *parent = node->parent; parent; parent = parent->parent) {
        if ((dir == DIR_NORTH && parent->split == SPLIT_X && parent->area.y < node->area.y) ||
            (dir == DIR_WEST  && parent->split == SPLIT_Y && parent->area.x < node->area.x) ||
            (dir == DIR_SOUTH && parent->split == SPLIT_X && (parent->area.y + parent->area.h) > (node->area.y + node->area.h)) ||
            (dir == DIR_EAST  && parent->split == SPLIT_Y && (parent->area.x + parent->area.w) > (node->area.x + node->area.w))) {
                return parent;
        }
    }

    return NULL;
}

struct window_node *view_find_min_depth_leaf_node(struct window_node *node)
{
    //
    // NOTE: breadth-first, so the first leaf found is the shallowest. Once the
    // queue is full, the nodes already in it are still checked but their children
    // are not queued, and a tree with no leaf in its first 256 nodes falls back to
    // the first leaf.
    //

    struct window_node *list[256] = { node };

    for (int i = 0, j = 0; i <= j; ++i) {
        if (window_node_is_leaf(list[i])) {
            return list[i];
        }

        if (j + 2 < (int) array_count(list)) {
            list[++j] = list[i]->left;
            list[++j] = list[i]->right;
        }
    }

    return window_node_find_first_leaf(node);
}

static inline bool area_is_in_direction(struct area *r1, CGPoint r1_max, struct area *r2, CGPoint r2_max, int direction)
{
    if (direction == DIR_NORTH && r1_max.y <= r2->y) return false;
    if (direction == DIR_EAST  && r2_max.x <= r1->x) return false;
    if (direction == DIR_SOUTH && r2_max.y <= r1->y) return false;
    if (direction == DIR_WEST  && r1_max.x <= r2->x) return false;

    if (direction == DIR_NORTH || direction == DIR_SOUTH) {
        return ((r2_max.x >  r1->x && r2_max.x <= r1_max.x) ||
                (r2->x    <  r1->x && r2_max.x >  r1_max.x) ||
                (r2->x    >= r1->x && r2->x    <  r1_max.x));
    }

    if (direction == DIR_EAST || direction == DIR_WEST) {
        return ((r2_max.y >  r1->y && r2_max.y <= r1_max.y) ||
                (r2->y    <  r1->y && r2_max.y >  r1_max.y) ||
                (r2->y    >= r1->y && r2->y    <  r1_max.y));
    }

    return false;
}

static inline int area_distance_in_direction(struct area *r1, CGPoint r1_max, struct area *r2, CGPoint r2_max, int direction)
{
    switch (direction) {
    case DIR_NORTH: {
        return r2_max.y > r1->y ? r2_max.y - r1->y : r1->y - r2_max.y;
    } break;
    case DIR_EAST: {
        return r2->x < r1_max.x ? r1_max.x - r2->x : r2->x - r1_max.x;
    } break;
    case DIR_SOUTH: {
        return r2->y < r1_max.y ? r1_max.y - r2->y : r2->y - r1_max.y;
    } break;
    case DIR_WEST: {
        return r2_max.x > r1->x ? r2_max.x - r1->x : r1->x - r2_max.x;
    } break;
    }

    return INT_MAX;
}

static struct window_node *view_find_window_node_in_direction_with_window_list(struct view *view, struct window_node *source, int direction, uint32_t *window_list, int window_count)
{
    int best_distance = INT_MAX;
    int best_rank = INT_MAX;
    struct window_node *best_node = NULL;

    //
    // NOTE: a zoomed column in the scroll layout fills the row and moves its neighbours
    // aside, so it does not cover them. BSP and accordion zooms do cover their neighbours.
    //

    bool respects_zoom = view->layout != VIEW_SCROLL;
    struct window_node *source_zoom = respects_zoom ? window_node_shown_zoom(source) : NULL;
    struct window_node *ignored_zoom = NULL;

search:;
    struct area source_area = source_zoom ? source_zoom->area : source->area;
    CGPoint source_area_max = area_max_point(source_area);

    for (struct window_node *target = window_node_find_first_leaf(view->root); target; target = window_node_find_next_leaf(target)) {
        if (source == target) continue;

        struct window_node *target_zoom = respects_zoom ? window_node_shown_zoom(target) : NULL;
        if (target_zoom == view->root) return target;
        if (respects_zoom && window_node_is_occluded_by_other_zoom(view, target, ignored_zoom)) continue;

        struct area target_area = target_zoom ? target_zoom->area : target->area;
        CGPoint target_area_max = area_max_point(target_area);
        if (area_is_in_direction(&source_area, source_area_max, &target_area, target_area_max, direction)) {
            int distance = area_distance_in_direction(&source_area, source_area_max, &target_area, target_area_max, direction);
            int rank = window_manager_find_rank_of_window_in_list(target->window_order[0], window_list, window_count);
            if ((distance < best_distance) || (distance == best_distance && rank < best_rank)) {
                best_node = target;
                best_distance = distance;
                best_rank = rank;
            }
        }
    }

    //
    // NOTE: nothing is visible beside a zoomed window on that side, which is always so for one that fills the
    // space. Search again from its own tile, or there would be no way to leave it by direction.
    //

    if (!best_node && source_zoom) {
        source_zoom = NULL;
        ignored_zoom = source;
        goto search;
    }

    return best_node;
}

struct window_node *view_find_window_node_in_direction(struct view *view, struct window_node *source, int direction)
{
    int window_count;
    uint32_t *window_list = space_window_list(view->sid, &window_count, false);
    if (!window_list) return NULL;

    return view_find_window_node_in_direction_with_window_list(view, source, direction, window_list, window_count);
}

struct window_node *view_find_window_node(struct view *view, uint32_t window_id)
{
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (window_node_contains_window(node, window_id)) return node;
    }

    return NULL;
}

bool view_swap_node_window(struct view *view, uint32_t old_wid, uint32_t new_wid)
{
    struct window_node *node = view_find_window_node(view, old_wid);
    if (!node) return false;

    bool rekey = node->window_order[0] == old_wid;
    if (view->insertion_point == old_wid) view->insertion_point = new_wid;

    window_copy_column(window_manager_find_window(&g_window_manager, old_wid), window_manager_find_window(&g_window_manager, new_wid));
    for (int i = 0; i < node->window_count; ++i) {
        if (node->window_list[i]  == old_wid) node->window_list[i]  = new_wid;
        if (node->window_order[i] == old_wid) node->window_order[i] = new_wid;
    }

    if (rekey) insert_feedback_rekey(node);

    return true;
}

static struct window_node *window_node_detach_leaf(struct view *view, struct window_node *node)
{
    struct window_node *parent = node->parent;
    struct window_node *child  = window_node_is_right_child(node)
                               ? parent->left
                               : parent->right;

    memcpy(parent->window_list, child->window_list, sizeof(uint32_t) * child->window_count);
    memcpy(parent->window_order, child->window_order, sizeof(uint32_t) * child->window_count);
    parent->window_count = child->window_count;

    bool child_is_internal = !window_node_is_leaf(child);
    if (child_is_internal) {
        parent->split = child->split;
        parent->split_override = child->split_override;
        parent->ratio = child->ratio;
        parent->child = child->child;
    } else {
        parent->split = SPLIT_NONE;
        parent->split_override = false;
        parent->ratio = 0.0f;
        parent->child = CHILD_NONE;
    }

    parent->left      = NULL;
    parent->right     = NULL;
    parent->zoom      = !g_space_manager.window_zoom_persist
                      ? NULL
                      : !child->zoom
                      ? NULL
                      : child->zoom == parent
                      ? parent->parent
                      : view->root;

    if (child->insert_dir) {
        parent->feedback_window = child->feedback_window;
        parent->insert_dir      = child->insert_dir;
        if (!child_is_internal) {
            parent->split = child->split;
            parent->split_override = child->split_override;
            parent->child = child->child;
        }
        insert_feedback_show(parent);
        insert_feedback_rekey(parent);
    } else {
        insert_feedback_destroy(child);
    }

    stack_indicator_destroy(child);

    if (child_is_internal) {
        parent->left          = child->left;
        parent->left->parent  = parent;
        parent->left->zoom    = !g_space_manager.window_zoom_persist
                              ? NULL
                              : !child->left->zoom
                              ? NULL
                              : child->left->zoom == child
                              ? parent
                              : view->root;

        parent->right         = child->right;
        parent->right->parent = parent;
        parent->right->zoom   = !g_space_manager.window_zoom_persist
                              ? NULL
                              : !child->right->zoom
                              ? NULL
                              : child->right->zoom == child
                              ? parent
                              : view->root;

        if (!g_space_manager.window_zoom_persist) {
            window_node_clear_zoom(parent);
        }

        if (!view_is_linear_layout(view)) window_node_update(view, parent);
    } else if (g_space_manager.window_size_constraints) {
        // NOTE: the limits of the window that is gone may have moved splits anywhere above it.
        if (!view_is_linear_layout(view)) window_node_update(view, parent);
    }

    insert_feedback_destroy(node);
    stack_indicator_destroy(node);

    //
    // NOTE: a drag can point at the feedback of either node. The feedback of the
    // surviving child now belongs to its parent.
    //

    if (g_mouse_state.feedback_node == child) g_mouse_state.feedback_node = parent;
    if (g_mouse_state.feedback_node == node)  g_mouse_state.feedback_node = NULL;

    free(child);
    free(node);

    return parent;
}

static void window_node_remap_zoom(struct window_node *node, struct window_node *old_root, struct window_node *new_root)
{
    if (!node) return;
    if (node->zoom == old_root) node->zoom = new_root;
    if (!window_node_is_leaf(node)) {
        window_node_remap_zoom(node->left, old_root, new_root);
        window_node_remap_zoom(node->right, old_root, new_root);
    }
}

static bool view_tree_contains_pointer(struct window_node *root, struct window_node *target)
{
    if (!root || !target) return false;
    if (root == target) return true;
    if (window_node_is_leaf(root)) return false;
    return view_tree_contains_pointer(root->left, target) || view_tree_contains_pointer(root->right, target);
}

struct window_node *view_remove_window_node(struct view *view, struct window *window)
{
    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    if (node->window_count > 1) {
        bool removed_entry = false;
        bool removed_order = false;
        for (int i = 0; i < node->window_count; ++i) {
            if (!removed_entry && node->window_list[i] == window->id) {
                memmove(node->window_list + i, node->window_list + i + 1, sizeof(uint32_t) * (node->window_count - i - 1));
                removed_entry = true;
            }
            if (!removed_order && node->window_order[i] == window->id) {
                memmove(node->window_order + i, node->window_order + i + 1, sizeof(uint32_t) * (node->window_count - i - 1));
                removed_order = true;
            }
        }
        assert(removed_entry);
        assert(removed_order);
        --node->window_count;
        if (node->window_order[0] != node->feedback_window.wid) insert_feedback_rekey(node);
        stack_indicator_update(view, node);
        if (view->insertion_point == window->id) {
            view->insertion_point = node->window_order[0];
        }
        return NULL;
    }

    if (node == view->root) {
        view->insertion_point = 0;
        insert_feedback_destroy(node);
        stack_indicator_destroy(node);
        memset(node, 0, sizeof(struct window_node));
        view->master_layout_valid = false;
        view_update(view);
        return NULL;
    }

    struct window_node *master = view_master_leaf_node(view);
    bool removing_master = master && node == master;
    uint32_t master_wid = (master && master->window_count > 0) ? master->window_order[0] : 0;

    if (view_is_master_layout(view) && removing_master) {
        enum master_side side = view_effective_master_side(view);
        if (side == MASTER_SIDE_CENTER && view_master_center_active(view)) {
            struct window_node *left_stack = view->root->left;
            struct window_node *right_stack = view->root->right ? view->root->right->right : NULL;
            struct window_node *promoted = left_stack ? window_node_find_first_leaf(left_stack) : NULL;
            if (!promoted && right_stack) promoted = window_node_find_first_leaf(right_stack);
            uint32_t promoted_wid = (promoted && promoted->window_count > 0) ? promoted->window_order[0] : 0;
            if (window_node_contains_window(node, view->insertion_point)) view->insertion_point = 0;
            view_clear_pending_insertion(view, promoted);
            window_node_detach_leaf(view, node);
            view->master_layout_valid = false;
            view_ensure_master_layout_internal(view, promoted_wid);
            if (view->auto_balance != SPLIT_NONE) {
                view_balance_window_tree(view, view->auto_balance);
                view_update(view);
                return view->root;
            }
            view_update(view);
            return view->root;
        }
        struct window_node *stack = view_master_stack_root(view);
        if (side != MASTER_SIDE_CENTER && stack && stack != view->root && !window_node_is_leaf(stack)) {
            struct window_node *promoted = window_node_find_first_leaf(stack);
            uint32_t window_list[NODE_MAX_WINDOW_COUNT];
            uint32_t window_order[NODE_MAX_WINDOW_COUNT];
            int window_count = promoted->window_count;
            memcpy(window_list, promoted->window_list, sizeof(uint32_t) * window_count);
            memcpy(window_order, promoted->window_order, sizeof(uint32_t) * window_count);
            bool promoted_was_zoomed = g_space_manager.window_zoom_persist && promoted->zoom != NULL;
            if (window_node_contains_window(node, view->insertion_point)) view->insertion_point = 0;
            view_clear_pending_insertion(view, promoted);
            node->insert_dir = 0;
            node->split = SPLIT_NONE;
            node->split_override = false;
            node->child = CHILD_NONE;
            insert_feedback_destroy(node);
            stack_indicator_destroy(node);
            if (g_mouse_state.feedback_node == node) g_mouse_state.feedback_node = NULL;
            window_node_detach_leaf(view, promoted);
            memcpy(node->window_list, window_list, sizeof(uint32_t) * window_count);
            memcpy(node->window_order, window_order, sizeof(uint32_t) * window_count);
            node->window_count = window_count;
            node->ratio = 0;
            node->zoom = promoted_was_zoomed ? view->root : NULL;
            if (view->auto_balance != SPLIT_NONE) view_balance_window_tree(view, view->auto_balance);
            view_update(view);
            stack_indicator_update(view, node);
            view->master_layout_valid = true;
            return node;
        }
    }

    bool removed_left = node->parent->left == node;
    struct window_node *parent = window_node_detach_leaf(view, node);

    if (view->layout == VIEW_BSP && view_effective_split_algorithm(view) == SPLIT_ALGO_SPIRAL) {
        window_node_rotate(parent, removed_left ? 90 : 270);
        window_node_update(view, parent);
    }

    if (view_is_master_layout(view)) {
        view_ensure_master_layout_internal(view, removing_master ? 0 : master_wid);
        view_update(view);
        if (!view_tree_contains_pointer(view->root, parent)) {
            struct window_node *new_master = view_master_leaf_node(view);
            parent = new_master ? new_master : view->root;
        }
    }

    if (view_is_linear_layout(view)) {
        view_update(view);
        return view->root;
    }

    if (view->auto_balance != SPLIT_NONE) {
        view_balance_window_tree(view, view->auto_balance);
    }

    // The cached parent area can predate a change to the usable display bounds
    // (for example the Dock). Refresh it even with auto_balance disabled, or a
    // surviving window keeps that stale width until the space is refreshed.
    // Every node can move when the root bounds change, so flush the whole tree.
    // view_update preserves the user's split ratios; it does not balance them.
    view_update(view);
    return view->root;
}

struct window_node *view_master_stack_root(struct view *view)
{
    if (!view_is_master_layout(view)) return view->root;
    struct window_node *root = view->root;
    if (!root || window_node_is_leaf(root)) return root;
    if (view_master_center_active(view)) return NULL;
    enum master_side side = view_effective_master_side(view);
    if (side == MASTER_SIDE_RIGHT || side == MASTER_SIDE_BOTTOM) {
        return root->left ? root->left : root;
    }
    return root->right ? root->right : root;
}

void view_rotate_master_stack(struct view *view, int degrees)
{
    if (!view_is_master_layout(view)) {
        window_node_rotate(view->root, degrees);
        return;
    }
    if (view_master_center_active(view)) {
        if (view->root && view->root->left) window_node_rotate(view->root->left, degrees);
        if (view->root && view->root->right && view->root->right->right) {
            window_node_rotate(view->root->right->right, degrees);
        }
        return;
    }
    window_node_rotate(view_master_stack_root(view), degrees);
}

void view_mirror_master_stack(struct view *view, enum window_node_split axis)
{
    if (!view_is_master_layout(view)) {
        window_node_mirror(view->root, axis);
        return;
    }
    if (view_master_center_active(view)) {
        if (view->root && view->root->left) window_node_mirror(view->root->left, axis);
        if (view->root && view->root->right && view->root->right->right) {
            window_node_mirror(view->root->right->right, axis);
        }
        return;
    }
    window_node_mirror(view_master_stack_root(view), axis);
}

static void window_node_collect_master_leaves(struct window_node *node, struct window_node **leaves, bool *zoomed, int *index)
{
    if (!node) return;
    if (window_node_is_leaf(node)) {
        leaves[*index] = node;
        zoomed[*index] = node->zoom != NULL;
        node->parent = NULL;
        (*index)++;
        return;
    }
    struct window_node *left = node->left;
    struct window_node *right = node->right;
    window_node_collect_master_leaves(left, leaves, zoomed, index);
    window_node_collect_master_leaves(right, leaves, zoomed, index);
    insert_feedback_destroy(node);
    stack_indicator_destroy(node);
    free(node);
}

static struct window_node *window_node_build_master_stack(struct window_node **leaves, int start, int count, enum window_node_split split)
{
    if (count <= 0) return NULL;
    if (count == 1) {
        leaves[start]->parent = NULL;
        return leaves[start];
    }
    struct window_node *node = calloc(1, sizeof(struct window_node));
    node->split = split;
    node->ratio = 0.0f;
    node->split_override = false;
    int left_count = count / 2;
    node->left = window_node_build_master_stack(leaves, start, left_count, split);
    node->right = window_node_build_master_stack(leaves, start + left_count, count - left_count, split);
    node->left->parent = node;
    node->right->parent = node;
    return node;
}

static void view_rebuild_master_layout(struct view *view, uint32_t master_wid)
{
    struct window_node *old_root = view->root;
    if (!old_root) return;
    struct area area = old_root->area;
    int count = view_master_leaf_count(old_root);
    if (count <= 1) {
        old_root->parent = NULL;
        view->master_layout_valid = true;
        return;
    }

    struct window_node **leaves = calloc(count, sizeof(struct window_node *));
    bool *zoomed = calloc(count, sizeof(bool));
    int index = 0;
    window_node_collect_master_leaves(old_root, leaves, zoomed, &index);

    if (g_mouse_state.feedback_node) {
        bool found = false;
        for (int i = 0; i < count; ++i) {
            if (g_mouse_state.feedback_node == leaves[i]) { found = true; break; }
        }
        if (!found) g_mouse_state.feedback_node = NULL;
    }

    int master_idx = 0;
    if (master_wid) {
        for (int i = 0; i < count; ++i) {
            if (window_node_contains_window(leaves[i], master_wid)) { master_idx = i; break; }
        }
    }
    struct window_node *master_leaf = leaves[master_idx];
    view_clear_pending_insertion(view, master_leaf);
    int slave_count = count - 1;
    struct window_node **slaves = calloc(slave_count, sizeof(struct window_node *));
    int si = 0;
    for (int i = 0; i < count; ++i) {
        if (i != master_idx) slaves[si++] = leaves[i];
    }

    enum master_side side = view_effective_master_side(view);
    struct window_node *new_root = NULL;
    if (side == MASTER_SIDE_CENTER && slave_count >= 2) {
        struct window_node **left_slaves = calloc(slave_count, sizeof(struct window_node *));
        struct window_node **right_slaves = calloc(slave_count, sizeof(struct window_node *));
        int lc = 0, rc = 0;
        for (int i = 0; i < slave_count; ++i) {
            if ((i % 2) == 0) left_slaves[lc++] = slaves[i];
            else right_slaves[rc++] = slaves[i];
        }
        struct window_node *left_stack = window_node_build_master_stack(left_slaves, 0, lc, SPLIT_X);
        struct window_node *right_stack = window_node_build_master_stack(right_slaves, 0, rc, SPLIT_X);
        free(left_slaves);
        free(right_slaves);

        struct window_node *inner = calloc(1, sizeof(struct window_node));
        inner->split = SPLIT_Y;
        inner->ratio = 0.0f;
        inner->split_override = false;
        inner->left = master_leaf;
        inner->right = right_stack;
        if (master_leaf) master_leaf->parent = inner;
        if (right_stack) right_stack->parent = inner;

        new_root = calloc(1, sizeof(struct window_node));
        new_root->split = SPLIT_Y;
        new_root->ratio = 0.0f;
        new_root->split_override = false;
        new_root->left = left_stack;
        new_root->right = inner;
        if (left_stack) left_stack->parent = new_root;
        inner->parent = new_root;
    } else {
        enum master_side shape_side = side == MASTER_SIDE_CENTER ? MASTER_SIDE_LEFT : side;
        enum window_node_split root_axis = (shape_side == MASTER_SIDE_TOP || shape_side == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
        enum window_node_split stack_axis = root_axis == SPLIT_Y ? SPLIT_X : SPLIT_Y;
        struct window_node *stack = window_node_build_master_stack(slaves, 0, slave_count, stack_axis);
        new_root = calloc(1, sizeof(struct window_node));
        new_root->split = root_axis;
        new_root->ratio = 0.0f;
        new_root->split_override = false;
        if (shape_side == MASTER_SIDE_LEFT || shape_side == MASTER_SIDE_TOP) {
            new_root->left = master_leaf;
            new_root->right = stack;
        } else {
            new_root->left = stack;
            new_root->right = master_leaf;
        }
        if (master_leaf) master_leaf->parent = new_root;
        if (stack) stack->parent = new_root;
    }

    new_root->area = area;
    new_root->parent = NULL;
    view->root = new_root;
    for (int i = 0; i < count; ++i) {
        leaves[i]->zoom = (zoomed[i] && g_space_manager.window_zoom_persist) ? new_root : NULL;
    }
    free(slaves);
    free(zoomed);
    free(leaves);
    view->master_layout_valid = true;
    window_node_update(view, new_root);
}

static void view_ensure_master_layout_internal(struct view *view, uint32_t master_wid)
{
    if (!view_is_master_layout(view)) return;
    struct window_node *root = view->root;
    if (!root) return;
    if (window_node_is_leaf(root)) {
        view->master_layout_valid = false;
        return;
    }
    enum master_side side = view_effective_master_side(view);
    if (master_wid == 0 && view->master_layout_valid) {
        struct window_node *existing = view_master_leaf_for_old_side(view, side);
        if (existing && existing->window_count > 0) master_wid = existing->window_order[0];
    }
    int leaves = view_master_leaf_count(root);
    if (side == MASTER_SIDE_CENTER && leaves >= 3) {
        bool shape = root->left && root->right && !window_node_is_leaf(root->right) &&
                     root->right->left && root->right->right &&
                     window_node_is_leaf(root->right->left) &&
                     root->right->left->parent == root->right;
        if (shape && view->master_layout_valid) {
            bool wid_ok = !master_wid || window_node_contains_window(root->right->left, master_wid);
            if (wid_ok) {
                root->split = SPLIT_Y;
                root->split_override = false;
                root->right->split = SPLIT_Y;
                root->right->split_override = false;
                return;
            }
        }
        view_rebuild_master_layout(view, master_wid);
        return;
    }
    enum master_side shape_side = side == MASTER_SIDE_CENTER ? MASTER_SIDE_LEFT : side;
    enum window_node_split axis = (shape_side == MASTER_SIDE_TOP || shape_side == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
    struct window_node *master_child = (shape_side == MASTER_SIDE_RIGHT || shape_side == MASTER_SIDE_BOTTOM) ? root->right : root->left;
    bool shape = root->left && root->right && master_child && window_node_is_leaf(master_child) &&
                 master_child->parent == root && root->left != root->right;
    if (shape && view->master_layout_valid) {
        bool wid_ok = !master_wid || window_node_contains_window(master_child, master_wid);
        if (wid_ok) {
            root->split = axis;
            root->split_override = false;
            if (side == MASTER_SIDE_CENTER) root->ratio = 0.0f;
            return;
        }
    }
    view_rebuild_master_layout(view, master_wid);
}

void view_ensure_master_layout(struct view *view)
{
    view_ensure_master_layout_internal(view, 0);
}

static struct window_node *view_master_leaf_for_old_side(struct view *view, enum master_side old_side)
{
    struct window_node *root = view ? view->root : NULL;
    if (!root) return NULL;
    if (window_node_is_leaf(root)) return root;
    if (old_side == MASTER_SIDE_CENTER) {
        if (root->right && !window_node_is_leaf(root->right) && root->right->left &&
            window_node_is_leaf(root->right->left)) return root->right->left;
        if (root->left && window_node_is_leaf(root->left)) return root->left;
    } else if (old_side == MASTER_SIDE_RIGHT || old_side == MASTER_SIDE_BOTTOM) {
        if (root->right && window_node_is_leaf(root->right)) return root->right;
    } else {
        if (root->left && window_node_is_leaf(root->left)) return root->left;
    }
    return window_node_find_first_leaf(root);
}

static void window_node_set_stack_split(struct window_node *node, enum window_node_split split)
{
    if (!node || window_node_is_leaf(node)) return;
    if (!node->split_override) node->split = split;
    window_node_set_stack_split(node->left, split);
    window_node_set_stack_split(node->right, split);
}

void view_refresh_master_layout_for_side_change(struct view *view, enum master_side old_side)
{
    if (!view_is_master_layout(view)) return;
    struct window_node *root = view->root;
    if (!root || window_node_is_leaf(root)) {
        view->master_layout_valid = false;
        return;
    }

    int leaves = view_master_leaf_count(root);
    enum master_side target_side = view_effective_master_side(view);
    enum master_side old_shape = old_side == MASTER_SIDE_CENTER && leaves < 3 ? MASTER_SIDE_LEFT : old_side;
    enum master_side target_shape = target_side == MASTER_SIDE_CENTER && leaves < 3 ? MASTER_SIDE_LEFT : target_side;
    struct window_node *master = NULL;
    struct window_node *stack = NULL;
    float master_share = g_space_manager.split_ratio;

    if (old_shape != MASTER_SIDE_CENTER) {
        bool master_second = (old_shape == MASTER_SIDE_RIGHT || old_shape == MASTER_SIDE_BOTTOM);
        struct window_node *master_child = master_second ? root->right : root->left;
        struct window_node *stack_child = master_second ? root->left : root->right;
        if (master_child && window_node_is_leaf(master_child) && stack_child &&
            master_child->parent == root && stack_child->parent == root) {
            master = master_child;
            stack = stack_child;
            float root_ratio = in_range_ii(root->ratio, 0.1f, 0.9f) ? root->ratio : g_space_manager.split_ratio;
            master_share = master_second ? 1.0f - root_ratio : root_ratio;
        }
    } else if (root->right && !window_node_is_leaf(root->right) &&
               root->right->left && window_node_is_leaf(root->right->left) &&
               root->right->left->parent == root->right &&
               root->left && root->right->right) {
        struct window_node *inner = root->right;
        master = inner->left;
        struct window_node *left_stack = root->left;
        struct window_node *right_stack = inner->right;
        float default_root_ratio = (1.0f - g_space_manager.split_ratio) * 0.5f;
        float default_inner_ratio = g_space_manager.split_ratio / (g_space_manager.split_ratio + default_root_ratio);
        float root_ratio = in_range_ii(root->ratio, 0.1f, 0.9f) ? root->ratio : default_root_ratio;
        float inner_ratio = in_range_ii(inner->ratio, 0.1f, 0.9f) ? inner->ratio : default_inner_ratio;
        master_share = (1.0f - root_ratio) * inner_ratio;
        if (master_share < 0.1f || master_share > 0.9f) master_share = g_space_manager.split_ratio;

        if (target_shape != MASTER_SIDE_CENTER) {
            enum window_node_split target_root_axis = (target_shape == MASTER_SIDE_TOP || target_shape == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
            enum window_node_split target_stack_axis = target_root_axis == SPLIT_Y ? SPLIT_X : SPLIT_Y;
            struct window_node *combined = calloc(1, sizeof(struct window_node));
            int lc = view_master_leaf_count(left_stack);
            int rc = view_master_leaf_count(right_stack);
            combined->split = target_stack_axis;
            combined->ratio = lc + rc > 0 ? (float)lc / (float)(lc + rc) : 0.0f;
            combined->left = left_stack;
            combined->right = right_stack;
            left_stack->parent = combined;
            right_stack->parent = combined;
            window_node_set_stack_split(left_stack, target_stack_axis);
            window_node_set_stack_split(right_stack, target_stack_axis);

            window_node_remap_zoom(root, inner, root);
            insert_feedback_destroy(inner);
            stack_indicator_destroy(inner);
            free(inner);

            root->split = target_root_axis;
            root->ratio = (target_shape == MASTER_SIDE_RIGHT || target_shape == MASTER_SIDE_BOTTOM) ? 1.0f - master_share : master_share;
            root->split_override = false;
            root->child = CHILD_NONE;
            root->insert_dir = 0;
            if (target_shape == MASTER_SIDE_LEFT || target_shape == MASTER_SIDE_TOP) {
                root->left = master;
                root->right = combined;
            } else {
                root->left = combined;
                root->right = master;
            }
            master->parent = root;
            combined->parent = root;
            root->parent = NULL;
            view->root = root;
            view->master_layout_valid = true;
            return;
        }
    }

    if (!master) {
        uint32_t master_wid = 0;
        struct window_node *old_master = view_master_leaf_for_old_side(view, old_side);
        if (old_master && old_master->window_count > 0) master_wid = old_master->window_order[0];
        view->master_layout_valid = false;
        view_ensure_master_layout_internal(view, master_wid);
        return;
    }

    if (target_shape != MASTER_SIDE_CENTER && old_shape != MASTER_SIDE_CENTER) {
        enum window_node_split target_root_axis = (target_shape == MASTER_SIDE_TOP || target_shape == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
        enum window_node_split target_stack_axis = target_root_axis == SPLIT_Y ? SPLIT_X : SPLIT_Y;
        root->split = target_root_axis;
        root->ratio = (target_shape == MASTER_SIDE_RIGHT || target_shape == MASTER_SIDE_BOTTOM) ? 1.0f - master_share : master_share;
        root->split_override = false;
        root->child = CHILD_NONE;
        root->insert_dir = 0;
        window_node_set_stack_split(stack, target_stack_axis);
        if (target_shape == MASTER_SIDE_LEFT || target_shape == MASTER_SIDE_TOP) {
            root->left = master;
            root->right = stack;
        } else {
            root->left = stack;
            root->right = master;
        }
        master->parent = root;
        stack->parent = root;
        root->parent = NULL;
        view->root = root;
        view->master_layout_valid = true;
        return;
    }

    uint32_t master_wid = master->window_count > 0 ? master->window_order[0] : 0;
    view->master_layout_valid = false;
    view_ensure_master_layout_internal(view, master_wid);
    if (view_master_center_active(view) && view->root && !window_node_is_leaf(view->root) &&
        view->root->right && !window_node_is_leaf(view->root->right)) {
        float m = master_share;
        view->root->ratio = (1.0f - m) * 0.5f;
        view->root->right->ratio = m / (m + (1.0f - m) * 0.5f);
    } else if (view->root && !window_node_is_leaf(view->root)) {
        enum master_side shape = target_side == MASTER_SIDE_CENTER ? MASTER_SIDE_LEFT : target_side;
        view->root->ratio = (shape == MASTER_SIDE_RIGHT || shape == MASTER_SIDE_BOTTOM) ? 1.0f - master_share : master_share;
    }
}

void view_set_master_side_override(struct view *view, enum master_side master_side)
{
    enum master_side old_side = view_effective_master_side(view);
    bool changed = old_side != master_side;
    view_set_flag(view, VIEW_MASTER_SIDE);
    view->master_side = master_side;
    if (view->layout == VIEW_BSP) {
        if (changed && view_effective_split_algorithm(view) == SPLIT_ALGO_MASTER) {
            view_refresh_master_layout_for_side_change(view, old_side);
            if (view->auto_balance != SPLIT_NONE) view_balance_window_tree(view, view->auto_balance);
        }
        view_update(view);
        view_flush(view);
    }
}

static bool window_node_is_descendant_of(struct window_node *node, struct window_node *ancestor)
{
    for (struct window_node *parent = node; parent; parent = parent->parent) {
        if (parent == ancestor) return true;
    }
    return false;
}

struct window_node *view_find_master_stack_leaf(struct view *view)
{
    if (!view_is_master_layout(view) || !view->root) return NULL;
    if (window_node_is_leaf(view->root)) return view->root;
    if (view_master_center_active(view)) {
        struct window_node *left_stack = view->root->left;
        struct window_node *right_stack = view->root->right ? view->root->right->right : NULL;
        struct window_node *leaf = NULL;
        if (g_space_manager.window_insertion_point == INSERT_FIRST) {
            struct window_node *stack = left_stack ? left_stack : right_stack;
            leaf = stack ? window_node_find_first_leaf(stack) : NULL;
        } else if (g_space_manager.window_insertion_point == INSERT_LAST) {
            struct window_node *stack = right_stack ? right_stack : left_stack;
            leaf = stack ? window_node_find_last_leaf(stack) : NULL;
        } else if (g_space_manager.window_insertion_point == INSERT_FOCUSED) {
            leaf = view_find_window_node(view, g_window_manager.focused_window_id);
            if (leaf && !(window_node_is_descendant_of(leaf, left_stack) || window_node_is_descendant_of(leaf, right_stack))) {
                leaf = NULL;
            }
        }
        if (!leaf) {
            struct window_node *stack = left_stack ? left_stack : right_stack;
            if (!stack) stack = right_stack;
            if (stack) leaf = window_node_find_first_leaf(stack);
        }
        return leaf;
    }
    struct window_node *stack = view_master_stack_root(view);
    struct window_node *leaf = NULL;
    if (g_space_manager.window_insertion_point == INSERT_FOCUSED) {
        leaf = view_find_window_node(view, g_window_manager.focused_window_id);
        if (leaf && !window_node_is_descendant_of(leaf, stack)) leaf = NULL;
    } else if (g_space_manager.window_insertion_point == INSERT_FIRST) {
        leaf = window_node_find_first_leaf(stack);
    } else if (g_space_manager.window_insertion_point == INSERT_LAST) {
        leaf = window_node_find_last_leaf(stack);
    }
    if (!leaf) leaf = window_node_find_first_leaf(stack);
    return leaf;
}

void view_stack_window_node(struct window_node *node, struct window *window)
{
    if (node->window_count) window_copy_column(window_manager_find_window(&g_window_manager, node->window_order[0]), window);

    int insert_index = node->window_count;

    for (int i = 0; i < node->window_count; ++i) {
        if (node->window_list[i] == node->window_order[0]) {
            insert_index = i+1;
            break;
        }
    }

    if (insert_index < node->window_count) {
        memmove(node->window_list + insert_index + 1, node->window_list + insert_index, sizeof(uint32_t) * (node->window_count - insert_index));
    }

    node->window_list[insert_index] = window->id;
    memmove(node->window_order + 1, node->window_order, sizeof(uint32_t) * node->window_count);
    node->window_order[0] = window->id;
    ++node->window_count;

    insert_feedback_rekey(node);
    stack_indicator_update(NULL, node);
}

static void view_order_window_after_insert(struct view *view, struct window *window)
{
    if (view->layout != VIEW_BSP && view->layout != VIEW_STACK) return;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return;

    if (node->window_count > 1) {
        if (node->window_order[0] == window->id) {
            scripting_addition_order_window(window->id, 1, node->window_order[1]);
        }

        return;
    }

    if (view->layout != VIEW_BSP || !node->parent) return;

    struct window_node *sibling = window_node_is_left_child(node)
                                ? node->parent->right
                                : node->parent->left;
    if (!sibling || !window_node_is_leaf(sibling) || !sibling->window_count) return;

    scripting_addition_order_window(window->id, 1, sibling->window_order[0]);
}

static struct window_node *view_expand_center_master_layout(struct view *view, struct window *window)
{
    struct window_node *root = view->root;
    if (!root || window_node_is_leaf(root) || !root->left || !root->right ||
        !window_node_is_leaf(root->left) || !window_node_is_leaf(root->right)) return NULL;
    struct window_node *master = root->left;
    struct window_node *left_slave = root->right;
    left_slave->split = SPLIT_NONE;
    left_slave->split_override = false;
    left_slave->child = CHILD_NONE;
    struct window_node *new_leaf = calloc(1, sizeof(struct window_node));
    new_leaf->window_list[0] = window->id;
    new_leaf->window_order[0] = window->id;
    new_leaf->window_count = 1;

    root->split = SPLIT_Y;
    root->ratio = 0.0f;
    root->split_override = false;
    root->child = CHILD_NONE;
    root->insert_dir = 0;
    root->left = master;
    root->right = new_leaf;
    master->parent = root;
    new_leaf->parent = root;

    struct window_node *outer = calloc(1, sizeof(struct window_node));
    outer->area = root->area;
    outer->split = SPLIT_Y;
    outer->ratio = 0.0f;
    outer->split_override = false;
    outer->left = left_slave;
    outer->right = root;
    left_slave->parent = outer;
    root->parent = outer;
    view->root = outer;
    if (g_space_manager.window_zoom_persist) window_node_remap_zoom(outer, root, outer);
    else window_node_clear_zoom(outer);
    window_node_update(view, outer);
    view->master_layout_valid = true;
    return outer;
}

static struct window_node *window_node_wrap_spiral(struct view *view, struct window_node *leaf, struct window *window)
{
    struct window_node *parent = leaf->parent;
    struct window_node *grandparent = parent->parent;

    struct window_node *wrapper = malloc(sizeof(struct window_node));
    memset(wrapper, 0, sizeof(struct window_node));

    struct window_node *new_leaf = malloc(sizeof(struct window_node));
    memset(new_leaf, 0, sizeof(struct window_node));
    new_leaf->parent = wrapper;
    new_leaf->window_list[0] = window->id;
    new_leaf->window_order[0] = window->id;
    new_leaf->window_count = 1;

    enum window_node_split split = parent->split != SPLIT_NONE ? parent->split : window_node_get_split(view, parent);
    float ratio = in_range_ii(parent->ratio, 0.1f, 0.9f) ? parent->ratio : window_node_get_ratio(view, parent);
    parent->split = split;
    parent->ratio = ratio;

    wrapper->split = split;
    wrapper->ratio = ratio;
    wrapper->area = parent->area;
    wrapper->parent = grandparent;
    if (!grandparent) {
        view->root = wrapper;
    } else if (grandparent->left == parent) {
        grandparent->left = wrapper;
    } else {
        grandparent->right = wrapper;
    }

    bool leaf_is_left = parent->left == leaf;
    parent->parent = wrapper;
    if (leaf_is_left) {
        wrapper->left = new_leaf;
        wrapper->right = parent;
        window_node_rotate(parent, 270);
    } else {
        wrapper->left = parent;
        wrapper->right = new_leaf;
        window_node_rotate(parent, 90);
    }

    if (!grandparent) window_node_remap_zoom(parent, parent, wrapper);
    window_node_update(view, wrapper);
    return wrapper;
}

struct window_node *view_add_window_node_with_insertion_point(struct view *view, struct window *window, uint32_t insertion_point)
{
    if (view_is_master_layout(view)) view_ensure_master_layout(view);

    if (!window_node_is_occupied(view->root) &&
        window_node_is_leaf(view->root)) {
        view->root->window_list[0] = window->id;
        view->root->window_order[0] = window->id;
        view->root->window_count = 1;
        return view->root;
    } else if (view->layout == VIEW_BSP || view_is_linear_layout(view)) {
        uint32_t prev_insertion_point = 0;
        struct window_node *leaf = NULL;

        if (insertion_point) {
            prev_insertion_point = view->insertion_point;
            view->insertion_point = insertion_point;
        }

        if (view->insertion_point) {
            leaf = view_find_window_node(view, view->insertion_point);
            view->insertion_point = prev_insertion_point;

            if (leaf) {
                if (window_node_contains_window(leaf, view->insertion_point)) {
                    view->insertion_point = 0;
                }

                //
                // NOTE: a stack holds at most NODE_MAX_WINDOW_COUNT windows. When the
                // stack the window was meant for is full, the window gets a tile of its
                // own next to it instead.
                //
                bool do_stack = leaf->insert_dir == STACK && leaf->window_count < NODE_MAX_WINDOW_COUNT;

                leaf->insert_dir = 0;
                insert_feedback_destroy(leaf);

                if (do_stack) {
                    leaf->split = SPLIT_NONE;
                    leaf->split_override = false;
                    leaf->child = CHILD_NONE;
                    view_stack_window_node(leaf, window);
                    view_order_window_after_insert(view, window);
                    return leaf;
                }
            }
        }

        if (view_is_master_layout(view)) {
            struct window_node *master_leaf = view_master_leaf_node(view);
            if (leaf && master_leaf && leaf == master_leaf && leaf != view->root) {
                leaf->insert_dir = 0;
                leaf->split = SPLIT_NONE;
                leaf->split_override = false;
                leaf->child = CHILD_NONE;
                insert_feedback_destroy(leaf);
                leaf = NULL;
            }
            if (!leaf) leaf = view_find_master_stack_leaf(view);
        }

        if (!leaf) {
            if (g_space_manager.window_insertion_point == INSERT_FOCUSED) {
                leaf = view_find_window_node(view, g_window_manager.focused_window_id);
            } else if (g_space_manager.window_insertion_point == INSERT_FIRST) {
                leaf = window_node_find_first_leaf(view->root);
            } else if (g_space_manager.window_insertion_point == INSERT_LAST) {
                leaf = window_node_find_last_leaf(view->root);
            }

            if (!leaf) leaf = view_find_min_depth_leaf_node(view->root);
        }

        // NOTE: a new window gets a column of its own, not one in the middle of the windows of another.
        if (view->layout == VIEW_SCROLL) {
            window->column_id = 0;
            leaf = window_node_get_child(leaf) == CHILD_SECOND ? window_node_column_last(leaf) : window_node_column_first(leaf);
        }

        struct window_node *new_node = leaf;
        bool center_expanded = false;
        if (view_is_master_layout(view) &&
            view_effective_master_side(view) == MASTER_SIDE_CENTER &&
            view->root && !window_node_is_leaf(view->root) &&
            window_node_is_leaf(view->root->left) &&
            window_node_is_leaf(view->root->right)) {
            new_node = view_expand_center_master_layout(view, window);
            center_expanded = new_node != NULL;
        }
        if (!center_expanded) {
            if (view->layout == VIEW_BSP &&
                view_effective_split_algorithm(view) == SPLIT_ALGO_SPIRAL &&
                leaf->parent &&
                !leaf->split_override) {
                new_node = window_node_wrap_spiral(view, leaf, window);
            } else {
                window_node_split(view, leaf, window);
            }
        }
        if (view_is_master_layout(view) && !window_node_is_leaf(view->root)) view->master_layout_valid = true;
        view_order_window_after_insert(view, window);

        if (view_is_linear_layout(view)) {
            view_update(view);
        } else if (view->auto_balance != SPLIT_NONE) {
            view_balance_window_tree(view, view->auto_balance);
            view_update(view);
            return view->root;
        }

        return new_node;
    } else if (view->layout == VIEW_STACK) {
        //
        // NOTE: a space with a stack layout is a single node, so it holds at most
        // NODE_MAX_WINDOW_COUNT windows. A window past that is not added, and stays
        // where it is like a window on a space with a float layout.
        //
        if (view->root->window_count >= NODE_MAX_WINDOW_COUNT) return NULL;

        view_stack_window_node(view->root, window);
        view_order_window_after_insert(view, window);
        return view->root;
    }

    return NULL;
}

struct window_node *view_add_window_node(struct view *view, struct window *window)
{
    return view_add_window_node_with_insertion_point(view, window, 0);
}

uint32_t *view_find_window_list(struct view *view, int *window_count)
{
    *window_count = 0;

    int capacity = 13;
    uint32_t *window_list = ts_alloc_list(uint32_t, capacity);

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        while (*window_count + node->window_count > capacity) {
            ts_expand(window_list, sizeof(uint32_t) * capacity, sizeof(uint32_t) * capacity);
            capacity *= 2;
        }

        for (int i = 0; i < node->window_count; ++i) {
            window_list[(*window_count)++] = node->window_list[i];
        }
    }

    return window_list;
}

bool view_is_invalid(struct view *view)
{
    return !view_check_flag(view, VIEW_IS_VALID);
}

bool view_is_dirty(struct view *view)
{
    return view_check_flag(view, VIEW_IS_DIRTY);
}

void view_flush(struct view *view)
{
    if (space_is_visible(view->sid)) {
        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }
}

void view_flush_direct(struct view *view)
{
    if (space_is_visible(view->sid)) {
        window_node_flush_direct(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }
}

void view_serialize(FILE *rsp, struct view *view, uint64_t flags)
{
    TIME_FUNCTION;

    if (flags == 0x0) flags |= ~flags;

    bool did_output = false;
    fprintf(rsp, "{\n");

    if (flags & SPACE_PROPERTY_ID) {
        fprintf(rsp, "\t\"id\":%lld", view->sid);
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_UUID) {
        if (did_output) fprintf(rsp, ",\n");

        char *uuid = ts_cfstring_copy(view->uuid);
        fprintf(rsp, "\t\"uuid\":\"%s\"", uuid ? uuid : "<unknown>");
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_INDEX) {
        if (did_output) fprintf(rsp, ",\n");

        fprintf(rsp, "\t\"index\":%d", space_manager_mission_control_index(view->sid));
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_LABEL) {
        if (did_output) fprintf(rsp, ",\n");

        struct space_label *space_label = space_manager_get_label_for_space(&g_space_manager, view->sid);
        fprintf(rsp, "\t\"label\":\"%s\"", space_label ? ts_json_string(space_label->label) : "");
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_TYPE) {
        if (did_output) fprintf(rsp, ",\n");

        fprintf(rsp, "\t\"type\":\"%s\"", view_type_str[view->layout]);
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_DISPLAY) {
        if (did_output) fprintf(rsp, ",\n");

        fprintf(rsp, "\t\"display\":%d", display_manager_display_id_arrangement(space_display_id(view->sid)));
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_WINDOWS) {
        if (did_output) fprintf(rsp, ",\n");

        int window_count = 0;
        uint32_t *window_list = space_window_list(view->sid, &window_count, true);

        fprintf(rsp, "\t\"windows\":[");
        for (int i = 0; i < window_count; ++i) {
            if (i < window_count - 1) {
                fprintf(rsp, "%d, ", window_list[i]);
            } else {
                fprintf(rsp, "%d", window_list[i]);
            }
        }
        fprintf(rsp, "]");
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_FIRST_WINDOW) {
        if (did_output) fprintf(rsp, ",\n");

        struct window_node *first_leaf = window_node_find_first_leaf(view->root);
        fprintf(rsp, "\t\"first-window\":%d", first_leaf ? first_leaf->window_order[0] : 0);
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_LAST_WINDOW) {
        if (did_output) fprintf(rsp, ",\n");

        struct window_node *last_leaf = window_node_find_last_leaf(view->root);
        fprintf(rsp, "\t\"last-window\":%d", last_leaf ? last_leaf->window_order[0] : 0);
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_HAS_FOCUS) {
        if (did_output) fprintf(rsp, ",\n");

        fprintf(rsp, "\t\"has-focus\":%s", json_bool(view->sid == g_space_manager.current_space_id));
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_IS_VISIBLE) {
        if (did_output) fprintf(rsp, ",\n");

        fprintf(rsp, "\t\"is-visible\":%s", json_bool(space_is_visible(view->sid)));
        did_output = true;
    }

    if (flags & SPACE_PROPERTY_IS_FULLSCREEN) {
        if (did_output) fprintf(rsp, ",\n");

        fprintf(rsp, "\t\"is-native-fullscreen\":%s", json_bool(space_is_fullscreen(view->sid)));
    }

    fprintf(rsp, "\n}");
}

void view_update(struct view *view)
{
    uint32_t did = space_display_id(view->sid);
    CGRect frame = display_bounds_constrained(did, false);
    view->root->area = area_from_cgrect(frame);

    if (view_check_flag(view, VIEW_ENABLE_PADDING)) {
        view->root->area.x += view->left_padding;
        view->root->area.w -= (view->left_padding + view->right_padding);
        view->root->area.y += view->top_padding;
        view->root->area.h -= (view->top_padding + view->bottom_padding);
    }

    window_node_update(view, view->root);
    view_set_flag(view, VIEW_IS_VALID);
    view_set_flag(view, VIEW_IS_DIRTY);
}

struct view *view_create(uint64_t sid)
{
    struct view *view = malloc(sizeof(struct view));
    memset(view, 0, sizeof(struct view));

    view->root = malloc(sizeof(struct window_node));
    memset(view->root, 0, sizeof(struct window_node));

    view->sid = sid;
    view->uuid = SLSSpaceCopyName(g_connection, sid);

    view_set_flag(view, VIEW_ENABLE_PADDING);
    view_set_flag(view, VIEW_ENABLE_GAP);

    if (space_is_user(view->sid)) {
        if (!view_check_flag(view, VIEW_LAYOUT))         view->layout         = g_space_manager.layout;
        if (!view_check_flag(view, VIEW_TOP_PADDING))    view->top_padding    = g_space_manager.top_padding;
        if (!view_check_flag(view, VIEW_BOTTOM_PADDING)) view->bottom_padding = g_space_manager.bottom_padding;
        if (!view_check_flag(view, VIEW_LEFT_PADDING))   view->left_padding   = g_space_manager.left_padding;
        if (!view_check_flag(view, VIEW_RIGHT_PADDING))  view->right_padding  = g_space_manager.right_padding;
        if (!view_check_flag(view, VIEW_WINDOW_GAP))     view->window_gap     = g_space_manager.window_gap;
        if (!view_check_flag(view, VIEW_AUTO_BALANCE))   view->auto_balance   = g_space_manager.auto_balance;
        if (!view_check_flag(view, VIEW_SPLIT_ALGO))     view->split_algorithm = g_space_manager.split_algorithm;
        if (!view_check_flag(view, VIEW_MASTER_SIDE))    view->master_side = g_space_manager.master_side;
        view->scroll_offset = 0;
        view->linear_window_id = 0;
        view->linear_index = 0;
        view->uncovered_window_id = 0;
        view->ordered_window_id = 0;
        view_update(view);
    } else {
        view->layout = VIEW_FLOAT;
    }

    return view;
}

void view_clear(struct view *view)
{
    if (view->root) {
        window_node_unmanage_windows(view->root, view->layout == VIEW_FLOAT);

        if (view->root->left)  window_node_destroy(view->root->left);
        if (view->root->right) window_node_destroy(view->root->right);

        insert_feedback_destroy(view->root);
        stack_indicator_destroy(view->root);
        memset(view->root, 0, sizeof(struct window_node));
        view->master_layout_valid = false;
        view->scroll_offset = 0;
        view->linear_window_id = 0;
        view->linear_index = 0;
        view->uncovered_window_id = 0;
        view->ordered_window_id = 0;
        view_update(view);
    }
}

//
// NOTE: The space of this view was destroyed, so its windows are no longer tiled.
// macOS moves them to another space (e.g. when a display is removed). If that
// space is float, nothing tiles them again, so they must be untiled here.
//

void view_destroy(struct view *view)
{
    if (view->root) {
        window_node_unmanage_windows(view->root, true);
        window_node_destroy(view->root);
    }

    if (view->uuid) {
        CFRelease(view->uuid);
    }
}
