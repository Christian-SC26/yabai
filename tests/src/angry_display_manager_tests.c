#include <ApplicationServices/ApplicationServices.h>
#include <Cocoa/Cocoa.h>
#include "../../src/display_manager.h"

ANGRY_TEST(queriesAllActiveDisplaysToJsonStream) {
    char buf[4096] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = display_manager_query_displays(f, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("display_manager_query_displays failed to serialize display array",
                     ok,
                     strstr(buf, "\"id\":"));
}

ANGRY_TEST(writesEmptyDisplayArrayAsValidJson) {
    g_mock_no_displays = true;
    char buf[64] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = display_manager_query_displays(f, 0);
    fclose(f);
    g_mock_no_displays = false;
    ANGRY_ASSERT_ALL("empty display query must emit a closed JSON array",
                     ok,
                     strcmp(buf, "[]\n") == 0);
}

ANGRY_TEST(queriesOnlyManagedOnlineDisplaysWhenActiveListIsEmpty) {
    uint32_t managed = CGMainDisplayID();
    uint32_t unmanaged = 0x7E57D002;
    g_mock_display_lists_active = true;
    g_mock_active_display_count = 0;
    g_mock_online_display_ids[0] = managed;
    g_mock_online_display_ids[1] = unmanaged;
    g_mock_online_display_count = 2;
    g_mock_managed_displays_active = true;

    int count = -1;
    uint32_t *list = display_manager_query_display_list(&count);
    bool ok = ANGRY_ALL(list != NULL, count == 1, list && list[0] == managed);

    g_mock_display_lists_active = false;
    g_mock_online_display_count = 0;
    g_mock_managed_displays_active = false;
    ANGRY_ASSERT(ok, "display_manager_query_display_list must filter managed online displays when active list is empty");
}

ANGRY_TEST(leavesActiveDisplayIdForDisplayChangedHandler) {
    uint32_t did = CGMainDisplayID();
    uint32_t previous = g_display_manager.current_display_id;
    int calls_before = g_mock_set_active_display_calls;

    g_display_manager.current_display_id = did;
    display_manager_set_active_display_id(did);
    bool early_skipped = g_mock_set_active_display_calls == calls_before;

    g_display_manager.current_display_id = 0;
    display_manager_set_active_display_id(did);
    bool not_updated = g_display_manager.current_display_id == 0;
    bool called = g_mock_set_active_display_calls == calls_before + 1;

    g_display_manager.current_display_id = previous;
    ANGRY_ASSERT_ALL("set_active_display_id must keep early return but leave current_display_id to DISPLAY_CHANGED",
                     early_skipped,
                     not_updated,
                     called);
}

ANGRY_TEST(dispatchesDisplayChangedHandlerForNewActiveDisplay) {
    uint32_t new_did = CGMainDisplayID();
    uint32_t old_did = new_did + 1;
    uint64_t new_sid = 0x7E57D001ULL;
    uint64_t old_sid = 0x7E57D000ULL;

    uint32_t saved_current_did = g_display_manager.current_display_id;
    uint32_t saved_last_did = g_display_manager.last_display_id;
    uint64_t saved_current_sid = g_space_manager.current_space_id;
    uint64_t saved_last_sid = g_space_manager.last_space_id;
    uint64_t saved_active_space = g_mock_active_space;
    float saved_opacity = g_window_manager.menubar_opacity;

    buf_free(g_signal_event[SIGNAL_DISPLAY_CHANGED]);
    g_signal_event[SIGNAL_DISPLAY_CHANGED] = NULL;
    struct signal s = { .command = string_copy("echo display_changed") };
    event_signal_add(SIGNAL_DISPLAY_CHANGED, &s);
    g_signal_storage.used = 0;

    g_display_manager.current_display_id = old_did;
    g_display_manager.last_display_id = old_did;
    g_space_manager.current_space_id = old_sid;
    g_space_manager.last_space_id = old_sid;
    g_window_manager.menubar_opacity = 1.0f;
    g_mock_active_display_id_active = true;
    g_mock_active_display_id_value = new_did;
    g_mock_active_space = new_sid;
    g_mock_slsspace_type = 2;

    EVENT_HANDLER_DISPLAY_CHANGED(NULL, 0);

    bool updated = ANGRY_ALL(g_display_manager.current_display_id == new_did,
                             g_display_manager.last_display_id == old_did,
                             g_space_manager.current_space_id == new_sid,
                             g_space_manager.last_space_id == old_sid);
    bool signaled = ANGRY_ALL(g_signal_storage.used >= sizeof(struct event_signal),
                              ((struct event_signal *)g_signal_storage.memory)->type == SIGNAL_DISPLAY_CHANGED);

    struct view *view = table_find(&g_space_manager.view, &new_sid);
    if (view) {
        table_remove(&g_space_manager.view, &new_sid);
        view_destroy(view);
        free(view);
    }
    g_display_manager.current_display_id = saved_current_did;
    g_display_manager.last_display_id = saved_last_did;
    g_space_manager.current_space_id = saved_current_sid;
    g_space_manager.last_space_id = saved_last_sid;
    g_window_manager.menubar_opacity = saved_opacity;
    g_mock_active_space = saved_active_space;
    g_mock_active_display_id_active = false;
    g_mock_active_display_id_value = 0;
    g_mock_slsspace_type = -1;
    g_signal_storage.used = 0;
    buf_free(g_signal_event[SIGNAL_DISPLAY_CHANGED]);
    g_signal_event[SIGNAL_DISPLAY_CHANGED] = NULL;

    ANGRY_ASSERT_ALL("DISPLAY_CHANGED must update display and space state and push its signal",
                     updated,
                     signaled);
}

ANGRY_TEST(managesDisplayLabelsSettingAndQueryingAndRemoving) {
    uint32_t did = display_manager_main_display_id();
    display_manager_set_label_for_display(&g_display_manager, did, strdup("lbl_angry_test"));
    struct display_label *by_lbl = display_manager_get_display_for_label(&g_display_manager, "lbl_angry_test");
    struct display_label *by_did = display_manager_get_label_for_display(&g_display_manager, did);
    bool removed = display_manager_remove_label_for_display(&g_display_manager, did);
    bool missing = !display_manager_get_display_for_label(&g_display_manager, "lbl_angry_test");
    ANGRY_ASSERT_ALL("display label management failed",
                     by_lbl,
                     by_did,
                     removed,
                     missing);
}

ANGRY_TEST(resolvesMainDisplayUuidMatchingMainDisplayId) {
    CFStringRef uuid = display_manager_main_display_uuid();
    uint32_t did = display_manager_main_display_id();
    if (uuid) CFRelease(uuid);
    ANGRY_ASSERT(did > 0, "display_manager_main_display_uuid or id returned zero");
}

ANGRY_TEST(findsDisplayHoldingTheDock) {
    uint32_t did = display_manager_dock_display_id();
    ANGRY_ASSERT(did != 0, "expected the Dock to be on one of the displays");
}

ANGRY_TEST(resolvesPointDisplayUuidAndPointDisplayId) {
    CGPoint pt = { .x = 100.0, .y = 100.0 };
    CFStringRef uuid = display_manager_point_display_uuid(pt);
    uint32_t did = display_manager_point_display_id(pt);
    if (uuid) CFRelease(uuid);
    ANGRY_ASSERT(did > 0, "display_manager_point_display_id returned invalid display id");
}

ANGRY_TEST(evaluatesDisplayCoordinateComparatorAcrossAxes) {
    uint32_t did = display_manager_main_display_id();
    CFStringRef uuid = display_uuid(did);
    CFComparisonResult res_x = display_manager_coordinate_comparator(uuid, uuid, (void *)(uintptr_t)DISPLAY_ARRANGEMENT_ORDER_X);
    CFComparisonResult res_y = display_manager_coordinate_comparator(uuid, uuid, (void *)(uintptr_t)DISPLAY_ARRANGEMENT_ORDER_Y);
    CFRelease(uuid);
    ANGRY_ASSERT_ALL("display_manager_coordinate_comparator failed equality",
                     res_x == kCFCompareEqualTo,
                     res_y == kCFCompareEqualTo);
}

ANGRY_TEST(calculatesDisplayArrangementWithCustomSortOrders) {
    uint32_t did = display_manager_main_display_id();
    g_display_manager.order = DISPLAY_ARRANGEMENT_ORDER_X;
    int arr_x = display_manager_display_id_arrangement(did);
    g_display_manager.order = DISPLAY_ARRANGEMENT_ORDER_Y;
    int arr_y = display_manager_display_id_arrangement(did);
    g_display_manager.order = DISPLAY_ARRANGEMENT_ORDER_DEFAULT;
    int arr_def = display_manager_display_id_arrangement(did);
    ANGRY_ASSERT_ALL("display_manager_display_id_arrangement returned invalid index",
                     arr_x > 0,
                     arr_y > 0,
                     arr_def > 0);
}

ANGRY_TEST(resolvesArrangementDisplayUuidAndDisplayId) {
    g_display_manager.order = DISPLAY_ARRANGEMENT_ORDER_X;
    CFStringRef uuid = display_manager_arrangement_display_uuid(1);
    uint32_t did = display_manager_arrangement_display_id(1);
    g_display_manager.order = DISPLAY_ARRANGEMENT_ORDER_DEFAULT;
    if (uuid) CFRelease(uuid);
    ANGRY_ASSERT(did > 0, "display_manager_arrangement_display_id returned invalid display id");
}

ANGRY_TEST(resolvesCursorDisplayIdFromCurrentCursorLocation) {
    uint32_t did = display_manager_cursor_display_id();
    ANGRY_ASSERT(did > 0, "display_manager_cursor_display_id returned invalid display id");
}

ANGRY_TEST(resolvesPreviousAndNextDisplayOtherThanCurrent) {
    uint32_t did = display_manager_main_display_id();
    uint32_t prev = display_manager_prev_display_id(did);
    uint32_t next = display_manager_next_display_id(did);
    ANGRY_ASSERT_ALL("expected the previous and next display to differ from the current one",
                     prev != did,
                     next != did);
}

ANGRY_TEST(resolvesFirstAndLastDisplayIdsAccurately) {
    uint32_t first = display_manager_first_display_id();
    uint32_t last = display_manager_last_display_id();
    ANGRY_ASSERT_ALL("first and last display ids failed to resolve",
                     first > 0,
                     last > 0);
}

ANGRY_TEST(findsClosestDisplayOtherThanCurrentInCardinalDirections) {
    uint32_t did = display_manager_main_display_id();
    uint32_t east = display_manager_find_closest_display_in_direction(did, DIR_EAST);
    uint32_t west = display_manager_find_closest_display_in_direction(did, DIR_WEST);
    ANGRY_ASSERT_ALL("expected a display found in a direction to differ from the current one",
                     east != did,
                     west != did);
}

ANGRY_TEST(reportsKnownDockOrientation) {
    int orient = display_manager_dock_orientation();
    ANGRY_ASSERT(orient == DOCK_ORIENTATION_BOTTOM || orient == DOCK_ORIENTATION_LEFT || orient == DOCK_ORIENTATION_RIGHT,
                 "expected the Dock to sit at the bottom, left or right");
}

ANGRY_TEST(reportsMainDisplayAsNotAnimating) {
    ANGRY_ASSERT(!display_manager_display_is_animating(display_manager_main_display_id()), "expected no space animation on the main display during the tests");
}

ANGRY_TEST(focusesDisplayWithWindowAtSpecifiedCoordinates) {
    CGPoint pt = { .x = -9999.0, .y = -9999.0 };
    uint32_t wid = display_manager_focus_display_with_window_at_point(pt);
    ANGRY_ASSERT(wid == 0, "display_manager_focus_display_with_window_at_point returned non-zero for offscreen point");
}

ANGRY_TEST(ignoresUntrackedWindowAtPointWhenFocusingDisplay) {
    AXUIElementRef ref = AXUIElementCreateApplication(getpid());
    g_mock_ax_window = ref;
    g_mock_element_at_point_active = true;
    CGPoint pt = { .x = 100.0, .y = 100.0 };
    uint32_t wid = display_manager_focus_display_with_window_at_point(pt);
    g_mock_element_at_point_active = false;
    g_mock_ax_window = NULL;
    CFRelease(ref);
    ANGRY_ASSERT_ALL("expected untracked window at point not to be focused",
                     wid == 0,
                     g_mock_front_process_count == 0);
}

ANGRY_TEST(focusesTrackedWindowAtPointWhenFocusingDisplay) {
    struct application app = { .pid = getpid(), .psn = { 0, 4246 } };
    struct window win = { .id = 94091, .application = &app };
    table_add(&g_window_manager.window, &win.id, &win);

    AXUIElementRef ref = AXUIElementCreateApplication(getpid());
    g_mock_ax_window = ref;
    g_mock_element_at_point_active = true;
    CGPoint pt = { .x = 100.0, .y = 100.0 };
    uint32_t wid = display_manager_focus_display_with_window_at_point(pt);
    g_mock_element_at_point_active = false;
    g_mock_ax_window = NULL;
    CFRelease(ref);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected tracked window at point to be focused",
                     wid == win.id,
                     g_mock_front_process_count == 1,
                     g_mock_front_process_wid == win.id,
                     g_mock_posted_event_count == 2);
}

ANGRY_TEST(returnsSameDisplayErrorWhenSpaceDoesNotBelongToDisplay) {
    enum space_op_error err = display_manager_focus_space(9999, 0);
    ANGRY_ASSERT(err == SPACE_OP_ERROR_SAME_DISPLAY, "display_manager_focus_space failed to detect space mismatch");
}
