extern mach_port_t g_bs_port;
#define JANKYBORDERS_TIMEOUT_MS 100
extern uint8_t *g_event_bytes;
extern struct event_loop g_event_loop;
extern void *g_workspace_context;
extern struct process_manager g_process_manager;
extern struct mouse_state g_mouse_state;
extern double g_cv_host_clock_frequency;

static TABLE_HASH_FUNC(hash_wm)
{
    return *(uint32_t *) key;
}

static TABLE_COMPARE_FUNC(compare_wm)
{
    return *(uint32_t *) key_a == *(uint32_t *) key_b;
}

bool window_manager_is_window_eligible(struct window *window)
{
    bool result = window->is_root && (window_is_real(window) || window_check_rule_flag(window, WINDOW_RULE_MANAGED));
    return result;
}

void window_manager_query_window_rules(FILE *rsp)
{
    TIME_FUNCTION;

    fprintf(rsp, "[");
    for (int i = 0; i < buf_len(g_window_manager.rules); ++i) {
        struct rule *rule = &g_window_manager.rules[i];
        rule_serialize(rsp, rule, i);
        if (i < buf_len(g_window_manager.rules) - 1) fprintf(rsp, ",");
    }
    fprintf(rsp, "]\n");
}

void window_manager_query_windows_for_spaces(FILE *rsp, uint64_t *space_list, int space_count, uint64_t flags)
{
    TIME_FUNCTION;

    int window_count = 0;
    uint32_t *window_list = space_window_list_for_connection(space_list, space_count, 0, &window_count, true);

    fprintf(rsp, "[");
    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, window_list[i]);
        if (window) window_serialize(rsp, window, flags); else window_nonax_serialize(rsp, window_list[i], flags);
        if (i < window_count - 1) fprintf(rsp, ",");
    }
    fprintf(rsp, "]\n");
}

void window_manager_query_windows_for_display(FILE *rsp, uint32_t did, uint64_t flags)
{
    TIME_FUNCTION;

    int space_count = 0;
    uint64_t *space_list = display_space_list(did, &space_count);
    window_manager_query_windows_for_spaces(rsp, space_list, space_count, flags);
}

void window_manager_query_windows_for_displays(FILE *rsp, uint64_t flags)
{
    TIME_FUNCTION;

    int display_count = 0;
    uint32_t *display_list = display_manager_active_display_list(&display_count);

    int space_count = 0;
    uint64_t *space_list = NULL;

    for (int i = 0; i < display_count; ++i) {
        int count;
        uint64_t *list = display_space_list(display_list[i], &count);
        if (!list) continue;

        //
        // NOTE(asmvik): display_space_list(..) uses a linear allocator,
        // and so we only need to track the beginning of the first list along
        // with the total number of spaces that have been allocated.
        //

        if (!space_list) space_list = list;
        space_count += count;
    }

    window_manager_query_windows_for_spaces(rsp, space_list, space_count, flags);
}

bool window_manager_rule_matches_window(struct rule *rule, struct window *window, char *window_title, char *window_role, char *window_subrole)
{
    int regex_match_app = rule_check_flag(rule, RULE_APP_EXCLUDE) ? REGEX_MATCH_YES : REGEX_MATCH_NO;
    if (regex_match(rule_check_flag(rule, RULE_APP_VALID), &rule->app_regex, window->application->name) == regex_match_app) return false;

    int regex_match_title = rule_check_flag(rule, RULE_TITLE_EXCLUDE) ? REGEX_MATCH_YES : REGEX_MATCH_NO;
    if (regex_match(rule_check_flag(rule, RULE_TITLE_VALID), &rule->title_regex, window_title) == regex_match_title) return false;

    int regex_match_role = rule_check_flag(rule, RULE_ROLE_EXCLUDE) ? REGEX_MATCH_YES : REGEX_MATCH_NO;
    if (regex_match(rule_check_flag(rule, RULE_ROLE_VALID), &rule->role_regex, window_role) == regex_match_role) return false;

    int regex_match_subrole = rule_check_flag(rule, RULE_SUBROLE_EXCLUDE) ? REGEX_MATCH_YES : REGEX_MATCH_NO;
    if (regex_match(rule_check_flag(rule, RULE_SUBROLE_VALID), &rule->subrole_regex, window_subrole) == regex_match_subrole) return false;

    if (rule_check_flag(rule, RULE_IDENTIFIER_VALID)) {
        int regex_match_identifier = rule_check_flag(rule, RULE_IDENTIFIER_EXCLUDE) ? REGEX_MATCH_YES : REGEX_MATCH_NO;
        if (regex_match(true, &rule->identifier_regex, window_identifier_ts(window)) == regex_match_identifier) return false;
    }

    return true;
}

void window_manager_apply_manage_rule_effects_to_window(struct space_manager *sm, struct window_manager *wm, struct window *window, struct rule_effects *effects)
{
    if (effects->manage == RULE_PROP_ON) {
        window_set_rule_flag(window, WINDOW_RULE_MANAGED);
        window_clear_rule_flag(window, WINDOW_RULE_EXPLICIT_TILE);
        window_manager_make_window_floating(sm, wm, window, false, true);
    } else if (effects->manage == RULE_PROP_OFF) {
        window_clear_rule_flag(window, WINDOW_RULE_MANAGED);
        window_clear_rule_flag(window, WINDOW_RULE_EXPLICIT_TILE);
        window_manager_make_window_floating(sm, wm, window, true, true);
    }
}

void window_manager_apply_rule_effects_to_window(struct space_manager *sm, struct window_manager *wm, struct window *window, struct rule_effects *effects)
{
    if (effects->sid || effects->did) {
        if (!window_is_fullscreen(window) && !space_is_fullscreen(window_space(window->id))) {
            uint64_t sid = effects->sid ? effects->sid : display_space_id(effects->did);
            window_manager_send_window_to_space(sm, wm, window, sid, true);
            if (rule_effects_check_flag(effects, RULE_FOLLOW_SPACE) || effects->fullscreen == RULE_PROP_ON) {
                space_manager_focus_space(sid);
            }
        }
    }

    if (effects->sticky == RULE_PROP_ON) {
        window_manager_make_window_sticky(sm, wm, window, true);
    } else if (effects->sticky == RULE_PROP_OFF) {
        window_manager_make_window_sticky(sm, wm, window, false);
    }

    if (effects->mff == RULE_PROP_ON) {
        window_set_rule_flag(window, WINDOW_RULE_MFF);
        window_set_rule_flag(window, WINDOW_RULE_MFF_VALUE);
    } else if (effects->mff == RULE_PROP_OFF) {
        window_set_rule_flag(window, WINDOW_RULE_MFF);
        window_clear_rule_flag(window, WINDOW_RULE_MFF_VALUE);
    }

    if (effects->ffm == RULE_PROP_ON) {
        window_set_rule_flag(window, WINDOW_RULE_FFM);
        window_set_rule_flag(window, WINDOW_RULE_FFM_VALUE);
    } else if (effects->ffm == RULE_PROP_OFF) {
        window_set_rule_flag(window, WINDOW_RULE_FFM);
        window_clear_rule_flag(window, WINDOW_RULE_FFM_VALUE);
    }

    if (rule_effects_check_flag(effects, RULE_LAYER)) {
        window_manager_set_window_layer(window, effects->layer);
    }

    if (rule_effects_check_flag(effects, RULE_OPACITY) && in_range_ii(effects->opacity, 0.0f, 1.0f)) {
        window->opacity = effects->opacity;
        window_manager_set_opacity(wm, window, effects->opacity);
    }

    if (effects->fullscreen == RULE_PROP_ON) {
        AXUIElementSetAttributeValue(window->ref, kAXFullscreenAttribute, kCFBooleanTrue);
        window_set_rule_flag(window, WINDOW_RULE_FULLSCREEN);
    }

    if (effects->real_fullscreen || effects->rfs_menubar || effects->rfs_dock) {
        rfs_apply_rule_effects(window->application, effects);
    }

    if (effects->rfs_titlebar) {
        rfs_apply_window_titlebar(window, effects->rfs_titlebar, effects->rfs_titlebar_oneshot);
    }

    if (effects->scratchpad) {
        char *scratchpad = string_copy(effects->scratchpad);
        if (!window_manager_set_scratchpad_for_window(wm, window, scratchpad)) {
            free(scratchpad);
        }
    }

    if (effects->grid[0] != 0 && effects->grid[1] != 0) {
        window_manager_apply_grid(sm, wm, window, effects->grid[0], effects->grid[1], effects->grid[2], effects->grid[3], effects->grid[4], effects->grid[5]);
    }
}

void window_manager_apply_manage_rules_to_window(struct space_manager *sm, struct window_manager *wm, struct window *window, char *window_title, char *window_role, char *window_subrole, bool one_shot_rules, int rule_count)
{
    bool match = false;
    struct rule_effects effects = {0};

    for (int i = 0; i < rule_count; ++i) {
        if (one_shot_rules || !rule_check_flag(&wm->rules[i], RULE_ONE_SHOT)) {
            if (window_manager_rule_matches_window(&wm->rules[i], window, window_title, window_role, window_subrole)) {
                if (wm->rules[i].effects.manage == RULE_PROP_ON) {
                    if (!rule_check_flag(&wm->rules[i], RULE_ROLE_VALID)    && !string_equals(window_role   , "AXWindow"))         continue;
                    if (!rule_check_flag(&wm->rules[i], RULE_SUBROLE_VALID) && !string_equals(window_subrole, "AXStandardWindow")) continue;
                }

                match = true;
                rule_combine_effects(&wm->rules[i].effects, &effects);

                // Incomplete windows only consume one-shot rules if the override makes them eligible.
                if (window->role && window->subrole && rule_check_flag(&wm->rules[i], RULE_ONE_SHOT)) rule_set_flag(&wm->rules[i], RULE_ONE_SHOT_REMOVE);
            }
        }
    }

    if (match) window_manager_apply_manage_rule_effects_to_window(sm, wm, window, &effects);
    if (effects.scratchpad) free(effects.scratchpad);
}

void window_manager_apply_rules_to_window(struct space_manager *sm, struct window_manager *wm, struct window *window, char *window_title, char *window_role, char *window_subrole, bool one_shot_rules, int rule_count)
{
    bool match = false;
    struct rule_effects effects = {0};

    for (int i = 0; i < rule_count; ++i) {
        if (one_shot_rules || !rule_check_flag(&wm->rules[i], RULE_ONE_SHOT)) {
            if (window_manager_rule_matches_window(&wm->rules[i], window, window_title, window_role, window_subrole)) {
                if (!window_check_rule_flag(window, WINDOW_RULE_MANAGED)) {
                    if (!rule_check_flag(&wm->rules[i], RULE_ROLE_VALID)    && !string_equals(window_role   , "AXWindow"))         continue;
                    if (!rule_check_flag(&wm->rules[i], RULE_SUBROLE_VALID) && !string_equals(window_subrole, "AXStandardWindow")) continue;
                }

                match = true;
                rule_combine_effects(&wm->rules[i].effects, &effects);
                if (wm->rules[i].effects.rfs_titlebar) effects.rfs_titlebar_oneshot = rule_check_flag(&wm->rules[i], RULE_ONE_SHOT);
                if (wm->rules[i].effects.real_fullscreen) effects.real_fullscreen_oneshot = rule_check_flag(&wm->rules[i], RULE_ONE_SHOT);

                if (rule_check_flag(&wm->rules[i], RULE_ONE_SHOT)) rule_set_flag(&wm->rules[i], RULE_ONE_SHOT_REMOVE);
            }
        }
    }

    if (match) window_manager_apply_rule_effects_to_window(sm, wm, window, &effects);

    // NOTE: the combined effects of every matching rule, so no titlebar value means no such rule.
    if (effects.rfs_titlebar == RULE_PROP_UD) rfs_apply_window_titlebar(window, RULE_PROP_UD, false);

    if (effects.scratchpad) free(effects.scratchpad);
}

static void window_manager_restart_mouse_handler(enum ffm_mode mode, uint8_t scroll_modifier, bool edge_switch)
{
    uint32_t mask = MOUSE_EVENT_MASK;
    if (mode != FFM_DISABLED || edge_switch) mask |= MOUSE_EVENT_MASK_FFM;
    if (scroll_modifier != MOUSE_MOD_NONE)   mask |= MOUSE_EVENT_MASK_SCROLL;

    mouse_handler_end(&g_mouse_state);
    mouse_handler_begin(&g_mouse_state, mask);
}

void window_manager_set_focus_follows_mouse(struct window_manager *wm, enum ffm_mode mode)
{
    event_loop_cancel_ffm_delay();
    event_loop_reset_open_menus();
    __atomic_store_n(&g_mouse_state.ffm_enabled, mode != FFM_DISABLED, __ATOMIC_RELEASE);
    window_manager_restart_mouse_handler(mode, __atomic_load_n(&g_mouse_state.scroll_modifier, __ATOMIC_RELAXED), wm->scroll_edge_switch);
    wm->ffm_mode = mode;
}

void window_manager_set_scroll_edge_switch(struct window_manager *wm, bool enabled)
{
    bool was_enabled = wm->scroll_edge_switch;
    wm->scroll_edge_switch = enabled;
    __atomic_store_n(&g_mouse_state.edge_switch_enabled, enabled, __ATOMIC_RELEASE);

    if (was_enabled != enabled && wm->ffm_mode == FFM_DISABLED) {
        event_loop_reset_open_menus();
        window_manager_restart_mouse_handler(wm->ffm_mode, __atomic_load_n(&g_mouse_state.scroll_modifier, __ATOMIC_RELAXED), enabled);
    }
}

void window_manager_set_mouse_scroll_modifier(struct window_manager *wm, uint8_t modifier)
{
    bool was_enabled = __atomic_load_n(&g_mouse_state.scroll_modifier, __ATOMIC_RELAXED) != MOUSE_MOD_NONE;
    bool is_enabled  = modifier != MOUSE_MOD_NONE;

    if (was_enabled != is_enabled) {
        event_loop_reset_open_menus();
        window_manager_restart_mouse_handler(wm->ffm_mode, modifier, wm->scroll_edge_switch);
    }
    __atomic_store_n(&g_mouse_state.scroll_modifier, modifier, __ATOMIC_RELAXED);
}

void window_manager_set_window_opacity_enabled(struct window_manager *wm, bool enabled)
{
    wm->enable_window_opacity = enabled;
    table_for (struct window *window, wm->window, {
        if (window_manager_is_window_eligible(window)) {
            window_manager_set_opacity(wm, window, enabled ? window->opacity : 1.0f);
        }
    })
}

//
// NOTE: where the window is, or where it is going to be: the scroll and accordion layouts slide it there.
//
CGRect window_manager_layout_frame(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || !view_is_linear_layout(view)) return window->frame;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return window->frame;

    struct area area = window_node_window_area(node);
    return CGRectMake(area.x, area.y, area.w, area.h);
}

void window_manager_center_mouse(struct window_manager *wm, struct window *window)
{
    if (window_check_rule_flag(window, WINDOW_RULE_MFF)) {
        if (!window_check_rule_flag(window, WINDOW_RULE_MFF_VALUE)) {
            return;
        }
    } else {
        if (!wm->enable_mff) {
            return;
        }
    }

    CGPoint cursor;
    SLSGetCurrentCursorLocation(g_connection, &cursor);
    CGRect frame = window_manager_layout_frame(wm, window);
    if (CGRectContainsPoint(frame, cursor)) return;

    uint32_t did = window_display_id(window->id);
    if (!did) return;

    CGPoint center = {
        CGRectGetMidX(frame),
        CGRectGetMidY(frame)
    };

    CGRect bounds = CGDisplayBounds(did);
    if (!CGRectContainsPoint(bounds, center)) return;

    CGWarpMouseCursorPosition(center);
}

bool window_manager_should_manage_window(struct window *window)
{
    if (!window->is_root)                           return false;
    if (window_check_flag(window, WINDOW_REAL_FULLSCREEN)) return false;
    if (window_check_flag(window, WINDOW_FLOAT))    return false;
    if (window_is_sticky(window->id))               return false;
    if (window_check_flag(window, WINDOW_MINIMIZE)) return false;
    if (window_check_flag(window, WINDOW_TILE_ON_MOUSE_UP)) return false;
    if (window->application->is_hidden)             return false;

    //
    // NOTE: Some applications keep an invisible 0x0 window alive. Tiling it reserves a
    // phantom slot; a window that starts at 0x0 is tiled later if its frame grows.
    //
    if (window->frame.size.width <= 0.0f || window->frame.size.height <= 0.0f) return false;

    return (window_is_standard(window) && window_level_is_standard(window) && window_can_move(window)) || window_check_rule_flag(window, WINDOW_RULE_MANAGED);
}

// NOTE: these checks can answer wrong while an application is busy, which happens right after
// yabai starts; validation runs them again for a window floated this way.
static bool window_manager_window_must_float(struct window *window)
{
    return window_is_sticky(window->id)
        || !window_can_move(window)
        || !window_is_standard(window)
        || !window_level_is_standard(window)
        || (!window_can_resize(window) && window_is_undersized(window));
}

struct view *window_manager_find_managed_window(struct window_manager *wm, struct window *window)
{
    return table_find(&wm->managed_window, &window->id);
}

void window_manager_remove_managed_window(struct window_manager *wm, uint32_t wid)
{
    table_remove(&wm->managed_window, &wid);

    // NOTE: a min size learned from a tile only holds while the window is tiled (window_size_learning).
    struct window *window = window_manager_find_window(wm, wid);
    if (window) {
        window->learned_min_size    = CGSizeZero;
        window->step_requested_size = CGSizeZero;
        window->step_actual_size    = CGSizeZero;
        window->placed_size         = CGSizeZero;
        window->is_parked           = false;
    }
    window_manager_cancel_window_slide(wid);
}

void window_manager_add_managed_window(struct window_manager *wm, struct window *window, struct view *view)
{
    if (view->layout == VIEW_FLOAT) return;

    //
    // NOTE: a window that did not get a node, because the stack it was meant for
    // is full, is not managed. It stays where it is at the normal layer, and gets
    // picked up again once there is room for it.
    //

    if (!view_find_window_node(view, window->id)) {
        window_manager_adjust_layer(window, LAYER_NORMAL);
        return;
    }

    table_add(&wm->managed_window, &window->id, view);
    window_manager_purify_window(wm, window);
}

enum window_op_error window_manager_adjust_window_ratio(struct window_manager *wm, struct window *window, int type, float ratio)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || view_is_linear_layout(view)) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    bool vertical = node->parent->split == SPLIT_Y;
    window_node_forget_learned_min_size(node->parent, vertical, !vertical);

    switch (type) {
    case TYPE_REL: {
        node->parent->ratio = clampf_range(window_node_shown_ratio(view, node->parent) + ratio, 0.1f, 0.9f);
    } break;
    case TYPE_ABS: {
        node->parent->ratio = clampf_range(ratio, 0.1f, 0.9f);
    } break;
    }

    window_node_update(view, node->parent);

    if (space_is_visible(view->sid)) {
        window_node_flush(node->parent);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }

    return WINDOW_OP_ERROR_SUCCESS;
}

enum window_op_error window_manager_move_window_relative(struct window_manager *wm, struct window *window, int type, float dx, float dy)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (view) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

    if (type == TYPE_REL) {
        dx += window->frame.origin.x;
        dy += window->frame.origin.y;
    }

    window_manager_animate_window((struct window_capture) { .window = window, .x = dx, .y = dy, .w = window->frame.size.width, .h = window->frame.size.height });
    return WINDOW_OP_ERROR_SUCCESS;
}

void window_manager_resize_window_relative_internal(struct window *window, CGRect frame, int direction, float dx, float dy, bool animate)
{
    TIME_FUNCTION;

    int x_mod = (direction & HANDLE_LEFT) ? -1 : (direction & HANDLE_RIGHT)  ? 1 : 0;
    int y_mod = (direction & HANDLE_TOP)  ? -1 : (direction & HANDLE_BOTTOM) ? 1 : 0;

    float fw = max(1, frame.size.width  + dx * x_mod);
    float fh = max(1, frame.size.height + dy * y_mod);
    float fx = (direction & HANDLE_LEFT) ? frame.origin.x + frame.size.width  - fw : frame.origin.x;
    float fy = (direction & HANDLE_TOP)  ? frame.origin.y + frame.size.height - fh : frame.origin.y;

    if (animate) {
        window_manager_animate_window((struct window_capture) { .window = window, .x = fx, .y = fy, .w = fw, .h = fh });
    } else {
        AX_ENHANCED_UI_WORKAROUND(window->application->ref, {
            window_manager_move_window(window, fx, fy);
            window_manager_resize_window(window, fw, fh);
        });
        window->frame = (CGRect){{fx, fy}, {fw, fh}};
    }
}

enum window_op_error window_manager_resize_window_relative(struct window_manager *wm, struct window *window, int direction, float dx, float dy, bool animate)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (view) {
        if (direction == HANDLE_ABS && view->layout != VIEW_SCROLL) return WINDOW_OP_ERROR_INVALID_OPERATION;

        struct window_node *node = view_find_window_node(view, window->id);
        if (!node) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

        if (view_is_linear_layout(view)) {
            if (view->layout != VIEW_SCROLL) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

            bool result = false;
            if (direction == HANDLE_ABS) {
                // NOTE: the last window of a column has none below it to take the height from.
                float height = dy - node->area.h;
                if (dy > 0.0f) result |= view_scroll_resize_row(node, height, false) || view_scroll_resize_row(node, height, true);
                if (dx > 0.0f) result |= view_scroll_resize_column(view, node, dx - node->area.w, false);
            } else {
                if (direction & HANDLE_TOP)    result |= view_scroll_resize_row(node, -dy, true);
                if (direction & HANDLE_BOTTOM) result |= view_scroll_resize_row(node, dy, false);
                if (direction & HANDLE_LEFT)   result |= view_scroll_resize_column(view, node, -dx, true);
                if (direction & HANDLE_RIGHT)  result |= view_scroll_resize_column(view, node, dx, false);
            }
            if (!result) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

            view_scroll_follow_focus(view);
            view_update(view);
            view_flush(view);
            return WINDOW_OP_ERROR_SUCCESS;
        }

        struct window_node *x_fence = NULL;
        struct window_node *y_fence = NULL;

        if (direction & HANDLE_TOP)    x_fence = window_node_fence(node, DIR_NORTH);
        if (direction & HANDLE_BOTTOM) x_fence = window_node_fence(node, DIR_SOUTH);
        if (direction & HANDLE_LEFT)   y_fence = window_node_fence(node, DIR_WEST);
        if (direction & HANDLE_RIGHT)  y_fence = window_node_fence(node, DIR_EAST);
        if (!x_fence && !y_fence)      return WINDOW_OP_ERROR_INVALID_DST_NODE;

        if (y_fence) {
            float sr = window_node_shown_ratio(view, y_fence) + (float) dx / (float) y_fence->area.w;
            y_fence->ratio = clampf_range(sr, 0.1f, 0.9f);
            window_node_forget_learned_min_size(y_fence, true, false);
        }

        if (x_fence) {
            float sr = window_node_shown_ratio(view, x_fence) + (float) dy / (float) x_fence->area.h;
            x_fence->ratio = clampf_range(sr, 0.1f, 0.9f);
            window_node_forget_learned_min_size(x_fence, false, true);
        }

        view_scroll_follow_focus(view);
        view_update(view);
        if (animate) {
            view_flush(view);
        } else {
            view_flush_direct(view);
        }
    } else {
        if (direction == HANDLE_ABS) {
            if (animate) {
                window_manager_animate_window((struct window_capture) { .window = window, .x = window->frame.origin.x, .y = window->frame.origin.y, .w = dx, .h = dy });
            } else {
                AX_ENHANCED_UI_WORKAROUND(window->application->ref, { window_manager_resize_window(window, dx, dy); });
            }
        } else {
            window_manager_resize_window_relative_internal(window, window_ax_frame(window), direction, dx, dy, animate);
        }
    }

    return WINDOW_OP_ERROR_SUCCESS;
}

static AXError window_manager_move_window_internal(struct window *window, float x, float y)
{
    CGPoint position = CGPointMake(x, y);
    CFTypeRef position_ref = AXValueCreate(kAXValueTypeCGPoint, (void *) &position);
    if (!position_ref) return kAXErrorFailure;

    AXError result = AXUIElementSetAttributeValue(window->ref, kAXPositionAttribute, position_ref);
    CFRelease(position_ref);
    return result;
}

void window_manager_move_window(struct window *window, float x, float y)
{
    if (window_manager_move_window_internal(window, x, y) == kAXErrorInvalidUIElement && window_refresh_ax_reference(window)) {
        window_manager_move_window_internal(window, x, y);
    }
}

static AXError window_manager_resize_window_internal(struct window *window, float width, float height)
{
    CGSize size = CGSizeMake(width, height);
    CFTypeRef size_ref = AXValueCreate(kAXValueTypeCGSize, (void *) &size);
    if (!size_ref) return kAXErrorFailure;

    AXError result = AXUIElementSetAttributeValue(window->ref, kAXSizeAttribute, size_ref);
    CFRelease(size_ref);
    return result;
}

void window_manager_resize_window(struct window *window, float width, float height)
{
    if (window_manager_resize_window_internal(window, width, height) == kAXErrorInvalidUIElement && window_refresh_ax_reference(window)) {
        window_manager_resize_window_internal(window, width, height);
    }
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
static inline void window_manager_notify_jankyborders(struct window_animation *animation_list, int animation_count, uint32_t event, bool skip, bool wait)
{
    mach_port_t port;
    if (g_bs_port && bootstrap_look_up(g_bs_port, "git.felix.jbevent", &port) == KERN_SUCCESS) {
        struct {
            uint32_t event;
            uint32_t count;
            uint32_t proxy_wid[512];
            uint32_t real_wid[512];
        } data = { event, 0 };

        for (int i = 0; i < animation_count; ++i) {
            if (skip && __atomic_load_n(&animation_list[i].skip, __ATOMIC_RELAXED)) continue;

            if (data.count == array_count(data.proxy_wid)) {
                mach_send(port, &data, sizeof(data), JANKYBORDERS_TIMEOUT_MS);
                data.count = 0;
            }

            data.proxy_wid[data.count] = animation_list[i].proxy.id;
            data.real_wid[data.count]  = animation_list[i].wid;

            ++data.count;
        }

        mach_send(port, &data, sizeof(data), JANKYBORDERS_TIMEOUT_MS);
        mach_port_deallocate(mach_task_self(), port);
        if (wait) usleep(20000);
    }
}
#pragma clang diagnostic pop

static void window_manager_create_window_proxy(int animation_connection, float alpha, struct window_proxy *proxy)
{
    if (!proxy->image) return;

    CFTypeRef frame_region;
    CGSNewRegionWithRect(&proxy->frame, &frame_region);
    CFTypeRef empty_region = CGRegionCreateEmptyRegion();

    uint64_t tags = 1ULL << 46;
    SLSNewWindowWithOpaqueShapeAndContext(animation_connection, 2, frame_region, empty_region, 13|(1 << 18), &tags, 0, 0, 64, &proxy->id, NULL);
    sls_window_disable_shadow(proxy->id);
    SLSSetWindowOpacity(animation_connection, proxy->id, 0);
    SLSSetWindowResolution(animation_connection, proxy->id, 2.0f);
    SLSSetWindowAlpha(animation_connection, proxy->id, alpha);
    SLSSetWindowLevel(animation_connection, proxy->id, proxy->level);
    SLSSetWindowSubLevel(animation_connection, proxy->id, proxy->sub_level);
    proxy->context = SLWindowContextCreate(animation_connection, proxy->id, 0);

    CGRect frame = { {0, 0}, proxy->frame.size };
    CGContextClearRect(proxy->context, frame);
    CGContextDrawImage(proxy->context, frame, proxy->image);
    CGContextFlush(proxy->context);
    CFRelease(frame_region);
    CFRelease(empty_region);
}

static void window_manager_destroy_window_proxy(int animation_connection, struct window_proxy *proxy)
{
    if (proxy->image) {
        CFRelease(proxy->image);
        proxy->image = NULL;
    }

    if (proxy->context) {
        CGContextRelease(proxy->context);
        proxy->context = NULL;
    }

    if (proxy->id) {
        SLSReleaseWindow(animation_connection, proxy->id);
        proxy->id = 0;
    }
}

static void *window_manager_build_window_proxy_thread_proc(void *data)
{
    struct window_animation *animation = data;

    float alpha = 1.0f;
    SLSGetWindowAlpha(animation->cid, animation->wid, &alpha);
    animation->proxy.level = window_level(animation->wid);
    animation->proxy.sub_level = window_sub_level(animation->wid);
    SLSGetWindowBounds(animation->cid, animation->wid, &animation->proxy.frame);
    animation->proxy.tx = animation->proxy.frame.origin.x;
    animation->proxy.ty = animation->proxy.frame.origin.y;
    animation->proxy.tw = animation->proxy.frame.size.width;
    animation->proxy.th = animation->proxy.frame.size.height;

    CFArrayRef image_array = SLSHWCaptureWindowList(animation->cid, &animation->wid, 1, (1 << 11) | (1 << 8));
    if (image_array) {
        animation->proxy.image = alpha == 1.0f
                               ? (CGImageRef) CFRetain(CFArrayGetValueAtIndex(image_array, 0))
                               : cgimage_restore_alpha((CGImageRef) CFArrayGetValueAtIndex(image_array, 0));
        CFRelease(image_array);
    } else {
        animation->proxy.image = NULL;
    }

    window_manager_create_window_proxy(animation->cid, alpha, &animation->proxy);
    return NULL;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
static CVReturn window_manager_animate_window_list_thread_proc(CVDisplayLinkRef link, const CVTimeStamp *now, const CVTimeStamp *output_time, CVOptionFlags flags, CVOptionFlags *flags_out, void *data)
{
    struct window_animation_context *context = data;
    int animation_count = context->animation_count;

    uint64_t current_clock = output_time->hostTime;
    if (!context->animation_clock) context->animation_clock = now->hostTime;

    double t = (double)(current_clock - context->animation_clock) / (double)(context->animation_duration * g_cv_host_clock_frequency);
    if (t <= 0.0) t = 0.0f;
    if (t >= 1.0) t = 1.0f;

    float mt;
    switch (context->animation_easing) {
#define ANIMATION_EASING_TYPE_ENTRY(value) case value##_type: mt = value(t); break;
        ANIMATION_EASING_TYPE_LIST
#undef ANIMATION_EASING_TYPE_ENTRY
    }

    CFTypeRef transaction = SLSTransactionCreate(context->animation_connection);
    for (int i = 0; i < animation_count; ++i) {
        if (__atomic_load_n(&context->animation_list[i].skip, __ATOMIC_RELAXED)) continue;

        context->animation_list[i].proxy.tx = lerp(context->animation_list[i].proxy.frame.origin.x,    mt, context->animation_list[i].x);
        context->animation_list[i].proxy.ty = lerp(context->animation_list[i].proxy.frame.origin.y,    mt, context->animation_list[i].y);
        context->animation_list[i].proxy.tw = lerp(context->animation_list[i].proxy.frame.size.width,  mt, context->animation_list[i].w);
        context->animation_list[i].proxy.th = lerp(context->animation_list[i].proxy.frame.size.height, mt, context->animation_list[i].h);

        CGAffineTransform transform = CGAffineTransformMakeTranslation(-context->animation_list[i].proxy.tx, -context->animation_list[i].proxy.ty);
        CGAffineTransform scale = CGAffineTransformMakeScale(context->animation_list[i].proxy.frame.size.width / context->animation_list[i].proxy.tw, context->animation_list[i].proxy.frame.size.height / context->animation_list[i].proxy.th);
        SLSTransactionSetWindowTransform(transaction, context->animation_list[i].proxy.id, 0, 0, CGAffineTransformConcat(transform, scale));

        float alpha = 0.0f;
        SLSGetWindowAlpha(context->animation_connection, context->animation_list[i].wid, &alpha);
        if (alpha != 0.0f) SLSTransactionSetWindowAlpha(transaction, context->animation_list[i].proxy.id, alpha);
    }
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
    if (t != 1.0f) goto out;

    int finish_count = 0;
    struct window_animation *finish = animation_count > 0 ? malloc(sizeof(struct window_animation) * animation_count) : NULL;

    pthread_mutex_lock(&g_window_manager.window_animations_lock);
    SLSDisableUpdate(context->animation_connection);
    for (int i = 0; i < animation_count; ++i) {
        if (__atomic_load_n(&context->animation_list[i].skip, __ATOMIC_RELAXED)) continue;
        if (finish) finish[finish_count++] = context->animation_list[i];
    }
    scripting_addition_swap_window_proxy_out(context->animation_list, context->animation_count);
    for (int i = 0; i < animation_count; ++i) {
        if (__atomic_load_n(&context->animation_list[i].skip, __ATOMIC_RELAXED)) continue;

        table_remove(&g_window_manager.window_animations_table, &context->animation_list[i].wid);
        window_manager_destroy_window_proxy(context->animation_connection, &context->animation_list[i].proxy);

    }
    SLSReenableUpdate(context->animation_connection);
    pthread_mutex_unlock(&g_window_manager.window_animations_lock);

    if (finish && finish_count) window_manager_notify_jankyborders(finish, finish_count, 1326, false, true);
    free(finish);

    SLSReleaseConnection(context->animation_connection);
    free(context->animation_list);
    free(context);

    CVDisplayLinkStop(link);
    CVDisplayLinkRelease(link);

out:
    return kCVReturnSuccess;
}
#pragma clang diagnostic pop

void window_manager_animate_window_list_async(struct window_capture *window_list, int window_count)
{
    struct window_animation_context *context = malloc(sizeof(struct window_animation_context));

    SLSNewConnection(0, &context->animation_connection);
    context->animation_count    = window_count;
    context->animation_list     = malloc(window_count * sizeof(struct window_animation));
    context->animation_duration = g_window_manager.window_animation_duration;
    context->animation_easing   = g_window_manager.window_animation_easing;
    context->animation_clock    = 0;

    int thread_count = 0;
    pthread_t *threads = ts_alloc_list(pthread_t, window_count);

    int replaced_count = 0;
    struct window_animation *replaced = ts_alloc_list(struct window_animation, window_count);
    struct window_animation *replacing = ts_alloc_list(struct window_animation, window_count);

    TIME_BODY(window_manager_animate_window_list_async___prep_proxies, {
    SLSDisableUpdate(context->animation_connection);
    pthread_mutex_lock(&g_window_manager.window_animations_lock);
    for (int i = 0; i < window_count; ++i) {
        context->animation_list[i].window = window_list[i].window;
        context->animation_list[i].wid    = window_list[i].window->id;
        context->animation_list[i].x      = window_list[i].x;
        context->animation_list[i].y      = window_list[i].y;
        context->animation_list[i].w      = window_list[i].w;
        context->animation_list[i].h      = window_list[i].h;
        context->animation_list[i].cid    = context->animation_connection;
        context->animation_list[i].skip   = false;
        memset(&context->animation_list[i].proxy, 0, sizeof(struct window_proxy));

        struct window_animation *existing_animation = table_find(&g_window_manager.window_animations_table, &context->animation_list[i].wid);
        if (existing_animation) {
            __atomic_store_n(&existing_animation->skip, true, __ATOMIC_RELEASE);

            context->animation_list[i].proxy.frame.origin.x    = (int)(existing_animation->proxy.tx);
            context->animation_list[i].proxy.frame.origin.y    = (int)(existing_animation->proxy.ty);
            context->animation_list[i].proxy.frame.size.width  = (int)(existing_animation->proxy.tw);
            context->animation_list[i].proxy.frame.size.height = (int)(existing_animation->proxy.th);
            context->animation_list[i].proxy.tx                = (int)(existing_animation->proxy.tx);
            context->animation_list[i].proxy.ty                = (int)(existing_animation->proxy.ty);
            context->animation_list[i].proxy.tw                = (int)(existing_animation->proxy.tw);
            context->animation_list[i].proxy.th                = (int)(existing_animation->proxy.th);
            context->animation_list[i].proxy.level             = existing_animation->proxy.level;
            context->animation_list[i].proxy.sub_level         = existing_animation->proxy.sub_level;
            context->animation_list[i].proxy.image             = existing_animation->proxy.image
                                                               ? (CGImageRef) CFRetain(existing_animation->proxy.image)
                                                               : NULL;
            __asm__ __volatile__ ("" ::: "memory");

            float alpha = 1.0f;
            SLSGetWindowAlpha(context->animation_connection, context->animation_list[i].wid, &alpha);
            window_manager_create_window_proxy(context->animation_connection, alpha, &context->animation_list[i].proxy);
            replacing[replaced_count] = context->animation_list[i];
            replaced[replaced_count++] = *existing_animation;

            CFTypeRef transaction = SLSTransactionCreate(context->animation_connection);
            SLSTransactionOrderWindowGroup(transaction, context->animation_list[i].proxy.id, 1, context->animation_list[i].wid);
            SLSTransactionSetWindowSystemAlpha(transaction, existing_animation->proxy.id, 0);
            SLSTransactionCommit(transaction, 0);
            CFRelease(transaction);

            table_remove(&g_window_manager.window_animations_table, &context->animation_list[i].wid);
            window_manager_destroy_window_proxy(existing_animation->cid, &existing_animation->proxy);
        } else {
            pthread_t thread;
            if (pthread_create(&thread, NULL, &window_manager_build_window_proxy_thread_proc, &context->animation_list[i]) == 0) {
                threads[thread_count++] = thread;
            } else {
                window_manager_build_window_proxy_thread_proc(&context->animation_list[i]);
            }
        }

        table_add(&g_window_manager.window_animations_table, &context->animation_list[i].wid, &context->animation_list[i]);
    }
    pthread_mutex_unlock(&g_window_manager.window_animations_lock);
    });

    if (replaced_count) {
        window_manager_notify_jankyborders(replacing, replaced_count, 1325, true, false);
        window_manager_notify_jankyborders(replaced, replaced_count, 1326, false, false);
    }

    TIME_BODY(window_manager_animate_window_list_async___wait_for_threads, {
    for (int i = 0; i < thread_count; ++i) {
        pthread_join(threads[i], NULL);
    }
    });

    TIME_BODY(window_manager_animate_window_list_async___swap_proxy_in, {
    scripting_addition_swap_window_proxy_in(context->animation_list, context->animation_count);
    });

    TIME_BODY(window_manager_animate_window_list_async___notify_jb, {
    window_manager_notify_jankyborders(context->animation_list, context->animation_count, 1325, true, false);
    });

    TIME_BODY(window_manager_animate_window_list_async___set_frame, {
    for (int i = 0; i < window_count; ++i) {
        window_manager_set_window_frame(window_list[i].window, window_list[i].x, window_list[i].y, window_list[i].w, window_list[i].h);
    }
    });

    CVDisplayLinkRef link;
    SLSReenableUpdate(context->animation_connection);
    CVDisplayLinkCreateWithActiveCGDisplays(&link);
    CVDisplayLinkSetOutputCallback(link, window_manager_animate_window_list_thread_proc, context);
    CVDisplayLinkStart(link);
}

void window_manager_animate_window_list(struct window_capture *window_list, int window_count)
{
    TIME_FUNCTION;

    if (g_window_manager.window_animation_duration) {
        window_manager_animate_window_list_async(window_list, window_count);
    } else {
        for (int i = 0; i < window_count; ++i) {
            window_manager_set_window_frame(window_list[i].window, window_list[i].x, window_list[i].y, window_list[i].w, window_list[i].h);
        }
    }
}

static pthread_mutex_t g_window_slide_lock = PTHREAD_MUTEX_INITIALIZER;
static struct window_slide g_window_slides[256];
static int g_window_slide_count;
static bool g_window_slide_link_running;

static int window_manager_find_window_slide(uint32_t wid)
{
    for (int i = 0; i < g_window_slide_count; ++i) {
        if (g_window_slides[i].wid == wid) return i;
    }

    return -1;
}

static float window_manager_bound_window_slide(struct window_slide *slide, float x)
{
    CGRect frame;
    if (!slide->is_bounded) return x;
    if (SLSGetWindowBounds(g_connection, slide->wid, &frame) != kCGErrorSuccess) return x;
    return window_slide_bound_x(slide, x, frame.size.width);
}

bool window_manager_is_window_sliding(uint32_t wid)
{
    pthread_mutex_lock(&g_window_slide_lock);
    bool result = window_manager_find_window_slide(wid) != -1;
    pthread_mutex_unlock(&g_window_slide_lock);
    return result;
}

void window_manager_cancel_window_slide(uint32_t wid)
{
    pthread_mutex_lock(&g_window_slide_lock);
    int index = window_manager_find_window_slide(wid);
    if (index != -1) g_window_slides[index] = g_window_slides[--g_window_slide_count];
    pthread_mutex_unlock(&g_window_slide_lock);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static CVReturn window_manager_slide_windows_thread_proc(CVDisplayLinkRef link, const CVTimeStamp *now, const CVTimeStamp *output_time, CVOptionFlags flags, CVOptionFlags *flags_out, void *data)
{
    struct window_slide frame_list[array_count(g_window_slides)];
    int frame_count = 0;

    pthread_mutex_lock(&g_window_slide_lock);
    for (int i = 0; i < g_window_slide_count; ++i) {
        struct window_slide *slide = &g_window_slides[i];
        if (!slide->start) slide->start = now->hostTime;
        double duration = (slide->duration ? slide->duration : g_window_manager.layout_animation_duration) * g_cv_host_clock_frequency;

        double t = duration > 0.0 ? (double)(output_time->hostTime - slide->start) / duration : 1.0;
        bool done = t >= 1.0;
        float mt = done ? 1.0f : 1.0f - (float)((1.0 - t) * (1.0 - t) * (1.0 - t));

        slide->x = window_manager_bound_window_slide(slide, done ? slide->end_x : lerp(slide->from_x, mt, slide->to_x));
        slide->y = done ? slide->end_y : lerp(slide->from_y, mt, slide->to_y);
        frame_list[frame_count++] = *slide;

        if (done) g_window_slides[i--] = g_window_slides[--g_window_slide_count];
    }

    // NOTE: sent with the lock held, so a window whose slide is cancelled is not moved after that.
    if (frame_count) scripting_addition_move_window_list(frame_list, frame_count);

    bool stop = g_window_slide_count == 0;
    if (stop) g_window_slide_link_running = false;
    pthread_mutex_unlock(&g_window_slide_lock);

    if (stop) {
        CVDisplayLinkStop(link);
        CVDisplayLinkRelease(link);
    }

    return kCVReturnSuccess;
}

//
// NOTE: the windows are ordered as they start to move. Returns false when the scripting-addition can not be reached,
// nothing is ordered or moved then.
//
bool window_manager_slide_windows(struct window_order *order_list, int order_count, struct window_slide *window_list, int window_count)
{
    TIME_FUNCTION;

    bool animate = g_window_manager.layout_animation_duration > 0.0f;
    pthread_mutex_lock(&g_window_slide_lock);

    for (int i = 0; i < window_count; ++i) {
        int index = window_manager_find_window_slide(window_list[i].wid);
        bool goes_on = false;
        if (index != -1) {
            struct window_slide *slide = &g_window_slides[index];

            // NOTE: the layout is updated again when the window gains focus, which must not start the slide over.
            goes_on = animate && !window_list[i].is_jump && !window_list[i].is_held && slide->start &&
                      slide->to_x  == window_list[i].to_x  && slide->to_y  == window_list[i].to_y &&
                      slide->end_x == window_list[i].end_x && slide->end_y == window_list[i].end_y;

            window_list[i].from_x = goes_on ? slide->from_x : slide->x;
            window_list[i].from_y = goes_on ? slide->from_y : slide->y;
            if (goes_on) {
                window_list[i].start    = slide->start;
                window_list[i].duration = slide->duration;
                window_list[i].x        = slide->x;
                window_list[i].y        = slide->y;
            }
        }

        // NOTE: a window that jumps must not be moved again by a slide it was in the middle of.
        bool slides = (animate && !window_list[i].is_jump) || window_list[i].is_held;
        if (window_list[i].is_held) {
            window_list[i].from_x = window_list[i].to_x;
            window_list[i].from_y = window_list[i].to_y;
        }
        if (!slides && index != -1) g_window_slides[index] = g_window_slides[--g_window_slide_count];

        if (goes_on) continue;
        window_list[i].x = window_manager_bound_window_slide(&window_list[i], slides ? window_list[i].from_x : window_list[i].end_x);
        window_list[i].y = slides ? window_list[i].from_y : window_list[i].end_y;
    }

    bool result = scripting_addition_arrange_window_list(order_list, order_count, window_list, window_count);
    bool any_slides = false;
    for (int i = 0; i < window_count; ++i) any_slides |= (animate && !window_list[i].is_jump) || window_list[i].is_held;

    if (result && any_slides) {
        for (int i = 0; i < window_count; ++i) {
            if (window_list[i].is_jump || (!animate && !window_list[i].is_held)) continue;

            int index = window_manager_find_window_slide(window_list[i].wid);
            if (index == -1 && g_window_slide_count == array_count(g_window_slides)) continue;
            g_window_slides[index != -1 ? index : g_window_slide_count++] = window_list[i];
        }

        if (!g_window_slide_link_running) {
            CVDisplayLinkRef link;
            if (CVDisplayLinkCreateWithActiveCGDisplays(&link) == kCVReturnSuccess) {
                g_window_slide_link_running = true;
                CVDisplayLinkSetOutputCallback(link, window_manager_slide_windows_thread_proc, NULL);
                CVDisplayLinkStart(link);
            } else {
                g_window_slide_count = 0;
                result = false;
            }
        }
    }

    pthread_mutex_unlock(&g_window_slide_lock);
    return result;
}
#pragma clang diagnostic pop

void window_manager_animate_window(struct window_capture capture)
{
    TIME_FUNCTION;

    if (g_window_manager.window_animation_duration) {
        window_manager_animate_window_list_async(&capture, 1);
    } else {
        window_manager_set_window_frame(capture.window, capture.x, capture.y, capture.w, capture.h);
    }
}

static AXError window_manager_set_window_frame_internal(struct window *window, float x, float y, float width, float height)
{
    AXError result = kAXErrorSuccess;
    //
    // NOTE(asmvik): Attempting to check the window frame cache to prevent unnecessary movement and resize calls to the AX API
    // is not reliable because it is possible to perform operations that should be applied, at a higher rate than the AX API events
    // are received, causing our cache to become out of date and incorrectly guard against some changes that **should** be applied.
    // This causes the window layout to **not** be modified the way we expect.
    //
    // A possible solution is to use the faster CG window notifications, as they are **a lot** more responsive, and can be used to
    // track changes to the window frame in real-time without delay.
    //

    AX_ENHANCED_UI_WORKAROUND(window->application->ref, {
        CGPoint position = CGPointMake(x, y);
        CFTypeRef position_ref = AXValueCreate(kAXValueTypeCGPoint, (void *) &position);

        CGSize size = CGSizeMake(width, height);
        CFTypeRef size_ref = AXValueCreate(kAXValueTypeCGSize, (void *) &size);

        // NOTE(asmvik): Due to macOS constraints (visible screen-area), we might need to resize the window *before* moving it.
        if (size_ref) {
            AXError r = AXUIElementSetAttributeValue(window->ref, kAXSizeAttribute, size_ref);
            if (result == kAXErrorSuccess) result = r;
        }

        if (position_ref) {
            AXError r = AXUIElementSetAttributeValue(window->ref, kAXPositionAttribute, position_ref);
            if (result == kAXErrorSuccess) result = r;
            CFRelease(position_ref);
        }

        // NOTE(asmvik): Due to macOS constraints (visible screen-area), we might need to resize the window *after* moving it.
        if (size_ref) {
            AXError r = AXUIElementSetAttributeValue(window->ref, kAXSizeAttribute, size_ref);
            if (result == kAXErrorSuccess) result = r;
            CFRelease(size_ref);
        }
    });

    return result;
}

void window_manager_set_window_frame(struct window *window, float x, float y, float width, float height)
{
    if (!window || !window->application) return;

    if (window_manager_set_window_frame_internal(window, x, y, width, height) == kAXErrorInvalidUIElement && window_refresh_ax_reference(window)) {
        window_manager_set_window_frame_internal(window, x, y, width, height);
    }
}

bool window_manager_set_purify_mode(struct window_manager *wm, enum purify_mode mode)
{
    bool result = true;

    wm->purify_mode = mode;
    table_for (struct window *window, wm->window, {
        if (window_manager_is_window_eligible(window)) {
            if (!window_manager_purify_window(wm, window)) result = false;
        }
    })

    return result;
}

bool window_manager_set_opacity(struct window_manager *wm, struct window *window, float opacity)
{
    if (opacity == 0.0f) {
        if (wm->enable_window_opacity) {
            opacity = window->id == wm->focused_window_id ? wm->active_window_opacity : wm->normal_window_opacity;
        } else {
            opacity = 1.0f;
        }
    }

    return scripting_addition_set_opacity(window->id, opacity, wm->window_opacity_duration);
}

void window_manager_set_window_opacity(struct window_manager *wm, struct window *window, float opacity)
{
    if (!wm->enable_window_opacity)                 return;
    if (!window_manager_is_window_eligible(window)) return;
    if (window->opacity != 0.0f)                    return;

    window_manager_set_opacity(wm, window, opacity);
}

void window_manager_set_menubar_opacity(struct window_manager *wm, float opacity)
{
    wm->menubar_opacity = opacity;
    SLSSetMenuBarInsetAndAlpha(g_connection, 0, 1, opacity);
}

void window_manager_set_active_window_opacity(struct window_manager *wm, float opacity)
{
    wm->active_window_opacity = opacity;
    struct window *window = window_manager_focused_window(wm);
    if (window) window_manager_set_window_opacity(wm, window, wm->active_window_opacity);
}

void window_manager_set_normal_window_opacity(struct window_manager *wm, float opacity)
{
    wm->normal_window_opacity = opacity;
    table_for (struct window *window, wm->window, {
        if (window->id == wm->focused_window_id) continue;
        if (window_manager_is_window_eligible(window)) {
            window_manager_set_window_opacity(wm, window, wm->normal_window_opacity);
        }
    })
}

static inline bool window_manager_is_auto_float(struct window_manager *wm, struct window *window)
{
    return window &&
           window->layer == LAYER_AUTO &&
           window_manager_is_window_eligible(window) &&
           !window_manager_find_managed_window(wm, window);
}

static bool window_manager_apply_window_layer(struct window_manager *wm, struct window *window, int layer)
{
    int parent_layer = layer;
    int child_layer = layer;
    bool is_managed = false;

    if (layer == LAYER_AUTO) {
        is_managed = window_manager_find_managed_window(wm, window) != NULL;
        parent_layer = window_manager_auto_layer(wm, window, is_managed);
        child_layer = LAYER_NORMAL;
    }

    window->layer = layer;

    if (wm->float_layer == FLOAT_LAYER_FOCUSED) {
        if (layer == LAYER_AUTO && !is_managed && parent_layer == LAYER_NORMAL && window_manager_is_window_eligible(window)) {
            wm->float_front_wid = window->id;
        } else if (wm->float_front_wid == window->id) {
            wm->float_front_wid = 0;
        }
    }

    bool result = scripting_addition_set_layer(window->id, parent_layer);
    if (!result) return false;

    CFArrayRef window_list = SLSCopyAssociatedWindows(g_connection, window->id);
    if (!window_list) return result;

    CFIndex associated_count = CFArrayGetCount(window_list);
    if (associated_count <= 0) {
        CFRelease(window_list);
        return result;
    }

    int window_count = (int) associated_count;
    CFTypeRef query = SLSWindowQueryWindows(g_connection, window_list, window_count);
    if (!query) {
        CFRelease(window_list);
        return result;
    }

    CFTypeRef iterator = SLSWindowQueryResultCopyWindows(query);
    if (!iterator) {
        CFRelease(query);
        CFRelease(window_list);
        return result;
    }

    int relation_count = 0;
    uint32_t parent_list[window_count];
    uint32_t child_list[window_count];

    while (relation_count < window_count && SLSWindowIteratorAdvance(iterator)) {
        parent_list[relation_count] = SLSWindowIteratorGetParentID(iterator);
        child_list[relation_count] = SLSWindowIteratorGetWindowID(iterator);
        ++relation_count;
    }

    int check_count = 1;
    uint32_t check_list[relation_count + 1];
    check_list[0] = window->id;

    for (int i = 0; i < check_count; ++i) {
        for (int j = 0; j < relation_count; ++j) {
            if (parent_list[j] != check_list[i]) continue;

            uint32_t child_id = child_list[j];
            if (!child_id) continue;

            bool seen = false;
            for (int k = 0; k < check_count; ++k) {
                if (check_list[k] == child_id) {
                    seen = true;
                    break;
                }
            }
            if (seen) continue;

            scripting_addition_set_layer(child_id, child_layer);
            if (check_count <= relation_count) {
                check_list[check_count++] = child_id;
            }
        }
    }

    CFRelease(iterator);
    CFRelease(query);
    CFRelease(window_list);

    return result;
}

void window_manager_adjust_layer(struct window *window, int layer)
{
    if (window->layer != LAYER_AUTO) return;

    // NOTE: a window leaving the layout floats; with float_layer focused it only stays in front while focused.
    if (layer == LAYER_NORMAL) layer = window_manager_auto_layer(&g_window_manager, window, false);

    if (g_window_manager.float_layer == FLOAT_LAYER_FOCUSED) {
        if (layer == LAYER_NORMAL && window_manager_is_window_eligible(window)) {
            g_window_manager.float_front_wid = window->id;
        } else if (g_window_manager.float_front_wid == window->id) {
            g_window_manager.float_front_wid = 0;
        }
    }

    scripting_addition_set_layer(window->id, layer);
}

//
// NOTE: tiled windows sit at the below sub-layer so that floating windows stay in front of them. With
// float_layer focused only the focused floating window stays in front; the others share the below
// sub-layer with the tiled windows, where the usual window order decides.
//
int window_manager_auto_layer(struct window_manager *wm, struct window *window, bool is_managed)
{
    if (is_managed) return LAYER_BELOW;
    if (wm->float_layer == FLOAT_LAYER_ABOVE) return LAYER_NORMAL;
    return window->id == wm->focused_window_id ? LAYER_NORMAL : LAYER_BELOW;
}

bool window_manager_set_window_layer(struct window *window, int layer)
{
    return window_manager_apply_window_layer(&g_window_manager, window, layer);
}

struct application *window_manager_find_application_by_name(struct window_manager *wm, const char *name)
{
    table_for (struct application *application, wm->application, {
        if (application->name && strcasecmp(application->name, name) == 0) return application;
    })

    return NULL;
}

static inline bool window_manager_is_summon_candidate(struct window *window, struct application *application)
{
    if (!window ||
        window->application != application ||
        !window_manager_is_window_eligible(window) ||
        window_check_flag(window, WINDOW_MINIMIZE) ||
        window_check_flag(window, WINDOW_FULLSCREEN) ||
        window_check_flag(window, WINDOW_STICKY) ||
        window_check_flag(window, WINDOW_TAB_MEMBER) ||
        window_is_sticky(window->id)) {
        return false;
    }

    // NOTE: without window_native_tabs a hidden tab is not flagged, but the application keeps it ordered out.
    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);
    return ordered_in;
}

struct window *window_manager_find_summon_window(struct window_manager *wm, struct application *application)
{
    if (application->ref) {
        struct window *own = window_manager_find_window(wm, application_focused_window(application));
        if (window_manager_is_summon_candidate(own, application)) return own;
    }

    struct window *focused = window_manager_find_window(wm, wm->focused_window_id);
    if (window_manager_is_summon_candidate(focused, application)) return focused;

    struct window *last = window_manager_find_window(wm, wm->last_window_id);
    if (window_manager_is_summon_candidate(last, application)) return last;

    table_for (struct window *window, wm->window, {
        if (window_manager_is_summon_candidate(window, application)) return window;
    })

    return NULL;
}

struct window *window_manager_find_summon_window_by_name(struct window_manager *wm, const char *name, struct application **matched_application)
{
    struct application *fallback_app = NULL;
    if (!name) goto out;

    struct window *focused = window_manager_find_window(wm, wm->focused_window_id);
    if (focused && focused->application && focused->application->name &&
        strcasecmp(focused->application->name, name) == 0 &&
        window_manager_is_summon_candidate(focused, focused->application)) {
        if (matched_application) *matched_application = focused->application;
        return focused;
    }

    struct window *last = window_manager_find_window(wm, wm->last_window_id);
    if (last && last->application && last->application->name &&
        strcasecmp(last->application->name, name) == 0) {
        fallback_app = last->application;
        struct window *window = window_manager_find_summon_window(wm, last->application);
        if (window) {
            if (matched_application) *matched_application = last->application;
            return window;
        }
    }

    table_for (struct application *application, wm->application, {
        if (!application->name || strcasecmp(application->name, name) != 0) continue;
        if (!fallback_app) fallback_app = application;

        struct window *window = window_manager_find_summon_window(wm, application);
        if (window) {
            if (matched_application) *matched_application = application;
            return window;
        }
    })

out:
    if (matched_application) *matched_application = fallback_app;
    return NULL;
}

void window_manager_set_float_layer(struct window_manager *wm, enum float_layer_mode mode)
{
    wm->float_layer = mode;
    wm->float_front_wid = 0;

    table_for (struct window *window, wm->window, {
        if (!window_manager_is_auto_float(wm, window)) continue;
        window_manager_apply_window_layer(wm, window, LAYER_AUTO);
    })
}

//
// NOTE: the float in front is tracked here instead of being read from focused_window_id, because focus is also
// cleared or handed over without a focus event (Finder without a window, Mission Control, tab handover). The
// float lifted last is the one to send back, whatever happened to focus in between.
//
void window_manager_relayer_on_focus(struct window_manager *wm, struct window *focused)
{
    if (wm->float_layer != FLOAT_LAYER_FOCUSED) return;

    struct window *front = wm->float_front_wid ? window_manager_find_window(wm, wm->float_front_wid) : NULL;
    bool focused_is_child_of_front = front && !focused->is_root && focused->application == front->application;

    if (front && front != focused && !focused_is_child_of_front) {
        if (window_manager_is_auto_float(wm, front)) window_manager_apply_window_layer(wm, front, LAYER_AUTO);
        wm->float_front_wid = 0;
    }

    if (focused->layer != LAYER_AUTO || !window_manager_is_window_eligible(focused)) return;

    if (window_manager_find_managed_window(wm, focused)) {
        // NOTE: floating windows now share the below sub-layer with tiled windows, so a tiled window
        // focused without a click (keyboard, focus_follows_mouse) has to be put in front of them.
        scripting_addition_order_window(focused->id, 1, 0);
    } else {
        window_manager_apply_window_layer(wm, focused, LAYER_AUTO);
    }
}

bool window_manager_purify_window(struct window_manager *wm, struct window *window)
{
    int value;

    if (wm->purify_mode == PURIFY_DISABLED) {
        value = 1;
    } else if (wm->purify_mode == PURIFY_MANAGED) {
        value = window_manager_find_managed_window(wm, window) ? 0 : 1;
    } else /*if (wm->purify_mode == PURIFY_ALWAYS) */ {
        value = 0;
    }

    if (!scripting_addition_set_shadow(window->id, value)) return false;

    if (value) {
        window_set_flag(window, WINDOW_SHADOW);
    } else {
        window_clear_flag(window, WINDOW_SHADOW);
    }

    return true;
}

int window_manager_find_rank_of_window_in_list(uint32_t wid, uint32_t *window_list, int window_count)
{
    for (int i = 0, rank = 0; i < window_count; ++i) {
        if (window_list[i] == wid) {
            return rank;
        } else {
            ++rank;
        }
    }

    return INT_MAX;
}

struct window *window_manager_find_window_on_space_by_rank_filtering_window(struct window_manager *wm, uint64_t sid, int rank, uint32_t filter_wid)
{
    int count;
    uint32_t *window_list = space_window_list(sid, &count, false);
    if (!window_list) return NULL;

    struct window *result = NULL;
    for (int i = 0, j = 0; i < count; ++i) {
        if (window_list[i] == filter_wid) continue;

        struct window *window = window_manager_find_window(wm, window_list[i]);
        if (!window) continue;

        // NOTE: a child or system window of an application sits above its parent, and focusing or raising it
        // on its own leaves it behind on other spaces (Rex keeps an empty AXSystemDialog child over each window).
        if (!window->is_eligible) continue;

        if (++j == rank) {
            result = window;
            break;
        }
    }

    return result;
}

void window_manager_record_last_focused_window(uint32_t wid)
{
    if (!wid) return;

    uint64_t sid = window_space(wid);
    if (!sid) return;

    struct view *view = space_manager_find_view(&g_space_manager, sid);
    if (view->last_focused_wid == wid) return;

    view->previous_focused_wid = view->last_focused_wid;
    view->last_focused_wid = wid;
}

uint32_t window_manager_focus_restore_wid(uint64_t sid, uint32_t outgoing_wid)
{
    if (!sid) return 0;

    struct view *view = space_manager_find_view(&g_space_manager, sid);
    if (view->last_focused_wid == outgoing_wid) return view->previous_focused_wid;

    return view->last_focused_wid;
}

bool window_manager_restore_space_focus(struct window_manager *wm, uint64_t sid, uint32_t wid, uint32_t exclude_wid)
{
    struct window *window = wid && wid != exclude_wid ? window_manager_find_window(wm, wid) : NULL;
    if (window && (window_check_flag(window, WINDOW_MINIMIZE) || window->application->is_hidden || (window_space(window->id) != sid && !window_is_sticky(window->id)))) {
        window = NULL;
    }

    if (!window) {
        int count;
        uint32_t *window_list = space_window_list(sid, &count, false);
        for (int i = 0; window_list && i < count; ++i) {
            struct window *candidate = window_manager_find_window(wm, window_list[i]);
            if (!candidate || candidate->id == exclude_wid || window_check_flag(candidate, WINDOW_MINIMIZE) || candidate->application->is_hidden || !window_manager_is_window_eligible(candidate) || window_is_sticky(candidate->id)) continue;

            window = candidate;
            break;
        }
    }

    if (window) window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);
    return window != NULL;
}

static struct window *window_manager_find_focusable_window_in_list(struct window_manager *wm, uint32_t *window_list, int count)
{
    for (int i = 0; i < count; ++i) {
        struct window *window = window_manager_find_window(wm, window_list[i]);
        if (!window) continue;
        if (!window_manager_is_window_eligible(window)) continue;
        if (window_check_flag(window, WINDOW_STICKY) || window_is_sticky(window->id)) continue;

        return window;
    }

    return NULL;
}

struct window *window_manager_find_focusable_window_on_space(struct window_manager *wm, uint64_t sid)
{
    int count;
    uint32_t *window_list = space_window_list(sid, &count, false);
    if (!window_list) return NULL;

    return window_manager_find_focusable_window_in_list(wm, window_list, count);
}

static inline bool window_manager_window_connection_is_jankyborders(int window_cid)
{
    static char process_name[PROC_PIDPATHINFO_MAXSIZE];

    pid_t window_pid = 0;
    SLSConnectionGetPID(window_cid, &window_pid);
    proc_name(window_pid, process_name, sizeof(process_name));

    return strcmp(process_name, "borders") == 0;
}

struct window *window_manager_find_window_at_point_filtering_window(struct window_manager *wm, CGPoint point, uint32_t filter_wid)
{
    CGPoint window_point;
    uint32_t window_id;
    int window_cid;

    SLSFindWindowAndOwner(g_connection, filter_wid, -1, 0, &point, &window_point, &window_id, &window_cid);
    if (g_connection == window_cid) SLSFindWindowAndOwner(g_connection, window_id, -1, 0, &point, &window_point, &window_id, &window_cid);

    if (window_manager_window_connection_is_jankyborders(window_cid)) {
        SLSFindWindowAndOwner(g_connection, window_id, -1, 0, &point, &window_point, &window_id, &window_cid);
        if (g_connection == window_cid) SLSFindWindowAndOwner(g_connection, window_id, -1, 0, &point, &window_point, &window_id, &window_cid);
    }

    return window_manager_find_window(wm, window_id);
}

struct window *window_manager_find_window_at_point(struct window_manager *wm, CGPoint point)
{
    CGPoint window_point;
    uint32_t window_id;
    int window_cid;

    SLSFindWindowAndOwner(g_connection, 0, 1, 0, &point, &window_point, &window_id, &window_cid);
    if (g_connection == window_cid) SLSFindWindowAndOwner(g_connection, window_id, -1, 0, &point, &window_point, &window_id, &window_cid);

    if (window_manager_window_connection_is_jankyborders(window_cid)) {
        SLSFindWindowAndOwner(g_connection, window_id, -1, 0, &point, &window_point, &window_id, &window_cid);
        if (g_connection == window_cid) SLSFindWindowAndOwner(g_connection, window_id, -1, 0, &point, &window_point, &window_id, &window_cid);
    }

    return window_manager_find_window(wm, window_id);
}

struct window *window_manager_find_window_below_cursor(struct window_manager *wm)
{
    CGPoint cursor;
    SLSGetCurrentCursorLocation(g_connection, &cursor);
    return window_manager_find_window_at_point(wm, cursor);
}

struct window *window_manager_find_closest_managed_window_in_direction(struct window_manager *wm, struct window *window, int direction)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    struct window_node *closest = view_find_window_node_in_direction(view, node, direction);
    if (!closest) return NULL;

    return window_manager_find_window(wm, closest->window_order[0]);
}

struct window *window_manager_find_prev_managed_window(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    struct window_node *prev = window_node_find_prev_leaf(node);
    if (!prev) {
        if (g_window_manager.focus_loop && view_is_linear_layout(view)) {
            prev = window_node_find_last_leaf(view->root);
        }
        if (!prev) return NULL;
    }

    return window_manager_find_window(wm, prev->window_order[0]);
}

struct window *window_manager_find_next_managed_window(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    struct window_node *next = window_node_find_next_leaf(node);
    if (!next) {
        if (g_window_manager.focus_loop && view_is_linear_layout(view)) {
            next = window_node_find_first_leaf(view->root);
        }
        if (!next) return NULL;
    }

    return window_manager_find_window(wm, next->window_order[0]);
}

struct window *window_manager_find_first_managed_window(struct space_manager *sm, struct window_manager *wm)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *first = window_node_find_first_leaf(view->root);
    if (!first) return NULL;

    return window_manager_find_window(wm, first->window_order[0]);
}

struct window *window_manager_find_last_managed_window(struct space_manager *sm, struct window_manager *wm)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *last = window_node_find_last_leaf(view->root);
    if (!last) return NULL;

    return window_manager_find_window(wm, last->window_order[0]);
}

struct window *window_manager_find_recent_managed_window(struct window_manager *wm)
{
    struct window *window = window_manager_find_window(wm, wm->last_window_id);
    if (!window) return NULL;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    return window;
}

struct window *window_manager_find_prev_window_in_stack(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    for (int i = 1; i < node->window_count; ++i) {
        if (node->window_list[i] == window->id) {
            return window_manager_find_window(wm, node->window_list[i-1]);
        }
    }

    return NULL;
}

struct window *window_manager_find_next_window_in_stack(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    for (int i = 0; i < node->window_count - 1; ++i) {
        if (node->window_list[i] == window->id) {
            return window_manager_find_window(wm, node->window_list[i+1]);
        }
    }

    return NULL;
}

struct window *window_manager_find_first_window_in_stack(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    return node->window_count > 1 ? window_manager_find_window(wm, node->window_list[0]) : NULL;
}

struct window *window_manager_find_last_window_in_stack(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    return node->window_count > 1 ? window_manager_find_window(wm, node->window_list[node->window_count-1]) : NULL;
}

struct window *window_manager_find_recent_window_in_stack(struct space_manager *sm, struct window_manager *wm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    return node->window_count > 1 ? window_manager_find_window(wm, node->window_order[1]) : NULL;
}

struct window *window_manager_find_window_in_stack(struct space_manager *sm, struct window_manager *wm, struct window *window, int index)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return NULL;

    return node->window_count > 1 && in_range_ii(index, 1, node->window_count) ? window_manager_find_window(wm, node->window_list[index-1]) : NULL;
}

struct window *window_manager_find_largest_managed_window(struct space_manager *sm, struct window_manager *wm)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    uint32_t best_id   = 0;
    uint32_t best_area = 0;

    for (struct window_node *node = window_node_find_first_leaf(view->root); node != NULL; node = window_node_find_next_leaf(node)) {
        uint32_t area = node->area.w * node->area.h;
        if (area > best_area) {
            best_id   = node->window_order[0];
            best_area = area;
        }
    }

    return best_id ? window_manager_find_window(wm, best_id) : NULL;
}

struct window *window_manager_find_smallest_managed_window(struct space_manager *sm, struct window_manager *wm)
{
    struct view *view = space_manager_find_view(sm, space_manager_active_space());
    if (!view) return NULL;

    uint32_t best_id   = 0;
    uint32_t best_area = UINT32_MAX;

    for (struct window_node *node = window_node_find_first_leaf(view->root); node != NULL; node = window_node_find_next_leaf(node)) {
        uint32_t area = node->area.w * node->area.h;
        if (area <= best_area) {
            best_id   = node->window_order[0];
            best_area = area;
        }
    }

    return best_id ? window_manager_find_window(wm, best_id) : NULL;
}

struct window *window_manager_find_sibling_for_managed_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return NULL;

    struct window_node *sibling_node = window_node_is_left_child(node) ? node->parent->right : node->parent->left;
    if (!window_node_is_leaf(sibling_node)) return NULL;

    return window_manager_find_window(wm, sibling_node->window_order[0]);
}

struct window *window_manager_find_first_nephew_for_managed_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return NULL;

    struct window_node *sibling_node = window_node_is_left_child(node) ? node->parent->right : node->parent->left;
    if (window_node_is_leaf(sibling_node) || !window_node_is_leaf(sibling_node->left)) return NULL;

    return window_manager_find_window(wm, sibling_node->left->window_order[0]);
}

struct window *window_manager_find_second_nephew_for_managed_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return NULL;

    struct window_node *sibling_node = window_node_is_left_child(node) ? node->parent->right : node->parent->left;
    if (window_node_is_leaf(sibling_node) || !window_node_is_leaf(sibling_node->right)) return NULL;

    return window_manager_find_window(wm, sibling_node->right->window_order[0]);
}

struct window *window_manager_find_uncle_for_managed_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return NULL;

    struct window_node *grandparent = node->parent->parent;
    if (!grandparent) return NULL;

    struct window_node *uncle_node = window_node_is_left_child(node->parent) ? grandparent->right : grandparent->left;
    if (!window_node_is_leaf(uncle_node)) return NULL;

    return window_manager_find_window(wm, uncle_node->window_order[0]);
}

struct window *window_manager_find_first_cousin_for_managed_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return NULL;

    struct window_node *grandparent = node->parent->parent;
    if (!grandparent) return NULL;

    struct window_node *uncle_node = window_node_is_left_child(node->parent) ? grandparent->right : grandparent->left;
    if (window_node_is_leaf(uncle_node) || !window_node_is_leaf(uncle_node->left)) return NULL;

    return window_manager_find_window(wm, uncle_node->left->window_order[0]);
}

struct window *window_manager_find_second_cousin_for_managed_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view) return NULL;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->parent) return NULL;

    struct window_node *grandparent = node->parent->parent;
    if (!grandparent) return NULL;

    struct window_node *uncle_node = window_node_is_left_child(node->parent) ? grandparent->right : grandparent->left;
    if (window_node_is_leaf(uncle_node) || !window_node_is_leaf(uncle_node->right)) return NULL;

    return window_manager_find_window(wm, uncle_node->right->window_order[0]);
}

void window_manager_make_key_window(ProcessSerialNumber *window_psn, uint32_t window_id)
{
    //
    // :SynthesizedEvent
    //
    // NOTE(asmvik): These events will be picked up by an event-tap
    // registered at the "Annotated Session" location; specifying that an
    // event-tap is placed at the point where session events have been
    // annotated to flow to an application.
    //
    // NOTE: the buffer is local because leaving Mission Control also calls this from the main queue.
    //

    uint8_t event_bytes[0xf8] = {0};
    event_bytes[0x04] = 0xf8;
    event_bytes[0x3a] = 0x10;
    memcpy(event_bytes + 0x3c, &window_id, sizeof(uint32_t));

    //
    // NOTE: the high words below complete zeroed low words into four -1e6 doubles instead of
    // NaN event locations, which close Chrome PWAs (#2816, #1355).
    //

    memcpy(event_bytes + 0x14, "\x80\x84\x2e\xc1", 4);
    memcpy(event_bytes + 0x1c, "\x80\x84\x2e\xc1", 4);
    memcpy(event_bytes + 0x24, "\x80\x84\x2e\xc1", 4);
    memcpy(event_bytes + 0x2c, "\x80\x84\x2e\xc1", 4);

    event_bytes[0x08] = 0x01;
    SLPSPostEventRecordTo(window_psn, event_bytes);

    event_bytes[0x08] = 0x02;
    SLPSPostEventRecordTo(window_psn, event_bytes);
}

//
// NOTE: A key event alone does not make the window that had the keyboard give it up, which leaves two windows
// of one application drawn as active. They have to be deactivated first, like when focusing a window normally.
//
void window_manager_transfer_key_window(ProcessSerialNumber *window_psn, uint32_t window_id, uint32_t old_ids[2])
{
    uint8_t event_bytes[0xf8] = {0};
    event_bytes[0x04] = 0xf8;
    event_bytes[0x08] = 0x0d;

    bool deactivated = false;
    for (int i = 0; i < 2; ++i) {
        if (!old_ids[i] || old_ids[i] == window_id) continue;
        if (i == 1 && old_ids[1] == old_ids[0]) continue;

        event_bytes[0x8a] = 0x02;
        memcpy(event_bytes + 0x3c, &old_ids[i], sizeof(uint32_t));
        SLPSPostEventRecordTo(window_psn, event_bytes);
        deactivated = true;
    }

    if (deactivated) {
        usleep(40000);

        event_bytes[0x8a] = 0x01;
        memcpy(event_bytes + 0x3c, &window_id, sizeof(uint32_t));
        SLPSPostEventRecordTo(window_psn, event_bytes);
    }

    window_manager_make_key_window(window_psn, window_id);
}

static struct view *window_manager_visible_linear_view(struct window_manager *wm, struct window *window)
{
    if (!window || !window->placed_size.width) return NULL;

    struct view *view = window_manager_find_managed_window(wm, window);
    return view && view_is_linear_layout(view) && space_is_visible(view->sid) ? view : NULL;
}

static bool window_manager_linear_window_is_past_edge(struct window_manager *wm, struct window *window, uint32_t *did, CGRect *frame)
{
    struct view *view = window_manager_visible_linear_view(wm, window);
    if (!view) return false;
    if (SLSGetWindowBounds(g_connection, window->id, frame) != kCGErrorSuccess) return false;

    *did = space_display_id(view->sid);
    CGRect bounds = CGDisplayBounds(*did);
    return CGRectGetMinX(*frame) < CGRectGetMinX(bounds) || CGRectGetMaxX(*frame) > CGRectGetMaxX(bounds);
}

//
// NOTE: some applications (Gemini) move a window that reaches past the edge of the display back to that edge when it
// is raised, and it shows there until the layout is updated. A slide that goes nowhere keeps it where it is; the
// one that brings it into view takes over from there.
//
static void window_manager_hold_linear_window(struct window_manager *wm, uint32_t window_id)
{
    uint32_t did;
    CGRect frame;
    struct window *window = window_manager_find_window(wm, window_id);
    if (!window_manager_linear_window_is_past_edge(wm, window, &did, &frame)) return;
    if (window->is_parked || fabs(frame.origin.x - window->placed_x) >= 1.0) return;
    if (wm->layout_animation_duration <= 0.0f || window_manager_is_window_sliding(window_id)) return;

    CGRect bounds = CGDisplayBounds(did);

    // NOTE: moving it with its center on no display would give it to the main one (view_flush_linear).
    if (did != CGMainDisplayID() && (CGRectGetMidX(frame) <= CGRectGetMinX(bounds) || CGRectGetMidX(frame) >= CGRectGetMaxX(bounds))) return;

    struct window_slide slide = {
        .wid    = window_id,
        .from_x = frame.origin.x,
        .from_y = frame.origin.y,
        .to_x   = frame.origin.x,
        .to_y   = frame.origin.y,
        .end_x  = frame.origin.x,
        .end_y  = frame.origin.y,
        .w      = frame.size.width,
        .h      = frame.size.height
    };
    window_manager_slide_windows(NULL, 0, &slide, 1);
}

void window_manager_focus_window_without_raise(ProcessSerialNumber *window_psn, uint32_t window_id)
{
    TIME_FUNCTION;

    window_manager_hold_linear_window(&g_window_manager, window_id);

    if (psn_equals(window_psn, &g_window_manager.focused_window_psn)) {
        memset(g_event_bytes, 0, 0xf8);
        g_event_bytes[0x04] = 0xf8;
        g_event_bytes[0x08] = 0x0d;

        g_event_bytes[0x8a] = 0x02;
        memcpy(g_event_bytes + 0x3c, &g_window_manager.focused_window_id, sizeof(uint32_t));
        SLPSPostEventRecordTo(&g_window_manager.focused_window_psn, g_event_bytes);

        //
        // @hack
        // Artificially delay the activation by 40ms. This is necessary
        // because some applications appear to be confused if both of
        // the events appear instantaneously.
        //

        usleep(40000);

        g_event_bytes[0x8a] = 0x01;
        memcpy(g_event_bytes + 0x3c, &window_id, sizeof(uint32_t));
        SLPSPostEventRecordTo(window_psn, g_event_bytes);
    }

    _SLPSSetFrontProcessWithOptions(window_psn, window_id, kCPSUserGenerated);
    window_manager_make_key_window(window_psn, window_id);
}

//
// NOTE: going back in an accordion, the expanded window slides down and uncovers the one that gains focus. Raising
// that one would hide the movement, so it is placed right below the window that follows it instead. Returns false
// if this does not apply, or if windows can not be ordered, and the window should be raised as usual.
//
bool window_manager_focus_window_uncovered(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || !view_is_linear_layout(view) || !space_is_visible(view->sid)) return false;

    if (view->layout == VIEW_SCROLL) {
        struct window_node *node = view_find_window_node(view, window->id);
        if (!node || !view_scroll_order_uncovered(view, node, window->id)) return false;

        window_manager_focus_window_without_raise(&window->application->psn, window->id);
        return true;
    }

    if (!wm->focused_window_id || wm->focused_window_id != view->linear_window_id) return false;

    uint32_t next_id = 0;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        if (window_node_contains_window(node, wm->focused_window_id)) return false;
        if (!window_node_contains_window(node, window->id)) continue;
        if (node->zoom) return false;

        do {
            node = window_node_find_next_leaf(node);
        } while (node && !window_node_is_occupied(node));
        next_id = node && !node->is_order_forward ? node->window_order[0] : 0;
        break;
    }

    if (!next_id) return false;

    //
    // NOTE: the expanded window was raised above the ones that follow it. It takes its place below them again before
    // it slides, or it would be put behind all others by then and move out of sight.
    //
    uint32_t prev_id = 0;
    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        if (!window_node_is_occupied(node)) continue;
        if (prev_id && !node->is_order_forward) scripting_addition_order_window(node->window_order[0], 1, prev_id);
        if (prev_id || window_node_contains_window(node, wm->focused_window_id)) prev_id = node->window_order[0];
    }

    if (!scripting_addition_order_window(window->id, -1, next_id)) return false;

    window_manager_focus_window_without_raise(&window->application->psn, window->id);
    return true;
}

//
// NOTE: a scrolled window that is out of view is behind one that is in view, and would show on top of it from the time it
// is raised until the layout is updated. It goes past the edge first, which is where it slides in from. On other displays
// it can not be there (view_flush_linear).
//
static void window_manager_unpark_linear_window(struct window_manager *wm, struct window *window)
{
    struct view *view = window_manager_visible_linear_view(wm, window);
    if (!view || !window->is_parked || space_display_id(view->sid) != CGMainDisplayID()) return;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || !node->is_parked || node->parked_x != node->area.x) return;

    window_manager_cancel_window_slide(window->id);
    scripting_addition_move_window(window->id, (int) node->parked_x, (int) node->area.y);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
void window_manager_focus_window_with_raise(ProcessSerialNumber *window_psn, uint32_t window_id, AXUIElementRef window_ref)
{
    TIME_FUNCTION;

    //
    // NOTE: even if it is held, a window that moves itself as it is raised covers the others for a frame. Applications
    // do not notice when it is ordered through the scripting-addition. Activating the application as a whole would
    // also raise its last used window, which can be out of view behind another one and shows on top of it until the
    // layout is updated. Within the application that has focus already it takes a raise to change the window.
    //
    struct window *window = window_manager_find_window(&g_window_manager, window_id);
    window_manager_unpark_linear_window(&g_window_manager, window);

    if (!psn_equals(window_psn, &g_window_manager.focused_window_psn) &&
        window_manager_visible_linear_view(&g_window_manager, window) &&
        scripting_addition_order_window(window_id, 1, 0)) {
        window_manager_focus_window_without_raise(window_psn, window_id);
        return;
    }

    window_manager_hold_linear_window(&g_window_manager, window_id);

    pid_t pid = 0;
    GetProcessPID(window_psn, &pid);
    if (pid > 0) {
        NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
        if (app) {
            [app activateWithOptions:NSApplicationActivateIgnoringOtherApps];
        }
    }

    //
    // NOTE: activating the application keeps the menu bar in sync, but it brings the application's
    // own key window forward; make the requested window key so that keyboard input goes to it.
    //

    _SLPSSetFrontProcessWithOptions(window_psn, window_id, kCPSUserGenerated);
    window_manager_make_key_window(window_psn, window_id);
    AXUIElementPerformAction(window_ref, kAXRaiseAction);
}
#pragma clang diagnostic pop

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
struct application *window_manager_focused_application(struct window_manager *wm)
{
    TIME_FUNCTION;

    ProcessSerialNumber psn = {0};
    _SLPSGetFrontProcess(&psn);

    pid_t pid;
    GetProcessPID(&psn, &pid);

    return window_manager_find_application(wm, pid);
}

struct window *window_manager_focused_window(struct window_manager *wm)
{
    TIME_FUNCTION;

    struct application *application = window_manager_focused_application(wm);
    if (!application) return NULL;

    uint32_t window_id = application_focused_window(application);
    return window_manager_find_window(wm, window_id);
}
#pragma clang diagnostic pop

bool window_manager_find_lost_front_switched_event(struct window_manager *wm, pid_t pid)
{
    return table_find(&wm->application_lost_front_switched_event, &pid) != NULL;
}

void window_manager_remove_lost_front_switched_event(struct window_manager *wm, pid_t pid)
{
    table_remove(&wm->application_lost_front_switched_event, &pid);
}

void window_manager_add_lost_front_switched_event(struct window_manager *wm, pid_t pid)
{
    table_add(&wm->application_lost_front_switched_event, &pid, (void *)(intptr_t) 1);
}

bool window_manager_find_lost_focused_event(struct window_manager *wm, uint32_t window_id)
{
    return wm->focused_window_request_id == window_id && table_find(&wm->window_lost_focused_event, &window_id) != NULL;
}

void window_manager_remove_lost_focused_event(struct window_manager *wm, uint32_t window_id)
{
    table_remove(&wm->window_lost_focused_event, &window_id);
}

void window_manager_add_lost_focused_event(struct window_manager *wm, uint32_t window_id)
{
    wm->focused_window_request_id = window_id;
    table_add(&wm->window_lost_focused_event, &window_id, (void *)(intptr_t) 1);
}

static void window_manager_replay_lost_focused_event(struct window_manager *wm, uint32_t window_id)
{
    bool replay = window_manager_find_lost_focused_event(wm, window_id);
    window_manager_remove_lost_focused_event(wm, window_id);
    if (replay) event_loop_post(&g_event_loop, WINDOW_FOCUSED, (void *)(intptr_t) window_id, WINDOW_FOCUS_REPLAY);
}

struct window *window_manager_find_window(struct window_manager *wm, uint32_t window_id)
{
    return table_find(&wm->window, &window_id);
}

void window_manager_remove_window(struct window_manager *wm, uint32_t window_id)
{
    if (wm->float_front_wid == window_id) wm->float_front_wid = 0;
    table_remove(&wm->window, &window_id);
}

void window_manager_add_window(struct window_manager *wm, struct window *window)
{
    window_manager_remove_lingering_float_window(wm, window->id);
    table_add(&wm->window, &window->id, window);
}

struct application *window_manager_find_application(struct window_manager *wm, pid_t pid)
{
    return table_find(&wm->application, &pid);
}

void window_manager_remove_application(struct window_manager *wm, pid_t pid)
{
    table_remove(&wm->application, &pid);
}

void window_manager_add_application(struct window_manager *wm, struct application *application)
{
    table_add(&wm->application, &application->pid, application);
}

struct window **window_manager_find_application_windows(struct window_manager *wm, struct application *application, int *window_count)
{
    *window_count = 0;
    struct window **window_list = ts_alloc_list(struct window *, wm->window.count);

    table_for (struct window *window, wm->window, {
        if (window->application == application) {
            window_list[(*window_count)++] = window;
        }
    })

    return window_list;
}

static void window_manager_configure_window(struct space_manager *sm, struct window_manager *wm, struct window *window, char *window_title, char *window_role, char *window_subrole, bool one_shot_rules);

struct window *window_manager_create_and_add_window(struct space_manager *sm, struct window_manager *wm, struct application *application, AXUIElementRef window_ref, uint32_t window_id, bool one_shot_rules)
{
    struct window *window = window_create(application, window_ref, window_id);

    char *window_title = window_title_ts(window);
    char *window_role = window_role_ts(window);
    char *window_subrole = window_subrole_ts(window);
    debug("%s:%d %s - %s (%s:%s:%d)\n", __FUNCTION__, window->id, window->application->name, window_title, window_role, window_subrole, window->is_root);

    if (window_is_unknown(window)) {
        debug("%s: ignoring AXUnknown window %s %d\n", __FUNCTION__, window->application->name, window->id);
        window_manager_remove_lost_focused_event(wm, window->id);
        window_destroy(window);
        return NULL;
    }

    //
    // NOTE(asmvik): Attempt to track **all** windows.
    //

    if (!window_observe(window)) {
        debug("%s: could not observe %s %d\n", __FUNCTION__, window->application->name, window->id);
        window_manager_remove_lost_focused_event(wm, window->id);
        window_unobserve(window);
        if (__sync_bool_compare_and_swap(&window->id_ptr, &window->id, NULL)) {
            window_destroy(window);
        }
        return NULL;
    }

    window_manager_replay_lost_focused_event(wm, window->id);

    window_manager_add_window(wm, window);

    window_manager_configure_window(sm, wm, window, window_title, window_role, window_subrole, one_shot_rules);
    return window;
}

static void window_manager_configure_window(struct space_manager *sm, struct window_manager *wm, struct window *window, char *window_title, char *window_role, char *window_subrole, bool one_shot_rules)
{
    //
    // NOTE(asmvik): However, only **root windows** are eligible for management.
    //

    if (window->is_root) {

        int rule_count = buf_len(wm->rules);
        if (window_check_flag(window, WINDOW_PENDING_ROLE)) {
            // Rules are appended in generation order, even when a label is replaced.
            while (rule_count && wm->rules[rule_count-1].generation > window->pending_rule_generation) --rule_count;
            window_clear_flag(window, WINDOW_PENDING_ROLE);
            window_clear_flag(window, WINDOW_PENDING_ONE_SHOT);
        }

        //
        // NOTE(asmvik): A lot of windows misreport their accessibility role, so we allow the user
        // to specify rules to make sure that we do in fact manage these windows properly.
        //
        // This part of the rule must be applied at this stage (prior to other rule properties), and if
        // no such rule matches this window, it will be ignored if it does not have a role of kAXWindowRole.
        //

        window_manager_apply_manage_rules_to_window(sm, wm, window, window_title, window_role, window_subrole, one_shot_rules, rule_count);

        // Allow explicit manage rules to match an empty role before deferring capture.
        if ((!window->role || !window->subrole) && !window_check_rule_flag(window, WINDOW_RULE_MANAGED)) {
            window->pending_rule_generation = wm->rule_generation;
            window_set_flag(window, WINDOW_FLOAT);
            window_set_flag(window, WINDOW_PENDING_ROLE);
            if (one_shot_rules) window_set_flag(window, WINDOW_PENDING_ONE_SHOT);
            return;
        }

        if (window_manager_is_window_eligible(window)) {
            window->is_eligible = true;
            window_manager_apply_rules_to_window(sm, wm, window, window_title, window_role, window_subrole, one_shot_rules, rule_count);
            window_manager_purify_window(wm, window);
            window_manager_set_window_opacity(wm, window, 0.0f);

            if (window->application->is_hidden)                      return;
            if (window_check_flag(window, WINDOW_MINIMIZE))          return;
            if (window_check_flag(window, WINDOW_FULLSCREEN))        return;
            if (window_check_rule_flag(window, WINDOW_RULE_MANAGED)) return;

            if (window_check_rule_flag(window, WINDOW_RULE_FULLSCREEN)) {
                window_clear_rule_flag(window, WINDOW_RULE_FULLSCREEN);
                return;
            }

            if (window_manager_window_must_float(window)) {
                if (!window_check_flag(window, WINDOW_FLOAT)) {
                    window_set_flag(window, WINDOW_FLOAT);
                    window_set_flag(window, WINDOW_FLOAT_CAPTURE);
                }
            }
        } else {
            debug("%s ignoring incorrectly marked window %s %d\n", __FUNCTION__, window->application->name, window->id);
            window_set_flag(window, WINDOW_FLOAT);

            //
            // NOTE(asmvik): Print window information when debug_output is enabled.
            // Useful for identifying and creating rules if this window should in fact be managed.
            //

            if (g_verbose) {
                fprintf(stdout, "window info: \n");
                window_serialize(stdout, window, 0);
                fprintf(stdout, "\n");
            }
        }
    } else {
        debug("%s ignoring child window %s %d\n", __FUNCTION__, window->application->name, window->id);
        window_set_flag(window, WINDOW_FLOAT);

        //
        // NOTE(asmvik): Print window information when debug_output is enabled.
        //

        if (g_verbose) {
            fprintf(stdout, "window info: \n");
            window_serialize(stdout, window, 0);
            fprintf(stdout, "\n");
        }
    }
}

void window_manager_remove_used_one_shot_rules(struct window_manager *wm)
{
    int rule_len = buf_len(wm->rules);
    for (int i = 0; i < rule_len; ++i) {
        if (rule_check_flag(&wm->rules[i], RULE_ONE_SHOT_REMOVE)) {
            rule_destroy(&wm->rules[i]);
            if (buf_del_ordered(wm->rules, i)) {
                --i;
                --rule_len;
            }
        }
    }
}

bool window_manager_add_untracked_application_windows(struct space_manager *sm, struct window_manager *wm, struct application *application)
{
    CFArrayRef window_list = application_window_list(application);
    if (!window_list) return false;

    bool added = false;
    for (int i = 0; i < CFArrayGetCount(window_list); ++i) {
        AXUIElementRef window_ref = CFArrayGetValueAtIndex(window_list, i);
        uint32_t window_id = ax_window_id(window_ref);
        if (!window_id || window_manager_find_window(wm, window_id)) continue;

        CFTypeRef role = NULL, subrole = NULL;
        AXUIElementCopyAttributeValue(window_ref, kAXRoleAttribute, &role);
        AXUIElementCopyAttributeValue(window_ref, kAXSubroleAttribute, &subrole);
        bool is_window = role && CFEqual(role, kAXWindowRole) && !(subrole && CFEqual(subrole, kAXUnknownSubrole));
        if (role) CFRelease(role);
        if (subrole) CFRelease(subrole);

        if (!is_window) continue;

        // NOTE: nothing else announces this window, so it is as new to rules and signals as one from WINDOW_CREATED.
        struct window *window = window_manager_create_and_add_window(sm, wm, application, CFRetain(window_ref), window_id, true);
        if (!window) continue;

        window_manager_remove_used_one_shot_rules(wm);
        if (window_manager_is_window_eligible(window)) event_signal_push(SIGNAL_WINDOW_CREATED, window);
        added = true;
    }

    CFRelease(window_list);
    if (added) update_window_notifications();
    return added;
}

struct window **window_manager_add_application_windows(struct space_manager *sm, struct window_manager *wm, struct application *application, int *count)
{
    *count = 0;
    CFArrayRef window_list = application_window_list(application);
    if (!window_list) return NULL;

    int window_count = CFArrayGetCount(window_list);
    struct window **list = ts_alloc_list(struct window *, window_count);

    for (int i = 0; i < window_count; ++i) {
        AXUIElementRef window_ref = CFArrayGetValueAtIndex(window_list, i);

        uint32_t window_id = ax_window_id(window_ref);
        if (!window_id || window_manager_find_window(wm, window_id)) continue;

        struct window *window = window_manager_create_and_add_window(sm, wm, application, CFRetain(window_ref), window_id, true);
        if (window) list[(*count)++] = window;
    }

    window_manager_remove_used_one_shot_rules(wm);

    CFRelease(window_list);
    return list;
}

static uint32_t *window_manager_existing_application_window_list(struct application *application, int *window_count)
{
    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return NULL;

    int space_count = 0;
    uint64_t *space_list = NULL;

    for (int i = 0; i < display_count; ++i) {
        int count;
        uint64_t *list = display_space_list(display_list[i], &count);
        if (!list) continue;

        //
        // NOTE(asmvik): display_space_list(..) uses a linear allocator,
        // and so we only need to track the beginning of the first list along
        // with the total number of windows that have been allocated.
        //

        if (!space_list) space_list = list;
        space_count += count;
    }

    return space_list ? space_window_list_for_connection(space_list, space_count, application ? application->connection : 0, window_count, true) : NULL;
}

#define AX_REMOTE_TOKEN_SCAN_MAX 0x1000

// NOTE: the tab bar belongs to whichever member is showing, so only a tracked window can name a group.
// Answer yes when a window will not say -- a skip on no evidence silently costs an application its tabs.
// An application that times out is the exception: each probe of the scan would block the event loop.
static bool window_manager_application_has_tab_group(struct window_manager *wm, uint32_t *window_list, int window_count)
{
    bool answered = false;

    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_manager_find_window(wm, window_list[i]);
        if (!window || !window->ref) continue;

        CFArrayRef children_ref = NULL;
        AXError error = AXUIElementCopyAttributeValue(window->ref, kAXChildrenAttribute, (CFTypeRef *) &children_ref);
        if (error == kAXErrorCannotComplete) return false;
        if (error != kAXErrorSuccess || !children_ref) return true;

        answered = true;
        bool found = false;
        for (int j = 0; j < CFArrayGetCount(children_ref) && !found; ++j) {
            CFTypeRef role_ref = NULL;
            if (AXUIElementCopyAttributeValue(CFArrayGetValueAtIndex(children_ref, j), kAXRoleAttribute, &role_ref) != kAXErrorSuccess) continue;
            if (!role_ref) continue;

            found = CFEqual(role_ref, CFSTR("AXTabGroup"));
            CFRelease(role_ref);
        }

        CFRelease(children_ref);
        if (found) return true;
    }

    return !answered;
}

// NOTE: a hidden native tab is ordered out and on no space, and the AX API hands out no element for
// one -- hence the remote-token scan. Do not route this through space_window_list_for_connection: its
// admission is free to reject this exact shape, which is the dead ordered-out window it must filter.
void window_manager_add_existing_application_tabs(struct space_manager *sm, struct window_manager *wm, struct application *application)
{
    uint64_t set_tags = 0;
    uint64_t clear_tags = 0;

    CFArrayRef space_list_ref = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayRef window_list_ref = SLSCopyWindowsWithOptionsAndTags(g_connection, application->connection, space_list_ref, 0x7, &set_tags, &clear_tags);
    CFRelease(space_list_ref);
    if (!window_list_ref) return;

    int count = CFArrayGetCount(window_list_ref);
    if (!count) {
        CFRelease(window_list_ref);
        return;
    }

    CFTypeRef query = SLSWindowQueryWindows(g_connection, window_list_ref, count);
    CFTypeRef iterator = SLSWindowQueryResultCopyWindows(query);

    uint32_t unseen[64];
    uint32_t tracked[64];
    int unseen_count = 0;
    int tracked_count = 0;

    while (SLSWindowIteratorAdvance(iterator)) {
        uint32_t wid = SLSWindowIteratorGetWindowID(iterator);

        if (window_manager_find_window(wm, wid)) {
            if (tracked_count < array_count(tracked)) tracked[tracked_count++] = wid;
            continue;
        }

        if (unseen_count == array_count(unseen))            continue;
        if (SLSWindowIteratorGetParentID(iterator) != 0)    continue;
        if (SLSWindowIteratorGetLevel(iterator) != 0)       continue;

        uint64_t attributes = SLSWindowIteratorGetAttributes(iterator);
        if (attributes != 0x0 && attributes != 0x1)         continue;

        uint64_t tags = SLSWindowIteratorGetTags(iterator);
        if (!(tags & 0x300000000000000) || !(tags & 0x1))   continue;

        uint8_t ordered_in = 0;
        SLSWindowIsOrderedIn(g_connection, wid, &ordered_in);
        if (ordered_in)                                     continue;

        unseen[unseen_count++] = wid;
    }

    CFRelease(query);
    CFRelease(iterator);
    CFRelease(window_list_ref);

    if (!unseen_count || !tracked_count) return;

    if (!window_manager_application_has_tab_group(wm, tracked, tracked_count)) {
        debug("%s: %s skipped %d candidates, no tab group\n", __FUNCTION__, application->name, unseen_count);
        return;
    }

    CFMutableDataRef data_ref = CFDataCreateMutable(NULL, 0x14);
    CFDataIncreaseLength(data_ref, 0x14);

    uint8_t *data = CFDataGetMutableBytePtr(data_ref);
    *(uint32_t *) (data + 0x0) = application->pid;
    *(uint32_t *) (data + 0x8) = 0x636f636f;

    int seeded = 0;
    int remaining = unseen_count;

    for (uint64_t element_id = 0; element_id < AX_REMOTE_TOKEN_SCAN_MAX && remaining > 0; ++element_id) {
        memcpy(data + 0xc, &element_id, sizeof(uint64_t));
        AXUIElementRef element_ref = _AXUIElementCreateWithRemoteToken(data_ref);
        if (!element_ref) continue;

        CFTypeRef role = NULL;
        AXError error = AXUIElementCopyAttributeValue(element_ref, kAXRoleAttribute, &role);
        bool consumed = false;

        if (role) {
            if (CFEqual(role, kAXWindowRole)) {
                uint32_t element_wid = ax_window_id(element_ref);

                for (int i = 0; element_wid && i < unseen_count; ++i) {
                    if (unseen[i] != element_wid) continue;
                    unseen[i] = 0;
                    --remaining;

                    // NOTE: an application can also keep other windows ordered out, like the quick terminal
                    // of Ghostty, which is a dialog. Tracking one makes it look like the application has a
                    // window on every space, so it would never pull the user to the space of its real windows.
                    CFTypeRef subrole = NULL;
                    AXUIElementCopyAttributeValue(element_ref, kAXSubroleAttribute, &subrole);
                    bool is_tab = subrole && CFEqual(subrole, kAXStandardWindowSubrole);
                    if (subrole) CFRelease(subrole);
                    if (!is_tab) break;

                    // NOTE: the element belongs to the window from here on, even if none is returned.
                    consumed = true;
                    struct window *window = window_manager_create_and_add_window(sm, wm, application, element_ref, element_wid, false);
                    if (window) {
                        window_set_flag(window, WINDOW_TAB_MEMBER);
                        ++seeded;
                    }
                    break;
                }
            }
            CFRelease(role);
        }

        if (!consumed) CFRelease(element_ref);
        if (error == kAXErrorCannotComplete) break;
    }

    CFRelease(data_ref);
    debug("%s: %s seeded %d of %d unseen\n", __FUNCTION__, application->name, seeded, unseen_count);
}

void window_manager_release_tab_members(struct window_manager *wm)
{
    table_for (struct window *window, wm->window, {
        window_clear_flag(window, WINDOW_TAB_MEMBER);
    })
}

void window_manager_add_existing_tabs(struct space_manager *sm, struct window_manager *wm)
{
    table_for (struct application *application, wm->application, {
        window_manager_add_existing_application_tabs(sm, wm, application);
    })

    update_window_notifications();
}

// NOTE: a window that its application lists but yabai does not track is never picked up again -- no
// further create is posted for it, and a restart can resolve the wrong window of the same application.
// Only the log shows when it happened, so name it there the first time it is seen untracked.
static uint32_t *g_reported_untracked;

static bool window_manager_untracked_was_reported(uint32_t wid, bool forget)
{
    for (int i = 0; i < buf_len(g_reported_untracked); ++i) {
        if (g_reported_untracked[i] != wid) continue;
        if (forget) buf_del(g_reported_untracked, i);
        return true;
    }

    return false;
}

static int window_manager_report_untracked_application_windows(struct window_manager *wm, struct application *application, const char *reason)
{
    CFArrayRef window_list_ref = application_window_list(application);
    if (!window_list_ref) return 0;

    int count = 0;
    for (int i = 0; i < CFArrayGetCount(window_list_ref); ++i) {
        AXUIElementRef window_ref = CFArrayGetValueAtIndex(window_list_ref, i);
        uint32_t wid = ax_window_id(window_ref);
        if (!wid) continue;

        if (window_manager_find_window(wm, wid)) {
            window_manager_untracked_was_reported(wid, true);
            continue;
        }

        CFTypeRef role = NULL, subrole = NULL, title = NULL;
        AXUIElementCopyAttributeValue(window_ref, kAXRoleAttribute, &role);
        AXUIElementCopyAttributeValue(window_ref, kAXSubroleAttribute, &subrole);

        // NOTE: yabai ignores AXUnknown windows on purpose; once one reports a real subrole it counts.
        bool is_window = role && CFEqual(role, kAXWindowRole) && !(subrole && CFEqual(subrole, kAXUnknownSubrole));

        if (is_window && !window_manager_untracked_was_reported(wid, false)) {
            AXUIElementCopyAttributeValue(window_ref, kAXTitleAttribute, &title);
            uint8_t ordered_in = 0;
            SLSWindowIsOrderedIn(g_connection, wid, &ordered_in);

            char *subrole_str = subrole ? ts_cfstring_copy(subrole) : NULL;
            char *title_str = title && CFGetTypeID(title) == CFStringGetTypeID() ? ts_cfstring_copy(title) : NULL;
            debug("%s: UNTRACKED WINDOW %s (%d) %d %s ordered-in=%d title='%s' (on %s)\n", __FUNCTION__,
                  application->name, application->pid, wid, subrole_str ? subrole_str : "<none>", ordered_in,
                  title_str ? title_str : "", reason);

            buf_push(g_reported_untracked, wid);
            ++count;
        }

        if (role) CFRelease(role);
        if (subrole) CFRelease(subrole);
        if (title) CFRelease(title);
    }

    CFRelease(window_list_ref);
    return count;
}

int window_manager_report_untracked_windows(struct window_manager *wm, struct application *application, const char *reason)
{
    if (!g_verbose) return 0;
    if (application) return window_manager_report_untracked_application_windows(wm, application, reason);

    int count = 0;
    table_for (struct application *it, wm->application, {
        count += window_manager_report_untracked_application_windows(wm, it, reason);
    })

    return count;
}

// NOTE: a window that is drawn while none of its spaces is visible shows over other spaces -- Rex's child
// window did this and came forward during native fullscreen transitions of other applications. Nothing in
// yabai's own state shows it, so look at what is on screen.
static uint32_t *g_reported_leaked;

int window_manager_report_leaked_windows(const char *reason)
{
    if (!g_verbose) return 0;

    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return 0;

    uint64_t visible_sids[16];
    int visible_count = 0;
    for (int i = 0; i < display_count && visible_count < 16; ++i) {
        uint64_t sid = display_space_id(display_list[i]);
        if (sid) visible_sids[visible_count++] = sid;
    }

    CFArrayRef window_list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
    if (!window_list) return 0;

    int count = 0;
    uint32_t *leaked = NULL;

    for (int i = 0; i < CFArrayGetCount(window_list); ++i) {
        CFDictionaryRef info = CFArrayGetValueAtIndex(window_list, i);
        int layer = 0;
        uint32_t wid = 0;
        int pid = 0;

        CFNumberRef layer_ref = CFDictionaryGetValue(info, kCGWindowLayer);
        CFNumberRef wid_ref = CFDictionaryGetValue(info, kCGWindowNumber);
        CFNumberRef pid_ref = CFDictionaryGetValue(info, kCGWindowOwnerPID);
        if (!layer_ref || !wid_ref) continue;

        CFNumberGetValue(layer_ref, kCFNumberIntType, &layer);
        CFNumberGetValue(wid_ref, kCFNumberSInt32Type, &wid);
        if (pid_ref) CFNumberGetValue(pid_ref, kCFNumberIntType, &pid);
        if (layer != 0 || !wid) continue;

        CFArrayRef wid_ref_list = cfarray_of_cfnumbers(&wid, sizeof(uint32_t), 1, kCFNumberSInt32Type);
        CFArrayRef space_list = SLSCopySpacesForWindows(g_connection, 0x7, wid_ref_list);
        CFRelease(wid_ref_list);
        if (!space_list) continue;

        int space_count = CFArrayGetCount(space_list);
        uint64_t first_sid = 0;
        bool on_visible_space = false;

        for (int j = 0; j < space_count; ++j) {
            uint64_t sid = 0;
            CFNumberGetValue(CFArrayGetValueAtIndex(space_list, j), kCFNumberSInt64Type, &sid);
            if (j == 0) first_sid = sid;
            for (int k = 0; k < visible_count; ++k) {
                if (visible_sids[k] == sid) on_visible_space = true;
            }
        }
        CFRelease(space_list);

        // NOTE: a window on no space at all is one in transition; only a window that belongs elsewhere is leaked.
        if (space_count == 0 || on_visible_space) continue;

        ts_buf_push(leaked, wid);

        bool reported = false;
        for (int j = 0; j < buf_len(g_reported_leaked); ++j) {
            if (g_reported_leaked[j] == wid) reported = true;
        }
        if (reported) continue;

        CFStringRef owner_ref = CFDictionaryGetValue(info, kCGWindowOwnerName);
        char *owner = owner_ref ? cfstring_copy(owner_ref) : NULL;
        debug("%s: LEAKED WINDOW %s (%d) %d belongs to space %lld but is on screen (on %s)\n", __FUNCTION__,
              owner ? owner : "<unknown>", pid, wid, first_sid, reason);
        free(owner);

        buf_push(g_reported_leaked, wid);
        ++count;
    }

    CFRelease(window_list);

    // NOTE: forget windows that are no longer leaked, so a window that leaks again is reported again.
    for (int j = buf_len(g_reported_leaked) - 1; j >= 0; --j) {
        bool still = false;
        for (int k = 0; k < ts_buf_len(leaked); ++k) {
            if (leaked[k] == g_reported_leaked[j]) still = true;
        }
        if (!still) buf_del(g_reported_leaked, j);
    }

    return count;
}

bool window_manager_add_existing_application_windows(struct space_manager *sm, struct window_manager *wm, struct application *application, int refresh_index)
{
    bool result = false;

    int global_window_count;
    uint32_t *global_window_list = window_manager_existing_application_window_list(application, &global_window_count);
    if (!global_window_list) return result;

    CFArrayRef window_list_ref = application_window_list(application);
    int window_count = window_list_ref ? CFArrayGetCount(window_list_ref) : 0;

    int empty_count = 0;
    for (int i = 0; i < window_count; ++i) {
        AXUIElementRef window_ref = CFArrayGetValueAtIndex(window_list_ref, i);
        uint32_t window_id = ax_window_id(window_ref);

        //
        // @cleanup
        //
        // :Workaround
        //
        // NOTE(asmvik): The AX API appears to always include a single element for Finder that returns an empty window id.
        // This is likely the desktop window. Other similar cases should be handled the same way; simply ignore the window when
        // we attempt to do an equality check to see if we have correctly discovered the number of windows to track.
        //

        if (!window_id) {
            ++empty_count;
            continue;
        }

        if (!window_manager_find_window(wm, window_id)) {
            window_manager_create_and_add_window(sm, wm, application, CFRetain(window_ref), window_id, false);
        }
    }

    if (global_window_count != window_count-empty_count) {
        if (refresh_index == -1) {
            bool missing_window = false;
            uint32_t *app_window_list = NULL;

            for (int i = 0; i < global_window_count; ++i) {
                struct window *window = window_manager_find_window(wm, global_window_list[i]);
                if (!window) {
                    missing_window = true;
                    ts_buf_push(app_window_list, global_window_list[i]);
                }
            }

            if (missing_window) {
                debug("%s: %s has %d windows that are not yet resolved, attempting workaround\n", __FUNCTION__, application->name, ts_buf_len(app_window_list));

                //
                // NOTE(asmvik): MacOS API does not return AXUIElementRef of windows on inactive spaces.
                // However, we can just brute-force the element_id and create the AXUIElementRef ourselves.
                //
                // :Attribution
                // https://github.com/decodism
                // https://github.com/lwouis/alt-tab-macos/issues/1324#issuecomment-2631035482
                //

                CFMutableDataRef data_ref = CFDataCreateMutable(NULL, 0x14);
                CFDataIncreaseLength(data_ref, 0x14);

                uint8_t *data = CFDataGetMutableBytePtr(data_ref);
                *(uint32_t *) (data + 0x0) = application->pid;
                *(uint32_t *) (data + 0x8) = 0x636f636f;

                for (uint64_t element_id = 0; element_id < 0x7fff; ++element_id) {
                    int app_window_list_len = ts_buf_len(app_window_list);
                    if (app_window_list_len == 0) break;

                    memcpy(data+0xc, &element_id, sizeof(uint64_t));
                    AXUIElementRef element_ref = _AXUIElementCreateWithRemoteToken(data_ref);
                    if (!element_ref) continue;

                    bool consumed = false;
                    const void *role = NULL;
                    AXUIElementCopyAttributeValue(element_ref, kAXRoleAttribute, &role);

                    if (role) {
                        if (CFEqual(role, kAXWindowRole)) {
                            uint32_t element_wid = ax_window_id(element_ref);
                            bool matched = false;

                            if (element_wid != 0) {
                                for (int i = 0; i < app_window_list_len; ++i) {
                                    if (app_window_list[i] == element_wid) {
                                        matched = true;
                                        ts_buf_del(app_window_list, i);
                                        break;
                                    }
                                }
                            }

                            if (matched) {
                                window_manager_create_and_add_window(sm, wm, application, element_ref, element_wid, false);
                                consumed = true;
                            }
                        }

                        CFRelease(role);
                    }

                    if (!consumed) CFRelease(element_ref);
                }

                CFRelease(data_ref);
            }

            if (ts_buf_len(app_window_list) > 0) {
                debug("%s: workaround failed to resolve all windows for %s\n", __FUNCTION__, application->name);
                bool queued = false;
                for (int i = 0; i < buf_len(wm->applications_to_refresh); ++i) {
                    if (wm->applications_to_refresh[i] == application) { queued = true; break; }
                }
                if (!queued) {
                    application->refresh_attempts = 0;
                    application->refresh_missing = 0;
                    buf_push(wm->applications_to_refresh, application);
                }
            } else {
                debug("%s: workaround resolved all windows for %s\n", __FUNCTION__, application->name);
            }
        } else {
            bool missing_window = false;

            for (int i = 0; i < global_window_count; ++i) {
                struct window *window = window_manager_find_window(wm, global_window_list[i]);
                if (!window) {
                    missing_window = true;
                    break;
                }
            }

            if (!missing_window) {
                debug("%s: all windows for %s are now resolved\n", __FUNCTION__, application->name);
                application->refresh_attempts = 0;
                buf_del(wm->applications_to_refresh, refresh_index);
                result = true;
            }
        }
    } else if (refresh_index != -1) {
        debug("%s: all windows for %s are now resolved\n", __FUNCTION__, application->name);
        application->refresh_attempts = 0;
        buf_del(wm->applications_to_refresh, refresh_index);
        result = true;
    }

    if (window_list_ref) CFRelease(window_list_ref);

    update_window_notifications();

    return result;
}

enum window_op_error window_manager_set_window_insertion(struct space_manager *sm, struct window *window, int direction)
{
    TIME_FUNCTION;

    uint64_t sid = window_space(window->id);
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout != VIEW_BSP) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    if (view_is_master_layout(view)) {
        struct window_node *master_leaf = view_master_leaf_node(view);
        if (master_leaf && node == master_leaf && node != view->root && direction != STACK) {
            insert_feedback_destroy(node);
            node->insert_dir = 0;
            node->split = SPLIT_NONE;
            node->split_override = false;
            node->child = CHILD_NONE;
            node = view_find_master_stack_leaf(view);
            if (!node) return WINDOW_OP_ERROR_INVALID_SRC_NODE;
        }
        if (node == view->root && direction != STACK) {
            enum master_side side = view_effective_master_side(view);
            if (side == MASTER_SIDE_RIGHT) direction = DIR_WEST;
            else if (side == MASTER_SIDE_TOP) direction = DIR_SOUTH;
            else if (side == MASTER_SIDE_BOTTOM) direction = DIR_NORTH;
            else direction = DIR_EAST;
        }
    }

    if (view->insertion_point) {
        struct window_node *insert_node = view_find_window_node(view, view->insertion_point);
        if (insert_node && insert_node != node) {
            insert_feedback_destroy(insert_node);
            insert_node->split = SPLIT_NONE;
            insert_node->split_override = false;
            insert_node->child = CHILD_NONE;
            insert_node->insert_dir = 0;
        }
    }

    if (direction == node->insert_dir) {
        insert_feedback_destroy(node);
        node->split = SPLIT_NONE;
        node->split_override = false;
        node->child = CHILD_NONE;
        node->insert_dir = 0;
        view->insertion_point = 0;
        return WINDOW_OP_ERROR_SUCCESS;
    }

    node->split = SPLIT_NONE;
    node->split_override = false;
    node->child = CHILD_NONE;
    if (direction == DIR_NORTH) {
        node->split = SPLIT_X;
        node->split_override = true;
        node->child = CHILD_FIRST;
    } else if (direction == DIR_EAST) {
        node->split = SPLIT_Y;
        node->split_override = true;
        node->child = CHILD_SECOND;
    } else if (direction == DIR_SOUTH) {
        node->split = SPLIT_X;
        node->split_override = true;
        node->child = CHILD_SECOND;
    } else if (direction == DIR_WEST) {
        node->split = SPLIT_Y;
        node->split_override = true;
        node->child = CHILD_FIRST;
    }

    node->insert_dir = direction;
    view->insertion_point = node->window_order[0];
    insert_feedback_show(node);

    return WINDOW_OP_ERROR_SUCCESS;
}

enum window_op_error window_manager_stack_window(struct space_manager *sm, struct window_manager *wm, struct window *a, struct window *b)
{
    TIME_FUNCTION;

    if (a->id == b->id) return WINDOW_OP_ERROR_SAME_WINDOW;

    struct view *a_view = window_manager_find_managed_window(wm, a);
    if (!a_view) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    //
    // NOTE: check for room before b is taken out of its node, so that a full stack
    // leaves b where it is. b does not take a slot of its own if it is already in
    // the stack. Untiling b can free and merge nodes, so look up a_node again after.
    //

    struct window_node *a_node = view_find_window_node(a_view, a->id);
    int stack_count = a_node->window_count - window_node_contains_window(a_node, b->id);
    if (stack_count >= NODE_MAX_WINDOW_COUNT) return WINDOW_OP_ERROR_MAX_STACK;

    struct view *b_view = window_manager_find_managed_window(wm, b);
    if (b_view) {
        space_manager_untile_window(b_view, b);
        window_manager_remove_managed_window(wm, b->id);
        window_manager_purify_window(wm, b);
    } else if (window_check_flag(b, WINDOW_FLOAT)) {
        if (!window_manager_is_window_eligible(b)) return WINDOW_OP_ERROR_INVALID_SRC_NODE;
        // NOTE: a window that does not float is tiled when it is no longer sticky, so do that first.
        if (window_check_flag(b, WINDOW_STICKY)) window_manager_make_window_sticky(sm, wm, b, false);
        window_clear_flag(b, WINDOW_FLOAT);
        window_clear_flag(b, WINDOW_FLOAT_CAPTURE);
    }

    if (window_space(b->id) != a_view->sid) space_manager_move_window_to_space(a_view->sid, b);
    a_node = view_find_window_node(a_view, a->id);

    view_stack_window_node(a_node, b);
    window_manager_add_managed_window(wm, b, a_view);
    window_manager_adjust_layer(b, LAYER_BELOW);
    scripting_addition_order_window(b->id, 1, a_node->window_order[1]);

    if (view_is_linear_layout(a_view)) {
        view_update(a_view);
        view_flush(a_view);
        return WINDOW_OP_ERROR_SUCCESS;
    }

    struct window_node *zoom = window_node_shown_zoom(a_node);
    struct area area = zoom ? zoom->area : a_node->area;
    window_manager_animate_window((struct window_capture) { .window = b, .x = area.x, .y = area.y, .w = area.w, .h = area.h });
    return WINDOW_OP_ERROR_SUCCESS;
}

//
// NOTE: in the scroll layout a window goes into the column of the other one, below it. Within a column it takes the place
// of the other one.
//
static enum window_op_error window_manager_warp_window_to_column(struct space_manager *sm, struct view *view, struct window *a, struct window *b)
{
    if (space_manager_find_view(sm, window_space(b->id)) != view) return WINDOW_OP_ERROR_INVALID_DST_VIEW;

    struct window_node *a_node = view_find_window_node(view, a->id);
    if (!a_node) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    struct window_node *b_node = view_find_window_node(view, b->id);
    if (!b_node) return WINDOW_OP_ERROR_INVALID_DST_NODE;

    if (a_node == b_node) return WINDOW_OP_ERROR_SAME_STACK;

    bool before = view_scroll_nodes_share_column(a_node, b_node) && a_node->area.y > b_node->area.y;
    view_scroll_join_column(view, a->id, b->id, before);
    view_scroll_follow_focus(view);
    view_update(view);
    view_flush(view);
    return WINDOW_OP_ERROR_SUCCESS;
}

enum window_op_error window_manager_warp_window(struct space_manager *sm, struct window_manager *wm, struct window *a, struct window *b)
{
    TIME_FUNCTION;

    if (a->id == b->id) return WINDOW_OP_ERROR_SAME_WINDOW;

    uint64_t a_sid = window_space(a->id);
    struct view *a_view = space_manager_find_view(sm, a_sid);
    if (a_view->layout == VIEW_SCROLL) return window_manager_warp_window_to_column(sm, a_view, a, b);
    if (a_view->layout != VIEW_BSP) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

    uint64_t b_sid = window_space(b->id);
    struct view *b_view = space_manager_find_view(sm, b_sid);
    if (b_view->layout != VIEW_BSP) return WINDOW_OP_ERROR_INVALID_DST_VIEW;

    struct window_node *a_node = view_find_window_node(a_view, a->id);
    if (!a_node) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    struct window_node *b_node = view_find_window_node(b_view, b->id);
    if (!b_node) return WINDOW_OP_ERROR_INVALID_DST_NODE;

    if (a_node == b_node) return WINDOW_OP_ERROR_SAME_STACK;

    if (a_node->parent && b_node->parent &&
        a_node->parent == b_node->parent &&
        a_node->window_count == 1) {
        if (window_node_contains_window(b_node, b_view->insertion_point)) {
            b_node->parent->split = b_node->split;
            b_node->parent->split_override = b_node->split_override;
            b_node->parent->child = b_node->child;

            view_remove_window_node(a_view, a);
            window_manager_remove_managed_window(wm, a->id);
            struct window_node *a_node_add = view_add_window_node_with_insertion_point(b_view, a, b->id);
            window_manager_add_managed_window(wm, a, b_view);

            struct window_capture *window_list = NULL;
            if (a_node_add) window_node_capture_windows(a_node_add, &window_list);
            window_manager_animate_window_list(window_list, ts_buf_len(window_list));
            view_update_stack_indicators(b_view);
        } else {
            if (window_node_contains_window(a_node, a_view->insertion_point)) {
                a_view->insertion_point = b->id;
            }

            window_node_swap_window_list(a_node, b_node);

            struct window_capture *window_list = NULL;
            window_node_capture_windows(a_node, &window_list);
            window_node_capture_windows(b_node, &window_list);
            window_manager_animate_window_list(window_list, ts_buf_len(window_list));
            view_update_stack_indicators(a_view);
        }
    } else {
        if (a_view->sid == b_view->sid) {

            //
            // :NaturalWarp
            //
            // NOTE(asmvik): Precalculate both target areas and select the one that has the closest distance to the source area.
            // This allows the warp to feel more natural in terms of where the window is placed on screen, however, this is only utilized
            // for warp operations where both operands belong to the same space. There may be a better system to handle this if/when multiple
            // monitors should be supported.
            //

            struct area cf, cs;
            area_make_pair(window_node_get_split(b_view, b_node), window_node_get_gap(b_view), window_node_get_ratio(b_view, b_node), &b_node->area, &cf, &cs);

            CGPoint ca = { (int)(0.5f + a_node->area.x + a_node->area.w / 2.0f), (int)(0.5f + a_node->area.y + a_node->area.h / 2.0f) };
            float dcf = powf((ca.x - (int)(0.5f + cf.x + cf.w / 2.0f)), 2.0f) + powf((ca.y - (int)(0.5f + cf.y + cf.h / 2.0f)), 2.0f);
            float dcs = powf((ca.x - (int)(0.5f + cs.x + cs.w / 2.0f)), 2.0f) + powf((ca.y - (int)(0.5f + cs.y + cs.h / 2.0f)), 2.0f);

            if (dcf < dcs) {
                b_node->child = CHILD_FIRST;
            } else if (dcf > dcs) {
                b_node->child = CHILD_SECOND;
            } else {
                b_node->child = window_node_is_left_child(a_node) ? CHILD_FIRST : CHILD_SECOND;
            }

            struct window_node *a_node_rm = view_remove_window_node(a_view, a);
            struct window_node *a_node_add = view_add_window_node_with_insertion_point(b_view, a, b->id);

            struct window_capture *window_list = NULL;
            if (a_node_rm) {
                window_node_capture_windows(a_node_rm, &window_list);
            }

            if (a_node_add && !(a_node_rm && window_node_is_ancestor_of(a_node_rm, a_node_add))) {
                window_node_capture_windows(a_node_add, &window_list);
            }

            window_manager_animate_window_list(window_list, ts_buf_len(window_list));
            view_update_stack_indicators(a_view);
        } else {
            if (wm->focused_window_id == a->id) {
                struct window *next = window_manager_find_window_on_space_by_rank_filtering_window(wm, a_view->sid, 1, a->id);
                if (next) {
                    window_manager_focus_window_with_raise(&next->application->psn, next->id, next->ref);
                } else {
                    _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
                }
            }

            //
            // :NaturalWarp
            //
            // TODO(asmvik): Warp operations with operands that belong to different monitors does not yet implement a heuristic to select
            // the target area that feels the most natural in terms of where the window is placed on screen. Is it possible to do better when
            // warping between spaces that belong to the same monitor as well??
            //

            space_manager_untile_window(a_view, a);
            window_manager_remove_managed_window(wm, a->id);
            space_manager_move_window_to_space(b_view->sid, a);
            space_manager_tile_window_on_space_with_insertion_point(sm, a, b_view->sid, b->id);
            window_manager_add_managed_window(wm, a, b_view);
        }
    }

    return WINDOW_OP_ERROR_SUCCESS;
}

//
// NOTE: the window at the top or the bottom of the column, from where the previous and the next one are in another column.
//
struct window *window_manager_column_edge_window(struct space_manager *sm, struct window_manager *wm, struct window *window, bool last)
{
    struct view *view = space_manager_find_view(sm, window_space(window->id));
    if (view->layout != VIEW_SCROLL) return window;

    struct window *edge = window_manager_find_window(wm, view_scroll_column_edge_window(view, window->id, last));
    return edge ? edge : window;
}

enum window_op_error window_manager_swap_window_column(struct space_manager *sm, struct window *a, struct window *b)
{
    TIME_FUNCTION;

    struct view *view = space_manager_find_view(sm, window_space(a->id));
    if (!view_is_linear_layout(view)) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;
    if (!view_find_window_node(view, a->id)) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    if (space_manager_find_view(sm, window_space(b->id)) != view) return WINDOW_OP_ERROR_INVALID_DST_VIEW;
    if (!view_find_window_node(view, b->id)) return WINDOW_OP_ERROR_INVALID_DST_NODE;

    if (!view_scroll_swap_columns(view, a->id, b->id)) return WINDOW_OP_ERROR_SAME_STACK;

    view_scroll_follow_focus(view);
    view_update(view);
    view_flush(view);
    return WINDOW_OP_ERROR_SUCCESS;
}

enum window_op_error window_manager_swap_window(struct space_manager *sm, struct window_manager *wm, struct window *a, struct window *b)
{
    TIME_FUNCTION;

    if (a->id == b->id) return WINDOW_OP_ERROR_SAME_WINDOW;

    uint64_t a_sid = window_space(a->id);
    struct view *a_view = space_manager_find_view(sm, a_sid);

    uint64_t b_sid = window_space(b->id);
    struct view *b_view = space_manager_find_view(sm, b_sid);

    struct window_node *a_node = view_find_window_node(a_view, a->id);
    if (!a_node) return WINDOW_OP_ERROR_INVALID_SRC_NODE;

    struct window_node *b_node = view_find_window_node(b_view, b->id);
    if (!b_node) return WINDOW_OP_ERROR_INVALID_DST_NODE;

    if (a_node == b_node) {
        int a_list_index = 0;
        int a_order_index = 0;

        int b_list_index = 0;
        int b_order_index = 0;

        for (int i = 0; i < a_node->window_count; ++i) {
            if (a_node->window_list[i] == a->id) {
                a_list_index = i;
            } else if (a_node->window_list[i] == b->id) {
                b_list_index = i;
            }

            if (a_node->window_order[i] == a->id) {
                a_order_index = i;
            } else if (a_node->window_order[i] == b->id) {
                b_order_index = i;
            }
        }

        a_node->window_list[a_list_index] = b->id;
        a_node->window_order[a_order_index] = b->id;

        a_node->window_list[b_list_index] = a->id;
        a_node->window_order[b_order_index] = a->id;
        insert_feedback_rekey(a_node);

        if (a->id == wm->focused_window_id) {
            window_manager_focus_window_with_raise(&b->application->psn, b->id, b->ref);
        } else if (b->id == wm->focused_window_id) {
            window_manager_focus_window_with_raise(&a->application->psn, a->id, a->ref);
        }

        return WINDOW_OP_ERROR_SUCCESS;
    }

    bool a_visible = space_is_visible(a_view->sid);
    bool b_visible = space_is_visible(b_view->sid);

    if (view_is_linear_layout(a_view)) {
        if (b_view->layout != a_view->layout) return WINDOW_OP_ERROR_INVALID_DST_VIEW;
    } else {
        if (a_view->layout != VIEW_BSP) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;
        if (b_view->layout != VIEW_BSP) return WINDOW_OP_ERROR_INVALID_DST_VIEW;
    }

    bool a_is_insertion_point = window_node_contains_window(a_node, a_view->insertion_point);
    bool b_is_insertion_point = window_node_contains_window(b_node, b_view->insertion_point);
    if (a_is_insertion_point) a_view->insertion_point = b->id;
    if (b_is_insertion_point) b_view->insertion_point = a->id;

    view_scroll_swap_places(a_node, b_node);

    if (a_view->sid != b_view->sid) {
        for (int i = 0; i < a_node->window_count; ++i) {
            struct window *window = window_manager_find_window(wm, a_node->window_list[i]);
            window_manager_remove_managed_window(wm, a_node->window_list[i]);
            space_manager_move_window_to_space(a_view->sid, window);
            window_manager_add_managed_window(wm, window, a_view);
        }

        for (int i = 0; i < b_node->window_count; ++i) {
            struct window *window = window_manager_find_window(wm, b_node->window_list[i]);
            window_manager_remove_managed_window(wm, b_node->window_list[i]);
            space_manager_move_window_to_space(b_view->sid, window);
            window_manager_add_managed_window(wm, window, b_view);
        }

        if (a_visible && !b_visible && a->id == wm->focused_window_id) {
            window_manager_focus_window_with_raise(&b->application->psn, b->id, b->ref);
        } else if (b_visible && !a_visible && b->id == wm->focused_window_id) {
            window_manager_focus_window_with_raise(&a->application->psn, a->id, a->ref);
        }
    }

    if (view_is_linear_layout(a_view)) {
        view_scroll_follow_focus(a_view);
        view_update(a_view);
        view_flush(a_view);
        if (b_view != a_view) {
            view_scroll_follow_focus(b_view);
            view_update(b_view);
            view_flush(b_view);
        }
        return WINDOW_OP_ERROR_SUCCESS;
    }

    struct window_capture *window_list = NULL;

    if (a_visible) {
        window_node_capture_windows(a_node, &window_list);
    } else {
        view_set_flag(a_view, VIEW_IS_DIRTY);
    }

    if (b_visible) {
        window_node_capture_windows(b_node, &window_list);
    } else {
        view_set_flag(b_view, VIEW_IS_DIRTY);
    }

    window_manager_animate_window_list(window_list, ts_buf_len(window_list));
    if (a_visible) view_update_stack_indicators(a_view);
    if (b_visible && b_view != a_view) view_update_stack_indicators(b_view);
    return WINDOW_OP_ERROR_SUCCESS;
}

enum window_op_error window_manager_minimize_window(struct window *window)
{
    TIME_FUNCTION;

    if (!window_can_minimize(window)) return WINDOW_OP_ERROR_CANT_MINIMIZE;
    if (window_check_flag(window, WINDOW_MINIMIZE)) return WINDOW_OP_ERROR_ALREADY_MINIMIZED;

    AXError result = AXUIElementSetAttributeValue(window->ref, kAXMinimizedAttribute, kCFBooleanTrue);
    return result == kAXErrorSuccess ? WINDOW_OP_ERROR_SUCCESS : WINDOW_OP_ERROR_MINIMIZE_FAILED;
}

void window_manager_push_minimized_window(struct window_manager *wm, uint32_t wid)
{
    int capacity = array_count(wm->minimized_window_stack);
    if (wm->minimized_window_count == capacity) {
        memmove(wm->minimized_window_stack, wm->minimized_window_stack + 1, (capacity - 1) * sizeof(uint32_t));
        wm->minimized_window_count--;
    }
    wm->minimized_window_stack[wm->minimized_window_count++] = wid;
}

struct window *window_manager_last_minimized_window(struct window_manager *wm)
{
    while (wm->minimized_window_count > 0) {
        uint32_t wid = wm->minimized_window_stack[--wm->minimized_window_count];
        struct window *window = window_manager_find_window(wm, wid);
        if (window && window_check_flag(window, WINDOW_MINIMIZE)) return window;
    }

    struct window *result = NULL;
    table_for (struct window *window, wm->window, {
        if (window_check_flag(window, WINDOW_MINIMIZE)) {
            result = window;
            break;
        }
    })
    return result;
}

enum window_op_error window_manager_deminimize_window(struct window *window)
{
    TIME_FUNCTION;

    if (!window_check_flag(window, WINDOW_MINIMIZE)) return WINDOW_OP_ERROR_NOT_MINIMIZED;

    AXError result = AXUIElementSetAttributeValue(window->ref, kAXMinimizedAttribute, kCFBooleanFalse);
    return result == kAXErrorSuccess ? WINDOW_OP_ERROR_SUCCESS : WINDOW_OP_ERROR_DEMINIMIZE_FAILED;
}

bool window_manager_close_window(struct window *window)
{
    TIME_FUNCTION;

    CFTypeRef button = NULL;
    AXError result = AXUIElementCopyAttributeValue(window->ref, kAXCloseButtonAttribute, &button);
    if (!button) return false;

    if (result == kAXErrorSuccess) {
        result = AXUIElementPerformAction(button, kAXPressAction);
    }
    CFRelease(button);

    return result == kAXErrorSuccess;
}

void window_manager_send_window_to_space(struct space_manager *sm, struct window_manager *wm, struct window *window, uint64_t dst_sid, bool moved_by_rule)
{
    TIME_FUNCTION;

    uint64_t src_sid = window_space(window->id);
    if (src_sid == dst_sid) return;

    //
    // NOTE: a window that a rule moves away has not taken the focus yet, so its source takes it back only
    // when the source is the focused space. Otherwise a helper window opened on another display would pull
    // the focus to that display.
    //

    if ((space_is_visible(src_sid) &&
         (wm->focused_window_id == window->id || (moved_by_rule && src_sid == sm->current_space_id))) &&
        !(sm->focus_restore && window_manager_restore_space_focus(wm, src_sid, window_manager_focus_restore_wid(src_sid, window->id), window->id))) {
        struct window *next = window_manager_find_window_on_space_by_rank_filtering_window(wm, src_sid, 1, window->id);
        if (next) {
            window_manager_focus_window_with_raise(&next->application->psn, next->id, next->ref);
        } else {
            _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
        }
    }

    struct view *view = window_manager_find_managed_window(wm, window);
    if (view) {
        space_manager_untile_window(view, window);
        window_manager_remove_managed_window(wm, window->id);
        window_manager_purify_window(wm, window);
    }

    space_manager_move_window_to_space(dst_sid, window);
    SLSSpaceSetFrontPSN(g_connection, dst_sid, window->application->psn);

    if (window_manager_should_manage_window(window)) {
        struct view *view = space_manager_tile_window_on_space(sm, window, dst_sid);
        window_manager_add_managed_window(wm, window, view);
    }
}

enum window_op_error window_manager_apply_grid(struct space_manager *sm, struct window_manager *wm, struct window *window, unsigned r, unsigned c, unsigned x, unsigned y, unsigned w, unsigned h)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (view) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

    uint32_t did = window_display_id(window->id);
    if (!did) return WINDOW_OP_ERROR_INVALID_SRC_VIEW;

    if (x >=   c) x = c - 1;
    if (y >=   r) y = r - 1;
    if (w <=   0) w = 1;
    if (h <=   0) h = 1;
    if (w >  c-x) w = c - x;
    if (h >  r-y) h = r - y;

    CGRect bounds = display_bounds_constrained(did, false);
    struct view *dview = space_manager_find_view(sm, display_space_id(did));

    if (dview) {
        if (view_check_flag(dview, VIEW_ENABLE_PADDING)) {
            bounds.origin.x    += dview->left_padding;
            bounds.size.width  -= (dview->left_padding + dview->right_padding);
            bounds.origin.y    += dview->top_padding;
            bounds.size.height -= (dview->top_padding + dview->bottom_padding);
        }

        if (view_check_flag(dview, VIEW_ENABLE_GAP)) {
            int gap = window_node_get_gap(dview);

            if (x > 0) {
                bounds.origin.x   += gap;
                bounds.size.width -= gap;
            }

            if (y > 0) {
                bounds.origin.y    += gap;
                bounds.size.height -= gap;
            }

            if (c > x+w) bounds.size.width  -= gap;
            if (r > y+h) bounds.size.height -= gap;
        }
    }

    float cw = bounds.size.width / c;
    float ch = bounds.size.height / r;
    float fx = bounds.origin.x + bounds.size.width  - cw * (c - x);
    float fy = bounds.origin.y + bounds.size.height - ch * (r - y);
    float fw = cw * w;
    float fh = ch * h;

    window_manager_animate_window((struct window_capture) { .window = window, .x = fx, .y = fy, .w = fw, .h = fh });
    return WINDOW_OP_ERROR_SUCCESS;
}

void window_manager_hand_over_float(struct window *from, struct window *to)
{
    bool capture_float = window_check_flag(from, WINDOW_FLOAT_CAPTURE);

    window_clear_flag(from, WINDOW_FLOAT);
    window_clear_flag(from, WINDOW_FLOAT_CAPTURE);
    window_set_flag(from, WINDOW_TAB_MEMBER);
    window_clear_flag(to, WINDOW_FLOAT_CAPTURE);
    if (capture_float) window_set_flag(to, WINDOW_FLOAT_CAPTURE);
    window_set_flag(to, WINDOW_FLOAT);
    window_clear_flag(to, WINDOW_TAB_MEMBER);
}

void window_manager_make_window_floating(struct space_manager *sm, struct window_manager *wm, struct window *window, bool should_float, bool force)
{
    TIME_FUNCTION;

    if (!window_manager_is_window_eligible(window)) return;

    if (!force) {
        if (!window_is_standard(window) || !window_level_is_standard(window) || !window_can_move(window)) {
            if (!window_check_rule_flag(window, WINDOW_RULE_MANAGED)) {
                return;
            }
        }
    }

    window_clear_flag(window, WINDOW_PENDING_ROLE);
    window_clear_flag(window, WINDOW_PENDING_ONE_SHOT);
    if (should_float) {
        struct view *view = window_manager_find_managed_window(wm, window);
        if (view) {
            space_manager_untile_window(view, window);
            window_manager_remove_managed_window(wm, window->id);
            window_manager_purify_window(wm, window);
        }
        window_clear_flag(window, WINDOW_FLOAT_CAPTURE);
        window_set_flag(window, WINDOW_FLOAT);
    } else {
        window_clear_flag(window, WINDOW_FLOAT);
        window_clear_flag(window, WINDOW_FLOAT_CAPTURE);

        if (!window_check_flag(window, WINDOW_STICKY)) {
            if ((window_manager_should_manage_window(window)) && (!window_manager_find_managed_window(wm, window))) {
                uint64_t sid = window_space(window->id);
                if (!sid || !space_is_user(sid)) sid = space_manager_active_space();
                struct view *view = space_manager_tile_window_on_space(sm, window, sid);
                window_manager_add_managed_window(wm, window, view);
            }
        }
    }
}

void window_manager_make_window_sticky(struct space_manager *sm, struct window_manager *wm, struct window *window, bool should_sticky)
{
    TIME_FUNCTION;

    if (!window_manager_is_window_eligible(window)) return;

    if (should_sticky) {
        if (scripting_addition_set_sticky(window->id, true)) {
            struct view *view = window_manager_find_managed_window(wm, window);
            if (view) {
                space_manager_untile_window(view, window);
                window_manager_remove_managed_window(wm, window->id);
                window_manager_purify_window(wm, window);
            }
            window_set_flag(window, WINDOW_STICKY);
        }
    } else {
        if (scripting_addition_set_sticky(window->id, false)) {
            window_clear_flag(window, WINDOW_STICKY);

            if (!window_check_flag(window, WINDOW_FLOAT)) {
                if ((window_manager_should_manage_window(window)) && (!window_manager_find_managed_window(wm, window))) {
                    struct view *view = space_manager_tile_window_on_space(sm, window, space_manager_active_space());
                    window_manager_add_managed_window(wm, window, view);
                }
            }
        }
    }
}

bool window_manager_toggle_window_shadow(struct window *window)
{
    TIME_FUNCTION;

    bool shadow = !window_check_flag(window, WINDOW_SHADOW);
    if (!scripting_addition_set_shadow(window->id, shadow)) return false;

    if (shadow) {
        window_set_flag(window, WINDOW_SHADOW);
    } else {
        window_clear_flag(window, WINDOW_SHADOW);
    }

    return true;
}

void window_manager_wait_for_native_fullscreen_transition(struct window *window)
{
    TIME_FUNCTION;

    if (workspace_is_macos_monterey() ||
        workspace_is_macos_ventura() ||
        workspace_is_macos_sonoma() ||
        workspace_is_macos_sequoia() ||
        (workspace_is_macos_tahoe() || workspace_is_macos_goldengate())) {
        int timeout = 30;
        while ((!space_is_user(space_manager_active_space()) ||
                !space_is_user(window_space(window->id))) && --timeout > 0) {

            //
            // NOTE(asmvik): Window has exited native-fullscreen mode.
            // We need to spin lock until the display is finished animating
            // because we are not actually able to interact with the window.
            //
            // The display_manager API does not work on macOS Monterey.
            //

            usleep(100000);
        }
    } else {
        uint32_t did = window_display_id(window->id);

        do {

            //
            // NOTE(asmvik): Window has exited native-fullscreen mode.
            // We need to spin lock until the display is finished animating
            // because we are not actually able to interact with the window.
            //

            usleep(100000);
        } while (display_manager_display_is_animating(did));
    }
}

void window_manager_toggle_window_native_fullscreen(struct window *window)
{
    TIME_FUNCTION;

    uint32_t sid = window_space(window->id);

    //
    // NOTE(asmvik): The window must become the focused window
    // before we can change its fullscreen attribute. We focus the
    // window and spin lock until a potential space animation has finished.
    //

    window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);

    int timeout = 30;
    while (sid != space_manager_active_space() && --timeout > 0) { usleep(100000); }


    if (!window_is_fullscreen(window)) {
        AXUIElementSetAttributeValue(window->ref, kAXFullscreenAttribute, kCFBooleanTrue);
    } else {
        AXUIElementSetAttributeValue(window->ref, kAXFullscreenAttribute, kCFBooleanFalse);
    }

    //
    // NOTE(asmvik): We toggled the fullscreen attribute and must
    // now spin lock until the post-exit space animation has finished.
    //

    window_manager_wait_for_native_fullscreen_transition(window);
}

static inline bool window_manager_frame_fills_area(CGRect frame, struct area area)
{
    return !AX_DIFF(area.x, frame.origin.x)  && !AX_DIFF(area.y, frame.origin.y) &&
           !AX_DIFF(area.w, frame.size.width) && !AX_DIFF(area.h, frame.size.height);
}

//
// NOTE: rfs stretches a window across its whole display, menu bar and notch included, without a
// native space, and puts it back whenever it is moved. Rather than flush such a managed window into
// its node over and over, let go of it, and tile it again once it leaves. Returns true when the
// frame change was handled here.
//
bool window_manager_check_real_fullscreen(struct window_manager *wm, struct window *window)
{
    bool was_real_fullscreen = window_check_flag(window, WINDOW_REAL_FULLSCREEN);
    struct view *view = window_manager_find_managed_window(wm, window);
    if (!was_real_fullscreen && (!view || (view->layout != VIEW_BSP && !view_is_linear_layout(view)))) return false;

    CGRect frame = window_ax_frame(window);
    uint32_t did = display_manager_point_display_id((CGPoint) { CGRectGetMidX(frame), CGRectGetMidY(frame) });
    CGRect bounds = did ? CGDisplayBounds(did) : CGRectNull;
    bool fills_display = did && window_manager_frame_fills_area(frame, (struct area) { bounds.origin.x, bounds.origin.y, bounds.size.width, bounds.size.height });

    if (was_real_fullscreen) {
        if (fills_display) return true;

        window_clear_flag(window, WINDOW_REAL_FULLSCREEN);
        rfs_did_leave_real_fullscreen(window);
        if (view || !window_manager_should_manage_window(window)) return false;

        uint64_t sid = window_space(window->id);
        if (!sid || !space_is_user(sid)) sid = space_manager_active_space();

        window_manager_add_managed_window(wm, window, space_manager_tile_window_on_space(&g_space_manager, window, sid));
        return true;
    }

    if (!fills_display) return false;

    struct window_node *node = view_find_window_node(view, window->id);
    if (!node || window_manager_frame_fills_area(frame, window_node_window_area(node))) return false;
    if (node->zoom && window_manager_frame_fills_area(frame, node->zoom->area)) return false;

    debug("%s: %s %d went into real fullscreen, no longer managed\n", __FUNCTION__, window->application->name, window->id);
    space_manager_untile_window(view, window);
    window_manager_remove_managed_window(wm, window->id);
    window_manager_purify_window(wm, window);
    window_set_flag(window, WINDOW_REAL_FULLSCREEN);
    return true;
}

void window_manager_toggle_window_zoom_parent(struct window_manager *wm, struct window *window)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || view->layout != VIEW_BSP) return;

    struct window_node *node = view_find_window_node(view, window->id);
    assert(node);

    if (!node->parent) return;

    if (node->zoom == node->parent) {
        node->zoom = NULL;
        if (space_is_visible(view->sid)) {
            window_node_flush(node->parent);
        } else {
            view_set_flag(view, VIEW_IS_DIRTY);
        }
    } else {
        struct window_node *sibling = window_node_is_left_child(node)
                                    ? node->parent->right
                                    : node->parent->left;
        if (sibling && sibling->zoom == node->parent) sibling->zoom = NULL;

        node->zoom = node->parent;
        if (space_is_visible(view->sid)) {
            window_node_flush(node->parent);
            view_update_stack_indicators(view);
        } else {
            view_set_flag(view, VIEW_IS_DIRTY);
        }
    }
}

bool window_manager_toggle_window_column(struct window_manager *wm, struct window *window)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || view->layout != VIEW_SCROLL) return false;
    if (!view_scroll_toggle_column(view, window->id)) return true;

    view_scroll_follow_focus(view);
    view_update(view);
    view_flush(view);
    return true;
}

bool window_manager_toggle_window_zoom_peek(struct window_manager *wm, struct window *window)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || view->layout != VIEW_SCROLL) return false;

    struct window_node *node = view_find_window_node(view, window->id);
    assert(node);

    // NOTE: the only window of a space fills it already.
    if (node == view->root) return true;

    view_scroll_toggle_zoom_peek(node);
    view_scroll_follow_focus(view);
    view_update(view);
    view_flush(view);
    if (window->id == wm->focused_window_id && space_is_visible(view->sid)) window_manager_center_mouse(wm, window);
    return true;
}

void window_manager_toggle_window_zoom_fullscreen(struct window_manager *wm, struct window *window)
{
    TIME_FUNCTION;

    struct view *view = window_manager_find_managed_window(wm, window);
    if (!view || (view->layout != VIEW_BSP && !view_is_linear_layout(view))) return;

    struct window_node *node = view_find_window_node(view, window->id);
    assert(node);

    if (node == view->root) return;

    if (view_is_linear_layout(view)) {
        if (view->layout == VIEW_SCROLL) view_scroll_toggle_zoom_fullscreen(view, node);
        else node->zoom = node->zoom ? NULL : view->root;
        view_scroll_follow_focus(view);
        view_update(view);

        // NOTE: the focused window of an accordion can be below the ones that follow it.
        if (node->is_zoomed && space_is_visible(view->sid)) AXUIElementPerformAction(window->ref, kAXRaiseAction);

        view_flush(view);
        if (window->id == wm->focused_window_id && space_is_visible(view->sid)) window_manager_center_mouse(wm, window);
        return;
    }

    if (node->zoom == view->root) {
        node->zoom = NULL;
        if (space_is_visible(view->sid)) {
            window_node_flush(view->root);
        } else {
            view_set_flag(view, VIEW_IS_DIRTY);
        }
    } else {
        node->zoom = view->root;
        if (space_is_visible(view->sid)) {
            window_node_flush(node);
            view_update_stack_indicators(view);
        } else {
            view_set_flag(view, VIEW_IS_DIRTY);
        }
    }
}

void window_manager_toggle_window_windowed_fullscreen(struct window *window)
{
    TIME_FUNCTION;

    uint32_t did = window_display_id(window->id);
    if (!did) return;

    if (window_check_flag(window, WINDOW_WINDOWED)) {
        window_clear_flag(window, WINDOW_WINDOWED);
        window_manager_animate_window((struct window_capture) { .window = window, .x = window->windowed_frame.origin.x , .y = window->windowed_frame.origin.y, .w = window->windowed_frame.size.width, .h = window->windowed_frame.size.height });
    } else {
        window_set_flag(window, WINDOW_WINDOWED);
        window->windowed_frame = window->frame;
        CGRect bounds = display_bounds_constrained(did, false);
        window_manager_animate_window((struct window_capture) { .window = window, .x = bounds.origin.x, .y = bounds.origin.y, .w = bounds.size.width, .h = bounds.size.height });
    }
}

void window_manager_toggle_window_expose(struct window *window)
{
    TIME_FUNCTION;

    window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);
    CoreDockSendNotification(CFSTR("com.apple.expose.front.awake"), 0);
}

void window_manager_toggle_window_pip(struct space_manager *sm, struct window *window)
{
    TIME_FUNCTION;

    uint32_t did = window_display_id(window->id);
    if (!did) return;

    uint64_t sid = display_space_id(did);
    struct view *dview = space_manager_find_view(sm, sid);

    CGRect bounds = display_bounds_constrained(did, false);
    if (dview && view_check_flag(dview, VIEW_ENABLE_PADDING)) {
        bounds.origin.x    += dview->left_padding;
        bounds.size.width  -= (dview->left_padding + dview->right_padding);
        bounds.origin.y    += dview->top_padding;
        bounds.size.height -= (dview->top_padding + dview->bottom_padding);
    }

    scripting_addition_scale_window(window->id, bounds.origin.x, bounds.origin.y, bounds.size.width, bounds.size.height);
}

static inline struct window *window_manager_find_scratchpad_window(struct window_manager *wm, char *label)
{
    for (int i = 0; i < buf_len(wm->scratchpad_window); ++i) {
        if (string_equals(wm->scratchpad_window[i].label, label)) {
            return wm->scratchpad_window[i].window;
        }
    }

    return NULL;
}

bool window_manager_toggle_scratchpad_window_by_label(struct window_manager *wm, char *label)
{
    struct window *window = window_manager_find_scratchpad_window(wm, label);
    return window ? window_manager_toggle_scratchpad_window(wm, window, 0) : false;
}

bool window_manager_toggle_scratchpad_window(struct window_manager *wm, struct window *window, int forced_mode)
{
    TIME_FUNCTION;

    uint64_t sid = space_manager_active_space();
    if (!sid) return false;

    // TODO(asmvik): Both functions use the same underlying API and could be combined in a single function to reduce redundant work.
    bool visible_space = window_space(window->id) == sid || window_is_sticky(window->id);

    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);

    switch (forced_mode) {
    case 0: goto mode_0;
    case 1: goto mode_1;
    case 2: goto mode_2;
    case 3: goto mode_3;
    }

mode_0:;
    if (visible_space && ordered_in) {
mode_1:;
        if (!(g_space_manager.focus_restore && window_manager_restore_space_focus(wm, sid, window_manager_focus_restore_wid(sid, window->id), window->id))) {
            struct window *next = window_manager_find_window_on_space_by_rank_filtering_window(wm, sid, 1, window->id);
            if (next) {
                window_manager_focus_window_with_raise(&next->application->psn, next->id, next->ref);
            } else {
                _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
            }
        }
        scripting_addition_order_window(window->id, 0, 0);
    } else if (visible_space && !ordered_in) {
mode_2:;
        scripting_addition_order_window(window->id, 1, 0);
        window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);
    } else {
mode_3:;
        space_manager_move_window_to_space(sid, window);
        scripting_addition_order_window(window->id, 1, 0);

        int attempts = 0;
        while (window_space(window->id) != sid && attempts++ < 10) {
            usleep(15000);
        }

        window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);
    }

    return true;
}

bool window_manager_set_scratchpad_for_window(struct window_manager *wm, struct window *window, char *label)
{
    if (!wm || !window || !label) return false;
    struct window *existing_window = window_manager_find_scratchpad_window(wm, label);
    if (existing_window) return false;

    window_manager_remove_scratchpad_for_window(wm, window, false);
    buf_push(wm->scratchpad_window, ((struct scratchpad) {
        .label = label,
        .window = window
    }));
    window->scratchpad = label;
    window_manager_make_window_floating(&g_space_manager, wm, window, true, false);

    return true;
}

bool window_manager_remove_scratchpad_for_window(struct window_manager *wm, struct window *window, bool unfloat)
{
    if (!wm || !window) return false;
    for (int i = 0; i < buf_len(wm->scratchpad_window); ++i) {
        if (wm->scratchpad_window[i].window == window) {
            window->scratchpad = NULL;

            free(wm->scratchpad_window[i].label);
            buf_del(wm->scratchpad_window, i);

            if (unfloat) {
                window_manager_toggle_scratchpad_window(wm, window, 3);
                window_manager_make_window_floating(&g_space_manager, wm, window, false, false);
            }

            return true;
        }
    }

    return false;
}

void window_manager_scratchpad_recover_windows(void)
{
    int window_count;
    uint32_t *window_list = window_manager_existing_application_window_list(NULL, &window_count);
    if (!window_list) return;

    if (scripting_addition_order_window_in(window_list, window_count)) {
        space_manager_refresh_application_windows(&g_space_manager);
    }
}

static inline bool window_manager_window_is_owned_by_connection(uint32_t window_id, int connection)
{
    int window_connection = 0;
    if (SLSGetWindowOwner(g_connection, window_id, &window_connection) != kCGErrorSuccess) return false;

    return window_connection == connection;
}

//
// NOTE(hankun): Some applications (WeChat, Notion, Spotify ..) hide their window instead of closing it. The
// accessibility API reports such a window as destroyed and we stop tracking it, but the window is still alive
// in the WindowServer and remains on the space it was hidden on. Remember these windows by id, so that they
// can still follow the visible space while they are hidden.
//

void window_manager_add_lingering_float_window(struct window_manager *wm, struct window *window)
{
    if (!window->application)                                                                      return;
    if (!window->is_eligible)                                                                      return;
    if (!window_check_flag(window, WINDOW_FLOAT))                                                  return;
    if (!window_manager_window_is_owned_by_connection(window->id, window->application->connection)) return;

    debug("%s: %s %d\n", __FUNCTION__, window->application->name, window->id);
    window_manager_remove_lingering_float_window(wm, window->id);
    buf_push(wm->lingering_float_window, ((struct lingering_window) {
        .id = window->id,
        .connection = window->application->connection
    }));
}

void window_manager_remove_lingering_float_window(struct window_manager *wm, uint32_t window_id)
{
    for (int i = buf_len(wm->lingering_float_window) - 1; i >= 0; --i) {
        if (wm->lingering_float_window[i].id == window_id) {
            buf_del(wm->lingering_float_window, i);
        }
    }
}

static void window_manager_move_hidden_window_to_visible_space(uint32_t window_id)
{
    uint8_t ordered_in = 0;
    SLSWindowIsOrderedIn(g_connection, window_id, &ordered_in);
    if (ordered_in) return;

    if (window_is_sticky(window_id)) return;

    uint64_t sid = window_space(window_id);
    if (!sid || !space_is_user(sid)) return;

    uint64_t visible_sid = display_space_id(space_display_id(sid));
    if (!visible_sid || visible_sid == sid || !space_is_user(visible_sid)) return;

    debug("%s: moving window %d from space %lld to space %lld\n", __FUNCTION__, window_id, sid, visible_sid);
    space_manager_move_window_list_to_space(visible_sid, &window_id, 1);
}

void window_manager_move_hidden_float_windows_to_visible_space(struct window_manager *wm)
{
    for (int i = buf_len(wm->lingering_float_window) - 1; i >= 0; --i) {
        struct lingering_window *lingering_window = &wm->lingering_float_window[i];
        if (!window_manager_window_is_owned_by_connection(lingering_window->id, lingering_window->connection)) {
            buf_del(wm->lingering_float_window, i);
        }
    }

    if (!wm->hidden_float_follows_space) return;

    for (int i = 0; i < buf_len(wm->lingering_float_window); ++i) {
        window_manager_move_hidden_window_to_visible_space(wm->lingering_float_window[i].id);
    }

    table_for (struct window *window, wm->window, {
        if (!window->application->is_hidden)            continue;
        if (!window->is_eligible)                       continue;
        if (!window_check_flag(window, WINDOW_FLOAT))   continue;
        if (window_check_flag(window, WINDOW_MINIMIZE)) continue;

        window_manager_move_hidden_window_to_visible_space(window->id);
    })
}

static void window_manager_validate_windows_on_space(struct window_manager *wm, struct view *view, uint32_t *window_list, int window_count)
{
    int view_window_count;
    uint32_t *view_window_list = view_find_window_list(view, &view_window_count);

    for (int i = 0; i < view_window_count; ++i) {
        bool found = false;

        for (int j = 0; j < window_count; ++j) {
            if (view_window_list[i] == window_list[j]) {
                found = true;
                break;
            }
        }

        if (!found) {
            struct window *window = window_manager_find_window(wm, view_window_list[i]);
            if (!window) continue;

            // NOTE: A window can change space during a drag. It stays in its view until MOUSE_UP.
            if (window == g_mouse_state.window) continue;

            uint8_t ordered_in = 0;
            SLSWindowIsOrderedIn(g_connection, window->id, &ordered_in);

            uint64_t w_sid = window_space(window->id);
            if (space_is_fullscreen(w_sid) || (ordered_in && w_sid == view->sid)) {
                continue;
            }

            if (view_keeps_strayed_window(view, window)) continue;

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
            window_manager_adjust_layer(window, LAYER_NORMAL);
            window_manager_remove_managed_window(wm, window->id);
            window_manager_purify_window(wm, window);

            view_set_flag(view, VIEW_IS_DIRTY);

            //
            // NOTE: a window on no space is either gone (asmvik/yabai#2828: a missed destroy leaves a gap)
            // or in transition, moving between spaces or into fullscreen. Only the AX element of a window
            // that is gone reports itself invalid, so do not fake a destroy for one that is still alive.
            //

            if (!window_space(window->id)) {
                if (window_ax_reference_is_invalid(window) && __sync_bool_compare_and_swap(&window->id_ptr, &window->id, NULL)) {
                    event_loop_post(&g_event_loop, WINDOW_DESTROYED, window, 0);
                }
            }
        }
    }
}

static void window_manager_check_for_windows_on_space(struct space_manager *sm, struct window_manager *wm, struct view *view, uint32_t *window_list, int window_count)
{
    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_manager_find_window(wm, window_list[i]);
        if (!window) continue;

        if (space_is_user(view->sid)) {
            if (window_check_flag(window, WINDOW_PENDING_ROLE)) {
                if (!window->id_ptr || !space_is_visible(view->sid)) continue;
                if ((!window->role || !window->subrole || CGRectIsEmpty(window->frame)) &&
                    !window_refresh_pending_reference(window)) continue;
                if (!window->role) window->role = window_ax_role(window);
                if (!window->subrole) window->subrole = window_ax_subrole(window);
                if (!window->id_ptr || !window->role || !window->subrole) continue;
            }
            if (window_check_flag(window, WINDOW_FULLSCREEN) && !window_is_fullscreen(window)) {
                window_clear_flag(window, WINDOW_FULLSCREEN);
                int attempts = 0;
                while (!window_ax_can_move(window) && attempts++ < 15) {
                    usleep(20000);
                }
            }
            if (!window_can_move(window) && window_ax_can_move(window)) {
                window_set_flag(window, WINDOW_MOVABLE);
            }
            if (!window_can_resize(window) && window_ax_can_resize(window)) {
                window_set_flag(window, WINDOW_RESIZABLE);
            }
            if (window_check_flag(window, WINDOW_PENDING_ROLE)) {
                if (!window->id_ptr) continue;
                if (window_is_unknown(window)) {
                    window_clear_flag(window, WINDOW_PENDING_ROLE | WINDOW_PENDING_ONE_SHOT);
                    continue;
                }

                bool one_shot_rules = window_check_flag(window, WINDOW_PENDING_ONE_SHOT);
                window_clear_flag(window, WINDOW_FLOAT);
                window_manager_configure_window(sm, wm, window, window_title_ts(window), window_role_ts(window), window_subrole_ts(window), one_shot_rules);
                if (one_shot_rules) window_manager_remove_used_one_shot_rules(wm);
                if (window_space(window->id) != view->sid) continue;
            }
            if (window_check_flag(window, WINDOW_FLOAT_CAPTURE) && !window_manager_window_must_float(window)) {
                window_clear_flag(window, WINDOW_FLOAT);
                window_clear_flag(window, WINDOW_FLOAT_CAPTURE);
            }
        }

        // NOTE: real fullscreen windows are outside the layout until they leave real fullscreen.
        if (window_check_flag(window, WINDOW_REAL_FULLSCREEN)) continue;
        if (window_check_flag(window, WINDOW_TILE_ON_MOUSE_UP) &&
            !CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, kCGMouseButtonLeft)) {
            window_clear_flag(window, WINDOW_TILE_ON_MOUSE_UP);
        }
        if (!window_manager_should_manage_window(window)) continue;

        // NOTE: a window mid-move between spaces can appear in the destination's window list before it has arrived.
        if (window_space(window->id) != view->sid) continue;

        // NOTE: a tab member reaching a space is a group switching tabs, not a window to tile.
        if (window_check_flag(window, WINDOW_TAB_MEMBER)) continue;

        struct view *existing_view = window_manager_find_managed_window(wm, window);
        if (existing_view && existing_view->layout != VIEW_FLOAT && existing_view != view) {

            //
            // NOTE: A window dragged onto another display appears in its window list before the
            // mouse is released. Leave it for MOUSE_UP to drop, rather than re-tiling under the cursor.
            //

            if (window == g_mouse_state.window) continue;
            if (view_keeps_strayed_window(existing_view, window)) continue;

            //
            // @cleanup
            //
            // :AXBatching
            //
            // NOTE(asmvik): Batch all operations and mark the view as dirty so that we can perform a single flush,
            // making sure that each window is only moved and resized a single time, when the final layout has been computed.
            // This is necessary to make sure that we do not call the AX API for each modification to the tree.
            //

            view_remove_window_node(existing_view, window);
            window_manager_adjust_layer(window, LAYER_NORMAL);
            window_manager_remove_managed_window(wm, window->id);
            window_manager_purify_window(wm, window);

            //
            // NOTE: Only the view being checked is flushed by our caller; flush the view the window
            // left if it is visible on another display, otherwise it keeps a gap.
            //

            if (space_is_visible(existing_view->sid)) {
                window_node_flush(existing_view->root);
                view_clear_flag(existing_view, VIEW_IS_DIRTY);
            } else {
                view_set_flag(existing_view, VIEW_IS_DIRTY);
            }
        }

        if (!existing_view || (existing_view->layout != VIEW_FLOAT && existing_view != view)) {

            //
            // @cleanup
            //
            // :AXBatching
            //
            // NOTE(asmvik): Batch all operations and mark the view as dirty so that we can perform a single flush,
            // making sure that each window is only moved and resized a single time, when the final layout has been computed.
            // This is necessary to make sure that we do not call the AX API for each modification to the tree.
            //

            view_add_window_node(view, window);
            window_manager_adjust_layer(window, LAYER_BELOW);
            window_manager_add_managed_window(wm, window, view);
            view_set_flag(view, VIEW_IS_DIRTY);
        }
    }
}

void window_manager_validate_and_check_for_windows_on_space(struct space_manager *sm, struct window_manager *wm, uint64_t sid)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return;

    int window_count;
    uint32_t *window_list;
    if (!space_query_window_list(&sid, 1, 0, &window_count, false, &window_list)) return;
    window_manager_validate_windows_on_space(wm, view, window_list, window_count);
    window_manager_check_for_windows_on_space(sm, wm, view, window_list, window_count);

    //
    // @cleanup
    //
    // :AXBatching
    //
    // NOTE(asmvik): Flush previously batched operations if the view is marked as dirty.
    // This is necessary to make sure that we do not call the AX API for each modification to the tree.
    //

    if (space_is_visible(view->sid) && view_is_invalid(view)) view_update(view);

    if (space_is_visible(view->sid) && view_is_dirty(view)) {
        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    }
}

void window_manager_correct_for_mission_control_changes(struct space_manager *sm, struct window_manager *wm)
{
    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return;

    float animation_duration = wm->window_animation_duration;
    wm->window_animation_duration = 0.0f;

    for (int i = 0; i < display_count; ++i) {
        uint32_t did = display_list[i];

        int space_count;
        uint64_t *space_list = display_space_list(did, &space_count);
        if (!space_list) continue;

        uint64_t sid = display_space_id(did);
        for (int j = 0; j < space_count; ++j) {
            if (space_list[j] == sid) {
                space_manager_mark_view_invalid(sm, sid);
                window_manager_validate_and_check_for_windows_on_space(sm, wm, sid);
            } else {
                space_manager_mark_view_invalid(sm, space_list[j]);
            }
        }
    }

    wm->window_animation_duration = animation_duration;
}

void window_manager_handle_display_add_and_remove(struct space_manager *sm, struct window_manager *wm, uint32_t did)
{
    int space_count;
    uint64_t *space_list = display_space_list(did, &space_count);
    if (!space_list) return;

    for (int i = 0; i < space_count; ++i) {
        if (space_is_user(space_list[i])) {
            int window_count;
            uint32_t *window_list = space_window_list(space_list[i], &window_count, false);
            if (window_list) {
                struct view *view = space_manager_find_view(sm, space_list[i]);
                if (view->layout != VIEW_FLOAT) {
                    window_manager_check_for_windows_on_space(sm, wm, view, window_list, window_count);
                }
            }
            break;
        }
    }

    uint64_t sid = display_space_id(did);
    for (int i = 0; i < space_count; ++i) {
        if (space_list[i] == sid) {
            space_manager_refresh_view(sm, sid);
        } else {
            space_manager_mark_view_invalid(sm, space_list[i]);
        }
    }
}

void window_manager_init(struct window_manager *wm)
{
    wm->system_element = AXUIElementCreateSystemWide();
    AXUIElementSetMessagingTimeout(wm->system_element, 1.0);

    wm->ffm_mode = FFM_DISABLED;
    wm->ffm_delay = 0.0f;
    wm->purify_mode = PURIFY_DISABLED;
    wm->window_origin_mode = WINDOW_ORIGIN_DEFAULT;
    wm->enable_mff = false;
    wm->enable_window_opacity = false;
    wm->menubar_opacity = 1.0f;
    wm->active_window_opacity = 1.0f;
    wm->normal_window_opacity = 1.0f;
    wm->window_opacity_duration = 0.0f;
    wm->window_native_tabs = false;
    wm->scroll_column_width = 0.5f;
    wm->scroll_reversed = false;
    wm->scroll_edge_switch = false;
    wm->mouse_scroll_snap = true;
    wm->accordion_ribbon_width = 24;
    wm->focus_loop = true;
    wm->scroll_peek_width = 24;
    wm->layout_animation_duration = 0.2f;
    wm->window_animation_duration = 0.0f;
    wm->window_animation_easing = ease_out_circ_type;
    wm->insert_feedback_color = rgba_color_from_hex(0xffd75f5f);
    wm->stack_indicator = false;
    wm->stack_indicator_position = STACK_INDICATOR_MIDDLE;
    wm->stack_indicator_style = STACK_INDICATOR_STYLE_BAR;
    wm->float_layer = FLOAT_LAYER_ABOVE;
    wm->float_front_wid = 0;
    wm->hidden_float_follows_space = false;

    table_init(&wm->application, 150, hash_wm, compare_wm);
    table_init(&wm->window, 150, hash_wm, compare_wm);
    table_init(&wm->managed_window, 150, hash_wm, compare_wm);
    table_init(&wm->window_lost_focused_event, 150, hash_wm, compare_wm);
    table_init(&wm->application_lost_front_switched_event, 150, hash_wm, compare_wm);
    table_init(&wm->window_animations_table, 150, hash_wm, compare_wm);
    table_init(&wm->insert_feedback, 150, hash_wm, compare_wm);
    pthread_mutex_init(&wm->window_animations_lock, NULL);
}

void window_manager_begin(struct space_manager *sm, struct window_manager *wm)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    table_for (struct process *process, g_process_manager.process, {
        if (workspace_application_is_observable(process)) {
            struct application *application = application_create(process);

            if (application_observe(application)) {
                window_manager_add_application(wm, application);
                window_manager_add_existing_application_windows(sm, wm, application, -1);
            } else {
                bool ax_retry = application->ax_retry;
                __block ProcessSerialNumber psn = process->psn;
                application_unobserve(application);
                application_destroy(application);

                // NOTE: an application that is busy during startup was left out of the layout for
                // good; retry it the way a launch does, which captures and tiles its windows.
                if (ax_retry) {
                    uint64_t retry_delay = process_ax_retry(process);
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, retry_delay), dispatch_get_main_queue(), ^{
                        struct process *_process = process_manager_find_process(&g_process_manager, &psn);
                        if (_process) {
                            _process->recovering = true;
                            event_loop_post(&g_event_loop, APPLICATION_LAUNCHED, _process, 0);
                        }
                    });
                }
            }
        } else {
            debug("%s: %s (%d) is not observable, subscribing to activationPolicy changes\n", __FUNCTION__, process->name, process->pid);
            workspace_application_observe_activation_policy(g_workspace_context, process);
        }
    })
    [pool drain];

    struct window *window = window_manager_focused_window(wm);
    if (window) {
        wm->last_window_id = window->id;
        wm->focused_window_id = window->id;
        wm->focused_window_request_id = window->id;
        wm->focused_window_psn = window->application->psn;
        window_manager_record_last_focused_window(window->id);
        window_manager_set_window_opacity(wm, window, wm->active_window_opacity);
    }
}
