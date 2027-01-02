#include <ApplicationServices/ApplicationServices.h>
#include <Cocoa/Cocoa.h>
#include "../../src/space_manager.h"

//
// NOTE: tests that change a view work on a space id of their own instead of
// the real active space, so they neither depend on nor leave behind a layout,
// gap or tiled window that another test would see.
//
#define ANGRY_PRIVATE_SID(n) (0x7E570000ULL + (n))

static struct view *angry_private_bsp_view(uint64_t sid)
{
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    return view;
}

ANGRY_TEST(comparesViewsUsingKeyEquality) {
    uint64_t a = 100, b = 100, c = 200;
    bool eq = compare_view(&a, &b);
    bool neq = !compare_view(&a, &c);
    ANGRY_ASSERT_ALL("compare_view failed equality evaluation",
                     eq,
                     neq);
}

ANGRY_TEST(queriesSpaceToJsonStream) {
    uint64_t sid = space_manager_active_space();
    char buf[2048] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = space_manager_query_space(f, sid, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("space_manager_query_space failed to serialize JSON",
                     ok,
                     strstr(buf, "\"id\":"));
}

ANGRY_TEST(writesEmptySpacesArrayForDisplayAsValidJson) {
    g_mock_managed_display_spaces_mode = 4;
    char buf[64] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = space_manager_query_spaces_for_display(f, display_manager_main_display_id(), 0);
    fclose(f);
    g_mock_managed_display_spaces_mode = 0;
    ANGRY_ASSERT_ALL("empty display space query must emit a closed JSON array",
                     ok,
                     strcmp(buf, "[]\n") == 0);
}

ANGRY_TEST(writesEmptySpacesArrayWithoutDisplaysAsValidJson) {
    g_mock_no_displays = true;
    char buf[64] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = space_manager_query_spaces_for_displays(f, 0);
    fclose(f);
    g_mock_no_displays = false;
    ANGRY_ASSERT_ALL("empty displays space query must emit a closed JSON array",
                     ok,
                     strcmp(buf, "[]\n") == 0);
}

ANGRY_TEST(queriesSpacesForWindowToJsonStream) {
    struct window win = { .id = angry_test_window() };
    char buf[2048] = {0}, expected[64];
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    space_manager_query_spaces_for_window(f, &win, 0);
    fclose(f);
    snprintf(expected, sizeof(expected), "\"id\":%lld,", display_space_id(CGMainDisplayID()));
    ANGRY_ASSERT_ALL("expected the spaces of the test window to list its space",
                     buf[0] == '[',
                     strstr(buf, expected));
}

ANGRY_TEST(queriesSpacesForDisplayToJsonStream) {
    uint32_t did = display_manager_main_display_id();
    char buf[2048] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = space_manager_query_spaces_for_display(f, did, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("space_manager_query_spaces_for_display failed serialization",
                     ok,
                     strstr(buf, "\"id\":"));
}

ANGRY_TEST(queriesSpacesForDisplaysToJsonStream) {
    char buf[4096] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = space_manager_query_spaces_for_displays(f, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("space_manager_query_spaces_for_displays failed serialization",
                     ok,
                     strstr(buf, "\"id\":"));
}

static bool angry_is_json_array(const char *text)
{
    NSData *data = [NSData dataWithBytes:text length:strlen(text)];
    id object = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    return object != nil && [object isKindOfClass:[NSArray class]];
}

ANGRY_TEST(emitsValidJsonForEmptyAndPartialDisplaySpaceLists)
{
    uint32_t did = display_manager_main_display_id();
    CFStringRef uuid = display_uuid(did);
    int real_count = 0;
    uint64_t *real_list = display_space_list(did, &real_count);
    uint64_t active_sid = real_list && real_count ? real_list[0] : space_manager_active_space();

    CFArrayRef displays = angry_make_display_spaces(uuid, NULL);
    g_mock_managed_display_spaces = displays;

    char missing_spaces[1024] = {0};
    FILE *f = fmemopen(missing_spaces, sizeof(missing_spaces), "w");
    bool ok_missing_spaces = space_manager_query_spaces_for_display(f, did, SPACE_PROPERTY_ID);
    fclose(f);

    char missing_spaces_all[2048] = {0};
    f = fmemopen(missing_spaces_all, sizeof(missing_spaces_all), "w");
    bool ok_missing_spaces_all = space_manager_query_spaces_for_displays(f, SPACE_PROPERTY_ID);
    fclose(f);

    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);

    uint64_t missing_ids[] = { 0, 0 };
    CFArrayRef spaces = angry_make_display_space_ids(missing_ids, 2);
    displays = angry_make_display_spaces(uuid, spaces);
    CFRelease(spaces);
    g_mock_managed_display_spaces = displays;

    char missing_ids_for_display[1024] = {0};
    f = fmemopen(missing_ids_for_display, sizeof(missing_ids_for_display), "w");
    bool ok_missing_ids = space_manager_query_spaces_for_display(f, did, SPACE_PROPERTY_ID);
    fclose(f);

    char missing_ids_for_displays[2048] = {0};
    f = fmemopen(missing_ids_for_displays, sizeof(missing_ids_for_displays), "w");
    bool ok_missing_ids_all = space_manager_query_spaces_for_displays(f, SPACE_PROPERTY_ID);
    fclose(f);

    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);

    uint64_t partial_ids[] = { 0, active_sid, 0 };
    spaces = angry_make_display_space_ids(partial_ids, 3);
    displays = angry_make_display_spaces(uuid, spaces);
    CFRelease(spaces);
    g_mock_managed_display_spaces = displays;

    char partial_for_displays[2048] = {0};
    f = fmemopen(partial_for_displays, sizeof(partial_for_displays), "w");
    bool ok_partial_all = space_manager_query_spaces_for_displays(f, SPACE_PROPERTY_ID);
    fclose(f);

    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);
    CFRelease(uuid);

    ANGRY_ASSERT_ALL("expected display space queries to emit valid JSON for missing spaces, missing ids and partial lists",
                     ok_missing_spaces && angry_is_json_array(missing_spaces),
                     ok_missing_spaces_all && angry_is_json_array(missing_spaces_all),
                     ok_missing_ids && angry_is_json_array(missing_ids_for_display),
                     ok_missing_ids_all && angry_is_json_array(missing_ids_for_displays),
                     ok_partial_all && angry_is_json_array(partial_for_displays),
                     active_sid != 0 && strstr(partial_for_displays, "\"id\":") != NULL);
}

ANGRY_TEST(selectsSameDisplayNeighborSpaceForVisibleSpaceReplacement)
{
    uint32_t did = display_manager_main_display_id();
    CFStringRef uuid = display_uuid(did);
    uint64_t ids[] = { 0x7E571101ULL, 0x7E571102ULL, 0x7E571103ULL };
    CFArrayRef spaces = angry_make_display_space_ids(ids, 3);
    CFArrayRef displays = angry_make_display_spaces(uuid, spaces);
    CFRelease(spaces);
    g_mock_managed_display_spaces = displays;

    uint64_t prev = space_manager_display_neighbor_space(ids[1], did);
    uint64_t next = space_manager_display_neighbor_space(ids[0], did);
    uint64_t last = space_manager_display_neighbor_space(ids[2], did);
    uint64_t missing = space_manager_display_neighbor_space(0x7E571109ULL, did);

    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);
    CFRelease(uuid);

    ANGRY_ASSERT_ALL("expected a visible space replacement to use a same-display neighbour",
                     prev == ids[0],
                     next == ids[1],
                     last == ids[1],
                     missing == 0);
}

ANGRY_TEST(returnsSameViewOnRepeatedLookupOfSpace) {
    uint64_t sid = ANGRY_PRIVATE_SID(12);
    struct view *first = space_manager_find_view(&g_space_manager, sid);
    ANGRY_ASSERT(space_manager_find_view(&g_space_manager, sid) == first, "expected a space to keep the view created for it");
}

ANGRY_TEST(marksViewInvalidForSpace) {
    uint64_t sid = ANGRY_PRIVATE_SID(1);
    struct view *view = angry_private_bsp_view(sid);
    view_set_flag(view, VIEW_IS_VALID);
    space_manager_mark_view_invalid(&g_space_manager, sid);
    bool valid = view_check_flag(view, VIEW_IS_VALID);
    ANGRY_ASSERT(!valid, "space_manager_mark_view_invalid failed to clear valid flag");
}

ANGRY_TEST(updatesOnlyViewsOfRequestedLayout)
{
    uint64_t scroll_sid = ANGRY_PRIVATE_SID(21);
    uint64_t accordion_sid = ANGRY_PRIVATE_SID(22);
    struct view *scroll = angry_private_bsp_view(scroll_sid);
    struct view *accordion = angry_private_bsp_view(accordion_sid);
    scroll->layout = VIEW_SCROLL;
    accordion->layout = VIEW_ACCORDION;

    view_clear_flag(scroll, VIEW_IS_VALID);
    view_clear_flag(scroll, VIEW_IS_DIRTY);
    view_clear_flag(accordion, VIEW_IS_VALID);
    view_clear_flag(accordion, VIEW_IS_DIRTY);

    space_manager_update_views_for_layout(&g_space_manager, VIEW_SCROLL);

    bool scroll_updated = view_check_flag(scroll, VIEW_IS_VALID) && view_check_flag(scroll, VIEW_IS_DIRTY);
    bool accordion_untouched = !view_check_flag(accordion, VIEW_IS_VALID) && !view_check_flag(accordion, VIEW_IS_DIRTY);

    scroll->layout = VIEW_BSP;
    accordion->layout = VIEW_BSP;

    ANGRY_ASSERT_ALL("layout update helper must only relayout views matching the requested layout",
                     scroll_updated,
                     accordion_untouched);
}

ANGRY_TEST(untilesWindowFromSpaceView) {
    uint64_t sid = ANGRY_PRIVATE_SID(2);
    struct view *view = angry_private_bsp_view(sid);
    struct window win = { .id = 99999, .ref = (AXUIElementRef)CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    space_manager_tile_window_on_space(&g_space_manager, &win, sid);
    space_manager_untile_window(view, &win);
    CFRelease(win.ref);
    ANGRY_ASSERT(view_find_window_node(view, win.id) == NULL, "expected the untiled window to leave the view");
}

ANGRY_TEST(managesSpaceLabelsSettingAndQueryingAndRemoving) {
    uint64_t sid = space_manager_active_space();
    space_manager_set_label_for_space(&g_space_manager, sid, strdup("lbl_space_angry"));
    struct space_label *by_lbl = space_manager_get_space_for_label(&g_space_manager, "lbl_space_angry");
    struct space_label *by_sid = space_manager_get_label_for_space(&g_space_manager, sid);
    bool removed = space_manager_remove_label_for_space(&g_space_manager, sid);
    bool missing = !space_manager_get_space_for_label(&g_space_manager, "lbl_space_angry");
    ANGRY_ASSERT_ALL("space label management failed",
                     by_lbl,
                     by_sid,
                     removed,
                     missing);
}

ANGRY_TEST(configuresSpaceLayoutAndValidates) {
    uint64_t sid = ANGRY_PRIVATE_SID(3);
    angry_private_bsp_view(sid);
    space_manager_set_layout_for_space(&g_space_manager, sid, VIEW_FLOAT);
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    bool is_float = view->layout == VIEW_FLOAT;
    space_manager_set_layout_for_space(&g_space_manager, sid, VIEW_BSP);
    ANGRY_ASSERT_ALL("space_manager_set_layout_for_space failed",
                     is_float,
                     view->layout == VIEW_BSP);
}

ANGRY_TEST(configuresGapForSpaceWithAbsAndRelTypes) {
    uint64_t sid = ANGRY_PRIVATE_SID(4);
    angry_private_bsp_view(sid);
    bool ok_abs = space_manager_set_gap_for_space(&g_space_manager, sid, TYPE_ABS, 12);
    bool ok_rel = space_manager_set_gap_for_space(&g_space_manager, sid, TYPE_REL, 4);
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    ANGRY_ASSERT_ALL("space_manager_set_gap_for_space failed",
                     ok_abs,
                     ok_rel,
                     view->window_gap == 16);
}

ANGRY_TEST(togglesGapForSpaceUpdatingState) {
    uint64_t sid = ANGRY_PRIVATE_SID(5);
    angry_private_bsp_view(sid);
    bool toggled_on = space_manager_toggle_gap_for_space(&g_space_manager, sid);
    bool toggled_off = space_manager_toggle_gap_for_space(&g_space_manager, sid);
    ANGRY_ASSERT_ALL("space_manager_toggle_gap_for_space failed",
                     toggled_on,
                     toggled_off);
}

ANGRY_TEST(asksDockToOpenMissionControl) {
    space_manager_toggle_mission_control(space_manager_active_space());
    ANGRY_ASSERT(strcmp(g_mock_dock_notification, "com.apple.expose.awake") == 0, "expected the Dock to be asked to open Mission Control");
}

ANGRY_TEST(asksDockToShowDesktop) {
    space_manager_toggle_show_desktop(space_manager_active_space());
    ANGRY_ASSERT(strcmp(g_mock_dock_notification, "com.apple.showdesktop.awake") == 0, "expected the Dock to be asked to show the desktop");
}

ANGRY_TEST(configuresLayoutForAllSpaces) {
    space_manager_set_layout_for_all_spaces(&g_space_manager, VIEW_BSP);
    ANGRY_ASSERT(g_space_manager.layout == VIEW_BSP, "space_manager_set_layout_for_all_spaces failed");
}

ANGRY_TEST(configuresWindowGapForAllSpaces) {
    space_manager_set_window_gap_for_all_spaces(&g_space_manager, 10);
    ANGRY_ASSERT(g_space_manager.window_gap == 10, "space_manager_set_window_gap_for_all_spaces failed");
}

ANGRY_TEST(configuresAllPaddingDimensionsForAllSpaces) {
    space_manager_set_top_padding_for_all_spaces(&g_space_manager, 15);
    space_manager_set_bottom_padding_for_all_spaces(&g_space_manager, 20);
    space_manager_set_left_padding_for_all_spaces(&g_space_manager, 25);
    space_manager_set_right_padding_for_all_spaces(&g_space_manager, 30);
    bool ok = ANGRY_ALL(g_space_manager.top_padding == 15, g_space_manager.bottom_padding == 20, g_space_manager.left_padding == 25, g_space_manager.right_padding == 30);
    ANGRY_ASSERT(ok, "space_manager padding setters for all spaces failed");
}

ANGRY_TEST(configuresSplitTypeAndAutoBalanceForAllSpaces) {
    space_manager_set_split_algorithm_for_all_spaces(&g_space_manager, SPLIT_ALGO_HORIZONTAL);
    space_manager_set_auto_balance_for_all_spaces(&g_space_manager, 1);
    bool ok = ANGRY_ALL(g_space_manager.split_algorithm == SPLIT_ALGO_HORIZONTAL, g_space_manager.auto_balance == 1);
    ANGRY_ASSERT(ok, "space_manager_set_split_algorithm or auto_balance failed");
}

ANGRY_TEST(recomputesGlobalSplitAlgorithmBalancingAndKeepingOverrides)
{
    float saved_ratio = g_space_manager.split_ratio;
    enum split_algorithm saved_algorithm = g_space_manager.split_algorithm;
    uint32_t saved_auto_balance = g_space_manager.auto_balance;
    g_space_manager.split_ratio = 0.5f;

    uint64_t sid = ANGRY_PRIVATE_SID(30);
    uint64_t override_sid = ANGRY_PRIVATE_SID(31);
    struct view *view = angry_private_bsp_view(sid);
    view->root->area = (struct area) { 0, 0, 1000, 600 };
    view->auto_balance = SPLIT_Y;
    struct window first = { .id = 7601 }, second = { .id = 7602 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view->root->ratio = 0.8f;
    view_update(view);

    struct view *override = angry_private_bsp_view(override_sid);
    override->split_algorithm = SPLIT_ALGO_VERTICAL;
    view_set_flag(override, VIEW_SPLIT_ALGO);
    override->root->area = (struct area) { 0, 0, 1000, 600 };
    struct window third = { .id = 7603 }, fourth = { .id = 7604 };
    view_add_window_node(override, &third);
    view_add_window_node(override, &fourth);
    override->root->ratio = 0.7f;
    view_update(override);

    space_manager_set_split_algorithm_for_all_spaces(&g_space_manager, SPLIT_ALGO_GOLDEN);
    bool balanced = view->split_algorithm == SPLIT_ALGO_GOLDEN && view->root->split == SPLIT_Y &&
                    fabsf(view->root->ratio - 0.5f) < 0.001f;
    bool override_kept = override->split_algorithm == SPLIT_ALGO_VERTICAL &&
                         fabsf(override->root->ratio - 0.7f) < 0.001f;

    table_remove(&g_space_manager.view, &sid);
    table_remove(&g_space_manager.view, &override_sid);
    view_destroy(view); free(view);
    view_destroy(override); free(override);
    space_manager_set_split_algorithm_for_all_spaces(&g_space_manager, saved_algorithm);
    space_manager_set_auto_balance_for_all_spaces(&g_space_manager, saved_auto_balance);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT_ALL("global algorithm change must recompute cached splits, honor auto_balance, and keep per-space algorithm overrides",
                     balanced,
                     override_kept);
}

ANGRY_TEST(balancesMasterLayoutWhenGlobalSideChanges)
{
    float saved_ratio = g_space_manager.split_ratio;
    enum master_side saved_side = g_space_manager.master_side;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    enum window_insertion_point saved_point = g_space_manager.window_insertion_point;
    g_space_manager.split_ratio = 0.5f;
    g_space_manager.master_side = MASTER_SIDE_LEFT;
    g_window_manager.focused_window_id = 0;
    g_space_manager.window_insertion_point = INSERT_FOCUSED;

    uint64_t sid = ANGRY_PRIVATE_SID(32);
    struct view *view = angry_private_bsp_view(sid);
    view->split_algorithm = SPLIT_ALGO_MASTER;
    view_set_flag(view, VIEW_SPLIT_ALGO);
    view->auto_balance = SPLIT_X | SPLIT_Y;
    view->root->area = (struct area) { 0, 0, 1000, 600 };
    struct window windows[6];
    for (int i = 0; i < 6; ++i) {
        windows[i] = (struct window) { .id = 8660 + i };
        if (i < 2) view_add_window_node(view, &windows[i]);
        else view_add_window_node_with_insertion_point(view, &windows[i], windows[1].id);
    }

    space_manager_set_master_side_for_all_spaces(&g_space_manager, MASTER_SIDE_CENTER);
    struct window_node *left_stack = view->root->left;
    struct window_node *right_stack = view->root->right ? view->root->right->right : NULL;
    bool left_balanced = left_stack && !window_node_is_leaf(left_stack) &&
                         fabsf(left_stack->ratio - (1.0f / 3.0f)) < 0.001f &&
                         left_stack->right && !window_node_is_leaf(left_stack->right) &&
                         fabsf(left_stack->right->ratio - 0.5f) < 0.001f;
    bool right_balanced = right_stack && !window_node_is_leaf(right_stack) &&
                          fabsf(right_stack->ratio - 0.5f) < 0.001f;

    table_remove(&g_space_manager.view, &sid);
    view_destroy(view);
    free(view);
    space_manager_set_master_side_for_all_spaces(&g_space_manager, saved_side);
    g_space_manager.split_ratio = saved_ratio;
    g_window_manager.focused_window_id = saved_focus;
    g_space_manager.window_insertion_point = saved_point;

    ANGRY_ASSERT_ALL("changing the global master side must balance rebuilt master stacks when auto_balance is set",
                     left_balanced,
                     right_balanced);
}

ANGRY_TEST(configuresPaddingForSpaceWithAbsAndRelTypes) {
    uint64_t sid = ANGRY_PRIVATE_SID(6);
    angry_private_bsp_view(sid);
    bool ok_abs = space_manager_set_padding_for_space(&g_space_manager, sid, TYPE_ABS, 5, 6, 7, 8);
    bool ok_rel = space_manager_set_padding_for_space(&g_space_manager, sid, TYPE_REL, 2, 2, 2, 2);
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    bool match = view->top_padding == 7 && view->bottom_padding == 8;
    ANGRY_ASSERT_ALL("space_manager_set_padding_for_space failed",
                     ok_abs,
                     ok_rel,
                     match);
}

ANGRY_TEST(togglesPaddingForSpaceUpdatingState) {
    uint64_t sid = ANGRY_PRIVATE_SID(7);
    angry_private_bsp_view(sid);
    bool ok1 = space_manager_toggle_padding_for_space(&g_space_manager, sid);
    bool ok2 = space_manager_toggle_padding_for_space(&g_space_manager, sid);
    ANGRY_ASSERT_ALL("space_manager_toggle_padding_for_space failed",
                     ok1,
                     ok2);
}

ANGRY_TEST(rotatesAndMirrorsSpaceSubtree) {
    uint64_t sid = ANGRY_PRIVATE_SID(8);
    angry_private_bsp_view(sid);
    bool rot = space_manager_rotate_space(&g_space_manager, sid, 90);
    bool mir = space_manager_mirror_space(&g_space_manager, sid, SPLIT_X);
    ANGRY_ASSERT_ALL("space_manager_rotate_space or mirror_space failed",
                     rot,
                     mir);
}

ANGRY_TEST(equalizesAndBalancesSpaceSubtree) {
    uint64_t sid = ANGRY_PRIVATE_SID(9);
    angry_private_bsp_view(sid);
    bool eq = space_manager_equalize_space(&g_space_manager, sid, 0);
    bool bal = space_manager_balance_space(&g_space_manager, sid, 0);
    ANGRY_ASSERT_ALL("space_manager_equalize_space or balance_space failed",
                     eq,
                     bal);
}

ANGRY_TEST(tilesWindowOnSpaceWithInsertionPoint) {
    uint64_t sid = ANGRY_PRIVATE_SID(10);
    angry_private_bsp_view(sid);
    struct window win = { .id = 99998, .ref = (AXUIElementRef)CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    struct view *v1 = space_manager_tile_window_on_space_with_insertion_point(&g_space_manager, &win, sid, 0);
    struct view *v2 = space_manager_tile_window_on_space(&g_space_manager, &win, sid);
    CFRelease(win.ref);
    ANGRY_ASSERT_ALL("space_manager_tile_window_on_space failed",
                     v1,
                     v2);
}

ANGRY_TEST(togglesWindowSplitDirectionInBspSubtree) {
    uint64_t sid = ANGRY_PRIVATE_SID(11);
    struct view *view = angry_private_bsp_view(sid);
    g_mock_active_space = sid;
    struct window a = { .id = 99996, .ref = (AXUIElementRef)CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    struct window b = { .id = 99997, .ref = (AXUIElementRef)CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    space_manager_tile_window_on_space(&g_space_manager, &a, sid);
    space_manager_tile_window_on_space(&g_space_manager, &b, sid);
    enum window_node_split before = view->root->split;
    space_manager_toggle_window_split(&g_space_manager, &b);
    enum window_node_split after = view->root->split;
    space_manager_untile_window(view, &a);
    space_manager_untile_window(view, &b);
    CFRelease(a.ref);
    CFRelease(b.ref);
    ANGRY_ASSERT(before != after, "expected the split of the parent node to change direction");
}

ANGRY_TEST(resolvesMissionControlSpaceByDesktopIndex) {
    uint64_t sid1 = space_manager_mission_control_space(1);
    uint64_t sid0 = space_manager_mission_control_space(9999);
    ANGRY_ASSERT_ALL("space_manager_mission_control_space returned invalid sid",
                     sid1 > 0,
                     sid0 == 0);
}

ANGRY_TEST(resolvesCursorSpaceMatchingCurrentCursor) {
    uint64_t sid = space_manager_cursor_space();
    ANGRY_ASSERT(sid > 0, "space_manager_cursor_space returned invalid sid");
}

ANGRY_TEST(resolvesPreviousAndNextSpaceOtherThanCurrent) {
    uint64_t sid = space_manager_active_space();
    uint64_t prev = space_manager_prev_space(sid);
    uint64_t next = space_manager_next_space(sid);
    ANGRY_ASSERT_ALL("expected the previous and next space to differ from the current one",
                     prev != sid,
                     next != sid);
}

ANGRY_TEST(resolvesFirstAndLastSpaceAcrossDisplays) {
    uint64_t first = space_manager_first_space();
    uint64_t last = space_manager_last_space();
    ANGRY_ASSERT_ALL("space_manager_first_space or last_space returned zero",
                     first > 0,
                     last > 0);
}

ANGRY_TEST(reportsUnknownWindowAsNotOnActiveSpace) {
    struct window win = { .id = 0x7FFFFFF0 };
    ANGRY_ASSERT(!space_manager_is_window_on_active_space(&win), "expected a window that does not exist to be on no space");
}

ANGRY_TEST(swapsSpaceWithSpaceOnSameAndCrossDisplay) {
    uint64_t sid = space_manager_active_space();
    uint32_t did = display_manager_main_display_id();
    enum space_op_error err_same = space_manager_swap_space_with_space(sid, sid);
    enum space_op_error err_swap = space_manager_swap_space_with_space_on_display(did, sid, did, sid);
    ANGRY_ASSERT_ALL("space swap operations failed",
                     err_same == SPACE_OP_ERROR_SAME_SPACE,
                     err_swap == SPACE_OP_ERROR_SUCCESS);
}

ANGRY_TEST(movesSpaceToSpaceDetectingErrors) {
    uint64_t sid = space_manager_active_space();
    enum space_op_error err_same = space_manager_move_space_to_space(sid, sid);
    enum space_op_error err_diff = space_manager_move_space_to_space(sid, 0);
    bool ok_diff = err_diff == SPACE_OP_ERROR_MISSING_DST;
    ANGRY_ASSERT_ALL("move_space_to_space failed error checks",
                     err_same == SPACE_OP_ERROR_SAME_SPACE,
                     ok_diff);
}

ANGRY_TEST(movesSpaceToDisplayDetectingErrors) {
    uint64_t sid = space_manager_active_space();
    uint32_t did = display_manager_main_display_id();
    enum space_op_error err_zero = space_manager_move_space_to_display(&g_space_manager, 0, did);
    enum space_op_error err_same = space_manager_move_space_to_display(&g_space_manager, sid, did);
    ANGRY_ASSERT_ALL("move_space_to_display failed error checks",
                     err_zero == SPACE_OP_ERROR_MISSING_SRC,
                     err_same == SPACE_OP_ERROR_INVALID_DST);
}

ANGRY_TEST(switchesSpaceDetectingSameSpace) {
    uint64_t sid = space_manager_active_space();
    enum space_op_error err = space_manager_switch_space(sid);
    ANGRY_ASSERT(err == SPACE_OP_ERROR_SAME_SPACE, "space_manager_switch_space failed to detect same space");
}

ANGRY_TEST(destroysSpaceDetectingMissingAndInvalidSrc) {
    enum space_op_error err_zero = space_manager_destroy_space(0);
    uint64_t sid = space_manager_active_space();
    enum space_op_error err_last = space_manager_destroy_space(sid);
    bool ok_last = err_last == SPACE_OP_ERROR_INVALID_SRC || err_last == SPACE_OP_ERROR_SCRIPTING_ADDITION || err_last == SPACE_OP_ERROR_INVALID_TYPE;
    ANGRY_ASSERT_ALL("destroy_space failed error checks",
                     err_zero == SPACE_OP_ERROR_MISSING_SRC,
                     ok_last);
}

ANGRY_TEST(addsSpaceDetectingMissingSrc) {
    enum space_op_error err = space_manager_add_space(0);
    ANGRY_ASSERT(err == SPACE_OP_ERROR_MISSING_SRC, "space_manager_add_space failed to detect missing src");
}

ANGRY_TEST(reportsNoRefreshWhenNoApplicationIsPending) {
    struct application **saved = g_window_manager.applications_to_refresh;
    g_window_manager.applications_to_refresh = NULL;
    bool refreshed = space_manager_refresh_application_windows(&g_space_manager);
    g_window_manager.applications_to_refresh = saved;
    ANGRY_ASSERT(!refreshed, "expected no refresh without pending applications");
}

ANGRY_TEST(findsFirstUserSpaceOfMainDisplay) {
    uint64_t first = space_manager_find_first_user_space_for_display(display_manager_main_display_id());
    ANGRY_ASSERT(space_is_user(first), "expected the first space found on the main display to be a user space");
}

ANGRY_TEST(enablesNaturalScrollingWhenExplicitlyOn) {
    struct space_manager sm = { .gesture_natural_scrolling = SPACE_GESTURE_NATURAL_SCROLL_ON };
    ANGRY_ASSERT(space_manager_is_natural_scrolling_active(&sm), "expected natural scrolling to be active when turned on");
}

ANGRY_TEST(disablesNaturalScrollingWhenExplicitlyOff) {
    struct space_manager sm = { .gesture_natural_scrolling = SPACE_GESTURE_NATURAL_SCROLL_OFF };
    ANGRY_ASSERT(!space_manager_is_natural_scrolling_active(&sm), "expected natural scrolling to be inactive when turned off");
}

ANGRY_TEST(prefersViewFromBeforeOverFreshViewWhenDisplayComesBack) {
    uint32_t did = display_manager_active_display_id();
    uint64_t sid = display_space_id(did);
    struct view *original = table_find(&g_space_manager.view, &sid);
    if (original) table_remove(&g_space_manager.view, &sid);

    struct view *fresh = view_create(sid);
    table_add(&g_space_manager.view, &sid, fresh);
    struct view *before = view_create(sid);
    before->sid = 0x7fff0001;
    table_add(&g_space_manager.view, &before->sid, before);

    struct window in_fresh = { .id = 7501 };
    struct window in_before = { .id = 7502 };
    view_add_window_node(fresh, &in_fresh);
    table_add(&g_window_manager.managed_window, &in_fresh.id, fresh);
    view_add_window_node(before, &in_before);
    table_add(&g_window_manager.managed_window, &in_before.id, before);

    space_manager_handle_display_add(&g_space_manager, did);

    bool replaced = table_find(&g_space_manager.view, &sid) == before && before->sid == sid;
    bool kept = table_find(&g_window_manager.managed_window, &in_before.id) == before;
    bool released = table_find(&g_window_manager.managed_window, &in_fresh.id) == NULL;

    table_remove(&g_window_manager.managed_window, &in_fresh.id);
    table_remove(&g_window_manager.managed_window, &in_before.id);
    struct view *now = table_find(&g_space_manager.view, &sid);
    table_remove(&g_space_manager.view, &sid);
    uint64_t stale_sid = 0x7fff0001;
    table_remove(&g_space_manager.view, &stale_sid);
    if (now) { view_destroy(now); free(now); }
    if (now != before && before) { view_destroy(before); free(before); }
    if (original) table_add(&g_space_manager.view, &sid, original);

    ANGRY_ASSERT_ALL("a returning display kept the fresh view instead of the view with the layout",
                     replaced,
                     kept,
                     released);
}

ANGRY_TEST(guardsFirstAndLastSpaceOnMalformedDisplayLists) {
    bool all_zero = true;
    for (uint32_t mode = 1; mode <= 4; ++mode) {
        g_mock_managed_display_spaces_mode = mode;
        all_zero = all_zero && space_manager_first_space() == 0 && space_manager_last_space() == 0;
    }
    g_mock_managed_display_spaces_mode = 5;
    uint64_t first = space_manager_first_space();
    uint64_t last = space_manager_last_space();
    g_mock_managed_display_spaces_mode = 0;
    ANGRY_ASSERT_ALL("first/last space lookups should guard malformed display lists and read mocked spaces",
                     all_zero,
                     first == 101,
                     last == 102);
}

ANGRY_TEST(backsOffUnresolvedApplicationWindowRefreshAttempts)
{
    struct application app = {0};
    bool first = application_refresh_attempt_is_due(&app);
    bool second = application_refresh_attempt_is_due(&app);
    bool third = !application_refresh_attempt_is_due(&app);
    bool fourth = application_refresh_attempt_is_due(&app);
    bool fifth = !application_refresh_attempt_is_due(&app);
    ANGRY_ASSERT_ALL("application window refresh retries must back off to powers of two", first, second, third, fourth, fifth, app.refresh_attempts == 5);
}

ANGRY_TEST(rejectsOverlappingGestureWithoutMutatingGuardState)
{
    uint64_t now = read_os_timer();
    uint64_t before = __atomic_load_n(&__last_space_change_time, __ATOMIC_ACQUIRE);
    __atomic_store_n(&__pending_synthesized_gesture_expiry, now + PENDING_SYNTHESIZED_GESTURE_TIMEOUT_NS, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);
    bool result = space_manager_focus_space_using_gesture(display_manager_active_display_id(), 0x7E57FFFFULL);
    uint64_t after = __atomic_load_n(&__last_space_change_time, __ATOMIC_ACQUIRE);
    space_manager_pending_synthesized_gesture_release();
    ANGRY_ASSERT_ALL("overlapping gesture must be rejected before guard state changes",
                     !result,
                     after == before);
}

ANGRY_TEST(allowsGestureAfterPendingSynthesisExpires)
{
    uint64_t now = read_os_timer();
    __atomic_store_n(&__pending_synthesized_gesture_expiry, now - 1, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);
    bool acquired = space_manager_pending_synthesized_gesture_acquire(now);
    uint64_t expiry = __atomic_load_n(&__pending_synthesized_gesture_expiry, __ATOMIC_ACQUIRE);
    bool blocked = !space_manager_pending_synthesized_gesture_acquire(now);
    bool pending = __atomic_load_n(&__pending_synthesized_gesture, __ATOMIC_ACQUIRE);
    space_manager_pending_synthesized_gesture_release();
    bool cleared = !__atomic_load_n(&__pending_synthesized_gesture, __ATOMIC_ACQUIRE)
                && __atomic_load_n(&__pending_synthesized_gesture_expiry, __ATOMIC_ACQUIRE) == 0;
    ANGRY_ASSERT_ALL("expired pending gesture must let a new gesture through until deadline",
                     acquired,
                     blocked,
                     pending,
                     expiry > now,
                     cleared);
}

ANGRY_TEST(acceptsRepeatedGestureToSpaceThatIsStillOnItsWay)
{
    usleep(200000);
    uint32_t did = display_manager_active_display_id();
    uint64_t sid_a = 999921;
    uint64_t sid_b = 999922;

    space_manager_pending_synthesized_gesture_release();
    bool first = space_manager_focus_space_using_gesture(did, sid_a);
    uint64_t now = read_os_timer();
    __atomic_store_n(&__pending_synthesized_gesture_expiry, now + 10 * PENDING_SYNTHESIZED_GESTURE_TIMEOUT_NS, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);

    bool right_away = space_manager_focus_space_using_gesture(did, sid_a);
    bool still_pending = __atomic_load_n(&__pending_synthesized_gesture, __ATOMIC_ACQUIRE);
    usleep(400000);
    bool later = space_manager_focus_space_using_gesture(did, sid_a);
    bool other = space_manager_focus_space_using_gesture(did, sid_b);
    space_manager_pending_synthesized_gesture_release();
    usleep(160000);

    ANGRY_ASSERT_ALL("expected a repeated request for the space a gesture is heading to to succeed, and one for another space to wait",
                     first,
                     right_away,
                     still_pending,
                     later,
                     !other);
}

ANGRY_TEST(retriesApplicationRefreshWhenOtherWindowsComeIntoView)
{
    struct application app = {0};
    bool due[6];

    application_refresh_note_missing(&app, 0); due[0] = application_refresh_attempt_is_due(&app);
    application_refresh_note_missing(&app, 0); due[1] = application_refresh_attempt_is_due(&app);
    application_refresh_note_missing(&app, 0); due[2] = application_refresh_attempt_is_due(&app);
    application_refresh_note_missing(&app, 7); due[3] = application_refresh_attempt_is_due(&app);
    application_refresh_note_missing(&app, 7); due[4] = application_refresh_attempt_is_due(&app);
    application_refresh_note_missing(&app, 7); due[5] = application_refresh_attempt_is_due(&app);

    ANGRY_ASSERT_ALL("expected the back-off to start over when other unresolved windows are visible, and to go on when they are the same",
                     due[0], due[1], !due[2],
                     due[3], due[4], !due[5]);
}

ANGRY_TEST(doesNotExtendDuplicateGestureWindow)
{
    usleep(200000);
    uint32_t did = display_manager_active_display_id();
    uint64_t sid_a = 999911;
    uint64_t sid_b = 999912;

    bool first = space_manager_focus_space_using_gesture(did, sid_a);
    space_manager_pending_synthesized_gesture_release();
    usleep(240000);
    bool duplicate = space_manager_focus_space_using_gesture(did, sid_a);
    space_manager_pending_synthesized_gesture_release();
    usleep(30000);
    bool after_window = space_manager_focus_space_using_gesture(did, sid_b);
    space_manager_pending_synthesized_gesture_release();
    usleep(160000);

    ANGRY_ASSERT_ALL("expected a duplicate gesture not to extend the time each following gesture is measured from",
                     first,
                     duplicate,
                     after_window);
}

ANGRY_TEST(mapsGestureFailureToScriptingAdditionError)
{
    g_mock_active_space = ANGRY_PRIVATE_SID(901);
    uint64_t target = ANGRY_PRIVATE_SID(902);
    uint32_t did = space_display_id(target);

    uint64_t now = read_os_timer();
    __atomic_store_n(&__pending_synthesized_gesture_expiry, now + PENDING_SYNTHESIZED_GESTURE_TIMEOUT_NS, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);
    enum space_op_error focus_err = space_manager_focus_space_by_user(target);
    enum space_op_error switch_err = space_manager_switch_space(target);
    enum space_op_error display_err = display_manager_focus_space(did, target);
    space_manager_pending_synthesized_gesture_release();

    ANGRY_ASSERT_ALL("gesture failure must map to scripting addition error consistently",
                     focus_err == SPACE_OP_ERROR_SCRIPTING_ADDITION,
                     switch_err == SPACE_OP_ERROR_SCRIPTING_ADDITION,
                     display_err == SPACE_OP_ERROR_SCRIPTING_ADDITION);
}

struct pending_gesture_race
{
    uint64_t now;
    volatile bool go;
    volatile int acquired;
};

static void *pending_gesture_race_worker(void *context)
{
    struct pending_gesture_race *race = context;
    while (!__atomic_load_n(&race->go, __ATOMIC_ACQUIRE)) {}
    if (space_manager_pending_synthesized_gesture_acquire(race->now)) {
        __atomic_add_fetch(&race->acquired, 1, __ATOMIC_RELAXED);
    }
    return NULL;
}

ANGRY_TEST(serializesExpiredPendingGestureTakeover)
{
    struct pending_gesture_race race = { .now = read_os_timer(), .go = false, .acquired = 0 };
    __atomic_store_n(&__pending_synthesized_gesture_expiry, race.now - 1, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_synthesized_gesture, true, __ATOMIC_RELEASE);

    pthread_t threads[4];
    for (int i = 0; i < 4; ++i) pthread_create(&threads[i], NULL, pending_gesture_race_worker, &race);
    __atomic_store_n(&race.go, true, __ATOMIC_RELEASE);
    for (int i = 0; i < 4; ++i) pthread_join(threads[i], NULL);

    space_manager_pending_synthesized_gesture_release();
    ANGRY_ASSERT(__atomic_load_n(&race.acquired, __ATOMIC_RELAXED) == 1,
                 "expired pending gesture takeover must admit exactly one acquirer");
}
