extern struct display_manager g_display_manager;
extern struct window_manager g_window_manager;
extern int g_connection;

bool display_manager_query_displays(FILE *rsp, uint64_t flags)
{
    TIME_FUNCTION;

    int count;
    uint32_t *display_list = display_manager_query_display_list(&count);
    if (!display_list) return false;

    fprintf(rsp, "[");
    for (int i = 0; i < count; ++i) {
        if (i) fprintf(rsp, ",");
        display_serialize(rsp, display_list[i], flags);
    }
    fprintf(rsp, "]\n");

    return true;
}

struct display_label *display_manager_get_label_for_display(struct display_manager *dm, uint32_t did)
{
    for (int i = 0; i < buf_len(dm->labels); ++i) {
        struct display_label *display_label = &dm->labels[i];
        if (display_label->did == did) {
            return display_label;
        }
    }

    return NULL;
}

struct display_label *display_manager_get_display_for_label(struct display_manager *dm, char *label)
{
    for (int i = 0; i < buf_len(dm->labels); ++i) {
        struct display_label *display_label = &dm->labels[i];
        if (string_equals(label, display_label->label)) {
            return display_label;
        }
    }

    return NULL;
}

bool display_manager_remove_label_for_display(struct display_manager *dm, uint32_t did)
{
    for (int i = 0; i < buf_len(dm->labels); ++i) {
        struct display_label *display_label = &dm->labels[i];
        if (display_label->did == did) {
            free(display_label->label);
            buf_del(dm->labels, i);
            return true;
        }
    }

    return false;
}

void display_manager_set_label_for_display(struct display_manager *dm, uint32_t did, char *label)
{
    display_manager_remove_label_for_display(dm, did);

    for (int i = 0; i < buf_len(dm->labels); ++i) {
        struct display_label *display_label = &dm->labels[i];
        if (string_equals(display_label->label, label)) {
            free(display_label->label);
            buf_del(dm->labels, i);
            break;
        }
    }

    buf_push(dm->labels, ((struct display_label) {
        .did   = did,
        .label = label
    }));
}

CFStringRef display_manager_main_display_uuid(void)
{
    uint32_t did = display_manager_main_display_id();
    return display_uuid(did);
}

uint32_t display_manager_main_display_id(void)
{
    return CGMainDisplayID();
}

CFStringRef display_manager_active_display_uuid(void)
{
    return SLSCopyActiveMenuBarDisplayIdentifier(g_connection);
}

uint32_t display_manager_active_display_id(void)
{
    CFStringRef uuid = display_manager_active_display_uuid();
    uint32_t result = 0;

    if (uuid) {
        result = display_id(uuid);
        CFRelease(uuid);
    }

    //
    // NOTE: while displays re-probe at wake there can be no menu-bar display.
    // Keep the last known display instead of crashing.
    //

    if (!result) result = g_display_manager.current_display_id;
    if (!result) result = display_manager_main_display_id();

    return result;
}

CFStringRef display_manager_dock_display_uuid(void)
{
    CGRect dock = display_manager_dock_rect();
    return SLSCopyBestManagedDisplayForRect(g_connection, dock);
}

uint32_t display_manager_dock_display_id(void)
{
    CFStringRef uuid = display_manager_dock_display_uuid();
    if (!uuid) return 0;

    uint32_t result = display_id(uuid);
    CFRelease(uuid);

    return result;
}

CFStringRef display_manager_point_display_uuid(CGPoint point)
{
    return SLSCopyBestManagedDisplayForPoint(g_connection, point);
}

uint32_t display_manager_point_display_id(CGPoint point)
{
    CFStringRef uuid = display_manager_point_display_uuid(point);
    if (!uuid) return 0;

    uint32_t result = display_id(uuid);
    CFRelease(uuid);

    return result;
}

static CFComparisonResult display_manager_coordinate_comparator(CFTypeRef a, CFTypeRef b, void *context)
{
    enum display_arrangement_order axis = (enum display_arrangement_order)(uintptr_t) context;

    uint32_t a_did = display_id(a);
    uint32_t b_did = display_id(b);

    CGPoint a_center = display_center(a_did);
    CGPoint b_center = display_center(b_did);

    float a_coord = axis == DISPLAY_ARRANGEMENT_ORDER_Y ? a_center.y : a_center.x;
    float b_coord = axis == DISPLAY_ARRANGEMENT_ORDER_Y ? b_center.y : b_center.x;

    if (a_coord < b_coord) return kCFCompareLessThan;
    if (a_coord > b_coord) return kCFCompareGreaterThan;

    a_coord = axis == DISPLAY_ARRANGEMENT_ORDER_Y ? a_center.x : a_center.y;
    b_coord = axis == DISPLAY_ARRANGEMENT_ORDER_Y ? b_center.x : b_center.y;

    if (a_coord < b_coord) return kCFCompareLessThan;
    if (a_coord > b_coord) return kCFCompareGreaterThan;

    return kCFCompareEqualTo;
}

int display_manager_display_id_arrangement(uint32_t did)
{
    int result = 0;

    CFStringRef uuid = display_uuid(did);
    if (!uuid) goto out;

    CFArrayRef displays = SLSCopyManagedDisplays(g_connection);
    if (!displays) goto err;

    int count = CFArrayGetCount(displays);
    if (!count) goto empty;

    if (g_display_manager.order != DISPLAY_ARRANGEMENT_ORDER_DEFAULT) {
        CFMutableArrayRef mut_displays = CFArrayCreateMutableCopy(NULL, count, displays);
        CFArraySortValues(mut_displays, CFRangeMake(0, count), &display_manager_coordinate_comparator, (void *)(uintptr_t) g_display_manager.order);
        CFRelease(displays); displays = mut_displays;
    }

    for (int i = 0; i < count; ++i) {
        if (CFEqual(CFArrayGetValueAtIndex(displays, i), uuid)) {
            result = i + 1;
            break;
        }
    }

empty:
    CFRelease(displays);
err:
    CFRelease(uuid);
out:
    return result;
}

CFStringRef display_manager_arrangement_display_uuid(int arrangement)
{
    CFStringRef result = NULL;
    CFArrayRef displays = SLSCopyManagedDisplays(g_connection);
    if (!displays) return NULL;

    int count = CFArrayGetCount(displays);
    int index = arrangement - 1;

    if (in_range_ie(index, 0, count)) {
        if (g_display_manager.order != DISPLAY_ARRANGEMENT_ORDER_DEFAULT) {
            CFMutableArrayRef mut_displays = CFArrayCreateMutableCopy(NULL, count, displays);
            CFArraySortValues(mut_displays, CFRangeMake(0, count), &display_manager_coordinate_comparator, (void *)(uintptr_t) g_display_manager.order);
            CFRelease(displays); displays = mut_displays;
        }

        result = CFRetain(CFArrayGetValueAtIndex(displays, index));
    }

    CFRelease(displays);
    return result;
}

uint32_t display_manager_arrangement_display_id(int arrangement)
{
    CFStringRef uuid = display_manager_arrangement_display_uuid(arrangement);
    if (!uuid) return 0;

    uint32_t result = display_id(uuid);
    CFRelease(uuid);

    return result;
}

uint32_t display_manager_cursor_display_id(void)
{
    CGPoint cursor;
    SLSGetCurrentCursorLocation(g_connection, &cursor);
    return display_manager_point_display_id(cursor);
}

uint32_t display_manager_prev_display_id(uint32_t did)
{
    int arrangement = display_manager_display_id_arrangement(did);
    if (arrangement <= 1) return 0;

    return display_manager_arrangement_display_id(arrangement - 1);
}

uint32_t display_manager_next_display_id(uint32_t did)
{
    int arrangement = display_manager_display_id_arrangement(did);
    if (arrangement >= display_manager_active_display_count()) return 0;

    return display_manager_arrangement_display_id(arrangement + 1);
}

uint32_t display_manager_first_display_id(void)
{
    return display_manager_arrangement_display_id(1);
}

uint32_t display_manager_last_display_id(void)
{
    int arrangement = display_manager_active_display_count();
    return display_manager_arrangement_display_id(arrangement);
}

uint32_t display_manager_find_closest_display_in_direction(uint32_t source_did, int direction)
{
    int display_count;
    uint32_t *display_list = display_manager_active_display_list(&display_count);
    if (!display_list) return 0;

    uint32_t best_did = 0;
    int best_distance = INT_MAX;

    struct area source_area = area_from_cgrect(CGDisplayBounds(source_did));
    CGPoint source_area_max = area_max_point(source_area);

    for (int i = 0; i < display_count; ++i) {
        uint32_t did = display_list[i];
        if (did == source_did) continue;

        struct area target_area = area_from_cgrect(CGDisplayBounds(did));
        CGPoint target_area_max = area_max_point(target_area);

        if (area_is_in_direction(&source_area, source_area_max, &target_area, target_area_max, direction)) {
            int distance = area_distance_in_direction(&source_area, source_area_max, &target_area, target_area_max, direction);
            if (distance < best_distance) {
                best_did = did;
                best_distance = distance;
            }
        }
    }

    return best_did;
}

bool display_manager_menu_bar_hidden(void)
{
    int status = 0;
    SLSGetMenuBarAutohideEnabled(g_connection, &status);
    return status;
}

CGRect display_manager_menu_bar_rect(uint32_t did)
{
    CGRect bounds = {0};

#ifdef __x86_64__
    SLSGetRevealedMenuBarBounds(&bounds, g_connection, display_space_id(did));
#elif __arm64__

    //
    // NOTE(asmvik): SLSGetRevealedMenuBarBounds is broken on Apple Silicon,
    // but we expected it to return the full display bounds along with the menubar
    // height. Combine this information ourselves using two separate functions..
    //

    uint32_t height = 0;
    SLSGetDisplayMenubarHeight(did, &height);

    bounds = CGDisplayBounds(did);
    bounds.size.height = height;
#endif

    //
    // NOTE(asmvik): Height needs to be offset by 1 because that is the actual
    // position on the screen that windows can be positioned at..
    //

    bounds.size.height += 1;
    return bounds;
}

bool display_manager_dock_hidden(void)
{
    return CoreDockGetAutoHideEnabled();
}

int display_manager_dock_orientation(void)
{
    int pinning = 0;
    int orientation = 0;
    CoreDockGetOrientationAndPinning(&orientation, &pinning);
    return orientation;
}

CGRect display_manager_dock_rect(void)
{
    int reason = 0;
    CGRect bounds = {0};
    SLSGetDockRectWithReason(g_connection, &bounds, &reason);
    return bounds;
}

bool display_manager_active_display_is_animating(void)
{
    if (workspace_is_macos_bigsur()   ||
        workspace_is_macos_monterey() ||
        workspace_is_macos_ventura())
    {
        CFStringRef uuid = display_manager_active_display_uuid();
        if (!uuid) return false;

        bool result = SLSManagedDisplayIsAnimating(g_connection, uuid);
        CFRelease(uuid);

        return result;
    }

    return false; // This does not return a correct result on modern macOS versions.
}

bool display_manager_display_is_animating(uint32_t did)
{
    if (workspace_is_macos_bigsur()   ||
        workspace_is_macos_monterey() ||
        workspace_is_macos_ventura())
    {
        CFStringRef uuid = display_uuid(did);
        if (!uuid) return false;

        bool result = SLSManagedDisplayIsAnimating(g_connection, uuid);
        CFRelease(uuid);

        return result;
    }

    return false; // This does not return a correct result on modern macOS versions.
}

int display_manager_active_display_count(void)
{
    uint32_t count = 0;
    CGGetActiveDisplayList(0, NULL, &count);
    if (!count) {
        CGGetOnlineDisplayList(0, NULL, &count);
    }
    return (int)count;
}

uint32_t *display_manager_active_display_list(int *count)
{
    int display_count = display_manager_active_display_count();
    uint32_t *result = ts_alloc_list(uint32_t, display_count);
    CGGetActiveDisplayList(display_count, result, (uint32_t*)count);
    if (!*count) {
        CGGetOnlineDisplayList(display_count, result, (uint32_t*)count);
    }
    return result;
}

// Queries still describe managed desktops while every physical display sleeps.
// Keep active-display semantics unchanged for movement/focus/event consumers.
static uint32_t display_manager_filter_managed_displays(uint32_t *list, uint32_t count)
{
    uint32_t result_count = 0;
    for (uint32_t i = 0; i < count; ++i) {
        // Exclude mirrors/non-desktop displays that have no managed arrangement.
        if (display_manager_display_id_arrangement(list[i]) > 0) {
            list[result_count++] = list[i];
        }
    }
    return result_count;
}

uint32_t *display_manager_query_display_list(int *count)
{
    *count = 0;

    uint32_t capacity = 0;
    if (CGGetActiveDisplayList(0, NULL, &capacity) == kCGErrorSuccess && capacity > 0) {
        uint32_t *result = ts_alloc_list(uint32_t, capacity);
        uint32_t active_count = 0;
        if (CGGetActiveDisplayList(capacity, result, &active_count) != kCGErrorSuccess) return NULL;
        if (active_count > capacity) return NULL; // topology changed between calls
        if (active_count > 0) {
            *count = display_manager_filter_managed_displays(result, active_count);
            return result;
        }
    }

    capacity = 0;
    if (CGGetOnlineDisplayList(0, NULL, &capacity) != kCGErrorSuccess) return NULL;

    uint32_t *result = ts_alloc_list(uint32_t, capacity + 1);
    uint32_t online_count = 0;
    if (CGGetOnlineDisplayList(capacity, result, &online_count) != kCGErrorSuccess) return NULL;
    if (online_count > capacity) return NULL; // topology changed between calls

    *count = display_manager_filter_managed_displays(result, online_count);
    return result;
}

static AXUIElementRef display_manager_find_element_at_point(CGPoint point)
{
    AXUIElementRef element_ref = NULL;
    AXUIElementCopyElementAtPosition(g_window_manager.system_element, point.x, point.y, &element_ref);
    if (!element_ref) return NULL;

    CFTypeRef role = NULL;
    AXUIElementCopyAttributeValue(element_ref, kAXRoleAttribute, &role);
    if (!role) {
        CFRelease(element_ref);
        return NULL;
    }

    if (CFEqual(role, kAXWindowRole)) {
        CFRelease(role);
        return element_ref;
    }

    CFTypeRef window_ref = NULL;
    AXUIElementCopyAttributeValue(element_ref, kAXWindowAttribute, &window_ref);
    CFRelease(element_ref);
    CFRelease(role);
    return window_ref;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
uint32_t display_manager_focus_display_with_window_at_point(CGPoint point)
{
    int element_connection;
    ProcessSerialNumber element_psn;

    AXUIElementRef element_ref = display_manager_find_element_at_point(point);
    if (!element_ref) goto out;

    uint32_t element_id = ax_window_id(element_ref);
    if (!element_id) goto err_ref;

    //
    // NOTE: only follow the cursor into windows yabai tracks. Hovering empty desktop on another
    // display would otherwise focus whatever sits there, such as Notification Center's widgets.
    //

    if (!window_manager_find_window(&g_window_manager, element_id)) goto err_ref;

    SLSGetWindowOwner(g_connection, element_id, &element_connection);
    SLSGetConnectionPSN(element_connection, &element_psn);
    window_manager_focus_window_with_raise(&element_psn, element_id, element_ref);
    CFRelease(element_ref);
    return element_id;

err_ref:
    CFRelease(element_ref);
out:
    return 0;
}
#pragma clang diagnostic pop

void display_manager_set_active_display_id(uint32_t did)
{
    if (did == g_display_manager.current_display_id) return;

    CFStringRef uuid = display_uuid(did);
    if (!uuid) return;

    SLSSetActiveMenuBarDisplayIdentifier(g_connection, uuid, uuid);
    CFRelease(uuid);

    //
    // NOTE: leave current_display_id to DISPLAY_CHANGED. Setting it here makes that
    // handler see the display as already active and skip the signal and space update.
    //
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
void display_manager_focus_display(uint32_t did, uint64_t sid)
{
    struct window *window = window_manager_find_focusable_window_on_space(&g_window_manager, sid);
    if (window) {
        window_manager_focus_window_with_raise(&window->application->psn, window->id, window->ref);
        window_manager_center_mouse(&g_window_manager, window);
        display_manager_set_active_display_id(did);
    } else {
        CGPoint point = display_center(did);
        CGWarpMouseCursorPosition(point);
        display_manager_set_active_display_id(did);

        if (space_manager_active_space() != display_space_id(did)) {
            CGPostMouseEvent(point, false, 1, true);
            CGPostMouseEvent(point, false, 1, false);
        }
    }
}
#pragma clang diagnostic pop

enum space_op_error display_manager_focus_space(uint32_t did, uint64_t sid)
{
    bool is_in_mc = mission_control_is_active();
    if (is_in_mc) return SPACE_OP_ERROR_IN_MISSION_CONTROL;

    bool is_animating = display_manager_display_is_animating(did);
    if (is_animating) return SPACE_OP_ERROR_DISPLAY_IS_ANIMATING;

    uint32_t space_did = space_display_id(sid);
    if (space_did != did) return SPACE_OP_ERROR_SAME_DISPLAY;

    mission_control_note_user_space_focus();

    bool disable_sa = getenv("YABAI_DISABLE_SA") != NULL || getenv("YABAI_SIMULATE_SIP_ON") != NULL;
    if (!disable_sa && scripting_addition_focus_space(sid, g_space_manager.space_animation_duration, g_space_manager.space_animation)) {
        return SPACE_OP_ERROR_SUCCESS;
    }

    return space_manager_focus_space_using_gesture(did, sid) ? SPACE_OP_ERROR_SUCCESS : SPACE_OP_ERROR_SCRIPTING_ADDITION;
}

bool display_manager_begin(struct display_manager *dm)
{
    dm->current_display_id = display_manager_active_display_id();
    dm->last_display_id = dm->current_display_id;
    dm->order = DISPLAY_ARRANGEMENT_ORDER_DEFAULT;
    dm->mode = EXTERNAL_BAR_OFF;
    dm->top_padding = 0;
    dm->bottom_padding = 0;
    dm->notch = true;
    return CGDisplayRegisterReconfigurationCallback(display_handler, NULL) == kCGErrorSuccess;
}
