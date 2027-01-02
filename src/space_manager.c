extern struct window_manager g_window_manager;
extern struct process_manager g_process_manager;
extern struct event_loop g_event_loop;
extern int g_connection;

static TABLE_HASH_FUNC(hash_view)
{
    return *(uint64_t *) key;
}

static TABLE_COMPARE_FUNC(compare_view)
{
    return *(uint64_t *) key_a == *(uint64_t *) key_b;
}

bool space_manager_query_space(FILE *rsp, uint64_t sid, uint64_t flags)
{
    TIME_FUNCTION;

    struct view *view = space_manager_query_view(&g_space_manager, sid);
    if (!view) return false;

    view_serialize(rsp, view, flags);
    fprintf(rsp, "\n");
    return true;
}

bool space_manager_query_spaces_for_window(FILE *rsp, struct window *window, uint64_t flags)
{
    TIME_FUNCTION;

    int space_count;
    uint64_t *space_list = window_space_list(window->id, &space_count);
    if (!space_list) return false;

    bool first = true;
    fprintf(rsp, "[");
    for (int i = 0; i < space_count; ++i) {
        struct view *view = space_manager_query_view(&g_space_manager, space_list[i]);
        if (!view) continue;

        if (!first) fprintf(rsp, ",");
        first = false;
        view_serialize(rsp, view, flags);
    }
    fprintf(rsp, "]\n");

    return true;
}

bool space_manager_query_spaces_for_display(FILE *rsp, uint32_t did, uint64_t flags)
{
    TIME_FUNCTION;

    int space_count = 0;
    uint64_t *space_list = display_space_list(did, &space_count);
    if (!space_list) {
        CFStringRef uuid = display_uuid(did);
        if (!uuid) return false;
        CFRelease(uuid);
    }

    fprintf(rsp, "[");
    bool first = true;
    for (int i = 0; space_list && i < space_count; ++i) {
        struct view *view = space_manager_query_view(&g_space_manager, space_list[i]);
        if (!view) continue;

        if (!first) fprintf(rsp, ",");
        view_serialize(rsp, view, flags);
        first = false;
    }
    fprintf(rsp, "]\n");

    return true;
}

bool space_manager_query_spaces_for_displays(FILE *rsp, uint64_t flags)
{
    TIME_FUNCTION;

    int display_count;
    uint32_t *display_list = display_manager_query_display_list(&display_count);
    if (!display_list) return false;

    fprintf(rsp, "[");
    bool first = true;
    for (int i = 0; i < display_count; ++i) {
        int space_count = 0;
        uint64_t *space_list = display_space_list(display_list[i], &space_count);
        if (!space_list) continue;

        for (int j = 0; j < space_count; ++j) {
            struct view *view = space_manager_query_view(&g_space_manager, space_list[j]);
            if (!view) continue;

            if (!first) fprintf(rsp, ",");
            view_serialize(rsp, view, flags);
            first = false;
        }
    }
    fprintf(rsp, "]\n");

    return true;
}

struct view *space_manager_query_view(struct space_manager *sm, uint64_t sid)
{
    if (sm->did_begin) return space_manager_find_view(sm, sid);
    return table_find(&sm->view, &sid);
}

struct view *space_manager_find_view(struct space_manager *sm, uint64_t sid)
{
    struct view *view = table_find(&sm->view, &sid);
    if (!view) {
        view = view_create(sid);
        table_add(&sm->view, &sid, view);
    }
    return view;
}

void space_manager_refresh_view(struct space_manager *sm, uint64_t sid)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return;

    view_update(view);
    view_flush(view);
}

void space_manager_mark_view_invalid(struct space_manager *sm,  uint64_t sid)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return;

    view_clear_flag(view, VIEW_IS_VALID);
}

void space_manager_untile_window(struct view *view, struct window *window)
{
    if (view->layout == VIEW_FLOAT) return;

    window_manager_adjust_layer(window, LAYER_NORMAL);
    struct window_node *node = view_remove_window_node(view, window);
    if (!node) return;

    if (space_is_visible(view->sid)) {
        window_node_flush(view->root);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }
}

struct space_label *space_manager_get_label_for_space(struct space_manager *sm, uint64_t sid)
{
    for (int i = 0; i < buf_len(sm->labels); ++i) {
        struct space_label *space_label = &sm->labels[i];
        if (space_label->sid == sid) {
            return space_label;
        }
    }

    return NULL;
}

struct space_label *space_manager_get_space_for_label(struct space_manager *sm, char *label)
{
    for (int i = 0; i < buf_len(sm->labels); ++i) {
        struct space_label *space_label = &sm->labels[i];
        if (string_equals(label, space_label->label)) {
            return space_label;
        }
    }

    return NULL;
}

bool space_manager_remove_label_for_space(struct space_manager *sm, uint64_t sid)
{
    for (int i = 0; i < buf_len(sm->labels); ++i) {
        struct space_label *space_label = &sm->labels[i];
        if (space_label->sid == sid) {
            free(space_label->label);
            buf_del(sm->labels, i);
            return true;
        }
    }

    return false;
}

void space_manager_set_label_for_space(struct space_manager *sm, uint64_t sid, char *label)
{
    space_manager_remove_label_for_space(sm, sid);

    for (int i = 0; i < buf_len(sm->labels); ++i) {
        struct space_label *space_label = &sm->labels[i];
        if (string_equals(space_label->label, label)) {
            free(space_label->label);
            buf_del(sm->labels, i);
            break;
        }
    }

    buf_push(sm->labels, ((struct space_label) {
        .sid   = sid,
        .label = label
    }));
}

//
// NOTE: windows that are no longer tiled go back to their normal layer, and get back a shadow that was taken from them.
//
void space_manager_clear_view(struct view *view, enum view_type layout)
{
    int window_count = 0;
    uint32_t *window_list = view_find_window_list(view, &window_count);

    view->layout = layout;
    view_clear(view);
    if (layout != VIEW_FLOAT) return;

    for (int i = 0; i < window_count; ++i) {
        struct window *window = window_manager_find_window(&g_window_manager, window_list[i]);
        if (!window) continue;

        window_manager_adjust_layer(window, LAYER_NORMAL);
        window_manager_purify_window(&g_window_manager, window);
    }
}

void space_manager_set_layout_for_space(struct space_manager *sm, uint64_t sid, enum view_type layout)
{
    struct view *view = space_manager_find_view(sm, sid);
    space_manager_clear_view(view, layout);

    if (view->layout != VIEW_FLOAT) {
        window_manager_validate_and_check_for_windows_on_space(sm, &g_window_manager, sid);
    }
}

bool space_manager_set_gap_for_space(struct space_manager *sm, uint64_t sid, int type, int gap)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return false;

    if (type == TYPE_ABS) {
        view->window_gap = gap;
    } else if (type == TYPE_REL) {
        view->window_gap = add_and_clamp_to_zero(view->window_gap, gap);
    }

    view_update(view);
    view_flush(view);

    return true;
}

bool space_manager_toggle_gap_for_space(struct space_manager *sm, uint64_t sid)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return false;

    if (view_check_flag(view, VIEW_ENABLE_GAP)) {
        view_clear_flag(view, VIEW_ENABLE_GAP);
    } else {
        view_set_flag(view, VIEW_ENABLE_GAP);
    }

    view_update(view);
    view_flush(view);

    return true;
}

void space_manager_toggle_mission_control(uint64_t sid)
{
    space_manager_focus_space(sid);
    CoreDockSendNotification(CFSTR("com.apple.expose.awake"), 0);
}

void space_manager_toggle_show_desktop(uint64_t sid)
{
    space_manager_focus_space(sid);
    CoreDockSendNotification(CFSTR("com.apple.showdesktop.awake"), 0);
}

void space_manager_set_layout_for_all_spaces(struct space_manager *sm, enum view_type layout)
{
    sm->layout = layout;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_LAYOUT)) {
            if (space_is_user(view->sid)) {
                space_manager_clear_view(view, layout);

                if (view->layout != VIEW_FLOAT) {
                    window_manager_validate_and_check_for_windows_on_space(sm, &g_window_manager, view->sid);
                }
            }
        }
    })
}

void space_manager_update_stack_indicators(struct space_manager *sm)
{
    table_for (struct view *view, sm->view, {
        view_update_stack_indicators(view);
    })
}

void space_manager_set_window_gap_for_all_spaces(struct space_manager *sm, int window_gap)
{
    sm->window_gap = window_gap;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_WINDOW_GAP)) {
            view->window_gap = window_gap;
            view_update(view);
            view_flush(view);
        }
    })
}

void space_manager_set_top_padding_for_all_spaces(struct space_manager *sm, int top_padding)
{
    sm->top_padding = top_padding;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_TOP_PADDING)) {
            view->top_padding = top_padding;
            view_update(view);
            view_flush(view);
        }
    })
}

void space_manager_set_bottom_padding_for_all_spaces(struct space_manager *sm, int bottom_padding)
{
    sm->bottom_padding = bottom_padding;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_BOTTOM_PADDING)) {
            view->bottom_padding = bottom_padding;
            view_update(view);
            view_flush(view);
        }
    })
}

void space_manager_set_left_padding_for_all_spaces(struct space_manager *sm, int left_padding)
{
    sm->left_padding = left_padding;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_LEFT_PADDING)) {
            view->left_padding = left_padding;
            view_update(view);
            view_flush(view);
        }
    })
}

void space_manager_set_right_padding_for_all_spaces(struct space_manager *sm, int right_padding)
{
    sm->right_padding = right_padding;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_RIGHT_PADDING)) {
            view->right_padding = right_padding;
            view_update(view);
            view_flush(view);
        }
    })
}

void space_manager_set_split_algorithm_for_all_spaces(struct space_manager *sm, enum split_algorithm split_algorithm)
{
    bool changed = sm->split_algorithm != split_algorithm;
    sm->split_algorithm = split_algorithm;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_SPLIT_ALGO)) {
            view->split_algorithm = split_algorithm;
            if (view->layout == VIEW_BSP) {
                if (changed) {
                    view->master_layout_valid = false;
                    view_reset_split_cache(view);
                }
                if (split_algorithm == SPLIT_ALGO_MASTER) view_ensure_master_layout(view);
                view_update(view);
                if (changed && view->auto_balance != SPLIT_NONE) {
                    view_balance_window_tree(view, view->auto_balance);
                    view_update(view);
                }
                view_flush(view);
            }
        }
    })
}

void space_manager_set_master_side_for_all_spaces(struct space_manager *sm, enum master_side master_side)
{
    enum master_side old_side = sm->master_side;
    bool changed = old_side != master_side;
    sm->master_side = master_side;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_MASTER_SIDE)) {
            view->master_side = master_side;
            if (changed && view->layout == VIEW_BSP && view_effective_split_algorithm(view) == SPLIT_ALGO_MASTER) {
                view_refresh_master_layout_for_side_change(view, old_side);
                if (view->auto_balance != SPLIT_NONE) view_balance_window_tree(view, view->auto_balance);
                view_update(view);
                view_flush(view);
            }
        }
    })
}

void space_manager_update_views_for_layout(struct space_manager *sm, enum view_type layout)
{
    table_for (struct view *view, sm->view, {
        if (view->layout == layout) {
            view_update(view);
            view_flush(view);
        }
    })
}

void space_manager_set_auto_balance_for_all_spaces(struct space_manager *sm, uint32_t auto_balance)
{
    sm->auto_balance = auto_balance;
    table_for (struct view *view, sm->view, {
        if (!view_check_flag(view, VIEW_AUTO_BALANCE)) {
            view->auto_balance = auto_balance;
        }
    })
}

bool space_manager_set_padding_for_space(struct space_manager *sm, uint64_t sid, int type, int top, int bottom, int left, int right)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return false;

    if (type == TYPE_ABS) {
        view->top_padding    = top;
        view->bottom_padding = bottom;
        view->left_padding   = left;
        view->right_padding  = right;
    } else if (type == TYPE_REL) {
        view->top_padding    = add_and_clamp_to_zero(view->top_padding, top);
        view->bottom_padding = add_and_clamp_to_zero(view->bottom_padding, bottom);
        view->left_padding   = add_and_clamp_to_zero(view->left_padding, left);
        view->right_padding  = add_and_clamp_to_zero(view->right_padding, right);
    }

    view_update(view);
    view_flush(view);

    return true;
}

bool space_manager_toggle_padding_for_space(struct space_manager *sm, uint64_t sid)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return false;

    if (view_check_flag(view, VIEW_ENABLE_PADDING)) {
        view_clear_flag(view, VIEW_ENABLE_PADDING);
    } else {
        view_set_flag(view, VIEW_ENABLE_PADDING);
    }

    view_update(view);
    view_flush(view);

    return true;
}

bool space_manager_rotate_space(struct space_manager *sm, uint64_t sid, int degrees)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout != VIEW_BSP) return false;

    view_rotate_master_stack(view, degrees);
    view_update(view);
    view_flush(view);

    return true;
}

bool space_manager_mirror_space(struct space_manager *sm, uint64_t sid, enum window_node_split axis)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout != VIEW_BSP) return false;

    view_mirror_master_stack(view, axis);
    view_update(view);
    view_flush(view);

    return true;
}

bool space_manager_equalize_space(struct space_manager *sm, uint64_t sid, uint32_t axis_flag)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout != VIEW_BSP) return false;

    window_node_equalize(view->root, axis_flag);
    view_update(view);
    view_flush(view);

    return true;
}

bool space_manager_balance_space(struct space_manager *sm, uint64_t sid, uint32_t axis_flag)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout != VIEW_BSP && view->layout != VIEW_SCROLL) return false;

    if (view->layout == VIEW_SCROLL) {
        view_scroll_reset_columns(view);
    } else {
        view_balance_window_tree(view, axis_flag);
    }
    view_update(view);
    view_flush(view);

    return true;
}

//
// NOTE: a window that was just created reports no size limits until the application sets them, about half a
// second later, and nothing tells us when they arrive. With window_size_constraints, check every 250ms for two seconds
// so that the layout makes room for its min size once it is known.
//
void space_manager_schedule_size_limits_check(uint32_t wid, int attempt)
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 0.25f * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        event_loop_post(&g_event_loop, WINDOW_SIZE_LIMITS_CHECK, (void *)(intptr_t) wid, attempt);
    });
}

static bool window_size_limits_are_unknown(uint32_t wid)
{
    CGSize min_size, max_size;
    if (!window_size_constraints(wid, &min_size, &max_size)) return true;
    return min_size.width <= 0.0f && min_size.height <= 0.0f;
}

struct view *space_manager_tile_window_on_space_with_insertion_point(struct space_manager *sm, struct window *window, uint64_t sid, uint32_t insertion_point)
{
    struct view *view = space_manager_find_view(sm, sid);
    if (view->layout == VIEW_FLOAT) return view;

    window_manager_adjust_layer(window, LAYER_BELOW);
    struct window_node *node = view_add_window_node_with_insertion_point(view, window, insertion_point);
    if (!node) {
        window_manager_adjust_layer(window, LAYER_NORMAL);
        return view;
    }

    if (view_is_linear_layout(view)) {
        view_flush(view);
    } else if (space_is_visible(view->sid)) {
        window_node_flush(node);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }

    view->last_tiled_wid = window->id;

    if (sm->window_size_constraints && view->layout == VIEW_BSP) {
        //
        // NOTE: checked through the event loop, after the caller has registered the window as managed.
        //
        if (window_size_limits_are_unknown(window->id)) {
            space_manager_schedule_size_limits_check(window->id, 1);
        } else {
            event_loop_post(&g_event_loop, WINDOW_SIZE_LIMITS_CHECK, (void *)(intptr_t) window->id, 8);
        }
    }

    return view;
}

void space_manager_check_size_limits(struct space_manager *sm, uint32_t wid, int attempt)
{
    if (!sm->window_size_constraints) return;

    struct window *window = window_manager_find_window(&g_window_manager, wid);
    if (!window) return;

    struct view *view = window_manager_find_managed_window(&g_window_manager, window);
    if (!view || view->layout != VIEW_BSP) return;

    //
    // NOTE: some applications never report limits (Mail), so after the last attempt the window is laid out
    // and checked with what is known, which includes a min size learned from it in the meantime.
    //
    if (window_size_limits_are_unknown(wid) && attempt < 8) {
        space_manager_schedule_size_limits_check(wid, attempt + 1);
        return;
    }

    view_update(view);
    if (space_is_visible(view->sid)) {
        window_node_flush(view->root);
        view_clear_flag(view, VIEW_IS_DIRTY);
    } else {
        view_set_flag(view, VIEW_IS_DIRTY);
    }

    space_manager_check_size_overflow(sm, view, window);
}

//
// NOTE: when the min sizes on a space no longer fit, the window tiled last is the one that does not fit, even
// when the overflow shows up as an older window that refuses the smaller tile the newcomer left it (a min size
// learned from Mail), so the space keeps the windows it had. Report it, and with window_size_overflow float,
// take it out of the layout so that the rest can be laid out without overlapping.
//
void space_manager_check_size_overflow(struct space_manager *sm, struct view *view, struct window *window)
{
    if (!sm->window_size_constraints || !view || !window) return;
    if (window_manager_find_managed_window(&g_window_manager, window) != view) return;

    if (!view_size_overflows(view)) {
        view->overflow_wid = 0;
        return;
    }

    struct window *newest = view->last_tiled_wid ? window_manager_find_window(&g_window_manager, view->last_tiled_wid) : NULL;
    if (newest && window_manager_find_managed_window(&g_window_manager, newest) == view) window = newest;

    // NOTE: report a window once, not on every layout pass that finds the space still overflowing.
    if (view->overflow_wid == window->id) return;
    view->overflow_wid = window->id;

    debug("%s: %s %d does not fit on space %lld\n", __FUNCTION__, window->application->name, window->id, view->sid);
    event_signal_push(SIGNAL_WINDOW_SIZE_OVERFLOW, window);

    if (sm->window_size_overflow == WINDOW_SIZE_OVERFLOW_FLOAT) {
        window_manager_make_window_floating(sm, &g_window_manager, window, true, true);
    }
}

struct view *space_manager_tile_window_on_space(struct space_manager *sm, struct window *window, uint64_t sid)
{
    return space_manager_tile_window_on_space_with_insertion_point(sm, window, sid, 0);
}

void space_manager_toggle_window_split(struct space_manager *sm, struct window *window)
{
    struct view *view = space_manager_find_view(sm, window_space(window->id));
    if (view->layout != VIEW_BSP) return;

    struct window_node *node = view_find_window_node(view, window->id);
    if (node && window_node_is_intermediate(node) &&
        !view_master_is_structural_node(view, node->parent)) {
        node->parent->split = node->parent->split == SPLIT_Y ? SPLIT_X : SPLIT_Y;
        node->parent->split_override = true;

        if (view->auto_balance != SPLIT_NONE) {
            view_balance_window_tree(view, view->auto_balance);
            view_update(view);
            view_flush(view);
        } else {
            window_node_update(view, node->parent);
            if (space_is_visible(view->sid)) {
                window_node_flush(node->parent);
            } else {
                view_set_flag(view, VIEW_IS_DIRTY);
            }
        }
    }
}

int space_manager_mission_control_index(uint64_t sid)
{
    uint64_t result = 0;
    int desktop_cnt = 1;

    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(g_connection);
    if (!display_spaces_ref) return 0;

    int display_spaces_count = CFArrayGetCount(display_spaces_ref);
    for (int i = 0; i < display_spaces_count; ++i) {
        CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, i);
        CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
        if (!spaces_ref) continue;

        int spaces_count = CFArrayGetCount(spaces_ref);

        for (int j = 0; j < spaces_count; ++j) {
            CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, j);
            CFNumberRef sid_ref = CFDictionaryGetValue(space_ref, CFSTR("ManagedSpaceID"));
            if (!sid_ref) sid_ref = CFDictionaryGetValue(space_ref, CFSTR("id64"));
            if (!sid_ref) continue;

            CFNumberGetValue(sid_ref, CFNumberGetType(sid_ref), &result);
            if (sid == result) goto out;

            ++desktop_cnt;
        }
    }

    desktop_cnt = 0;
out:
    CFRelease(display_spaces_ref);
    return desktop_cnt;
}

uint64_t space_manager_mission_control_space(int desktop_id)
{
    uint64_t result = 0;
    int desktop_cnt = 1;

    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(g_connection);
    if (!display_spaces_ref) return 0;

    int display_spaces_count = CFArrayGetCount(display_spaces_ref);
    for (int i = 0; i < display_spaces_count; ++i) {
        CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, i);
        CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
        if (!spaces_ref) continue;

        int spaces_count = CFArrayGetCount(spaces_ref);

        for (int j = 0; j < spaces_count; ++j) {
            CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, j);
            CFNumberRef sid_ref = CFDictionaryGetValue(space_ref, CFSTR("ManagedSpaceID"));
            if (!sid_ref) sid_ref = CFDictionaryGetValue(space_ref, CFSTR("id64"));
            if (!sid_ref) continue;

            CFNumberGetValue(sid_ref, CFNumberGetType(sid_ref), &result);
            if (desktop_cnt == desktop_id) goto out;

            ++desktop_cnt;
        }
    }

    result = 0;
out:
    CFRelease(display_spaces_ref);
    return result;
}

uint64_t space_manager_cursor_space(void)
{
    uint32_t did = display_manager_cursor_display_id();
    return display_space_id(did);
}

//
// NOTE: read the id of a space the way mission control lookups do, preferring
// ManagedSpaceID and falling back to id64, and give 0 when neither is there.
//

static uint64_t space_manager_space_ref_id(CFDictionaryRef space_ref)
{
    uint64_t result = 0;

    CFNumberRef sid_ref = CFDictionaryGetValue(space_ref, CFSTR("ManagedSpaceID"));
    if (!sid_ref) sid_ref = CFDictionaryGetValue(space_ref, CFSTR("id64"));
    if (sid_ref) CFNumberGetValue(sid_ref, kCFNumberSInt64Type, &result);

    return result;
}

uint64_t space_manager_prev_space(uint64_t sid)
{
    uint64_t p_sid = 0;
    uint64_t n_sid = 0;
    bool found_sid = false;

    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(g_connection);
    if (!display_spaces_ref) return 0;

    int display_spaces_count = CFArrayGetCount(display_spaces_ref);
    for (int i = 0; i < display_spaces_count; ++i) {
        CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, i);
        CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
        if (!spaces_ref) continue;

        int spaces_count = CFArrayGetCount(spaces_ref);

        for (int j = 0; j < spaces_count; ++j) {
            CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, j);
            n_sid = space_manager_space_ref_id(space_ref);
            if (n_sid == sid) {
                found_sid = true;
                goto out;
            }

            p_sid = n_sid;
        }
    }

out:
    CFRelease(display_spaces_ref);
    return found_sid && p_sid != sid ? p_sid : 0;
}

uint64_t space_manager_next_space(uint64_t sid)
{
    uint64_t n_sid = 0;
    bool found_sid = false;

    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(g_connection);
    if (!display_spaces_ref) return 0;

    int display_spaces_count = CFArrayGetCount(display_spaces_ref);
    for (int i = 0; i < display_spaces_count; ++i) {
        CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, i);
        CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
        if (!spaces_ref) continue;

        int spaces_count = CFArrayGetCount(spaces_ref);

        for (int j = 0; j < spaces_count; ++j) {
            CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, j);
            n_sid = space_manager_space_ref_id(space_ref);
            if (found_sid) goto out;

            found_sid = n_sid == sid;
        }
    }

    n_sid = 0;

out:
    CFRelease(display_spaces_ref);
    return n_sid != sid ? n_sid : 0;
}

uint64_t space_manager_first_space(void)
{
    uint64_t sid = 0;

    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(g_connection);
    if (!display_spaces_ref) return 0;
    if (CFArrayGetCount(display_spaces_ref) == 0) goto out;

    CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, 0);
    CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
    if (!spaces_ref || CFArrayGetCount(spaces_ref) == 0) goto out;

    CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, 0);
    sid = space_manager_space_ref_id(space_ref);

out:
    CFRelease(display_spaces_ref);
    return sid;
}

uint64_t space_manager_last_space(void)
{
    uint64_t sid = 0;

    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(g_connection);
    if (!display_spaces_ref) return 0;

    int display_spaces_count = CFArrayGetCount(display_spaces_ref);
    if (display_spaces_count == 0) goto out;

    CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, display_spaces_count-1);
    CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
    int spaces_count = spaces_ref ? CFArrayGetCount(spaces_ref) : 0;
    if (spaces_count == 0) goto out;

    CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, spaces_count-1);
    sid = space_manager_space_ref_id(space_ref);

out:
    CFRelease(display_spaces_ref);
    return sid;
}

uint64_t space_manager_active_space(void)
{
    struct window *window = window_manager_focused_window(&g_window_manager);
    if (window && !window_check_flag(window, WINDOW_STICKY) && !window_is_sticky(window->id)) {
        uint64_t w_sid = window_space(window->id);
        if (w_sid && space_is_user(w_sid) && space_is_visible(w_sid)) {
            return w_sid;
        }
    }

    uint32_t did = 0;
    if (window) did = window_display_id(window->id);
    if (!did)   did = display_manager_active_display_id();
    if (!did)   return 0;

    return display_space_id(did);
}

void space_manager_move_window_list_to_space(uint64_t sid, uint32_t *window_list, int window_count)
{
    // The bridged operation silently fails for hidden spaces on some machines (asmvik/yabai#2789).

    if (workspace_use_macos_space_workaround() && scripting_addition_move_window_list_to_space(sid, window_list, window_count)) return;

    if (SLSPerformAsynchronousBridgedWindowManagementOperation) {
        CFArrayRef window_list_ref = cfarray_of_cfnumbers(window_list, sizeof(uint32_t), window_count, kCFNumberSInt32Type);
        Class cls = objc_getClass("SLSBridgedMoveWindowsToManagedSpaceOperation");
        SEL sel = sel_registerName("initWithWindows:spaceID:");
        id operation = ((id (*)(id, SEL, id, uint64_t))objc_msgSend)([cls alloc], sel, (__bridge id)window_list_ref, sid);
        SLSPerformAsynchronousBridgedWindowManagementOperation(operation);
        [operation release];
        CFRelease(window_list_ref);
    } else if (!workspace_use_macos_space_workaround()) {
        CFArrayRef window_list_ref = cfarray_of_cfnumbers(window_list, sizeof(uint32_t), window_count, kCFNumberSInt32Type);
        SLSMoveWindowsToManagedSpace(g_connection, window_list_ref, sid);
        CFRelease(window_list_ref);
    } else {
        SLSSpaceSetCompatID(g_connection, sid, 0x79616265);
        SLSSetWindowListWorkspace(g_connection, window_list, window_count, 0x79616265);
        SLSSpaceSetCompatID(g_connection, sid, 0x0);
    }
}

void space_manager_move_window_to_space(uint64_t sid, struct window *window)
{
    // The bridged operation silently fails for hidden spaces on some machines (asmvik/yabai#2789).

    if (workspace_use_macos_space_workaround() && scripting_addition_move_window_to_space(sid, window->id)) return;

    if (SLSPerformAsynchronousBridgedWindowManagementOperation) {
        CFArrayRef window_list_ref = cfarray_of_cfnumbers(&window->id, sizeof(uint32_t), 1, kCFNumberSInt32Type);
        Class cls = objc_getClass("SLSBridgedMoveWindowsToManagedSpaceOperation");
        SEL sel = sel_registerName("initWithWindows:spaceID:");
        id operation = ((id (*)(id, SEL, id, uint64_t))objc_msgSend)([cls alloc], sel, (__bridge id)window_list_ref, sid);
        SLSPerformAsynchronousBridgedWindowManagementOperation(operation);
        [operation release];
        CFRelease(window_list_ref);
    } else if (!workspace_use_macos_space_workaround()) {
        CFArrayRef window_list_ref = cfarray_of_cfnumbers(&window->id, sizeof(uint32_t), 1, kCFNumberSInt32Type);
        SLSMoveWindowsToManagedSpace(g_connection, window_list_ref, sid);
        CFRelease(window_list_ref);
    } else {
        SLSSpaceSetCompatID(g_connection, sid, 0x79616265);
        SLSSetWindowListWorkspace(g_connection, &window->id, 1, 0x79616265);
        SLSSpaceSetCompatID(g_connection, sid, 0x0);
    }
}

static inline uint64_t space_manager_find_first_user_space_for_display(uint32_t did)
{
    int count;
    uint64_t *space_list = display_space_list(did, &count);
    if (!space_list) return 0;

    for (int i = 0; i < count; ++i) {
        uint64_t sid = space_list[i];

        if (space_is_user(sid)) {
            return sid;
        }
    }

    return 0;
}

static inline bool space_manager_is_space_last_user_space(uint64_t sid)
{
    bool result = true;

    int count;
    uint64_t *space_list = display_space_list(space_display_id(sid), &count);
    if (!space_list) return true;

    for (int i = 0; i < count; ++i) {
        uint64_t c_sid = space_list[i];
        if (sid == c_sid) continue;

        if (space_is_user(c_sid)) {
            result = false;
            break;
        }
    }

    return result;
}

static enum space_op_error space_manager_swap_space_with_space_on_display(uint32_t a_did, uint64_t a_sid, uint32_t b_did, uint64_t b_sid)
{
    if (!space_is_user(a_sid) || !space_is_user(b_sid)) return SPACE_OP_ERROR_INVALID_TYPE;

    if (display_manager_display_is_animating(a_did)) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;
    if (display_manager_display_is_animating(b_did)) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    float window_animation_duration = g_window_manager.window_animation_duration;
    g_window_manager.window_animation_duration = 0.0f;
    __asm__ __volatile__ ("" ::: "memory");

    int a_window_list_count = 0;
    uint32_t *a_window_list = space_window_list(a_sid, &a_window_list_count, true);

    int b_window_list_count = 0;
    uint32_t *b_window_list = space_window_list(b_sid, &b_window_list_count, true);

    struct view *a_view = space_manager_find_view(&g_space_manager, a_sid);
    struct view *b_view = space_manager_find_view(&g_space_manager, b_sid);

    table_remove(&g_space_manager.view, &a_sid);
    table_remove(&g_space_manager.view, &b_sid);

    a_view->sid = b_sid;
    b_view->sid = a_sid;

    CFStringRef tmp = a_view->uuid;
    a_view->uuid    = b_view->uuid;
    b_view->uuid    = tmp;

    table_add(&g_space_manager.view, &a_sid, b_view);
    table_add(&g_space_manager.view, &b_sid, a_view);

    if (a_window_list_count) {
        space_manager_move_window_list_to_space(b_sid, a_window_list, a_window_list_count);
    }

    if (b_window_list_count) {
        space_manager_move_window_list_to_space(a_sid, b_window_list, b_window_list_count);
    }

    for (int i = 0; i < buf_len(g_space_manager.labels); ++i) {
        struct space_label *label = &g_space_manager.labels[i];
        if      (label->sid == a_sid) label->sid = b_sid;
        else if (label->sid == b_sid) label->sid = a_sid;
    }

    view_update(a_view);
    view_update(b_view);

    view_flush(a_view);
    view_flush(b_view);

    __asm__ __volatile__ ("" ::: "memory");
    g_window_manager.window_animation_duration = window_animation_duration;
    return SPACE_OP_ERROR_SUCCESS;
}

enum space_op_error space_manager_swap_space_with_space(uint64_t acting_sid, uint64_t selector_sid)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;

    uint32_t acting_did = space_display_id(acting_sid);
    uint32_t selector_did = space_display_id(selector_sid);

    if (acting_sid == selector_sid) return SPACE_OP_ERROR_SAME_SPACE;
    if (acting_did != selector_did) return space_manager_swap_space_with_space_on_display(acting_did, acting_sid, selector_did, selector_sid);

    bool is_animating = display_manager_display_is_animating(acting_did);
    if (is_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    uint64_t acting_prev_sid = space_manager_prev_space(acting_sid);
    uint64_t selector_prev_sid = space_manager_prev_space(selector_sid);

    uint32_t acting_prev_did = acting_prev_sid ? space_display_id(acting_prev_sid) : 0;
    uint32_t selector_prev_did = selector_prev_sid ? space_display_id(selector_prev_sid) : 0;

    bool acting_sid_is_first = !acting_prev_sid || acting_prev_did != acting_did;
    bool selector_sid_is_first = !selector_prev_sid || selector_prev_did != selector_did;

    int acting_mci = space_manager_mission_control_index(acting_sid);
    int selector_mci = space_manager_mission_control_index(selector_sid);
    bool success = true;

    if (acting_sid_is_first && !selector_sid_is_first && selector_mci - acting_mci == 1) {
        success = scripting_addition_move_space_after_space(acting_sid, selector_sid, acting_sid == space_manager_active_space());
    } else if (!acting_sid_is_first && selector_sid_is_first && acting_mci - selector_mci == 1) {
        success = scripting_addition_move_space_after_space(selector_sid, acting_sid, selector_sid == space_manager_active_space());
    } else if (acting_sid_is_first && !selector_sid_is_first) {
        success  = scripting_addition_move_space_after_space(selector_sid, acting_sid, false);
        success &= scripting_addition_move_space_after_space(acting_sid, selector_prev_sid, acting_sid == space_manager_active_space());
    } else if (!acting_sid_is_first && selector_sid_is_first) {
        success  = scripting_addition_move_space_after_space(acting_sid, selector_sid, acting_sid == space_manager_active_space());
        success &= scripting_addition_move_space_after_space(selector_sid, acting_prev_sid, false);
    } else if (!acting_sid_is_first && !selector_sid_is_first) {
        if (acting_mci > selector_mci) {
            success  = scripting_addition_move_space_after_space(selector_sid, acting_sid, false);
            success &= scripting_addition_move_space_after_space(acting_sid, selector_prev_sid, acting_sid == space_manager_active_space());
        } else {
            success  = scripting_addition_move_space_after_space(acting_sid, selector_sid, acting_sid == space_manager_active_space());
            success &= scripting_addition_move_space_after_space(selector_sid, acting_prev_sid, false);
        }
    }

    return success ? SPACE_OP_ERROR_SUCCESS : SPACE_OP_ERROR_SCRIPTING_ADDITION;
}

enum space_op_error space_manager_move_space_to_space(uint64_t acting_sid, uint64_t selector_sid)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;

    uint32_t acting_did = space_display_id(acting_sid);
    uint32_t selector_did = space_display_id(selector_sid);

    if (acting_sid == selector_sid) return SPACE_OP_ERROR_SAME_SPACE;
    if (!selector_sid) return SPACE_OP_ERROR_MISSING_DST;
    if (acting_did != selector_did) return SPACE_OP_ERROR_SAME_DISPLAY;

    bool is_animating = display_manager_display_is_animating(acting_did);
    if (is_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    uint64_t acting_prev_sid = space_manager_prev_space(acting_sid);
    uint64_t selector_prev_sid = space_manager_prev_space(selector_sid);

    uint32_t acting_prev_did = acting_prev_sid ? space_display_id(acting_prev_sid) : 0;
    uint32_t selector_prev_did = selector_prev_sid ? space_display_id(selector_prev_sid) : 0;

    bool acting_sid_is_first = !acting_prev_sid || acting_prev_did != acting_did;
    bool selector_sid_is_first = !selector_prev_sid || selector_prev_did != selector_did;
    bool success = true;

    if (acting_sid_is_first && !selector_sid_is_first) {
        success = scripting_addition_move_space_after_space(acting_sid, selector_sid, acting_sid == space_manager_active_space());
    } else if (!acting_sid_is_first && selector_sid_is_first) {
        success  = scripting_addition_move_space_after_space(acting_sid, selector_sid, acting_sid == space_manager_active_space());
        success &= scripting_addition_move_space_after_space(selector_sid, acting_sid, false);
    } else if (!acting_sid_is_first && !selector_sid_is_first) {
        if (space_manager_mission_control_index(acting_sid) > space_manager_mission_control_index(selector_sid)) {
            success = scripting_addition_move_space_after_space(acting_sid, selector_prev_sid, acting_sid == space_manager_active_space());
        } else {
            success = scripting_addition_move_space_after_space(acting_sid, selector_sid, acting_sid == space_manager_active_space());
        }
    }

    return success ? SPACE_OP_ERROR_SUCCESS : SPACE_OP_ERROR_SCRIPTING_ADDITION;
}

static uint64_t space_manager_display_neighbor_space(uint64_t sid, uint32_t did)
{
    int space_count;
    uint64_t *space_list = display_space_list(did, &space_count);
    if (!space_list) return 0;

    uint64_t prev_sid = 0;
    for (int i = 0; i < space_count; ++i) {
        if (space_list[i] == sid) {
            if (prev_sid) return prev_sid;

            for (int j = i + 1; j < space_count; ++j) {
                if (space_is_user(space_list[j])) return space_list[j];
            }

            return 0;
        }

        if (space_is_user(space_list[i])) prev_sid = space_list[i];
    }

    return 0;
}

enum space_op_error space_manager_move_space_to_display(struct space_manager *sm, uint64_t sid, uint32_t did)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;
    if (!sid)     return SPACE_OP_ERROR_MISSING_SRC;

    uint32_t s_did = space_display_id(sid);
    if (s_did == did) return SPACE_OP_ERROR_INVALID_DST;

    bool is_src_animating = display_manager_display_is_animating(s_did);
    if (is_src_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    bool last_space = space_manager_is_space_last_user_space(sid);
    if (last_space) return SPACE_OP_ERROR_INVALID_SRC;

    bool is_dst_animating = display_manager_display_is_animating(did);
    if (is_dst_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    uint64_t d_sid = display_space_id(did);
    if (!d_sid) return SPACE_OP_ERROR_MISSING_DST;

    bool focus_space = sid == space_manager_active_space();

    //
    // NOTE: a visible space must be replaced on its display before the move, even when it is
    // not focused. Otherwise the WindowServer keeps it shown on the destination display next
    // to that display's current space, and its menubar stays on screen above the real one.
    //

    uint64_t replacement_sid = space_is_visible(sid) ? space_manager_display_neighbor_space(sid, s_did) : 0;

    if (scripting_addition_move_space_to_display(sid, d_sid, replacement_sid, focus_space ? 1 : 0)) {
        space_manager_mark_view_invalid(sm, sid);
        if (focus_space) {
            space_manager_focus_space(sid);
        }
        return SPACE_OP_ERROR_SUCCESS;
    }

    return SPACE_OP_ERROR_SCRIPTING_ADDITION;
}

#define PENDING_SYNTHESIZED_GESTURE_TIMEOUT_NS (500ULL * 1000000ULL)

static pthread_mutex_t g_pending_synthesized_gesture_lock = PTHREAD_MUTEX_INITIALIZER;

static bool space_manager_pending_synthesized_gesture_acquire(uint64_t now)
{
    pthread_mutex_lock(&g_pending_synthesized_gesture_lock);
    bool acquired = false;
    if (!__atomic_load_n(&__pending_synthesized_gesture, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&__pending_synthesized_gesture_expiry, now + PENDING_SYNTHESIZED_GESTURE_TIMEOUT_NS, __ATOMIC_RELEASE);
        __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);
        acquired = true;
    } else {
        uint64_t expiry = __atomic_load_n(&__pending_synthesized_gesture_expiry, __ATOMIC_ACQUIRE);
        if (expiry && now >= expiry) {
            __atomic_store_n(&__pending_synthesized_gesture_expiry, now + PENDING_SYNTHESIZED_GESTURE_TIMEOUT_NS, __ATOMIC_RELEASE);
            acquired = true;
        }
    }
    pthread_mutex_unlock(&g_pending_synthesized_gesture_lock);
    return acquired;
}

static bool space_manager_pending_synthesized_gesture_is_active(uint64_t now)
{
    pthread_mutex_lock(&g_pending_synthesized_gesture_lock);
    bool active = __atomic_load_n(&__pending_synthesized_gesture, __ATOMIC_ACQUIRE) &&
                  now < __atomic_load_n(&__pending_synthesized_gesture_expiry, __ATOMIC_ACQUIRE);
    pthread_mutex_unlock(&g_pending_synthesized_gesture_lock);
    return active;
}

void space_manager_pending_synthesized_gesture_release(void)
{
    pthread_mutex_lock(&g_pending_synthesized_gesture_lock);
    __atomic_store_n(&__pending_synthesized_gesture_expiry, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, false, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&g_pending_synthesized_gesture_lock);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
bool space_manager_focus_space_using_gesture(uint32_t new_did, uint64_t new_sid)
{
    static uint64_t last_gesture_sid = 0;
    static uint64_t prev_gesture_sid = 0;
    static uint64_t last_gesture_time = 0;
    static int ping_pong_count = 0;

    uint64_t now = read_os_timer();
    uint64_t dt_ms = (now > last_gesture_time) ? (now - last_gesture_time) / 1000000ULL : 0;

    //
    // Guard 1: Duplicate gesture to the same space within 350ms, or while the first one is still on its way.
    // This comes before the pending gesture is claimed: asking for the same space again is not an error, and
    // must not end the wait for the gesture that is already under way.
    //
    if (last_gesture_sid == new_sid && (dt_ms < 350 || space_manager_pending_synthesized_gesture_is_active(now))) {
        debug("%s: skipping duplicate gesture to space %lld (dt=%llums)\n", __FUNCTION__, new_sid, dt_ms);
        return true;
    }

    if (!space_manager_pending_synthesized_gesture_acquire(now)) return false;

    // Guard 2: Minimum physical gesture spacing (150ms) to prevent Dock queue storms
    if (dt_ms < 150) {
        space_manager_pending_synthesized_gesture_release();
        debug("%s: rate-limiting gesture to space %lld (dt=%llums < 150ms)\n", __FUNCTION__, new_sid, dt_ms);
        return false;
    }

    // Guard 3: Ping-pong oscillation breaker
    if (new_sid == prev_gesture_sid && dt_ms < 400) {
        ping_pong_count++;
        if (ping_pong_count >= 2) {
            space_manager_pending_synthesized_gesture_release();
            debug("%s: ping-pong oscillation detected between spaces %lld and %lld! Blocking loop.\n",
                  __FUNCTION__, last_gesture_sid, new_sid);
            return false;
        }
    } else if (dt_ms >= 500) {
        ping_pong_count = 0;
    }

    prev_gesture_sid = last_gesture_sid;
    last_gesture_sid = new_sid;
    last_gesture_time = now;
    __atomic_store_n(&__last_space_change_time, now, __ATOMIC_RELEASE);

    int cur_index = space_manager_mission_control_index(display_space_id(new_did));
    int new_index = space_manager_mission_control_index(new_sid);

    int count = abs(new_index - cur_index);
    if (count == 0) {
        display_manager_focus_display(new_did, new_sid);
        space_manager_pending_synthesized_gesture_release();
        return true;
    }

    CGPoint point = display_center(new_did);
    uint32_t cur_did = display_manager_cursor_display_id();

    bool focus_display = cur_did != new_did;
    if (focus_display) CGWarpMouseCursorPosition(point);

    //
    // NOTE(asmvik): MacOS does not have an API that allows for space activation.
    // However, we can synthesize a sequence of high velocity gestures to skip the
    // animation instead.
    //
    // :Attribution
    // https://github.com/jurplel/InstantSpaceSwitcher
    // https://github.com/thenickdude/wacom-driver-fix/blob/bdfda9a788934c88d09d31ea6a42664b9ba1471e/Readme.md
    // Technique first observed in practice, and reverse-engineered from, BetterTouchTool.
    //

    bool is_right = (new_index - cur_index) > 0;

    if (iss_requires_event_augmentation()) {
        //
        // NOTE: the augmented macOS 27 event follows the natural scrolling setting; the
        // plain dock-swipe event used before 27 does not, so only flip it here.
        //

        if (!space_manager_is_natural_scrolling_active(&g_space_manager)) {
            is_right = !is_right;
        }

        const double progress = is_right ? -0.000016 : 0.000016;
        const double modern_vel = is_right ? -9999.0 : 9999.0;
        const int phases[3] = { /* Began */ 1, /* Changed */ 2, /* Ended */ 4 };

        //
        // NOTE: Post the steps back to back. A pause between them lets the Dock drop
        // a step of a multi-space jump (e.g. 4 -> 1 ending up on space 2).
        //

        bool complete = true;
        for (int i = 0; i < count && complete; ++i) {
            for (int p = 0; p < 3; ++p) {
                int phase = phases[p];
                CGEventRef ev = CGEventCreate(NULL);
                if (!ev) {
                    complete = false;
                    break;
                }

                CGEventSetIntegerValueField(ev, /* kCGSEventTypeField            */  55, /* kCGSEventDockControl       */ 30);
                CGEventSetIntegerValueField(ev, /* kCGEventGestureHIDType        */ 110, /* kIOHIDEventTypeDockSwipe   */ 23);
                CGEventSetIntegerValueField(ev, /* kCGEventGesturePhase          */ 132, phase);
                CGEventSetDoubleValueField(ev,  /* kCGEventGestureSwipeProgress  */ 124, progress);
                CGEventSetIntegerValueField(ev, /* kCGEventGestureSwipeMotion    */ 123, /* kCGGestureMotionHorizontal */  1);
                CGEventSetIntegerValueField(ev, /* kCGEventGesturePhaseAlias     */ 134, phase);
                CGEventSetDoubleValueField(ev,  /* kCGEventGestureZoomDeltaY     */ 138, 3.0);
                CGEventSetDoubleValueField(ev,  /* kCGEventSourceUnixPIDAlias    */ 169, (double)mach_absolute_time());
                CGEventSetDoubleValueField(ev,  /* kCGEventGestureSwipePositionX */ 125, 0.1);

                if (phase == 4) {
                    CGEventSetDoubleValueField(ev, /* kCGEventGestureSwipeVelocityX */ 129, modern_vel);
                }

                CGEventRef augmented = iss_augment_dock_swipe_event(ev);
                CFRelease(ev);
                if (!augmented) {
                    complete = false;
                    break;
                }

                CGEventPost(kCGSessionEventTap, augmented);
                CFRelease(augmented);
            }
        }
        if (!complete) {
            space_manager_pending_synthesized_gesture_release();
            return false;
        }
    } else {
        CGEventRef event_dock_control = CGEventCreate(NULL);
        if (!event_dock_control) {
            space_manager_pending_synthesized_gesture_release();
            return false;
        }

        float sign = is_right ? 1.0 : -1.0;
        CGEventSetIntegerValueField(event_dock_control, /* kCGSEventTypeField            */  55, /* kCGSEventDockControl       */ 30);
        CGEventSetIntegerValueField(event_dock_control, /* kCGEventGestureHIDType        */ 110, /* kIOHIDEventTypeDockSwipe   */ 23);
        CGEventSetIntegerValueField(event_dock_control, /* kCGEventGestureSwipeMotion    */ 123, /* kCGGestureMotionHorizontal */  1);
        CGEventSetDoubleValueField(event_dock_control,  /* kCGEventGestureSwipeProgress  */ 124, sign);
        CGEventSetDoubleValueField(event_dock_control,  /* kCGEventGestureSwipeVelocityX */ 129, sign * 9999.0);

        for (int i = 0; i < count; ++i) {
            CGEventSetIntegerValueField(event_dock_control, /* kCGEventGesturePhase */ 132, /* kCGSGesturePhaseBegan */ 1);
            CGEventPost(kCGSessionEventTap, event_dock_control);
            CGEventSetIntegerValueField(event_dock_control, /* kCGEventGesturePhase */ 132, /* kCGSGesturePhaseEnded */ 4);
            CGEventPost(kCGSessionEventTap, event_dock_control);
        }
        CFRelease(event_dock_control);
    }

    if (focus_display) {
        display_manager_set_active_display_id(new_did);
        if (space_manager_active_space() != new_sid) {
            CGPostMouseEvent(point, false, 1, true);
            CGPostMouseEvent(point, false, 1, false);
        }
    }

    return true;
}
#pragma clang diagnostic pop

static enum space_op_error space_manager_focus_space_internal(uint64_t sid, bool by_user)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;

    uint64_t cur_sid = space_manager_active_space();
    if (cur_sid == sid) return SPACE_OP_ERROR_SAME_SPACE;

    uint32_t cur_did = space_display_id(cur_sid);
    uint32_t new_did = space_display_id(sid);

    if (cur_did == new_did && display_space_id(new_did) == sid) return SPACE_OP_ERROR_SAME_SPACE;

    bool is_animating = display_manager_display_is_animating(new_did);
    if (is_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    uint64_t now = read_os_timer();
    __atomic_store_n(&__last_space_change_time, now, __ATOMIC_RELEASE);
    if (by_user) {
        __atomic_store_n(&g_mission_control_user_space_focus_time, now, __ATOMIC_RELEASE);
    }

    bool has_focusable_window = window_manager_find_focusable_window_on_space(&g_window_manager, sid) != NULL;
    if (!has_focusable_window) {
        __atomic_store_n(&__last_empty_space_focus_time, now, __ATOMIC_RELEASE);
    }

    bool disable_sa = getenv("YABAI_DISABLE_SA") != NULL || getenv("YABAI_SIMULATE_SIP_ON") != NULL;
    if (!disable_sa && scripting_addition_focus_space(sid, g_space_manager.space_animation_duration, g_space_manager.space_animation)) {
        if (cur_did != new_did) {
            display_manager_focus_display(new_did, sid);
        } else if (!has_focusable_window) {
            //
            // NOTE: a same-display switch only swaps the visible space; it never changes the
            // frontmost application. If the destination space has no focusable window (sticky
            // windows such as an Arc PiP are skipped), the previously frontmost application
            // keeps its key window on the old space, and macOS bounces back to it. Drop the
            // front process to Finder with no key window so we land on the empty space instead.
            //
            _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
        }
    } else {
        if (!space_manager_focus_space_using_gesture(new_did, sid)) return SPACE_OP_ERROR_SCRIPTING_ADDITION;
    }

    return SPACE_OP_ERROR_SUCCESS;
}

enum space_op_error space_manager_focus_space(uint64_t sid)
{
    return space_manager_focus_space_internal(sid, false);
}

enum space_op_error space_manager_focus_space_by_user(uint64_t sid)
{
    return space_manager_focus_space_internal(sid, true);
}

enum space_op_error space_manager_switch_space(uint64_t sid)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;

    uint64_t cur_sid = space_manager_active_space();
    if (cur_sid == sid) return SPACE_OP_ERROR_SAME_SPACE;

    uint32_t cur_did = space_display_id(cur_sid);
    uint32_t did     = space_display_id(sid);

    if (cur_did == did && display_space_id(did) == sid) return SPACE_OP_ERROR_SAME_SPACE;

    bool is_src_animating = display_manager_display_is_animating(cur_did);
    if (is_src_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    bool is_dst_animating = display_manager_display_is_animating(did);
    if (is_dst_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    mission_control_note_user_space_focus();

    if (cur_did != did) {
        enum space_op_error result = space_manager_swap_space_with_space_on_display(cur_did, cur_sid, did, sid);
        if (result == SPACE_OP_ERROR_SUCCESS) display_manager_focus_display(cur_did, cur_sid);
        return result;
    }

    uint64_t now = read_os_timer();
    __atomic_store_n(&__last_space_change_time, now, __ATOMIC_RELEASE);

    bool has_focusable_window = window_manager_find_focusable_window_on_space(&g_window_manager, sid) != NULL;
    if (!has_focusable_window) {
        __atomic_store_n(&__last_empty_space_focus_time, now, __ATOMIC_RELEASE);
    }

    bool disable_sa = getenv("YABAI_DISABLE_SA") != NULL || getenv("YABAI_SIMULATE_SIP_ON") != NULL;
    if (!disable_sa && scripting_addition_focus_space(sid, g_space_manager.space_animation_duration, g_space_manager.space_animation)) {
        if (!has_focusable_window) {
            _SLPSSetFrontProcessWithOptions(&g_process_manager.finder_psn, 0, kCPSNoWindows);
        }
        return SPACE_OP_ERROR_SUCCESS;
    }

    return space_manager_focus_space_using_gesture(did, sid) ? SPACE_OP_ERROR_SUCCESS : SPACE_OP_ERROR_SCRIPTING_ADDITION;
}

enum space_op_error space_manager_destroy_space(uint64_t sid)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;

    if (!sid) return SPACE_OP_ERROR_MISSING_SRC;
    if (!space_is_user(sid)) return SPACE_OP_ERROR_INVALID_TYPE;
    if (space_manager_is_space_last_user_space(sid)) return SPACE_OP_ERROR_INVALID_SRC;

    uint32_t did = space_display_id(sid);
    uint64_t first_sid = space_manager_find_first_user_space_for_display(did);

    bool is_animating = display_manager_display_is_animating(did);
    if (is_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    bool success = scripting_addition_destroy_space(sid);
    if (!success) return SPACE_OP_ERROR_SCRIPTING_ADDITION;

    if (first_sid) {
        window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, first_sid);
    }

    return SPACE_OP_ERROR_SUCCESS;
}

enum space_op_error space_manager_add_space(uint64_t sid)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;
    if (!sid)     return SPACE_OP_ERROR_MISSING_SRC;

    bool is_animating = display_manager_display_is_animating(space_display_id(sid));
    if (is_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    return scripting_addition_create_space(sid) ? SPACE_OP_ERROR_SUCCESS : SPACE_OP_ERROR_SCRIPTING_ADDITION;
}

void space_manager_assign_process_to_space(pid_t pid, uint64_t sid)
{
    SLSProcessAssignToSpace(g_connection, pid, sid);
}

void space_manager_assign_process_to_all_spaces(pid_t pid)
{
    SLSProcessAssignToAllSpaces(g_connection, pid);
}

bool space_manager_is_window_on_active_space(struct window *window)
{
    uint64_t sid = space_manager_active_space();
    bool result = space_manager_is_window_on_space(sid, window);
    return result;
}

bool space_manager_is_window_on_space(uint64_t sid, struct window *window)
{
    int space_count;
    uint64_t *space_list = window_space_list(window->id, &space_count);
    if (!space_list) return false;

    for (int i = 0; i < space_count; ++i) {
        if (sid == space_list[i]) {
            return true;
        }
    }

    return false;
}

void space_manager_mark_spaces_invalid_for_display(struct space_manager *sm, uint32_t did)
{
    int space_count;
    uint64_t *space_list = display_space_list(did, &space_count);
    if (!space_list) return;

    uint64_t sid = display_space_id(did);
    for (int i = 0; i < space_count; ++i) {
        if (space_list[i] == sid) {
            space_manager_refresh_view(sm, sid);
        } else {
            space_manager_mark_view_invalid(sm, space_list[i]);
        }
    }
}

void space_manager_mark_spaces_invalid(struct space_manager *sm)
{
    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return;

    for (int i = 0; i < display_count; ++i) {
        space_manager_mark_spaces_invalid_for_display(sm, display_list[i]);
    }
}

//
// NOTE: AX only returns the windows of a space while it is visible. The value identifies the windows of the
// application that are visible now and not tracked yet; it is 0 if there are none.
//

static uint32_t application_missing_visible_windows(struct application *application)
{
    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return 0;

    uint32_t result = 0;
    for (int i = 0; i < display_count; ++i) {
        uint64_t sid = display_space_id(display_list[i]);
        if (!sid) continue;

        int window_count = 0;
        uint32_t *window_list = space_window_list_for_connection(&sid, 1, application->connection, &window_count, true);
        if (!window_list) continue;

        for (int j = 0; j < window_count; ++j) {
            if (window_manager_find_window(&g_window_manager, window_list[j])) continue;
            result += (window_list[j] * 2654435761u) | 1;
        }
    }

    return result;
}

//
// NOTE: An application can have windows that never resolve, so the attempts back off. Other windows that come
// into view can resolve right now though, and would stay untiled on their space if they had to wait for that.
//

static void application_refresh_note_missing(struct application *application, uint32_t missing)
{
    if (missing && missing != application->refresh_missing) application->refresh_attempts = 0;
    application->refresh_missing = missing;
}

static bool application_refresh_attempt_is_due(struct application *application)
{
    uint32_t attempt = ++application->refresh_attempts;
    return !(attempt & (attempt - 1));
}

bool space_manager_refresh_application_windows(struct space_manager *sm)
{
    int refresh_count = buf_len(g_window_manager.applications_to_refresh);
    if (!refresh_count) return false;
    int window_count = g_window_manager.window.count;
    for (int i = 0; i < refresh_count; ++i) {
        struct application *application = g_window_manager.applications_to_refresh[i];
        application_refresh_note_missing(application, application_missing_visible_windows(application));
        if (!application_refresh_attempt_is_due(application)) continue;
        debug("%s: %s has windows that are not yet resolved (attempt %u)\n", __FUNCTION__, application->name, application->refresh_attempts);
        bool result = window_manager_add_existing_application_windows(sm, &g_window_manager, application, i);
        if (result) {
            --refresh_count;
            --i;
        }
    }
    return window_count != g_window_manager.window.count;
}

//
// NOTE: a view that is replaced by another view for the same space. Its windows
// are no longer managed through it, and space validation tiles them again in the
// view that takes its place. A window another view manages stays with that view.
//

static void space_manager_discard_view(struct view *view)
{
    int window_count = 0;
    uint32_t *window_list = view_find_window_list(view, &window_count);

    for (int i = 0; i < window_count; ++i) {
        if (table_find(&g_window_manager.managed_window, &window_list[i]) == view) {
            window_manager_remove_managed_window(&g_window_manager, window_list[i]);
        }
    }

    for (struct window_node *node = window_node_find_first_leaf(view->root); node; node = window_node_find_next_leaf(node)) {
        node->window_count = 0;
    }

    view_destroy(view);
    free(view);
}

void space_manager_handle_display_add(struct space_manager *sm, uint32_t did)
{
    int space_count;
    uint64_t *space_list = display_space_list(did, &space_count);
    if (!space_list) return;

    int list_count = 0;
    struct view *view_list[sm->view.count];
    CFStringRef uuid_list[sm->view.count];

    table_for (struct view *view, sm->view, {
        view_list[list_count] = view;
        uuid_list[list_count] = view->uuid;
        ++list_count;
    })

    //
    // NOTE: the spaces of a display that comes back get new ids, and the views from
    // before are found again by the uuid of their space. Before DISPLAY_ADDED is
    // handled, anything that looked up a view for one of the new ids has already
    // created a fresh, empty view there with the same uuid. Prefer the view from
    // before, which holds the layout, and let it replace the fresh one.
    //

    struct view *moved_view[space_count];
    uint64_t moved_sid[space_count];
    struct space_label *moved_label[space_count];
    int moved_count = 0;

    for (int i = 0; i < space_count; ++i) {
        uint64_t sid = space_list[i];
        CFStringRef uuid = SLSSpaceCopyName(g_connection, sid);
        if (!uuid) continue;

        int match = -1;
        for (int j = 0; j < list_count; ++j) {
            if (!uuid_list[j] || !CFEqual(uuid_list[j], uuid)) continue;

            if (match == -1 || view_list[match]->sid == sid) match = j;
            if (view_list[match]->sid != sid) break;
        }

        if (match != -1) {
            uuid_list[match] = NULL;

            if (view_list[match]->sid != sid) {
                moved_view[moved_count] = view_list[match];
                moved_sid[moved_count] = sid;
                moved_label[moved_count] = space_manager_get_label_for_space(sm, view_list[match]->sid);
                ++moved_count;
            }
        }

        CFRelease(uuid);
    }

    //
    // NOTE: take every view that moves off its old id first, so that a view moving
    // to an id that another moving view still holds does not find it taken.
    //

    for (int i = 0; i < moved_count; ++i) {
        struct view *view = moved_view[i];
        if (table_find(&sm->view, &view->sid) == view) table_remove(&sm->view, &view->sid);
    }

    for (int i = 0; i < moved_count; ++i) {
        struct view *view = moved_view[i];
        uint64_t sid = moved_sid[i];

        struct view *existing = table_find(&sm->view, &sid);
        if (existing) {
            table_remove(&sm->view, &sid);
            space_manager_discard_view(existing);
        }

        if (moved_label[i]) moved_label[i]->sid = sid;
        view->sid = sid;
        table_add(&sm->view, &sid, view);
    }

    sm->current_space_id = space_manager_active_space();
    sm->last_space_id = sm->current_space_id;
}

bool space_manager_is_natural_scrolling_active(struct space_manager *sm)
{
    if (sm->gesture_natural_scrolling == SPACE_GESTURE_NATURAL_SCROLL_ON) {
        return true;
    } else if (sm->gesture_natural_scrolling == SPACE_GESTURE_NATURAL_SCROLL_OFF) {
        return false;
    }

    Boolean exists = false;
    Boolean natural = CFPreferencesGetAppBooleanValue(
        CFSTR("com.apple.swipescrolldirection"),
        kCFPreferencesAnyApplication,
        &exists
    );
    return exists ? (bool)natural : true;
}

void space_manager_begin(struct space_manager *sm)
{
    sm->layout = VIEW_FLOAT;
    sm->split_ratio = 0.5f;
    sm->auto_balance = SPLIT_NONE;
    sm->split_algorithm = SPLIT_ALGO_LONGEST_SIDE;
    sm->master_side = MASTER_SIDE_LEFT;
    sm->window_placement = CHILD_SECOND;
    sm->window_insertion_point = INSERT_FOCUSED;
    sm->window_zoom_persist = true;
    sm->window_size_constraints = false;
    sm->window_size_learning = false;
    sm->window_size_steps = false;
    sm->window_size_overflow = WINDOW_SIZE_OVERFLOW_OVERLAP;
    sm->labels = NULL;
    sm->skip_window_focus_animation = false;
    sm->focus_restore = false;
    sm->pending_focus_restore_sid = 0;
    sm->pending_focus_restore_wid = 0;
    sm->space_animation_duration = 0.0f;
    sm->space_animation = SPACE_ANIMATION_SLIDE;
    sm->gesture_natural_scrolling = SPACE_GESTURE_NATURAL_SCROLL_AUTO;
    table_init(&sm->view, 23, hash_view, compare_view);

    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return;

    for (int i = 0; i < display_count; ++i) {
        int space_count;
        uint64_t *space_list = display_space_list(display_list[i], &space_count);
        if (!space_list) continue;

        for (int j = 0; j < space_count; ++j) {
            struct view *view = view_create(space_list[j]);
            table_add(&sm->view, &space_list[j], view);
        }
    }

    sm->current_space_id = space_manager_active_space();
    sm->last_space_id = sm->current_space_id;
    sm->did_begin = true;
}
