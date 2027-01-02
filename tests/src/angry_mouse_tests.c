#include <ApplicationServices/ApplicationServices.h>
#include "../../src/mouse_handler.h"

ANGRY_TEST(initializesMouseStateWithDefaultParameters) {
    struct mouse_state ms;
    mouse_state_init(&ms);
    ANGRY_ASSERT_ALL("mouse_state_init failed to populate default values",
                     ms.modifier == MOUSE_MOD_FN,
                     ms.action1 == MOUSE_MODE_MOVE,
                     ms.action2 == MOUSE_MODE_RESIZE,
                     ms.bsp_live_resize == true);
}

ANGRY_TEST(parsesMouseModifierFromCommandAndAltFlags) {
    uint8_t mod = mouse_mod_from_cgflags(kCGEventFlagMaskCommand | kCGEventFlagMaskAlternate);
    ANGRY_ASSERT(mod == (MOUSE_MOD_CMD | MOUSE_MOD_ALT), "mouse_mod_from_cgflags failed on Cmd+Alt");
}

ANGRY_TEST(parsesMouseModifierFromShiftAndControlFlags) {
    uint8_t mod = mouse_mod_from_cgflags(kCGEventFlagMaskShift | kCGEventFlagMaskControl | kCGEventFlagMaskSecondaryFn);
    ANGRY_ASSERT(mod == (MOUSE_MOD_SHIFT | MOUSE_MOD_CTRL | MOUSE_MOD_FN), "mouse_mod_from_cgflags failed on Shift+Ctrl+Fn");
}

ANGRY_TEST(scrollsOneColumnPerWheelNotchHoweverFastItTurns) {
    struct mouse_state ms = {0};
    ANGRY_ASSERT_ALL("mouse_scroll_columns must turn a wheel notch into one column",
                     mouse_scroll_columns(&ms, 0.1f, false) == 1,
                     mouse_scroll_columns(&ms, -12.0f, false) == -1);
}

ANGRY_TEST(scrollsByColumnOnceTrackpadMovedFarEnough) {
    struct mouse_state ms = {0};
    ANGRY_ASSERT_ALL("mouse_scroll_columns must add up small trackpad movements",
                     mouse_scroll_columns(&ms, 100, true) == 0,
                     mouse_scroll_columns(&ms, 100, true) == 1,
                     mouse_scroll_columns(&ms, -100, true) == 0);
}

ANGRY_TEST(scrollsAlongAxisFingersMoveOn) {
    struct mouse_state ms = {0};
    float down = mouse_scroll_delta(&ms, 1, -5, true);
    bool down_is_vertical = ms.scroll_is_vertical;
    float right = mouse_scroll_delta(&ms, -4, 1, false);
    ANGRY_ASSERT_ALL("mouse_scroll_delta must go down or to the right for positive values and remember the axis",
                     down == 5.0f,
                     down_is_vertical,
                     right == 4.0f,
                     !ms.scroll_is_vertical);
}

ANGRY_TEST(measuresScrollVelocityOfEventsThatArriveTogether) {
    float velocity = 0;
    for (int i = 0; i < 50; ++i) velocity = mouse_scroll_velocity(mouse_scroll_velocity(velocity, 8, 0.016f), 8, 0);
    ANGRY_ASSERT_ALL("mouse_scroll_velocity must measure 16 points in 16 ms as about 1000 points per second, and forget it after a pause",
                     velocity > 800.0f,
                     velocity < 1300.0f,
                     mouse_scroll_velocity(velocity, 0, 0.3f) < 5.0f);
}

ANGRY_TEST(keepsScrollGestureWithWhoeverItStartedFor) {
    struct mouse_state ms = { .scroll_modifier = MOUSE_MOD_ALT };
    ANGRY_ASSERT_ALL("mouse_scroll_is_consumed must decide at the start of a gesture",
                     mouse_scroll_is_consumed(&ms, MOUSE_MOD_ALT, kCGScrollPhaseBegan, 0),
                     mouse_scroll_is_consumed(&ms, 0, kCGScrollPhaseChanged, 0),
                     mouse_scroll_is_consumed(&ms, 0, 0, kCGMomentumScrollPhaseContinue),
                     !mouse_scroll_is_consumed(&ms, 0, kCGScrollPhaseBegan, 0),
                     !mouse_scroll_is_consumed(&ms, MOUSE_MOD_ALT, kCGScrollPhaseChanged, 0));
}

ANGRY_TEST(populatesMouseWindowInfoCalculatingDeltasAndFlags) {
    struct window win = { .frame = {{ 120, 160 }, { 800, 600 }} };
    struct mouse_state ms = { .window = &win, .window_frame = {{ 100, 150 }, { 750, 600 }} };
    struct mouse_window_info info = {0};
    mouse_window_info_populate(&ms, &info);
    ANGRY_ASSERT_ALL("mouse_window_info_populate calculated incorrect deltas",
                     info.dx == 20.0f,
                     info.dy == 10.0f,
                     info.dw == 50.0f,
                     info.dh == 0.0f,
                     info.changed_position,
                     info.changed_size);
}

ANGRY_TEST(treatsReleaseNearGestureOriginAsStationaryClick) {
    struct mouse_state ms = { .origin_location = { 100, 100 } };
    ANGRY_ASSERT(!mouse_gesture_moved(&ms, CGPointMake(102, 101.5)), "mouse_gesture_moved reported movement for a stationary click");
}

ANGRY_TEST(treatsReleaseFarFromGestureOriginAsDrag) {
    struct mouse_state ms = { .origin_location = { 100, 100 } };
    ANGRY_ASSERT(mouse_gesture_moved(&ms, CGPointMake(103, 100)), "mouse_gesture_moved missed movement of three pixels");
}

ANGRY_TEST(treatsResizedGestureAsMovedWhenCursorReturnsToOrigin) {
    struct mouse_state ms = { .origin_location = { 100, 100 }, .resize_applied = true };
    ANGRY_ASSERT(mouse_gesture_moved(&ms, CGPointMake(100, 100)), "mouse_gesture_moved ignored a resize that was already applied");
}

ANGRY_TEST(determinesStackDropActionWhenCursorInCenterAndModeIsStack) {
    struct mouse_state ms = { .drop_action = MOUSE_MODE_STACK };
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 300, 300 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_STACK, "mouse_determine_drop_action failed to select stack in center");
}

ANGRY_TEST(determinesSwapDropActionWhenCursorInCenterAndModeIsSwap) {
    struct mouse_state ms = { .drop_action = MOUSE_MODE_SWAP };
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 300, 300 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_SWAP, "mouse_determine_drop_action failed to select swap in center");
}

ANGRY_TEST(determinesWarpTopDropActionWhenCursorInTopTriangle) {
    struct mouse_state ms = {0};
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 300, 150 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_WARP_TOP, "mouse_determine_drop_action failed to select warp top");
}

ANGRY_TEST(determinesWarpRightDropActionWhenCursorInRightTriangle) {
    struct mouse_state ms = {0};
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 450, 300 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_WARP_RIGHT, "mouse_determine_drop_action failed to select warp right");
}

ANGRY_TEST(determinesWarpBottomDropActionWhenCursorInBottomTriangle) {
    struct mouse_state ms = {0};
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 300, 450 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_WARP_BOTTOM, "mouse_determine_drop_action failed to select warp bottom");
}

ANGRY_TEST(determinesWarpLeftDropActionWhenCursorInLeftTriangle) {
    struct mouse_state ms = {0};
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 150, 300 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_WARP_LEFT, "mouse_determine_drop_action failed to select warp left");
}

ANGRY_TEST(returnsDropActionNoneWhenCursorIsOutsideWindowBounds) {
    struct mouse_state ms = {0};
    struct window_node src = { .window_count = 1 };
    struct window dst = { .frame = {{ 100, 100 }, { 400, 400 }} };
    enum mouse_drop_action act = mouse_determine_drop_action(&ms, &src, &dst, (CGPoint){ 50, 50 });
    ANGRY_ASSERT(act == MOUSE_DROP_ACTION_NONE, "mouse_determine_drop_action should return NONE for point outside bounds");
}

ANGRY_TEST(swapsWindowsBetweenNodesUpdatingInsertionPoints) {
    struct view src_v = { .sid = 1, .insertion_point = 10 };
    struct view dst_v = { .sid = 1, .insertion_point = 20 };
    struct window_node src_n = { .window_count = 1, .window_list = { 10 } };
    struct window_node dst_n = { .window_count = 1, .window_list = { 20 } };
    struct window src_w = { .id = 10 };
    struct window dst_w = { .id = 20 };
    mouse_drop_action_swap(&g_window_manager, &src_v, &src_n, &src_w, &dst_v, &dst_n, &dst_w);
    ANGRY_ASSERT_ALL("mouse_drop_action_swap failed to exchange window lists",
                     src_n.window_list[0] == 20,
                     dst_n.window_list[0] == 10);
}

ANGRY_TEST(consumesMouseClickWhenModifiersMatchAndFreesOnRelease) {
    struct mouse_state ms = { .modifier = MOUSE_MOD_ALT };
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDown, (CGPoint){10, 20}, kCGMouseButtonLeft);
    CGEventSetFlags(ev, kCGEventFlagMaskAlternate);
    CGEventRef res = mouse_handler(NULL, kCGEventLeftMouseDown, ev, &ms);
    bool consumed = res == NULL && ms.consume_mouse_click;
    mouse_handler(NULL, kCGEventLeftMouseUp, ev, &ms);
    CFRelease(ev);
    ANGRY_ASSERT_ALL("mouse_handler failed to consume and release click",
                     consumed,
                     !ms.consume_mouse_click);
}

ANGRY_TEST(stacksWindowIntoDestinationNodeOnMouseDropActionStack) {
    struct window src_w = { .id = 201 };
    struct window dst_w = { .id = 202 };
    struct window_node dst_n = { .window_count = 1, .window_list = { 202 }, .window_order = { 202 } };
    struct view src_v = { .sid = 1, .layout = VIEW_FLOAT };
    struct view dst_v = { .sid = 1, .layout = VIEW_BSP, .root = &dst_n };
    table_add(&g_window_manager.window, &src_w.id, &src_w);
    table_add(&g_window_manager.window, &dst_w.id, &dst_w);
    mouse_drop_action_stack(&g_window_manager, &src_v, &src_w, &dst_v, &dst_w);
    bool stacked = ANGRY_ALL(dst_n.window_count == 2, dst_n.window_list[1] == 201);
    table_remove(&g_window_manager.window, &src_w.id);
    table_remove(&g_window_manager.window, &dst_w.id);
    ANGRY_ASSERT(stacked, "mouse_drop_action_stack failed to stack source window into target node");
}

ANGRY_TEST(relayoutsScrollDestinationViewAfterMouseSwap)
{
    struct window src_w = { .id = 8171 };
    struct window dst_w = { .id = 8172 };
    struct window other_w = { .id = 8173 };
    struct window_node src_n = { .window_count = 1, .window_list = { 8171 }, .window_order = { 8171 }, .area = { 0, 0, 400, 300 } };
    struct window_node dst_n = { .window_count = 1, .window_list = { 8172 }, .window_order = { 8172 } };
    struct window_node other_n = { .window_count = 1, .window_list = { 8173 }, .window_order = { 8173 } };
    struct window_node dst_root = { .left = &dst_n, .right = &other_n };
    dst_n.parent = other_n.parent = &dst_root;
    struct view src_v = { .sid = space_manager_active_space(), .layout = VIEW_BSP, .root = &src_n };
    struct view dst_v = { .sid = space_manager_active_space(), .layout = VIEW_SCROLL, .root = &dst_root, .flags = VIEW_ENABLE_GAP };
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = other_w.id;

    mouse_drop_action_swap(&g_window_manager, &src_v, &src_n, &src_w, &dst_v, &dst_n, &dst_w);

    float left_w = dst_n.area.w, right_w = other_n.area.w;
    float left_x = dst_n.area.x, right_x = other_n.area.x;
    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("mouse swap must relayout a scroll destination even when source is BSP",
                     dst_n.window_list[0] == 8171,
                     left_w > 0.0f,
                     left_w == right_w,
                     right_x > left_x);
}

ANGRY_TEST(warpsWindowBetweenSiblingsWithMatchingSplitSwappingNodes) {
    struct window_node parent = { .split = SPLIT_X };
    struct window_node src_n = { .parent = &parent, .window_count = 1, .window_list = { 301 }, .window_order = { 301 } };
    struct window_node dst_n = { .parent = &parent, .window_count = 1, .window_list = { 302 }, .window_order = { 302 } };
    struct view src_v = { .sid = 1 };
    struct view dst_v = { .sid = 1 };
    struct window src_w = { .id = 301 };
    struct window dst_w = { .id = 302 };
    mouse_drop_action_warp(&g_window_manager, &src_v, &src_n, &src_w, &dst_v, &dst_n, &dst_w, SPLIT_X, CHILD_FIRST);
    ANGRY_ASSERT_ALL("mouse_drop_action_warp failed to swap siblings with matching split",
                     src_n.window_list[0] == 302,
                     dst_n.window_list[0] == 301);
}

ANGRY_TEST(handlesMouseRightMouseDownConsumingWhenModifierMatches) {
    struct mouse_state ms = { .modifier = MOUSE_MOD_ALT };
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventRightMouseDown, (CGPoint){10, 20}, kCGMouseButtonRight);
    CGEventSetFlags(ev, kCGEventFlagMaskAlternate);
    CGEventRef res = mouse_handler(NULL, kCGEventRightMouseDown, ev, &ms);
    bool consumed = ANGRY_ALL(res == NULL, ms.consume_mouse_click);
    mouse_handler(NULL, kCGEventRightMouseUp, ev, &ms);
    CFRelease(ev);
    ANGRY_ASSERT(consumed, "mouse_handler failed to consume RightMouseDown with matching modifier");
}

ANGRY_TEST(handlesMouseDraggedEventSettingDragDetectedFlag) {
    struct mouse_state ms = {0};
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDragged, (CGPoint){50, 50}, kCGMouseButtonLeft);
    mouse_handler(NULL, kCGEventLeftMouseDragged, ev, &ms);
    CFRelease(ev);
    ANGRY_ASSERT(ms.drag_detected == true, "mouse_handler failed to set drag_detected on mouse dragged");
}

ANGRY_TEST(handlesMouseMovedEventPassingThroughWhenModifierMatches) {
    struct mouse_state ms = { .modifier = MOUSE_MOD_ALT };
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved, (CGPoint){50, 50}, 0);
    CGEventSetFlags(ev, kCGEventFlagMaskAlternate);
    CGEventRef res = mouse_handler(NULL, kCGEventMouseMoved, ev, &ms);
    CFRelease(ev);
    ANGRY_ASSERT(res != NULL, "mouse_handler should pass through MouseMoved when modifier matches");
}

ANGRY_TEST(handlesDockSwipeGestureBeganAndEndedEvents) {
    extern volatile bool __pending_gesture;
    CGEventRef ev = CGEventCreate(NULL);
    CGEventSetIntegerValueField(ev, 55, 30);
    CGEventSetIntegerValueField(ev, 110, 23);
    CGEventSetIntegerValueField(ev, 123, 2);
    CGEventSetIntegerValueField(ev, 132, 1);
    mouse_handler(NULL, 30, ev, &g_mouse_state);
    bool began = __pending_gesture == true;
    CGEventSetIntegerValueField(ev, 132, 4);
    mouse_handler(NULL, 30, ev, &g_mouse_state);
    bool ended = __pending_gesture == false;
    CFRelease(ev);
    ANGRY_ASSERT_ALL("mouse_handler failed to track dock swipe gesture began and ended",
                     began,
                     ended);
}

ANGRY_TEST(endsDockSwipeGestureOnNonMatchingMotion) {
    extern volatile bool __pending_gesture;
    extern volatile uint64_t __pending_gesture_time;
    extern volatile uint64_t __last_gesture_time;
    uint64_t saved_gesture = __last_gesture_time;
    __atomic_store_n(&__pending_gesture, false, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture_time, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&__last_gesture_time, 0, __ATOMIC_RELEASE);

    CGEventRef ev = CGEventCreate(NULL);
    CGEventSetIntegerValueField(ev, 55, 30);
    CGEventSetIntegerValueField(ev, 110, 23);
    CGEventSetIntegerValueField(ev, 123, 1);
    CGEventSetIntegerValueField(ev, 132, 1);
    mouse_handler(NULL, 30, ev, &g_mouse_state);
    bool began = __pending_gesture && __pending_gesture_time != 0;

    __atomic_store_n(&__last_gesture_time, 0, __ATOMIC_RELEASE);
    CGEventSetIntegerValueField(ev, 123, 3);
    CGEventSetIntegerValueField(ev, 132, 4);
    mouse_handler(NULL, 30, ev, &g_mouse_state);
    bool ended = !__pending_gesture;
    bool recorded = __last_gesture_time != 0;

    CFRelease(ev);
    __atomic_store_n(&__last_gesture_time, saved_gesture, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture_time, 0, __ATOMIC_RELEASE);
    ANGRY_ASSERT_ALL("mouse_handler failed to end a pending gesture whose end reports another motion",
                     began,
                     ended,
                     recorded);
}

ANGRY_TEST(expiresPendingGestureOnMouseMovedWhileFfmDisabled) {
    extern volatile bool __pending_gesture;
    extern volatile uint64_t __pending_gesture_time;
    extern volatile uint64_t __last_gesture_time;
    uint64_t saved_gesture = __last_gesture_time;
    __atomic_store_n(&__pending_gesture, true, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture_time, read_os_timer() - read_os_freq() * 4, __ATOMIC_RELEASE);

    struct mouse_state ms = { .modifier = MOUSE_MOD_FN, .ffm_enabled = false };
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved, (CGPoint){50, 50}, 0);
    mouse_handler(NULL, kCGEventMouseMoved, ev, &ms);
    bool cleared = !__atomic_load_n(&__pending_gesture, __ATOMIC_RELAXED);

    CFRelease(ev);
    __atomic_store_n(&__last_gesture_time, saved_gesture, __ATOMIC_RELEASE);
    __atomic_store_n(&__pending_gesture_time, 0, __ATOMIC_RELEASE);
    ANGRY_ASSERT(cleared, "expected mouse movement to expire a stale swipe even while focus follows mouse is disabled");
}

ANGRY_TEST(swapsWindowsAcrossDifferentSpacesUpdatingManagedTable) {
    struct view src_v = { .sid = 1 };
    struct view dst_v = { .sid = 2 };
    struct window src_w = { .id = 401 };
    struct window dst_w = { .id = 402 };
    struct window_node src_n = { .window_count = 1, .window_list = { 401 }, .window_order = { 401 } };
    struct window_node dst_n = { .window_count = 1, .window_list = { 402 }, .window_order = { 402 } };
    table_add(&g_window_manager.window, &src_w.id, &src_w);
    table_add(&g_window_manager.window, &dst_w.id, &dst_w);
    mouse_drop_action_swap(&g_window_manager, &src_v, &src_n, &src_w, &dst_v, &dst_n, &dst_w);
    table_remove(&g_window_manager.window, &src_w.id);
    table_remove(&g_window_manager.window, &dst_w.id);
    ANGRY_ASSERT_ALL("mouse_drop_action_swap failed across different spaces",
                     src_n.window_list[0] == 402,
                     dst_n.window_list[0] == 401);
}

ANGRY_TEST(warpsWindowBetweenSiblingsWithDifferentSplitModifyingParent) {
    struct view *view = view_create(1);
    view->layout = VIEW_BSP;
    view->split_algorithm = SPLIT_ALGO_DWINDLE;
    view_set_flag(view, VIEW_SPLIT_ALGO);
    view->root->area = (struct area) { 0, 0, 800, 400 };
    struct window src_w = { .id = 501 };
    struct window dst_w = { .id = 502 };
    view_add_window_node(view, &src_w);
    view_add_window_node(view, &dst_w);
    struct window_node *src_n = view_find_window_node(view, 501);
    struct window_node *dst_n = view_find_window_node(view, 502);
    mouse_drop_action_warp(&g_window_manager, view, src_n, &src_w, view, dst_n, &dst_w, SPLIT_X, CHILD_SECOND);
    bool ok = view->root->split == SPLIT_X && view->root->split_override &&
              window_node_contains_window(view->root->left, 502) &&
              window_node_contains_window(view->root->right, 501);
    view_destroy(view);
    ANGRY_ASSERT(ok, "mouse_drop_action_warp must keep the requested split override in dwindle");
}

ANGRY_TEST(warpsWindowBetweenSpiralSiblingsKeepingRequestedSplit) {
    struct view *view = view_create(1);
    view->layout = VIEW_BSP;
    view->split_algorithm = SPLIT_ALGO_SPIRAL;
    view_set_flag(view, VIEW_SPLIT_ALGO);
    view->root->area = (struct area) { 0, 0, 800, 400 };
    struct window src_w = { .id = 511 };
    struct window dst_w = { .id = 512 };
    view_add_window_node(view, &src_w);
    view_add_window_node(view, &dst_w);
    struct window_node *src_n = view_find_window_node(view, 511);
    struct window_node *dst_n = view_find_window_node(view, 512);
    mouse_drop_action_warp(&g_window_manager, view, src_n, &src_w, view, dst_n, &dst_w, SPLIT_X, CHILD_SECOND);
    bool ok = view->root->split == SPLIT_X && view->root->split_override &&
              window_node_contains_window(view->root->left, 512) &&
              window_node_contains_window(view->root->right, 511);
    view_destroy(view);
    ANGRY_ASSERT(ok, "mouse_drop_action_warp must keep the requested split override in spiral");
}
ANGRY_TEST(handlesMouseMovedEventPostingEventWhenModifierDiffers) {
    struct mouse_state ms = { .modifier = MOUSE_MOD_ALT };
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved, (CGPoint){50, 50}, 0);
    CGEventRef res = mouse_handler(NULL, kCGEventMouseMoved, ev, &ms);
    CFRelease(ev);
    ANGRY_ASSERT(res != NULL, "mouse_handler failed to process MouseMoved with different modifier");
}

ANGRY_TEST(handlesZoomedNodeOnMouseDropActionStack) {
    struct window src_w = { .id = 601 };
    struct window dst_w = { .id = 602 };
    struct window_node zoom_n = { .area = {{ 0, 0 }, { 1920, 1080 }} };
    struct window_node dst_n = { .window_count = 1, .window_list = { 602 }, .window_order = { 602 }, .zoom = &zoom_n };
    struct view src_v = { .sid = 1, .layout = VIEW_FLOAT };
    struct view dst_v = { .sid = 1, .layout = VIEW_BSP, .root = &dst_n };
    table_add(&g_window_manager.window, &src_w.id, &src_w);
    table_add(&g_window_manager.window, &dst_w.id, &dst_w);
    mouse_drop_action_stack(&g_window_manager, &src_v, &src_w, &dst_v, &dst_w);
    bool stacked = ANGRY_ALL(dst_n.window_count == 2, dst_n.window_list[1] == 601);
    table_remove(&g_window_manager.window, &src_w.id);
    table_remove(&g_window_manager.window, &dst_w.id);
    ANGRY_ASSERT(stacked, "mouse_drop_action_stack failed on zoomed destination node");
}

ANGRY_TEST(dropsStackIndicatorOfNodeLeftWithOneWindowAfterMouseSwap) {
    bool saved_indicator = g_window_manager.stack_indicator;
    g_window_manager.stack_indicator = true;

    // NOTE: no window server window has this id, so releasing it is a no-op.
    struct window_node root = { .split = SPLIT_Y };
    struct window_node left = { .parent = &root, .window_count = 2, .window_list = { 1101, 1102 }, .window_order = { 1101, 1102 }, .stack_indicator = { .id = 0xfffffff0 } };
    struct window_node right = { .parent = &root, .window_count = 1, .window_list = { 1103 }, .window_order = { 1103 } };
    root.left = &left;
    root.right = &right;
    struct view view = { .sid = 0xfffffff0, .layout = VIEW_BSP, .root = &root };
    struct window src_w = { .id = 1101 };
    struct window dst_w = { .id = 1103 };

    mouse_drop_action_swap(&g_window_manager, &view, &left, &src_w, &view, &right, &dst_w);
    g_window_manager.stack_indicator = saved_indicator;

    ANGRY_ASSERT_ALL("mouse_drop_action_swap must drop the indicator of the node the stack moved away from",
                     left.window_count == 1,
                     left.stack_indicator.id == 0);
}

ANGRY_TEST(refreshesEveryStackIndicatorInViewAfterMouseWarp) {
    bool saved_indicator = g_window_manager.stack_indicator;
    g_window_manager.stack_indicator = false;

    //
    // NOTE: With stack_indicator off any refresh drops an indicator, so the
    // bystander stack, which the warp itself never touches, keeps its stale
    // indicator unless the warp refreshes the whole view.
    //

    struct window_node root = { .split = SPLIT_Y };
    struct window_node branch = { .parent = &root, .split = SPLIT_X };
    struct window_node left = { .parent = &root, .window_count = 2, .window_list = { 1201, 1202 }, .window_order = { 1201, 1202 } };
    struct window_node top = { .parent = &branch, .window_count = 1, .window_list = { 1203 }, .window_order = { 1203 }, .insert_dir = STACK };
    struct window_node bystander = { .parent = &branch, .window_count = 2, .window_list = { 1204, 1205 }, .window_order = { 1204, 1205 }, .stack_indicator = { .id = 0xfffffff1 } };
    root.left = &left;
    root.right = &branch;
    branch.left = &top;
    branch.right = &bystander;
    struct view view = { .sid = 0xfffffff0, .layout = VIEW_BSP, .root = &root };
    struct window src_w = { .id = 1201 };
    struct window dst_w = { .id = 1203 };

    mouse_drop_action_warp(&g_window_manager, &view, &left, &src_w, &view, &top, &dst_w, SPLIT_Y, CHILD_SECOND);
    window_manager_remove_managed_window(&g_window_manager, src_w.id);
    g_window_manager.stack_indicator = saved_indicator;

    ANGRY_ASSERT_ALL("mouse_drop_action_warp must refresh the indicators of every stack in the view",
                     top.window_count == 2,
                     bystander.stack_indicator.id == 0);
}

ANGRY_TEST(avoidsDuplicateCapturesWhenWarpingInSameView)
{
    uint64_t sid = 0x7E575040ULL;
    struct application app = { .pid = 4440, .ref = AXUIElementCreateApplication(getpid()) };
    struct window a = { .id = 94101, .application = &app, .ref = AXUIElementCreateApplication(getpid()) };
    struct window b = { .id = 94102, .application = &app, .ref = AXUIElementCreateApplication(getpid()) };
    struct window c = { .id = 94103, .application = &app, .ref = AXUIElementCreateApplication(getpid()) };
    struct window d = { .id = 94104, .application = &app, .ref = AXUIElementCreateApplication(getpid()) };
    a.id_ptr = &a.id; b.id_ptr = &b.id; c.id_ptr = &c.id; d.id_ptr = &d.id;

    struct window_node *root = calloc(1, sizeof(struct window_node));
    struct window_node *left = calloc(1, sizeof(struct window_node));
    struct window_node *right = calloc(1, sizeof(struct window_node));
    struct window_node *na = calloc(1, sizeof(struct window_node));
    struct window_node *nd = calloc(1, sizeof(struct window_node));
    struct window_node *nb = calloc(1, sizeof(struct window_node));
    struct window_node *nc = calloc(1, sizeof(struct window_node));
    *na = (struct window_node) { .parent = left, .window_count = 1, .window_list = { a.id }, .window_order = { a.id } };
    *nd = (struct window_node) { .parent = left, .window_count = 1, .window_list = { d.id }, .window_order = { d.id } };
    *nb = (struct window_node) { .parent = right, .window_count = 1, .window_list = { b.id }, .window_order = { b.id } };
    *nc = (struct window_node) { .parent = right, .window_count = 1, .window_list = { c.id }, .window_order = { c.id } };
    root->split = SPLIT_X;
    root->ratio = 0.5f;
    root->left = left;
    root->right = right;
    left->parent = root;
    right->parent = root;
    left->split = SPLIT_Y;
    left->ratio = 0.5f;
    left->left = na;
    left->right = nd;
    right->split = SPLIT_Y;
    right->ratio = 0.5f;
    right->left = nb;
    right->right = nc;

    struct view view = { .sid = sid, .root = root, .layout = VIEW_BSP, .auto_balance = SPLIT_NONE };
    view_update(&view);

    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);
    table_add(&g_window_manager.window, &c.id, &c);
    table_add(&g_window_manager.window, &d.id, &d);

    bool saved_ax_read = g_mock_ax_read;
    float saved_duration = g_window_manager.window_animation_duration;
    bool saved_constraints = g_space_manager.window_size_constraints;
    g_mock_ax_read = true;
    g_window_manager.window_animation_duration = 0.0f;
    g_space_manager.window_size_constraints = false;
    int writes_before = g_mock_ax_write_count;

    mouse_drop_action_warp(&g_window_manager, &view, na, &a, &view, nb, &b, SPLIT_Y, CHILD_SECOND);
    int writes = g_mock_ax_write_count - writes_before;
    bool a_present = view_find_window_node(&view, a.id) != NULL;
    bool b_present = view_find_window_node(&view, b.id) != NULL;

    g_mock_ax_read = saved_ax_read;
    g_window_manager.window_animation_duration = saved_duration;
    g_space_manager.window_size_constraints = saved_constraints;

    window_node_destroy(root);
    table_remove(&g_window_manager.managed_window, &a.id);
    table_remove(&g_window_manager.managed_window, &b.id);
    table_remove(&g_window_manager.managed_window, &c.id);
    table_remove(&g_window_manager.managed_window, &d.id);
    table_remove(&g_window_manager.window, &a.id);
    table_remove(&g_window_manager.window, &b.id);
    table_remove(&g_window_manager.window, &c.id);
    table_remove(&g_window_manager.window, &d.id);
    CFRelease(a.ref); CFRelease(b.ref); CFRelease(c.ref); CFRelease(d.ref);
    CFRelease(app.ref);

    ANGRY_ASSERT_ALL("same-view warp must capture each window once",
                     a_present,
                     b_present,
                     writes == 12);
}

ANGRY_TEST(reenablesMouseTapWhileTrusted)
{
    struct mouse_state state = {0};
    CGEventRef event = CGEventCreate(NULL);
    CGEventRef result = mouse_handler(NULL, kCGEventTapDisabledByTimeout, event, &state);
    bool passed_on = result == event;
    CFRelease(event);
    ANGRY_ASSERT(passed_on, "expected a trusted yabai to keep running and pass the event on when its tap timed out");
}

ANGRY_TEST(checksAllApplicationsTrustWithPromptAtStartup)
{
    bool has_target_api = dlsym(RTLD_DEFAULT, "kAXTrustedCheckOptionTargetBundleIdentifier") &&
                          dlsym(RTLD_DEFAULT, "kAXTrustedCheckTargetAllApplications");
    bool trusted = ax_privilege();
    ANGRY_ASSERT_ALL("ax_privilege must prompt and request all-applications trust when supported",
                     trusted,
                     g_mock_ax_trusted_calls == 1,
                     g_mock_ax_last_prompt == true,
                     g_mock_ax_last_target_all == has_target_api);
}

ANGRY_TEST(checksAllApplicationsTrustWithoutPromptOnMouseTap)
{
    bool has_target_api = dlsym(RTLD_DEFAULT, "kAXTrustedCheckOptionTargetBundleIdentifier") &&
                          dlsym(RTLD_DEFAULT, "kAXTrustedCheckTargetAllApplications");
    bool trusted = ax_is_trusted(false);
    ANGRY_ASSERT_ALL("ax_is_trusted(false) must check all-applications trust without prompting",
                     trusted,
                     g_mock_ax_trusted_calls == 1,
                     g_mock_ax_last_prompt == false,
                     g_mock_ax_last_target_all == has_target_api);
}

ANGRY_TEST(triggersEdgePushAfterCrossingThresholdAndRespectsCooldown)
{
    struct mouse_state ms = {0};
    CGRect bounds = CGRectMake(0, 0, 1512, 982);
    CGPoint right = CGPointMake(1511, 500);

    int r1 = mouse_edge_push_step(&ms, right, 30.0f, bounds, false, false, 1000);
    int r2 = mouse_edge_push_step(&ms, right, 35.0f, bounds, false, false, 1020);
    int r3 = mouse_edge_push_step(&ms, right, 80.0f, bounds, false, false, 1100);
    int r4 = mouse_edge_push_step(&ms, right, 65.0f, bounds, false, false, 1400);
    // Moving away past re-arm distance clears cooldown immediately.
    mouse_edge_push_step(&ms, CGPointMake(1450, 500), -40.0f, bounds, false, false, 1420);
    int r5 = mouse_edge_push_step(&ms, right, 65.0f, bounds, false, false, 1450);

    ANGRY_ASSERT_ALL("expected edge push to trigger once over threshold, hold during cooldown, and re-arm after cooldown or moving inward",
                     r1 == 0,
                     r2 == 1,
                     r3 == 0,
                     r4 == 1,
                     r5 == 1);
}

ANGRY_TEST(ignoresEdgePushInCornersAndBesideNeighborDisplay)
{
    struct mouse_state ms = {0};
    CGRect bounds = CGRectMake(0, 0, 1512, 982);

    int top_corner = mouse_edge_push_step(&ms, CGPointMake(0, 10), -100.0f, bounds, false, false, 1000);
    int bot_corner = mouse_edge_push_step(&ms, CGPointMake(1511, 970), 100.0f, bounds, false, false, 1020);
    int left_neighbor = mouse_edge_push_step(&ms, CGPointMake(0, 500), -100.0f, bounds, true, false, 1040);
    int right_neighbor = mouse_edge_push_step(&ms, CGPointMake(1511, 500), 100.0f, bounds, false, true, 1060);
    // Partial push followed by timeout resets accumulation.
    int before_timeout = mouse_edge_push_step(&ms, CGPointMake(0, 500), -40.0f, bounds, false, false, 1100);
    int after_timeout  = mouse_edge_push_step(&ms, CGPointMake(0, 500), -40.0f, bounds, false, false, 1500);
    int left_trigger   = mouse_edge_push_step(&ms, CGPointMake(0, 500), -30.0f, bounds, false, false, 1520);

    ANGRY_ASSERT_ALL("expected corner deadzones, adjacent displays, and pause timeouts to prevent false edge switches",
                     top_corner == 0,
                     bot_corner == 0,
                     left_neighbor == 0,
                     right_neighbor == 0,
                     before_timeout == 0,
                     after_timeout == 0,
                     left_trigger == -1);
}
