#include <ApplicationServices/ApplicationServices.h>
#include "../../src/display.h"
#include "../../src/space.h"

ANGRY_TEST(postsDisplayAddedEventCarryingDisplayId) {
    display_handler(7001, kCGDisplayAddFlag, NULL);
    struct event *e = angry_last_posted_event();
    ANGRY_ASSERT_ALL("expected a DISPLAY_ADDED event for the display to be posted",
                     e->type == DISPLAY_ADDED,
                     (uint32_t)(intptr_t)e->context == 7001);
}

ANGRY_TEST(postsDisplayRemovedEventCarryingDisplayId) {
    display_handler(7002, kCGDisplayRemoveFlag, NULL);
    struct event *e = angry_last_posted_event();
    ANGRY_ASSERT_ALL("expected a DISPLAY_REMOVED event for the display to be posted",
                     e->type == DISPLAY_REMOVED,
                     (uint32_t)(intptr_t)e->context == 7002);
}

ANGRY_TEST(postsDisplayMovedEventCarryingDisplayId) {
    display_handler(7003, kCGDisplayMovedFlag, NULL);
    struct event *e = angry_last_posted_event();
    ANGRY_ASSERT_ALL("expected a DISPLAY_MOVED event for the display to be posted",
                     e->type == DISPLAY_MOVED,
                     (uint32_t)(intptr_t)e->context == 7003);
}

ANGRY_TEST(postsDisplayResizedEventCarryingDisplayId) {
    display_handler(7004, kCGDisplayDesktopShapeChangedFlag, NULL);
    struct event *e = angry_last_posted_event();
    ANGRY_ASSERT_ALL("expected a DISPLAY_RESIZED event for the display to be posted",
                     e->type == DISPLAY_RESIZED,
                     (uint32_t)(intptr_t)e->context == 7004);
}

//
// NOTE: CoreGraphics reports a display that starts or stops mirroring another
// one with flags of its own, along with the ones for a move.
//
static CGDirectDisplayID test_display_mirrors;

CGDirectDisplayID CGDisplayMirrorsDisplay(CGDirectDisplayID display)
{
    return test_display_mirrors;
}

static int test_display_change(CGDisplayChangeSummaryFlags flags, CGDirectDisplayID mirrors)
{
    struct event *before = g_event_loop.tail;
    test_display_mirrors = mirrors;
    display_handler(7005, flags, NULL);
    test_display_mirrors = 0;

    if (g_event_loop.tail == before) return -1;
    struct event *e = g_event_loop.tail;
    return (uint32_t)(intptr_t)e->context == 7005 ? (int)e->type : -2;
}

ANGRY_TEST(postsMirrorChangesAsDisplayRemovedAndAdded) {
    int idle = test_display_change(kCGDisplayBeginConfigurationFlag, 0);
    int added = test_display_change(kCGDisplayAddFlag, 0);
    int removed = test_display_change(kCGDisplayRemoveFlag, 0);
    int moved = test_display_change(kCGDisplayMovedFlag | kCGDisplaySetModeFlag, 0);
    int resized = test_display_change(kCGDisplayDesktopShapeChangedFlag, 0);
    int mirrors = test_display_change((CGDisplayChangeSummaryFlags)(kCGDisplayMovedFlag | kCGDisplaySetModeFlag | kCGDisplayMirrorFlag | kCGDisplayDesktopShapeChangedFlag), 1);
    int unmirrors = test_display_change((CGDisplayChangeSummaryFlags)(kCGDisplayMovedFlag | kCGDisplaySetModeFlag | kCGDisplayUnMirrorFlag | kCGDisplayDesktopShapeChangedFlag), 0);
    int source = test_display_change(kCGDisplayMirrorFlag | kCGDisplayDesktopShapeChangedFlag, 0);
    ANGRY_ASSERT_ALL("expected display mirroring changes to signal display removal and addition",
                     idle == -1,
                     added == DISPLAY_ADDED,
                     removed == DISPLAY_REMOVED,
                     moved == DISPLAY_MOVED,
                     resized == DISPLAY_RESIZED,
                     mirrors == DISPLAY_REMOVED,
                     unmirrors == DISPLAY_ADDED,
                     source == DISPLAY_RESIZED);
}

ANGRY_TEST(serializesDisplayPropertiesToJsonStream) {
    char buf[4096] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    uint32_t did = display_manager_main_display_id();
    display_serialize(f, did, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("display_serialize failed to emit complete JSON",
                     strstr(buf, "\"id\":"),
                     strstr(buf, "\"uuid\":"),
                     strstr(buf, "\"frame\":"));
}

ANGRY_TEST(serializesIndividualDisplayPropertyFields) {
    char buf[1024] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    uint32_t did = display_manager_main_display_id();
    display_serialize(f, did, DISPLAY_PROPERTY_ID | DISPLAY_PROPERTY_FRAME | DISPLAY_PROPERTY_HAS_FOCUS);
    fclose(f);
    ANGRY_ASSERT_ALL("display_serialize failed to emit selected fields",
                     strstr(buf, "\"id\":"),
                     strstr(buf, "\"has-focus\":"));
}

ANGRY_TEST(countsSpacesForActiveDisplay) {
    uint32_t did = display_manager_main_display_id();
    int count = display_space_count(did);
    ANGRY_ASSERT(count > 0, "display_space_count failed to count spaces on active display");
}

ANGRY_TEST(returnsZeroSpacesForInvalidDisplayId) {
    int count = display_space_count(0xFFFFFFFF);
    ANGRY_ASSERT(count == 0, "display_space_count returned non-zero for invalid display");
}

ANGRY_TEST(guardsDisplaySpaceQueriesAndCompactsMissingIds) {
    uint32_t did = display_manager_main_display_id();
    CFStringRef uuid = display_uuid(did);

    uint64_t missing_only[] = { 0, 0 };
    CFArrayRef spaces = angry_make_display_space_ids(missing_only, 2);
    CFArrayRef displays = angry_make_display_spaces(uuid, spaces);
    CFRelease(spaces);
    g_mock_managed_display_spaces = displays;
    int count = -1;
    uint64_t *list = display_space_list(did, &count);
    int count_missing_ids = display_space_count(did);
    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);
    bool missing_ids_empty = list == NULL && count == 0 && count_missing_ids == 0;

    displays = angry_make_display_spaces(uuid, NULL);
    g_mock_managed_display_spaces = displays;
    count = -1;
    list = display_space_list(did, &count);
    int count_missing_spaces = display_space_count(did);
    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);
    bool missing_spaces_empty = list == NULL && count == 0 && count_missing_spaces == 0;

    uint64_t mixed_ids[] = { 0, 7001, 0, 7002 };
    spaces = angry_make_display_space_ids(mixed_ids, 4);
    displays = angry_make_display_spaces(NULL, spaces);
    g_mock_managed_display_spaces = displays;
    count = -1;
    list = display_space_list(did, &count);
    int count_without_identifier = display_space_count(did);
    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);
    bool missing_identifier_ignored = list == NULL && count == 0 && count_without_identifier == 0;

    displays = angry_make_display_spaces(uuid, spaces);
    CFRelease(spaces);
    g_mock_managed_display_spaces = displays;
    count = -1;
    list = display_space_list(did, &count);
    int count_mixed = display_space_count(did);
    g_mock_managed_display_spaces = NULL;
    CFRelease(displays);

    bool compacted = list && count == 2 && count_mixed == 2 && list[0] == 7001 && list[1] == 7002;

    CFRelease(uuid);
    ANGRY_ASSERT_ALL("expected display space queries to guard missing data and compact valid ids",
                     missing_ids_empty,
                     missing_spaces_empty,
                     missing_identifier_ignored,
                     compacted);
}

ANGRY_TEST(resolvesDisplayBoundsConstrainedWithExternalBarPadding) {
    uint32_t did = display_manager_main_display_id();
    g_display_manager.mode = EXTERNAL_BAR_MAIN;
    g_display_manager.top_padding = 20;
    g_display_manager.bottom_padding = 10;
    CGRect r = display_bounds_constrained(did, false);
    g_display_manager.mode = EXTERNAL_BAR_OFF;
    g_display_manager.top_padding = 0;
    g_display_manager.bottom_padding = 0;
    ANGRY_ASSERT_ALL("display_bounds_constrained failed with external bar",
                     r.size.width > 0,
                     r.size.height > 0);
}

ANGRY_TEST(convertsDisplayIdToUuidAndBack) {
    uint32_t did = display_manager_main_display_id();
    CFStringRef uuid = display_uuid(did);
    uint32_t resolved_did = display_id(uuid);
    CFRelease(uuid);
    ANGRY_ASSERT(resolved_did == did, "display_id failed to resolve did from uuid");
}

ANGRY_TEST(identifiesSystemSpaceAccurately) {
    bool sys = space_is_system(0);
    ANGRY_ASSERT(sys == false, "space_is_system returned true for space 0");
}

ANGRY_TEST(evaluatesSpaceVisibilityForActiveSpace) {
    uint64_t sid = space_manager_active_space();
    bool vis = space_is_visible(sid);
    ANGRY_ASSERT(vis == true, "active space must be reported as visible");
}

ANGRY_TEST(guardsSpaceDisplayIdOnMalformedUuid) {
    g_mock_managed_display_invalid_uuid = true;
    uint32_t id = space_display_id(0x7E570001ULL);
    g_mock_managed_display_invalid_uuid = false;
    ANGRY_ASSERT(id == 0, "space_display_id should return 0 for a malformed display UUID");
}

ANGRY_TEST(guardsSpaceWindowQueryFailures) {
    uint64_t sid = 0x7E570001ULL;
    int count = -1;
    uint32_t *result = (uint32_t *)0x1;
    g_mock_space_windows_mode = 1;
    bool null_list = space_query_window_list(&sid, 1, 0, &count, true, &result);
    bool null_wrapper = space_window_list_for_connection(&sid, 1, 0, &count, true) == NULL;

    count = -1;
    result = (uint32_t *)0x1;
    g_mock_space_windows_mode = 2;
    bool empty_list = space_query_window_list(&sid, 1, 0, &count, true, &result);
    bool empty_ok = result == NULL && count == 0;

    count = -1;
    result = (uint32_t *)0x1;
    g_mock_space_windows_mode = 3;
    g_mock_associated_windows_active = true;
    g_mock_window_query_null = true;
    bool null_query = space_query_window_list(&sid, 1, 0, &count, true, &result);
    bool query_ok = result == NULL && count == 0;

    count = -1;
    result = (uint32_t *)0x1;
    g_mock_window_query_null = false;
    g_mock_window_iterator_null = true;
    bool null_iterator = space_query_window_list(&sid, 1, 0, &count, true, &result);
    bool iterator_ok = result == NULL && count == 0;

    ANGRY_ASSERT_ALL("space query guards failed",
                     !null_list, null_wrapper, empty_list, empty_ok,
                     !null_query, query_ok, !null_iterator, iterator_ok);
}

ANGRY_TEST(queriesSpaceWindowListWithMockedIterator) {
    struct window win = { .id = 94199 };
    uint64_t sid = 0x7E570002ULL;
    table_add(&g_window_manager.window, &win.id, &win);
    g_mock_space_windows_mode = 3;
    g_mock_associated_windows_active = true;
    g_mock_window_relation_count = 1;
    g_mock_window_relations[0] = (typeof(g_mock_window_relations[0])) { .parent = 0, .child = win.id };

    int count = 0;
    uint32_t *result = NULL;
    bool ok = space_query_window_list(&sid, 1, 0, &count, true, &result);
    bool matched = ok && count == 1 && result && result[0] == win.id;
    table_remove(&g_window_manager.window, &win.id);
    ANGRY_ASSERT(matched, "space_query_window_list should return the mocked window from the iterator");
}
