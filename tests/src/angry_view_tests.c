#include <ApplicationServices/ApplicationServices.h>
#include "../../src/view.h"

ANGRY_TEST(identifiesLeftChildInBinaryTreeHierarchy) {
    struct window_node parent = {0};
    struct window_node child = { .parent = &parent };
    parent.left = &child;
    bool left = window_node_is_left_child(&child);
    ANGRY_ASSERT(left, "window_node_is_left_child returned false for left child");
}

ANGRY_TEST(equalizesBspNodeRatioAcrossSpecifiedSplitAxis) {
    struct view view = { .layout = VIEW_BSP, .split_algorithm = SPLIT_ALGO_GOLDEN };
    view_set_flag(&view, VIEW_SPLIT_ALGO);
    struct window_node node = { .split = SPLIT_Y, .ratio = 0.8f };
    g_space_manager.split_ratio = 0.5f;
    window_node_equalize(&node, SPLIT_Y);
    bool cleared = node.ratio == 0.0f;
    bool golden = fabs(window_node_get_ratio(&view, &node) - 0.618f) < 0.001f;
    view.split_algorithm = SPLIT_ALGO_SPIRAL;
    bool spiral = fabs(window_node_get_ratio(&view, &node) - 0.5f) < 0.001f;
    struct window_node stale = { .split = SPLIT_X, .ratio = 0.7f };
    window_node_equalize(&stale, SPLIT_Y);
    bool stale_cleared = stale.ratio == 0.0f;
    ANGRY_ASSERT_ALL("window_node_equalize must clear cached ratio so algorithm defaults apply",
                     cleared,
                     golden,
                     spiral,
                     stale_cleared);
}

ANGRY_TEST(locatesIndexOfWindowInWindowNodeList) {
    struct window_node node = { .window_count = 3, .window_list = { 101, 202, 303 } };
    int idx = window_node_index_of_window(&node, 202);
    ANGRY_ASSERT(idx == 1, "window_node_index_of_window returned incorrect index");
}

ANGRY_TEST(clearsZoomNodeRecursivelyFromBspSubtree) {
    struct window_node zoom_n = {0};
    struct window_node node = { .zoom = &zoom_n };
    window_node_clear_zoom(&node);
    ANGRY_ASSERT(node.zoom == NULL, "window_node_clear_zoom failed to clear zoom pointer");
}

ANGRY_TEST(locatesLastLeafNodeInDeepBspTree) {
    struct window_node left = {0}, right = {0};
    struct window_node root = { .left = &left, .right = &right };
    struct window_node *last = window_node_find_last_leaf(&root);
    ANGRY_ASSERT(last == &right, "window_node_find_last_leaf failed to return rightmost leaf");
}

ANGRY_TEST(locatesPreviousLeafNodeInBspTree) {
    struct window_node left = {0}, right = {0};
    struct window_node root = { .left = &left, .right = &right };
    left.parent = &root; right.parent = &root;
    struct window_node *prev = window_node_find_prev_leaf(&right);
    ANGRY_ASSERT(prev == &left, "window_node_find_prev_leaf failed to return left sibling");
}

ANGRY_TEST(returnsNullWhenSearchingDirectionalNodeOnInvalidSpace) {
    struct view v = { .sid = 0 };
    struct window_node src = {0};
    struct window_node *target = view_find_window_node_in_direction(&v, &src, DIR_EAST);
    ANGRY_ASSERT(target == NULL, "view_find_window_node_in_direction should return NULL for invalid space");
}

ANGRY_TEST(selectsZoomedWindowAtItsVisibleAreaAndSkipsOccludedSiblings)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y };
    struct window_node parent = { .parent = &root, .area = { 0, 0, 500, 600 }, .split = SPLIT_Y };
    struct window_node first = { .parent = &parent, .area = { 0, 0, 250, 600 }, .window_count = 1, .window_list = { 8101 }, .window_order = { 8101 }, .zoom = &parent };
    struct window_node sibling = { .parent = &parent, .area = { 250, 0, 250, 600 }, .window_count = 1, .window_list = { 8102 }, .window_order = { 8102 } };
    struct window_node third = { .parent = &root, .area = { 500, 0, 500, 600 }, .window_count = 1, .window_list = { 8103 }, .window_order = { 8103 } };
    parent.left = &first; parent.right = &sibling;
    root.left = &parent; root.right = &third;
    struct view view = { .layout = VIEW_BSP, .root = &root };

    uint32_t window_list[] = { 8102, 8101, 8103 };
    struct window_node *target = view_find_window_node_in_direction_with_window_list(&view, &third, DIR_WEST, window_list, array_count(window_list));
    bool sibling_occluded = window_node_is_occluded_by_zoom(&view, &sibling);
    bool zoomed_visible = !window_node_is_occluded_by_zoom(&view, &first);

    ANGRY_ASSERT_ALL("expected a zoomed window to cover its sibling and be found at its zoomed area",
                     target == &first,
                     sibling_occluded,
                     zoomed_visible);
}

ANGRY_TEST(findsFullscreenZoomedWindowAndLeavesItByItsOwnTile)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y };
    struct window_node left = { .parent = &root, .area = { 0, 0, 500, 600 }, .window_count = 1, .window_list = { 8111 }, .window_order = { 8111 }, .zoom = &root };
    struct window_node right = { .parent = &root, .area = { 500, 0, 500, 600 }, .window_count = 1, .window_list = { 8112 }, .window_order = { 8112 } };
    root.left = &left; root.right = &right;
    struct view view = { .layout = VIEW_BSP, .root = &root };

    uint32_t window_list[] = { 8111, 8112 };
    struct window_node *to_zoomed = view_find_window_node_in_direction_with_window_list(&view, &right, DIR_WEST, window_list, array_count(window_list));
    struct window_node *from_zoomed = view_find_window_node_in_direction_with_window_list(&view, &left, DIR_EAST, window_list, array_count(window_list));
    struct window_node *beyond_edge = view_find_window_node_in_direction_with_window_list(&view, &left, DIR_WEST, window_list, array_count(window_list));

    ANGRY_ASSERT_ALL("expected a fullscreen zoomed window to be found from another window and to be left towards the neighbour of its tile",
                     to_zoomed == &left,
                     from_zoomed == &right,
                     beyond_edge == NULL);
}

ANGRY_TEST(prefersVisibleNeighbourOfParentZoomedWindow)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y };
    struct window_node left = { .parent = &root, .area = { 0, 0, 500, 600 }, .window_count = 1, .window_list = { 8141 }, .window_order = { 8141 } };
    struct window_node pair = { .parent = &root, .area = { 500, 0, 500, 600 }, .split = SPLIT_Y };
    struct window_node inner = { .parent = &pair, .area = { 500, 0, 250, 600 }, .window_count = 1, .window_list = { 8142 }, .window_order = { 8142 } };
    struct window_node outer = { .parent = &pair, .area = { 750, 0, 250, 600 }, .window_count = 1, .window_list = { 8143 }, .window_order = { 8143 }, .zoom = &pair };
    root.left = &left; root.right = &pair; pair.left = &inner; pair.right = &outer;
    struct view view = { .layout = VIEW_BSP, .root = &root };

    uint32_t window_list[] = { 8141, 8142, 8143 };
    struct window_node *visible = view_find_window_node_in_direction_with_window_list(&view, &outer, DIR_WEST, window_list, array_count(window_list));

    outer.zoom = NULL; inner.zoom = &pair;
    struct window_node *covered = view_find_window_node_in_direction_with_window_list(&view, &inner, DIR_EAST, window_list, array_count(window_list));

    ANGRY_ASSERT_ALL("expected a visible neighbour to win over a covered one, and the covered one to be found when it is the only one",
                     visible == &left,
                     covered == &outer);
}

ANGRY_TEST(keepsScrollColumnsNavigableThroughZoomedColumn)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y };
    struct window_node left = { .parent = &root, .area = { 0, 0, 500, 600 }, .window_count = 1, .window_list = { 8121 }, .window_order = { 8121 }, .zoom = &root };
    struct window_node right = { .parent = &root, .area = { 500, 0, 500, 600 }, .window_count = 1, .window_list = { 8122 }, .window_order = { 8122 } };
    root.left = &left; root.right = &right;
    struct view view = { .layout = VIEW_SCROLL, .root = &root };

    uint32_t window_list[] = { 8121, 8122 };
    struct window_node *east = view_find_window_node_in_direction_with_window_list(&view, &left, DIR_EAST, window_list, array_count(window_list));
    struct window_node *west = view_find_window_node_in_direction_with_window_list(&view, &right, DIR_WEST, window_list, array_count(window_list));

    ANGRY_ASSERT_ALL("expected scroll columns to stay reachable in both directions while one is zoomed",
                     east == &right,
                     west == &left);
}

ANGRY_TEST(treatsAccordionZoomAsCoveringLayoutOnlyWhileShown)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y };
    struct window_node left = { .parent = &root, .area = { 0, 0, 500, 600 }, .placed = { 0, 0, 1000, 600 }, .is_placed = true, .is_zoomed = true, .window_count = 1, .window_list = { 8131 }, .window_order = { 8131 }, .zoom = &root };
    struct window_node right = { .parent = &root, .area = { 500, 0, 500, 600 }, .placed = { 500, 0, 500, 600 }, .is_placed = true, .window_count = 1, .window_list = { 8132 }, .window_order = { 8132 } };
    root.left = &left; root.right = &right;
    struct view view = { .layout = VIEW_ACCORDION, .root = &root };

    uint32_t window_list[] = { 8131, 8132 };
    struct window_node *to_zoom = view_find_window_node_in_direction_with_window_list(&view, &right, DIR_WEST, window_list, array_count(window_list));
    struct window_node *from_zoom = view_find_window_node_in_direction_with_window_list(&view, &left, DIR_EAST, window_list, array_count(window_list));

    left.is_zoomed = false;
    struct window_node *east = view_find_window_node_in_direction_with_window_list(&view, &left, DIR_EAST, window_list, array_count(window_list));
    struct window_node *west = view_find_window_node_in_direction_with_window_list(&view, &right, DIR_WEST, window_list, array_count(window_list));

    ANGRY_ASSERT_ALL("expected an accordion zoom to be found and left in both directions, shown or not",
                     to_zoom == &left,
                     from_zoom == &right,
                     east == &right,
                     west == &left);
}

ANGRY_TEST(allocatesAndPopulatesWindowListFromLeafNodes) {
    struct window_node node = { .window_count = 2, .window_list = { 401, 402 } };
    struct view v = { .root = &node };
    int count = 0;
    uint32_t *list = view_find_window_list(&v, &count);
    ANGRY_ASSERT_ALL("view_find_window_list failed to populate window list",
                     count == 2,
                     list[0] == 401,
                     list[1] == 402);
}

ANGRY_TEST(evaluatesViewIsInvalidWhenValidFlagIsUnset) {
    struct view v = { .flags = 0 };
    bool inv = view_is_invalid(&v);
    ANGRY_ASSERT(inv == true, "view_is_invalid must return true when VIEW_IS_VALID flag is missing");
}

ANGRY_TEST(marksViewDirtyWhenFlushingInvisibleSpace) {
    struct view v = { .sid = 0 };
    view_flush(&v);
    bool dirty = view_is_dirty(&v);
    ANGRY_ASSERT(dirty, "view_flush failed to mark invisible space view as dirty");
}

ANGRY_TEST(serializesBspViewPropertiesToJsonStream) {
    struct view v = { .sid = 501, .layout = VIEW_BSP, .uuid = CFSTR("view-test-uuid") };
    char buf[2048] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    view_serialize(f, &v, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("view_serialize failed to emit complete JSON",
                     strstr(buf, "\"id\":501"),
                     strstr(buf, "\"type\":\"bsp\""));
}

ANGRY_TEST(clearsViewRootTreeAndResetsNodeDimensions) {
    struct window_node root = {0};
    struct view v = { .sid = space_manager_active_space(), .root = &root };
    view_clear(&v);
    ANGRY_ASSERT(v.root->window_count == 0, "view_clear failed to reset root node");
}

ANGRY_TEST(displaysAndDestroysInsertFeedbackWindow) {
    struct window_node node = { .area = {{ 100, 100 }, { 300, 300 }}, .window_order = { 1 }, .insert_dir = STACK };
    insert_feedback_show(&node);
    bool showed = node.feedback_window.id != 0;
    insert_feedback_destroy(&node);
    bool destroyed = node.feedback_window.id == 0;
    ANGRY_ASSERT_ALL("insert_feedback failed to create and destroy feedback window",
                     showed,
                     destroyed);
}

ANGRY_TEST(movesInsertFeedbackEntryToNewFrontWindowOfStack) {
    struct window_node node = { .area = {{ 100, 100 }, { 300, 300 }}, .window_count = 1, .window_list = { 7101 }, .window_order = { 7101 }, .insert_dir = STACK };
    insert_feedback_show(&node);
    struct window w = { .id = 7102 };
    view_stack_window_node(&node, &w);
    uint32_t old_front = 7101, new_front = 7102;
    bool moved = table_find(&g_window_manager.insert_feedback, &new_front) == &node;
    bool cleared = table_find(&g_window_manager.insert_feedback, &old_front) == NULL;
    insert_feedback_destroy(&node);
    bool removed = table_find(&g_window_manager.insert_feedback, &new_front) == NULL;
    ANGRY_ASSERT_ALL("insert_feedback entry did not follow the new front window of the stack",
                     moved,
                     cleared,
                     removed);
}

ANGRY_TEST(handsInsertFeedbackEntryToParentWhenSiblingIsRemoved) {
    struct view *view = view_create(998);
    view->layout = VIEW_BSP;
    struct window w1 = { .id = 7201 };
    struct window w2 = { .id = 7202 };
    view_add_window_node(view, &w1);
    view_add_window_node(view, &w2);
    struct window_node *node = view_find_window_node(view, w2.id);
    node->insert_dir = STACK;
    insert_feedback_show(node);
    view_remove_window_node(view, &w1);
    bool handed = table_find(&g_window_manager.insert_feedback, &w2.id) == view->root;
    insert_feedback_destroy(view->root);
    bool removed = table_find(&g_window_manager.insert_feedback, &w2.id) == NULL;
    view_destroy(view);
    ANGRY_ASSERT_ALL("insert_feedback entry still pointed at the freed sibling node",
                     handed,
                     removed);
}

//
// NOTE: a node keeps its windows in arrays of NODE_MAX_WINDOW_COUNT entries.
// A space with a stack layout is a single node, so the window after the last
// one that fits used to be written past the end of those arrays.
//
ANGRY_TEST(leavesFullStackLayoutUntouchedWhenOneMoreWindowArrives)
{
    struct view *view = view_create(999);
    view->layout = VIEW_STACK;
    struct window windows[NODE_MAX_WINDOW_COUNT + 1];
    for (int i = 0; i <= NODE_MAX_WINDOW_COUNT; ++i) windows[i] = (struct window) { .id = 5000 + i };
    for (int i = 0; i < NODE_MAX_WINDOW_COUNT; ++i) view_add_window_node(view, &windows[i]);
    struct window *extra = &windows[NODE_MAX_WINDOW_COUNT];
    struct window_node *node = view_add_window_node(view, extra);
    bool kept = ANGRY_ALL((node == NULL),
                          (view->root->window_count == NODE_MAX_WINDOW_COUNT),
                          (!window_node_contains_window(view->root, extra->id)),
                          (view->root->window_order[0] == windows[NODE_MAX_WINDOW_COUNT - 1].id));
    view_destroy(view);
    ANGRY_ASSERT(kept, "a window past the capacity of a stack layout must not be added to its node");
}

ANGRY_TEST(tilesWindowBesideFullStackInsteadOfStackingOntoIt)
{
    struct view *view = view_create(999);
    view->layout = VIEW_BSP;
    struct window windows[NODE_MAX_WINDOW_COUNT];
    for (int i = 0; i < NODE_MAX_WINDOW_COUNT; ++i) windows[i] = (struct window) { .id = 6000 + i };
    view_add_window_node(view, &windows[0]);
    for (int i = 1; i < NODE_MAX_WINDOW_COUNT; ++i) view_stack_window_node(view->root, &windows[i]);
    view->root->insert_dir = STACK;
    view->insertion_point = windows[0].id;
    struct window extra = { .id = 6100 };
    view_add_window_node(view, &extra);
    struct window_node *stack = view_find_window_node(view, windows[0].id);
    struct window_node *tile = view_find_window_node(view, extra.id);
    bool beside = ANGRY_ALL((stack != NULL),
                            (tile != NULL),
                            (stack != tile),
                            (stack->window_count == NODE_MAX_WINDOW_COUNT),
                            (tile->window_count == 1));
    view_destroy(view);
    ANGRY_ASSERT(beside, "a window meant for a full stack must get a tile of its own next to it");
}

ANGRY_TEST(leavesWindowOutOfLayoutWhenTilingOnFullStackSpace)
{
    uint64_t sid = 0xBE5C0001;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_STACK;
    struct application app = { .pid = 4400, .name = "stack_app" };
    struct window windows[NODE_MAX_WINDOW_COUNT + 1];
    for (int i = 0; i <= NODE_MAX_WINDOW_COUNT; ++i) windows[i] = (struct window) { .id = 7000 + i, .application = &app };
    for (int i = 0; i < NODE_MAX_WINDOW_COUNT; ++i) space_manager_tile_window_on_space(&g_space_manager, &windows[i], sid);
    struct window *extra = &windows[NODE_MAX_WINDOW_COUNT];
    struct view *result = space_manager_tile_window_on_space(&g_space_manager, extra, sid);
    bool left_out = ANGRY_ALL((result == view),
                              (view_find_window_node(view, extra->id) == NULL),
                              (view->root->window_count == NODE_MAX_WINDOW_COUNT));
    for (int i = NODE_MAX_WINDOW_COUNT - 1; i >= 0; --i) space_manager_untile_window(view, &windows[i]);
    ANGRY_ASSERT(left_out, "tiling a window on a full stack space must leave it out of the layout instead of failing");
}

//
// NOTE: three windows in a view whose tree is built by hand, so the scroll and
// accordion layout math runs without a display, a space or the real windows of
// the session. The column layout is [(first second) third] over an area of
// 1000x600 with a gap of 10, which gives columns of 500 and a step of 510.
//
struct angry_three_columns
{
    struct window_node root, branch, first, second, third;
    struct view view;
};

static void angry_three_columns_begin(struct angry_three_columns *cols, enum view_type layout)
{
    cols->first  = (struct window_node) { .parent = &cols->branch, .window_count = 1 };
    cols->second = (struct window_node) { .parent = &cols->branch, .window_count = 1 };
    cols->branch = (struct window_node) { .parent = &cols->root, .left = &cols->first, .right = &cols->second };
    cols->third  = (struct window_node) { .parent = &cols->root, .window_count = 1 };
    cols->root   = (struct window_node) { .area = { 0, 0, 1000, 600 }, .left = &cols->branch, .right = &cols->third };

    cols->first.window_list[0]  = cols->first.window_order[0]  = 8101;
    cols->second.window_list[0] = cols->second.window_order[0] = 8102;
    cols->third.window_list[0]  = cols->third.window_order[0]  = 8103;

    cols->view = (struct view) { .layout = layout, .root = &cols->root, .window_gap = 10, .flags = VIEW_ENABLE_GAP };
    g_window_manager.scroll_peek_width = 0;
}

ANGRY_TEST(tilesScrollColumnsWithConfiguredWidthAndGap)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    float saved_width    = g_window_manager.scroll_column_width;
    bool saved_reversed  = g_window_manager.scroll_reversed;
    g_window_manager.focused_window_id = 8101;
    g_window_manager.scroll_column_width = 0.5f;
    g_window_manager.scroll_reversed = false;

    window_node_update(&cols.view, &cols.root);

    float first_x = cols.first.area.x, second_x = cols.second.area.x, third_x = cols.third.area.x;
    float width = cols.first.area.w, height = cols.first.area.h;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_column_width = saved_width;
    g_window_manager.scroll_reversed = saved_reversed;

    ANGRY_ASSERT_ALL("scroll layout did not place the two columns and the gap between them on exactly the root width",
                     first_x == 0.0f,
                     second_x == 505.0f,
                     third_x == 1010.0f,
                     width == 495.0f,
                     height == 600.0f);
}

ANGRY_TEST(scrollsFocusedColumnIntoView)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8103;

    window_node_update(&cols.view, &cols.root);

    float offset = cols.view.scroll_offset;
    float third_x = cols.third.area.x;
    float first_x = cols.first.area.x;

    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("scroll layout did not scroll the last focused column to the right edge",
                     offset == 505.0f,
                     third_x == 505.0f,
                     first_x == -505.0f);
}

ANGRY_TEST(tellsWindowPulledToDisplayEdgeFromMovedWindow)
{
    CGRect bounds = CGRectMake(1800, 0, 1000, 800);
    CGRect left   = CGRectMake(1800, 64, 500, 700);
    CGRect right  = CGRectMake(2300, 64, 500, 700);
    CGRect middle = CGRectMake(1950, 64, 500, 700);

    ANGRY_ASSERT_ALL("only a window that was past an edge of the display and is now exactly at it was pulled back",
                     is_pulled_to_display_edge(bounds, 1400, left),
                     is_pulled_to_display_edge(bounds, 2700, right),
                     !is_pulled_to_display_edge(bounds, 1400, right),
                     !is_pulled_to_display_edge(bounds, 1400, middle),
                     !is_pulled_to_display_edge(bounds, 1824, left));
}

ANGRY_TEST(movesScrollColumnsAlongWithFingers)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);
    cols.view.scroll_offset = 0;

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8101;

    view_scroll_track(&cols.view, 120);
    window_node_update(&cols.view, &cols.root);
    float first_x = cols.first.area.x, second_x = cols.second.area.x;

    view_scroll_track(&cols.view, 5000);
    float end_offset = cols.view.scroll_offset;

    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("the row must follow the fingers, not the focused column, and stop at its end",
                     first_x == -120.0f,
                     second_x == 385.0f,
                     end_offset == 505.0f);
}

ANGRY_TEST(settlesScrollColumnsAtNearestColumnOrNextOneAfterFlick)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    bool saved_snap = g_window_manager.mouse_scroll_snap;
    g_window_manager.mouse_scroll_snap = true;

    cols.view.scroll_offset = 0;
    view_scroll_track(&cols.view, 120);
    view_scroll_settle(&cols.view, 0);
    float back_offset = cols.view.scroll_offset;

    view_scroll_track(&cols.view, 300);
    view_scroll_settle(&cols.view, 0);
    float near_offset = cols.view.scroll_offset;

    view_scroll_track(&cols.view, -20);
    view_scroll_settle(&cols.view, -400);
    float flick_offset = cols.view.scroll_offset;
    g_window_manager.mouse_scroll_snap = saved_snap;

    ANGRY_ASSERT_ALL("the row must come to rest at the start of a column",
                     back_offset == 0.0f,
                     near_offset == 505.0f,
                     flick_offset == 0.0f);
}

ANGRY_TEST(movesNextAccordionWindowUpAlongWithFingers)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8101;

    window_node_update(&cols.view, &cols.root);
    float second_down = cols.second.placed.y, third_down = cols.third.placed.y;

    view_scroll_catch(&cols.view);
    view_scroll_track(&cols.view, 100);
    float second_y = cols.second.placed.y, third_y = cols.third.placed.y;
    uint32_t first_below = cols.first.order_below;

    uint32_t back_id = view_scroll_settle(&cols.view, 0);
    float second_back = cols.second.placed.y;

    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("only the next window must move up over the expanded one, and go back if it did not get far",
                     second_y == second_down - 100.0f,
                     third_y == third_down,
                     first_below == 8102,
                     back_id == 0,
                     second_back == second_down);
}

ANGRY_TEST(expandsAccordionWindowScrolledToBeforeItHasFocus)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8101;

    window_node_update(&cols.view, &cols.root);
    view_scroll_catch(&cols.view);
    view_scroll_track(&cols.view, 40);
    uint32_t next_id = view_scroll_settle(&cols.view, 400);
    float third_down = cols.third.placed.y;
    float second_up  = cols.second.placed.y;

    window_node_update(&cols.view, &cols.root);
    float second_kept = cols.second.placed.y;

    g_window_manager.focused_window_id = 8102;
    window_node_update(&cols.view, &cols.root);
    float second_focused = cols.second.placed.y, third_focused = cols.third.placed.y;

    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("a flick must expand the next window, and focus arriving later must change nothing",
                     next_id == 8102,
                     second_up < third_down,
                     second_kept == second_up,
                     second_focused == second_up,
                     third_focused == third_down);
}

ANGRY_TEST(leavesScrollColumnsWhereTheyRollToWithoutSnap)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);
    bool saved_snap = g_window_manager.mouse_scroll_snap;
    g_window_manager.mouse_scroll_snap = false;

    cols.view.scroll_offset = 0;
    view_scroll_track(&cols.view, 120);
    view_scroll_settle(&cols.view, 0);
    float rest_offset = cols.view.scroll_offset;

    view_scroll_settle(&cols.view, 500);
    float roll_offset = cols.view.scroll_offset;

    view_scroll_settle(&cols.view, 9000);
    float end_offset = cols.view.scroll_offset;
    g_window_manager.mouse_scroll_snap = saved_snap;

    ANGRY_ASSERT_ALL("without mouse_scroll_snap the row must stay where it stops, but not go past its end",
                     rest_offset == 120.0f,
                     roll_offset == 270.0f,
                     end_offset == 505.0f);
}

ANGRY_TEST(clampsScrollOffsetPastFirstAndLastColumn)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);
    cols.view.scroll_offset = 0;

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8101;

    view_scroll_by(&cols.view, 10);
    float right_offset = cols.view.scroll_offset;
    float third_x = cols.third.area.x;

    view_scroll_by(&cols.view, -10);
    float left_offset = cols.view.scroll_offset;
    float first_x = cols.first.area.x;

    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("scrolling past either end of the columns must stop at the end",
                     right_offset == 505.0f,
                     third_x == 505.0f,
                     left_offset == 0.0f,
                     first_x == 0.0f);
}

ANGRY_TEST(reversesScrollColumnOrderWhenScrollReversed)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    bool saved_reversed  = g_window_manager.scroll_reversed;
    g_window_manager.focused_window_id = 8101;
    g_window_manager.scroll_reversed = true;

    window_node_update(&cols.view, &cols.root);

    float first_x = cols.first.area.x;
    float third_x = cols.third.area.x;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_reversed = saved_reversed;

    ANGRY_ASSERT_ALL("reversed scroll columns must place the first window rightmost",
                     first_x == 505.0f,
                     third_x == -505.0f);
}

ANGRY_TEST(clampsOversizedAccordionRibbonToFitAllWindows)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    int saved_ribbon     = g_window_manager.accordion_ribbon_width;
    g_window_manager.focused_window_id = 8102;
    g_window_manager.accordion_ribbon_width = 500;

    window_node_update(&cols.view, &cols.root);

    struct area first = cols.first.area, focused = cols.second.area, third = cols.third.area;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.accordion_ribbon_width = saved_ribbon;

    ANGRY_ASSERT_ALL("accordion layout must cap oversized ribbons so every window fits",
                     first.h == 196.0f,
                     focused.y == 196.0f,
                     focused.h == 198.0f,
                     third.y == 404.0f,
                     third.h == 196.0f);
}

ANGRY_TEST(zoomedAccordionWindowCoversLayoutWhileItHasFocus)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);
    uint32_t saved_focus = g_window_manager.focused_window_id;
    cols.first.zoom = &cols.root;

    g_window_manager.focused_window_id = 8101;
    window_node_update(&cols.view, &cols.root);
    bool covers = cols.first.is_zoomed && cols.first.placed.w == 1000.0f && cols.first.placed.h == 600.0f;
    bool others = !cols.second.is_zoomed && !cols.third.is_zoomed;

    g_window_manager.focused_window_id = 8199;
    window_node_update(&cols.view, &cols.root);
    bool stays = cols.first.is_zoomed;

    g_window_manager.focused_window_id = 8102;
    window_node_update(&cols.view, &cols.root);
    bool returns = !cols.first.is_zoomed && !(cols.first.placed.w == 1000.0f && cols.first.placed.h == 600.0f);

    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("expected a zoomed window to cover an accordion until another window of it gains focus",
                     covers, others, stays, returns);
}

ANGRY_TEST(zoomedScrollColumnFillsLayoutAndMovesOthersAside)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);
    uint32_t saved_focus = g_window_manager.focused_window_id;
    float saved_width = g_window_manager.scroll_column_width;
    g_window_manager.scroll_column_width = 0.5f;
    g_window_manager.scroll_peek_width = 20;
    cols.second.zoom = &cols.root;

    g_window_manager.focused_window_id = 8102;
    window_node_update(&cols.view, &cols.root);
    bool fills = cols.second.placed.x == 0.0f && cols.second.placed.w == 1000.0f && !cols.second.is_zoomed;
    bool aside = cols.first.area.x + cols.first.area.w == -10.0f && cols.third.area.x == 1010.0f;

    g_window_manager.focused_window_id = 8101;
    window_node_update(&cols.view, &cols.root);
    bool keeps_width = cols.second.area.w == 1000.0f && cols.second.area.x > 0.0f;

    view_scroll_by(&cols.view, 1);
    float scrolled_x = cols.second.area.x;

    cols.second.zoom = NULL;
    window_node_update(&cols.view, &cols.root);
    bool returns = cols.second.area.w == cols.first.area.w;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_column_width = saved_width;
    g_window_manager.scroll_peek_width = 0;

    ANGRY_ASSERT_ALL("expected a zoomed column to be as wide as the layout, with or without focus, until the zoom ends",
                     fills, aside, keeps_width, scrolled_x == 0.0f, returns);
}

ANGRY_TEST(peekZoomLeavesRoomForNextScrollColumnsAndRestoresWidth)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);
    uint32_t saved_focus = g_window_manager.focused_window_id;
    struct window second = { .id = 8102, .column_width = 0.3f };
    table_add(&g_window_manager.window, &second.id, &second);
    g_window_manager.scroll_peek_width = 20;
    g_window_manager.focused_window_id = 8102;

    view_scroll_toggle_zoom_peek(&cols.second);
    window_node_update(&cols.view, &cols.root);
    float x = cols.second.area.x, w = cols.second.area.w;

    cols.second.zoom = &cols.root;
    view_scroll_toggle_zoom_peek(&cols.second);
    bool replaces_fullscreen = !cols.second.zoom && second.is_zoom_peek && second.column_width == 1.0f;

    view_scroll_toggle_zoom_peek(&cols.second);
    bool restores = !second.is_zoom_peek && second.column_width == 0.3f;

    table_remove(&g_window_manager.window, &second.id);
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_peek_width = 0;

    ANGRY_ASSERT_ALL("expected zoom-peek to leave the peek width and the gap at both sides and to go back to the width from before",
                     x == 30.0f, w == 940.0f, replaces_fullscreen, restores);
}

struct angry_scroll_windows
{
    struct angry_three_columns cols;
    struct window window[3];
    uint32_t saved_focus;
    float saved_width;
};

static void angry_scroll_windows_begin(struct angry_scroll_windows *test)
{
    angry_three_columns_begin(&test->cols, VIEW_SCROLL);
    test->saved_focus = g_window_manager.focused_window_id;
    test->saved_width = g_window_manager.scroll_column_width;
    g_window_manager.scroll_column_width = 0.5f;
    g_window_manager.focused_window_id = 8101;

    for (int i = 0; i < 3; ++i) {
        test->window[i] = (struct window) { .id = 8101 + i };
        table_add(&g_window_manager.window, &test->window[i].id, &test->window[i]);
    }
    window_node_update(&test->cols.view, &test->cols.root);
}

static void angry_scroll_windows_end(struct angry_scroll_windows *test)
{
    for (int i = 0; i < 3; ++i) table_remove(&g_window_manager.window, &test->window[i].id);
    g_window_manager.focused_window_id = test->saved_focus;
    g_window_manager.scroll_column_width = test->saved_width;
}

ANGRY_TEST(joinsWindowsIntoOneScrollColumnFromTopToBottom)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);

    // NOTE: 8103 goes below 8101, so 8102 becomes the last column.
    view_scroll_join_column(&test.cols.view, 8103, 8101, false);
    window_node_update(&test.cols.view, &test.cols.root);
    struct area upper = test.cols.first.area, lower = test.cols.second.area, other = test.cols.third.area;
    bool in_order = test.cols.first.window_order[0] == 8101 && test.cols.second.window_order[0] == 8103 && test.cols.third.window_order[0] == 8102;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the joined window below the other one, with half of the height and the same width",
                     in_order,
                     upper.x == lower.x && upper.w == 495.0f && lower.w == 495.0f,
                     upper.y == 0.0f && upper.h == 295.0f,
                     lower.y == 305.0f && lower.h == 295.0f,
                     other.x == upper.x + 505.0f && other.h == 600.0f);
}

ANGRY_TEST(togglesScrollWindowOutOfColumnAndBackIn)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);

    view_scroll_toggle_column(&test.cols.view, 8102);
    window_node_update(&test.cols.view, &test.cols.root);
    bool joined = test.cols.first.area.x == test.cols.second.area.x && test.cols.second.area.y > 0.0f;

    // NOTE: the upper window leaves to the right of the column, and the lower one is alone then.
    view_scroll_toggle_column(&test.cols.view, 8101);
    window_node_update(&test.cols.view, &test.cols.root);
    bool left = test.cols.first.window_order[0] == 8102 && test.cols.second.window_order[0] == 8101 &&
                test.cols.first.area.h == 600.0f && test.cols.second.area.h == 600.0f && test.cols.second.area.x > test.cols.first.area.x;
    bool forgot = !test.window[0].column_id && !test.window[1].column_id;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected a window to join the column before it and to get its own back, leaving nothing behind", joined, left, forgot);
}

ANGRY_TEST(resizesRowsOfScrollColumnAgainstEachOther)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    view_scroll_join_column(&test.cols.view, 8102, 8101, false);
    window_node_update(&test.cols.view, &test.cols.root);

    bool resized = view_scroll_resize_row(&test.cols.first, 100, false);
    window_node_update(&test.cols.view, &test.cols.root);
    float upper_h = test.cols.first.area.h, lower_h = test.cols.second.area.h;
    bool alone = view_scroll_resize_row(&test.cols.third, 100, false);

    test.window[1].learned_min_size.height = 400;
    window_node_update(&test.cols.view, &test.cols.root);
    float min_h = test.cols.second.area.h, rest_h = test.cols.first.area.h;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the height to come from the other window, but not below its min height",
                     resized, !alone, upper_h == 395.0f, lower_h == 195.0f, min_h == 400.0f, rest_h == 190.0f);
}

ANGRY_TEST(swapsScrollWindowsButNotTheirColumns)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    view_scroll_join_column(&test.cols.view, 8102, 8101, false);
    test.window[2].column_width = 0.3f;

    view_scroll_swap_places(&test.cols.second, &test.cols.third);
    window_node_update(&test.cols.view, &test.cols.root);
    bool swapped = test.cols.second.window_order[0] == 8103 && test.cols.third.window_order[0] == 8102;
    bool shares  = test.cols.first.area.x == test.cols.second.area.x && test.cols.second.area.h == 295.0f && test.cols.third.area.h == 600.0f;
    float shared_w = test.cols.first.area.w, other_w = test.cols.third.area.w;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the window from the other column in the place of the swapped one, and both columns as they were",
                     swapped, shares, shared_w == 495.0f, other_w < 300.0f);
}

ANGRY_TEST(keepsZoomInsideEachSpaceWhenSwappingScrollColumns)
{
    struct window window[2] = { { .id = 990001 }, { .id = 990002 } };
    struct window_node a_root = { .window_count = 1, .window_list = { 990001 }, .window_order = { 990001 } };
    struct window_node b_root = { .window_count = 1, .window_list = { 990002 }, .window_order = { 990002 } };
    struct view a_view = { .sid = 991, .layout = VIEW_SCROLL, .root = &a_root };
    struct view b_view = { .sid = 992, .layout = VIEW_SCROLL, .root = &b_root };
    struct view *view[2] = { &a_view, &b_view };

    for (int i = 0; i < 2; ++i) {
        table_add(&g_window_manager.window, &window[i].id, &window[i]);
        table_add(&g_window_manager.managed_window, &window[i].id, view[i]);
    }

    a_root.zoom = &a_root;
    b_root.zoom = &b_root;
    view_scroll_swap_places(&a_root, &b_root);
    bool both_stay = a_root.zoom == &a_root && b_root.zoom == &b_root;

    // NOTE: back again with only one of them zoomed, whose zoom goes along to the root of the other space.
    a_root.zoom = &a_root;
    b_root.zoom = NULL;
    for (int i = 0; i < 2; ++i) {
        table_remove(&g_window_manager.managed_window, &window[i].id);
        table_add(&g_window_manager.managed_window, &window[i].id, view[1 - i]);
    }
    view_scroll_swap_places(&a_root, &b_root);
    bool one_moves = a_root.zoom == NULL && b_root.zoom == &b_root;

    for (int i = 0; i < 2; ++i) {
        table_remove(&g_window_manager.window, &window[i].id);
        table_remove(&g_window_manager.managed_window, &window[i].id);
    }

    ANGRY_ASSERT_ALL("expected zoom to point to the root of the space that the column is in", both_stay, one_moves);
}

ANGRY_TEST(swapsScrollColumnsWithAllTheirWindows)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    view_scroll_join_column(&test.cols.view, 8102, 8101, false);
    window_node_update(&test.cols.view, &test.cols.root);
    view_scroll_resize_row(&test.cols.first, 100, false);
    test.window[2].column_width = 0.3f;

    // NOTE: the lower window is the one that is given, and the column goes with it.
    bool did_swap = view_scroll_swap_columns(&test.cols.view, 8102, 8103);
    window_node_update(&test.cols.view, &test.cols.root);
    bool in_order = test.cols.first.window_order[0] == 8103 && test.cols.second.window_order[0] == 8101 && test.cols.third.window_order[0] == 8102;
    struct area other = test.cols.first.area, upper = test.cols.second.area, lower = test.cols.third.area;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the column of two windows behind the other one, both with the size they had",
                     did_swap, in_order,
                     other.w < 300.0f && other.h == 600.0f,
                     upper.x == lower.x && upper.x > other.x && upper.w == 495.0f,
                     upper.h == 395.0f && lower.h == 195.0f);
}

ANGRY_TEST(findsWindowAtEitherEndOfScrollColumn)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    view_scroll_join_column(&test.cols.view, 8102, 8101, false);
    uint32_t last  = view_scroll_column_edge_window(&test.cols.view, 8101, true);
    uint32_t first = view_scroll_column_edge_window(&test.cols.view, 8102, false);
    uint32_t alone = view_scroll_column_edge_window(&test.cols.view, 8103, true);
    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the lowest and the highest window of the column, and a window that is alone itself", last == 8102, first == 8101, alone == 8103);
}

ANGRY_TEST(ordersWindowsOfStackBehindTheOneOnTop)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    test.cols.second.window_count   = 2;
    test.cols.second.window_list[1] = test.cols.second.window_order[1] = 8104;

    g_linear_order_failed = false;
    g_linear_order_list   = NULL;
    view_order_linear_windows(&test.cols.view);
    int count = ts_buf_len(g_linear_order_list);
    struct window_order last = count ? g_linear_order_list[count - 1] : (struct window_order) {0};
    g_linear_order_list = NULL;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the other window of the stack to be put right behind the one on top, after everything else",
                     last.wid == 8104, last.order == -1, last.other_wid == 8102);
}

ANGRY_TEST(keepsScrollColumnsBetweenSwappedOnes)
{
    struct window_node leaf[6] = {0}, branch[5] = {0};
    struct window window[6] = {0};
    struct view view = { .layout = VIEW_SCROLL, .root = &branch[0] };
    for (int i = 0; i < 6; ++i) {
        window[i].id = 8111 + i;
        window[i].column_id = (uint32_t[]) { 9001, 9001, 9002, 9002, 0, 9003 }[i];
        table_add(&g_window_manager.window, &window[i].id, &window[i]);
        leaf[i].window_count = 1;
        leaf[i].window_list[0] = leaf[i].window_order[0] = window[i].id;
        leaf[i].parent = &branch[min(i, 4)];
        if (i == 5) continue;
        branch[i].left  = &leaf[i];
        branch[i].right = i == 4 ? &leaf[5] : &branch[i + 1];
        if (i) branch[i].parent = &branch[i - 1];
    }

    // NOTE: [1/2] [3/4] [5] [6] becomes [5] [3/4] [1/2] [6], and then [5] [1/2] [3/4] [6].
    uint32_t apart[6], adjacent[6];
    view_scroll_swap_columns(&view, 8115, 8112);
    for (int i = 0; i < 6; ++i) apart[i] = leaf[i].window_order[0];
    view_scroll_swap_columns(&view, 8111, 8114);
    for (int i = 0; i < 6; ++i) adjacent[i] = leaf[i].window_order[0];
    bool rejects_itself = !view_scroll_swap_columns(&view, 8113, 8114) && !view_scroll_swap_columns(&view, 8115, 8115);

    for (int i = 0; i < 6; ++i) table_remove(&g_window_manager.window, &window[i].id);

    ANGRY_ASSERT_ALL("expected two columns to change places and everything else to stay in order",
                     !memcmp(apart,    (uint32_t[]) { 8115, 8113, 8114, 8111, 8112, 8116 }, sizeof(apart)),
                     !memcmp(adjacent, (uint32_t[]) { 8115, 8111, 8112, 8113, 8114, 8116 }, sizeof(adjacent)),
                     rejects_itself);
}

ANGRY_TEST(hidesParkedScrollWindowBehindRowThatCoversIt)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    view_scroll_join_column(&test.cols.view, 8102, 8101, false);

    // NOTE: the upper row is too low to cover the parked window, the lower one is not.
    struct window_node *upper = &test.cols.first, *lower = &test.cols.second, *parked = &test.cols.third;
    upper->area  = (struct area) { 0, 0, 1000, 190 };
    lower->area  = (struct area) { 0, 200, 1000, 400 };
    parked->area = (struct area) { 1010, 0, 495, 300 };
    view_place_node(upper, upper->area);
    view_place_node(lower, lower->area);
    view_place_node(parked, parked->area);
    parked->is_parked = true;
    parked->placed.x  = 505.0f;
    view_scroll_hide_from_gaps(&test.cols.view, (struct view_neighbors) {0});
    struct area covered = parked->placed;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the window out of view behind the one row that is as high as it is",
                     covered.x == 0.0f, covered.y == 200.0f, covered.w == 495.0f, covered.h == 300.0f);
}

ANGRY_TEST(keepsSizeOfScrollWindowsBehindZoomedColumn)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    test.cols.first.zoom = &test.cols.root;
    window_node_update(&test.cols.view, &test.cols.root);
    bool zoomed = !test.cols.first.keeps_size && test.cols.second.keeps_size && test.cols.third.keeps_size &&
                  test.cols.second.placed.x == 0.0f && test.cols.third.placed.x == 0.0f;

    test.cols.first.zoom = NULL;
    window_node_update(&test.cols.view, &test.cols.root);
    bool ended = !test.cols.first.keeps_size && !test.cols.second.keeps_size && !test.cols.third.keeps_size;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected windows to keep their size only while a zoomed column covers them", zoomed, ended);
}

ANGRY_TEST(ordersScrollColumnThatComesIntoViewBelowOnesThatWereInView)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    test.cols.view.scroll_in_view[0] = 8103;
    test.cols.view.scroll_in_view[1] = 8102;
    test.cols.view.scroll_in_view_count = 2;
    test.cols.view.ordered_window_id = 8101;

    // NOTE: 8101 has focus and is back in view, 8103 is not in view anymore.
    test.cols.third.area.x = 1010; test.cols.third.placed.x = 505;
    test.cols.second.area.x = test.cols.second.placed.x = 505;
    test.cols.first.area.x = test.cols.first.placed.x = 0;

    uint32_t window_list[SCROLL_MAX_COLUMNS_IN_VIEW];
    int count = view_scroll_columns_in_view(&test.cols.view, window_list, array_count(window_list));

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected the column that was in view above the one that comes into view", count == 2, window_list[0] == 8102, window_list[1] == 8101);
}

ANGRY_TEST(keepsScrollOffsetOnUpdateUntilFocusIsFollowedAgain)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    view_scroll_by(&test.cols.view, 1);
    float scrolled = test.cols.view.scroll_offset;

    window_node_update(&test.cols.view, &test.cols.root);
    float updated = test.cols.view.scroll_offset;

    view_scroll_follow_focus(&test.cols.view);
    window_node_update(&test.cols.view, &test.cols.root);
    float followed = test.cols.view.scroll_offset;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT_ALL("expected an update to leave the row where it was scrolled to, and to bring the focused window back only when asked", scrolled > 0.0f, updated == scrolled, followed == 0.0f);
}

ANGRY_TEST(tellsWhereScrolledWindowIsGoingToBe)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    table_add(&g_window_manager.managed_window, &test.window[2].id, &test.cols.view);
    test.window[2].frame = CGRectMake(1010, 0, 495, 600);

    g_window_manager.focused_window_id = 8103;
    window_node_update(&test.cols.view, &test.cols.root);
    CGRect frame = window_manager_layout_frame(&g_window_manager, &test.window[2]);

    table_remove(&g_window_manager.managed_window, &test.window[2].id);
    angry_scroll_windows_end(&test);

    ANGRY_ASSERT(CGRectEqualToRect(frame, CGRectMake(505, 0, 495, 600)), "expected the place in the layout, not the frame from before it was scrolled into view");
}

ANGRY_TEST(doesNotReuniteScrollColumnThatWasSplitByAnotherWindow)
{
    struct angry_scroll_windows test;
    angry_scroll_windows_begin(&test);
    test.window[0].column_id = test.window[2].column_id = 77;

    window_node_update(&test.cols.view, &test.cols.root);
    bool forgot = !test.window[0].column_id && !test.window[2].column_id;

    angry_scroll_windows_end(&test);

    ANGRY_ASSERT(forgot, "expected windows that are no longer next to each other to be columns of their own");
}

ANGRY_TEST(keepsScrollOffsetWhenFocusLeavesLayout)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8103;
    window_node_update(&cols.view, &cols.root);

    g_window_manager.focused_window_id = 8199;
    window_node_update(&cols.view, &cols.root);
    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("expected focusing a window outside of the scroll layout to leave the columns in place",
                     cols.view.scroll_offset == 505.0f,
                     cols.third.area.x == 505.0f);
}

ANGRY_TEST(keepsAccordionWindowExpandedWhenFocusLeavesLayout)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    int saved_ribbon     = g_window_manager.accordion_ribbon_width;
    g_window_manager.accordion_ribbon_width = 24;
    g_window_manager.focused_window_id = 8103;
    window_node_update(&cols.view, &cols.root);

    g_window_manager.focused_window_id = 8199;
    window_node_update(&cols.view, &cols.root);
    float outside_h = cols.third.area.h;

    // The expanded window is replaced, as when it is closed while nothing else in the layout has focus.
    cols.third.window_list[0] = cols.third.window_order[0] = 8104;
    window_node_update(&cols.view, &cols.root);
    float replaced_h = cols.third.area.h;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.accordion_ribbon_width = saved_ribbon;

    ANGRY_ASSERT_ALL("expected the expanded accordion window to stay expanded while focus is outside of the layout",
                     outside_h == 542.0f,
                     replaced_h == 542.0f);
}

ANGRY_TEST(parksScrolledOutColumnBehindEdgeColumn)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8103;
    window_node_update(&cols.view, &cols.root);
    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("expected a column that is out of view to be placed behind the outermost one in view",
                     cols.first.is_parked && !cols.second.is_parked && !cols.third.is_parked,
                     cols.first.area.x == -505.0f,
                     cols.first.placed.x == cols.second.placed.x,
                     cols.first.order_below == 8102);
}

ANGRY_TEST(showsPartOfNextScrollColumnAtEitherSide)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    int saved_peek       = g_window_manager.scroll_peek_width;
    g_window_manager.scroll_peek_width = 24;
    g_window_manager.focused_window_id = 8101;
    window_node_update(&cols.view, &cols.root);
    float start_x = cols.first.area.x, start_next_x = cols.third.area.x;

    g_window_manager.focused_window_id = 8102;
    window_node_update(&cols.view, &cols.root);
    float same_x = cols.first.area.x;

    g_window_manager.focused_window_id = 8103;
    window_node_update(&cols.view, &cols.root);
    float end = cols.third.area.x + cols.third.area.w, end_previous = cols.first.area.x + cols.first.area.w;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_peek_width = saved_peek;

    ANGRY_ASSERT_ALL("expected part of the next column at the side that has one, and none of the room lost at the ends",
                     start_x == 0.0f,
                     start_next_x == 942.0f,
                     same_x == start_x,
                     end == 1000.0f,
                     end_previous == 58.0f,
                     !cols.first.is_parked);
}

ANGRY_TEST(givesScrollColumnTheWidthItsWindowNeeds)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    // NOTE: with the row at its start, this one ends past the room for a glimpse of the next column.
    struct window second = { .id = 8102, .learned_min_size = { 520, 0 } };
    table_add(&g_window_manager.window, &second.id, &second);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    int saved_peek       = g_window_manager.scroll_peek_width;
    g_window_manager.scroll_peek_width = 24;
    g_window_manager.focused_window_id = 8102;
    window_node_update(&cols.view, &cols.root);

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_peek_width = saved_peek;
    table_remove(&g_window_manager.window, &second.id);

    float second_end = cols.second.area.x + cols.second.area.w;
    ANGRY_ASSERT_ALL("expected the column to be as wide as its window needs, in view, with part of the next one beside it",
                     cols.second.area.w == 520.0f,
                     cols.first.area.w < 500.0f && cols.first.area.w == cols.third.area.w,
                     cols.second.area.x >= 0.0f && second_end <= 1000.0f,
                     cols.third.area.x == second_end + 10.0f,
                     cols.third.area.x < 1000.0f);
}

ANGRY_TEST(resizesOneScrollColumnAndMovesTheOthers)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    struct window first = { .id = 8101 };
    table_add(&g_window_manager.window, &first.id, &first);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8101;
    window_node_update(&cols.view, &cols.root);

    bool resized = view_scroll_resize_column(&cols.view, &cols.first, 100, false);
    window_node_update(&cols.view, &cols.root);
    float wider = cols.first.area.w, second_x = cols.second.area.x, second_w = cols.second.area.w;

    view_scroll_resize_column(&cols.view, &cols.first, 10000, false);
    window_node_update(&cols.view, &cols.root);
    float widest = cols.first.area.w;

    view_scroll_reset_columns(&cols.view);
    window_node_update(&cols.view, &cols.root);

    g_window_manager.focused_window_id = saved_focus;
    table_remove(&g_window_manager.window, &first.id);

    ANGRY_ASSERT_ALL("expected only the width of the resized column to change, up to that of the layout",
                     resized,
                     wider == 595.0f,
                     second_x == 605.0f && second_w == 495.0f,
                     widest == 1000.0f,
                     cols.first.area.w == 495.0f);
}

ANGRY_TEST(findsDisplaysNextToEdgesOfDisplay)
{
    CGRect display_list[] = {{{0, 0}, {1512, 982}}, {{-1278, 0}, {1278, 588}}, {{100, 982}, {1000, 600}}, {{1512, 2000}, {800, 600}}};
    struct view_neighbors neighbors = view_find_neighbors(display_list[0], display_list, 4);

    ANGRY_ASSERT_ALL("expected a display at the left and one below, and none at the right where it does not touch the edge",
                     neighbors.left,
                     neighbors.below,
                     !neighbors.right);
}

ANGRY_TEST(keepsScrollColumnsOffDisplayAtTheLeft)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8103;
    window_node_update(&cols.view, &cols.root);
    g_window_manager.focused_window_id = saved_focus;

    struct window_node *leaves[] = { &cols.first, &cols.second, &cols.third };
    for (int i = 0; i < 3; ++i) view_place_node(leaves[i], leaves[i]->area);
    view_scroll_park(&cols.view, (struct view_neighbors) { .left = true });

    ANGRY_ASSERT_ALL("expected the column past the left edge to be placed behind the outermost one in view",
                     cols.first.placed.x == -246.0f,
                     !cols.first.is_parked,
                     cols.first.order_below == 8102,
                     cols.second.order_below == 0 && cols.third.order_below == 0);
}

ANGRY_TEST(showsNextScrollColumnBelowTheOneInViewNextToDisplay)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    int saved_peek    = g_window_manager.scroll_peek_width;
    float saved_width = g_window_manager.scroll_column_width;
    g_window_manager.scroll_peek_width = 24;
    g_window_manager.scroll_column_width = 0.9f;

    cols.view.scroll_offset = 0;
    view_scroll_apply(&cols.view, view_scroll_band(&cols.view), (struct view_neighbors) { .right = true });
    bool right = cols.first.placed.x == 0.0f &&
                 cols.second.placed.x + 0.5f * cols.second.placed.w < 1000.0f &&
                 cols.second.placed.x + 0.5f * cols.second.placed.w >= 998.0f &&
                 cols.second.order_below == 8101 && cols.third.order_below == 8102;
    float strip = 1000.0f - (cols.first.placed.x + cols.first.placed.w);

    cols.view.scroll_offset = 10000;
    view_scroll_apply(&cols.view, view_scroll_band(&cols.view), (struct view_neighbors) { .left = true });
    bool left = cols.third.placed.x + cols.third.placed.w == 1000.0f &&
                cols.second.placed.x + 0.5f * cols.second.placed.w > 0.0f &&
                cols.second.placed.x + 0.5f * cols.second.placed.w <= 2.0f &&
                cols.first.placed.x == cols.second.placed.x &&
                cols.second.order_below == 8103 && cols.first.order_below == 8102;

    g_window_manager.scroll_peek_width = saved_peek;
    g_window_manager.scroll_column_width = saved_width;

    ANGRY_ASSERT_ALL("expected the next column to stop with half of it past the edge with a display next to it and show from below the one in view",
                     right, left, strip > 100.0f);
}

ANGRY_TEST(keepsWindowOnItsDisplayWhileItsSizeChanges)
{
    struct window_slide slide = { .min_w = 1000, .max_w = 1000, .is_bounded = true, .min_center = -INFINITY, .max_center = 1800 };
    float same    = window_slide_bound_x(&slide, 1600, 1000);
    float shrinks = window_slide_bound_x(&slide, 1600, 1700);
    float grows   = window_slide_bound_x(&slide, 1600, 600);

    slide.max_w = 1700;
    float asked = window_slide_bound_x(&slide, 1600, 1000);

    slide.min_center = 0;
    slide.max_center = INFINITY;
    float left = window_slide_bound_x(&slide, -900, 600);

    slide.is_bounded = false;
    ANGRY_ASSERT_ALL("expected a window that changes its size to keep its center on the display with the old and the new one",
                     same == 1299.0f,
                     shrinks == 949.0f,
                     grows == 1299.0f,
                     asked == 949.0f,
                     left == -299.0f,
                     window_slide_bound_x(&slide, 1600, 1000) == 1600.0f);
}

ANGRY_TEST(coversWideScrollColumnThatIsNotNext)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    // NOTE: a wide column in view and a narrow one at the edge, then the next one and one further away.
    struct window_node fourth = { .parent = &cols.third, .window_count = 1, .window_order = { 8104 }, .window_list = { 8104 } };
    struct window_node next   = { .parent = &cols.third, .window_count = 1, .window_order = { 8103 }, .window_list = { 8103 } };
    cols.third = (struct window_node) { .parent = &cols.root, .left = &next, .right = &fourth };

    cols.first.area  = (struct area) {    0, 0, 790, 600 };
    cols.second.area = (struct area) {  800, 0, 200, 600 };
    next.area        = (struct area) { 1010, 0, 300, 600 };
    fourth.area      = (struct area) { 1320, 0, 700, 600 };

    struct window_node *leaves[] = { &cols.first, &cols.second, &next, &fourth };
    for (int i = 0; i < 4; ++i) view_place_node(leaves[i], leaves[i]->area);
    view_scroll_park(&cols.view, (struct view_neighbors) { .right = true });

    bool covered = next.placed.x == 849.0f && !next.is_parked &&
                   fourth.placed.x == 0.0f && fourth.is_parked && fourth.parked_x == 649.0f &&
                   fourth.order_below == 8103;

    // NOTE: none is wide enough, and the first one reaches the other edge.
    cols.first.area = (struct area) { -10, 0, 600, 600 };
    for (int i = 0; i < 4; ++i) view_place_node(leaves[i], leaves[i]->area);
    view_scroll_park(&cols.view, (struct view_neighbors) { .right = true });
    bool opposite = fourth.placed.x + 700.0f == 590.0f && fourth.is_parked && fourth.parked_x == 649.0f;

    for (int i = 0; i < 4; ++i) view_place_node(leaves[i], leaves[i]->area);
    view_scroll_park(&cols.view, (struct view_neighbors) { .left = true, .right = true });
    bool stopped = fourth.placed.x == 649.0f && !fourth.is_parked;

    ANGRY_ASSERT_ALL("expected a wide column behind the next one to be covered, or else to go past an edge without a display",
                     covered, opposite, stopped);
}

ANGRY_TEST(keepsScrollColumnsOffDisplayAtTheRight)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 8101;
    window_node_update(&cols.view, &cols.root);
    g_window_manager.focused_window_id = saved_focus;

    struct window_node *leaves[] = { &cols.first, &cols.second, &cols.third };
    for (int i = 0; i < 3; ++i) view_place_node(leaves[i], leaves[i]->area);
    view_scroll_park(&cols.view, (struct view_neighbors) { .right = true });

    ANGRY_ASSERT_ALL("expected the column past the right edge to be placed behind the outermost one in view",
                     cols.third.placed.x == 751.0f,
                     cols.third.order_below == 8102,
                     cols.third.is_order_forward,
                     cols.first.order_below == 0 && cols.second.order_below == 0);
}

ANGRY_TEST(keepsAccordionWindowSizeWhenFocusChanges)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    int saved_ribbon     = g_window_manager.accordion_ribbon_width;
    g_window_manager.accordion_ribbon_width = 24;
    g_window_manager.focused_window_id = 8101;
    window_node_update(&cols.view, &cols.root);
    float before = cols.second.placed.h;

    g_window_manager.focused_window_id = 8102;
    window_node_update(&cols.view, &cols.root);
    float after = cols.second.placed.h;
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.accordion_ribbon_width = saved_ribbon;

    ANGRY_ASSERT_ALL("expected accordion windows to only move when focus changes, with the expanded one left on top",
                     before == 542.0f && after == 542.0f,
                     cols.first.order_below == 8102,
                     cols.second.order_below == 0,
                     cols.third.order_below == 0);
}

ANGRY_TEST(clampsReversedScrollOffsetAtBothEnds)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_SCROLL);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    bool saved_reversed  = g_window_manager.scroll_reversed;
    g_window_manager.focused_window_id = 8103;
    g_window_manager.scroll_reversed = true;

    window_node_update(&cols.view, &cols.root);
    float initial_offset = cols.view.scroll_offset;

    view_scroll_by(&cols.view, 10);
    float right_offset = cols.view.scroll_offset;
    float right_first_x = cols.first.area.x;
    float right_third_x = cols.third.area.x;

    view_scroll_by(&cols.view, -10);
    float left_offset = cols.view.scroll_offset;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_reversed = saved_reversed;

    ANGRY_ASSERT_ALL("reversed scroll columns must clamp at both ends",
                     initial_offset == 0.0f,
                     right_offset == 505.0f,
                     right_first_x == 505.0f,
                     right_third_x == -505.0f,
                     left_offset == 0.0f);
}

ANGRY_TEST(reflowsScrollColumnsAfterRemovingWindow)
{
    struct window_node *root   = calloc(1, sizeof(struct window_node));
    struct window_node *branch = calloc(1, sizeof(struct window_node));
    struct window_node *first  = calloc(1, sizeof(struct window_node));
    struct window_node *second = calloc(1, sizeof(struct window_node));
    struct window_node *third  = calloc(1, sizeof(struct window_node));
    root->left  = branch;
    root->right = third;
    branch->parent = root;
    branch->left   = first;
    branch->right  = second;
    first->parent  = branch;
    second->parent = branch;
    third->parent  = root;
    first->window_count = second->window_count = third->window_count = 1;
    first->window_list[0] = first->window_order[0] = 8161;
    second->window_list[0] = second->window_order[0] = 8162;
    third->window_list[0] = third->window_order[0] = 8163;

    struct view view = { .sid = space_manager_active_space(), .layout = VIEW_SCROLL, .root = root, .window_gap = 10, .flags = VIEW_ENABLE_GAP };
    struct window second_window = { .id = 8162 };
    uint32_t saved_focus = g_window_manager.focused_window_id;
    float saved_width    = g_window_manager.scroll_column_width;
    bool saved_reversed  = g_window_manager.scroll_reversed;
    g_window_manager.focused_window_id = 8161;
    g_window_manager.scroll_column_width = 0.5f;
    g_window_manager.scroll_reversed = false;

    view_update(&view);
    float root_w = root->area.w;
    float col_w = (int)((root_w + 10) * 0.5f) - 10;
    float third_x_before = third->area.x;

    view_remove_window_node(&view, &second_window);

    bool second_gone = view_find_window_node(&view, 8162) == NULL;
    bool reflowed = ANGRY_ALL((third->area.x == root->area.x + col_w + 10.0f),
                              (third->area.w == col_w),
                              (third->area.x < third_x_before));

    free(root);
    free(branch);
    free(third);
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_column_width = saved_width;
    g_window_manager.scroll_reversed = saved_reversed;

    ANGRY_ASSERT_ALL("removing a window from scroll layout must reflow remaining columns",
                     second_gone,
                     reflowed);
}

ANGRY_TEST(stacksAccordionRibbonsAroundFocusedColumn)
{
    struct angry_three_columns cols;
    angry_three_columns_begin(&cols, VIEW_ACCORDION);

    uint32_t saved_focus = g_window_manager.focused_window_id;
    int saved_ribbon     = g_window_manager.accordion_ribbon_width;
    g_window_manager.focused_window_id = 8102;
    g_window_manager.accordion_ribbon_width = 100;

    window_node_update(&cols.view, &cols.root);

    struct area focused = cols.second.area, first = cols.first.area, third = cols.third.area;

    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.accordion_ribbon_width = saved_ribbon;

    ANGRY_ASSERT_ALL("accordion layout did not stack ribbons above and below the focused window",
                     first.y == 0.0f,
                     first.h == 100.0f,
                     focused.y == 100.0f,
                     focused.h == 390.0f,
                     focused.w == 1000.0f,
                     third.y == 500.0f,
                     third.h == 100.0f);
}

//
// NOTE: a BSP view whose split algorithm is fixed, over an area of 1000x600 so
// that the longer side is horizontal and the shorter side is vertical.
//
static struct view *angry_split_view(uint64_t sid, enum split_algorithm algorithm)
{
    struct view *view = view_create(sid);
    view->layout = VIEW_BSP;
    view->auto_balance = SPLIT_NONE;
    view->split_algorithm = algorithm;
    view_set_flag(view, VIEW_SPLIT_ALGO);
    view->root->area = (struct area) { 0, 0, 1000, 600 };
    return view;
}

ANGRY_TEST(splitsAlongLongestSideWhenConfigured)
{
    struct view *view = angry_split_view(994, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8111 }, second = { .id = 8112 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);

    enum window_node_split split = view->root->split;
    float left_w = view->root->left->area.w;
    float right_x = view->root->right->area.x;
    view_destroy(view);

    ANGRY_ASSERT_ALL("longest_side must split the longer horizontal side into equal vertical halves",
                     split == SPLIT_Y,
                     left_w == 500.0f,
                     right_x == 500.0f);
}

ANGRY_TEST(splitsAcrossShortestSideWhenConfigured)
{
    struct view *view = angry_split_view(995, SPLIT_ALGO_SHORTEST_SIDE);
    struct window first = { .id = 8121 }, second = { .id = 8122 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);

    enum window_node_split split = view->root->split;
    float left_h = view->root->left->area.h;
    view_destroy(view);

    ANGRY_ASSERT_ALL("shortest_side must split the shorter vertical side into equal horizontal halves",
                     split == SPLIT_X,
                     left_h == 300.0f);
}

ANGRY_TEST(usesGoldenRatioForGoldenAlgorithm)
{
    struct view *view = angry_split_view(996, SPLIT_ALGO_GOLDEN);
    struct window first = { .id = 8131 }, second = { .id = 8132 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);

    enum window_node_split split = view->root->split;
    float ratio = view->root->ratio;
    float left_w = view->root->left->area.w;
    view_destroy(view);

    ANGRY_ASSERT_ALL("golden must split the longer side by the golden ratio",
                     split == SPLIT_Y,
                     ratio == 0.618f,
                     left_w == 618.0f);
}

ANGRY_TEST(ordersBspInsertAboveZoomedSibling)
{
    bool saved_persist = g_space_manager.window_zoom_persist;
    enum window_node_child saved_placement = g_space_manager.window_placement;
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.window_zoom_persist = true;
    g_space_manager.window_placement = CHILD_SECOND;
    g_space_manager.split_ratio = 0.5f;

    struct view view = { .layout = VIEW_BSP };
    struct window_node root = { .split = SPLIT_Y, .ratio = 0.5f, .area = { 0, 0, 100, 100 } };
    struct window_node left = { .parent = &root, .area = { 0, 0, 50, 100 }, .window_count = 1, .window_list = { 11 }, .window_order = { 11 }, .zoom = &root };
    struct window_node right = { .parent = &root, .area = { 50, 0, 50, 100 }, .window_count = 1, .window_list = { 33 }, .window_order = { 33 } };
    root.left = &left;
    root.right = &right;
    view.root = &root;
    view.insertion_point = 11;

    memset(&g_test_scripting_addition_order_window, 0, sizeof(g_test_scripting_addition_order_window));

    struct window window = { .id = 22 };
    view_add_window_node_with_insertion_point(&view, &window, 0);
    struct window_node *old_node = view_find_window_node(&view, 11);
    struct window_node *new_node = view_find_window_node(&view, 22);
    bool zoomed = old_node && old_node->zoom == &root;

    int count = g_test_scripting_addition_order_window.count;
    uint32_t a_wid = g_test_scripting_addition_order_window.a_wid;
    int order = g_test_scripting_addition_order_window.order;
    uint32_t b_wid = g_test_scripting_addition_order_window.b_wid;

    if (old_node) {
        free(left.left);
        free(left.right);
    }

    g_space_manager.window_zoom_persist = saved_persist;
    g_space_manager.window_placement = saved_placement;
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT_ALL("expected a BSP insert beside a zoomed sibling to be ordered above it",
                     new_node != NULL,
                     zoomed,
                     count == 1,
                     a_wid == 22,
                     order == 1,
                     b_wid == 11);
}

ANGRY_TEST(ordersStackLayoutInsertAbovePreviousFrontWindow)
{
    struct view *view = view_create(1011);
    view->layout = VIEW_STACK;
    struct window first = { .id = 8301 };
    struct window second = { .id = 8302 };

    view_add_window_node(view, &first);
    memset(&g_test_scripting_addition_order_window, 0, sizeof(g_test_scripting_addition_order_window));
    view_add_window_node(view, &second);

    int count = g_test_scripting_addition_order_window.count;
    uint32_t a_wid = g_test_scripting_addition_order_window.a_wid;
    int order = g_test_scripting_addition_order_window.order;
    uint32_t b_wid = g_test_scripting_addition_order_window.b_wid;
    view_destroy(view);

    ANGRY_ASSERT_ALL("expected a stack layout insert to be ordered above the previous front window",
                     count == 1,
                     a_wid == 8302,
                     order == 1,
                     b_wid == 8301);
}

ANGRY_TEST(ordersBspStackInsertAbovePreviousFrontWindow)
{
    struct view *view = view_create(1012);
    view->layout = VIEW_BSP;
    struct window first = { .id = 8321 };
    struct window second = { .id = 8322 };

    view_add_window_node(view, &first);
    view->root->insert_dir = STACK;
    memset(&g_test_scripting_addition_order_window, 0, sizeof(g_test_scripting_addition_order_window));
    view_add_window_node_with_insertion_point(view, &second, first.id);

    int count = g_test_scripting_addition_order_window.count;
    uint32_t a_wid = g_test_scripting_addition_order_window.a_wid;
    int order = g_test_scripting_addition_order_window.order;
    uint32_t b_wid = g_test_scripting_addition_order_window.b_wid;
    bool stacked = view->root->window_count == 2;
    view_destroy(view);

    ANGRY_ASSERT_ALL("expected a BSP stack insert to be ordered above the previous front window",
                     stacked,
                     count == 1,
                     a_wid == 8322,
                     order == 1,
                     b_wid == 8321);
}

ANGRY_TEST(alternatesSplitAxisAcrossDepthForAlternateAlgorithm)
{
    struct view *view = angry_split_view(992, SPLIT_ALGO_ALTERNATE);
    view->root->area = (struct area) { 0, 0, 3000, 1000 };
    view->root->ratio = 0.5f;
    struct window first = { .id = 8141 }, second = { .id = 8142 }, third = { .id = 8143 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node_with_insertion_point(view, &third, first.id);

    enum window_node_split root_split = view->root->split;
    enum window_node_split child_split = view_find_window_node(view, first.id)->parent->split;
    view_destroy(view);

    ANGRY_ASSERT_ALL("alternate_axis must split the child across the axis of its parent, not along the longer side",
                     root_split == SPLIT_Y,
                     child_split == SPLIT_X);
}

ANGRY_TEST(wrapsSpiralInsertionAndRotatesParentSubtree)
{
    struct view *view = angry_split_view(993, SPLIT_ALGO_SPIRAL);
    view->root->area = (struct area) { 0, 0, 3000, 1000 };
    struct window first = { .id = 8151 }, second = { .id = 8152 }, third = { .id = 8153 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    struct window_node *old_root = view->root;
    view->root->ratio = 0.4f;
    view_add_window_node_with_insertion_point(view, &third, first.id);

    bool wrapped = view->root != old_root && view->root->right == old_root;
    bool wrapper_inherited = view->root->split == SPLIT_Y && fabs(view->root->ratio - 0.4f) < 0.001f;
    bool new_left = window_node_contains_window(view->root->left, third.id);
    bool parent_rotated = old_root->split == SPLIT_X && fabs(old_root->ratio - 0.4f) < 0.001f;
    view_destroy(view);

    ANGRY_ASSERT_ALL("spiral insertion must put the new window in the insertion area and rotate the parent subtree",
                     wrapped,
                     wrapper_inherited,
                     new_left,
                     parent_rotated);
}

ANGRY_TEST(wrapsSpiralInsertionAtRightChildAndSwapsRatio)
{
    struct view *view = angry_split_view(994, SPLIT_ALGO_SPIRAL);
    view->root->area = (struct area) { 0, 0, 1000, 600 };
    struct window first = { .id = 8154 }, second = { .id = 8155 }, third = { .id = 8156 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    struct window_node *old_root = view->root;
    view->root->ratio = 0.7f;
    view_add_window_node_with_insertion_point(view, &third, second.id);

    bool wrapped = view->root != old_root && view->root->left == old_root;
    bool wrapper_inherited = view->root->split == SPLIT_Y && fabs(view->root->ratio - 0.7f) < 0.001f;
    bool new_right = window_node_contains_window(view->root->right, third.id);
    bool parent_rotated = old_root->split == SPLIT_X && fabs(old_root->ratio - 0.3f) < 0.001f;
    view_destroy(view);

    ANGRY_ASSERT_ALL("spiral insertion into a right child must rotate in the opposite direction and swap the ratio",
                     wrapped,
                     wrapper_inherited,
                     new_right,
                     parent_rotated);
}

ANGRY_TEST(rotatesSpiralParentWhenWindowIsRemoved)
{
    struct view *view = angry_split_view(995, SPLIT_ALGO_SPIRAL);
    view->root->area = (struct area) { 0, 0, 3000, 1000 };
    struct window first = { .id = 8157 }, second = { .id = 8158 }, third = { .id = 8159 }, fourth = { .id = 8160 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node_with_insertion_point(view, &third, first.id);
    view_add_window_node_with_insertion_point(view, &fourth, second.id);
    struct window_node *spiral_root = view->root;
    view_remove_window_node(view, &third);

    bool same_root = view->root == spiral_root;
    bool rotated = view->root->split == SPLIT_Y;
    bool ratio_kept = fabs(view->root->ratio - g_space_manager.split_ratio) < 0.001f;
    bool remaining = view_find_window_node(view, first.id) &&
                     view_find_window_node(view, second.id) &&
                     view_find_window_node(view, fourth.id);
    view_destroy(view);

    ANGRY_ASSERT_ALL("spiral removal must rotate the sibling subtree after collapsing the parent",
                     same_root,
                     rotated,
                     ratio_kept,
                     remaining);
}

ANGRY_TEST(doesNotRotateLinearLayoutsUnderSpiralAlgorithm)
{
    enum split_algorithm saved_algorithm = g_space_manager.split_algorithm;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    float saved_width = g_window_manager.scroll_column_width;
    bool saved_reversed = g_window_manager.scroll_reversed;
    int saved_ribbon = g_window_manager.accordion_ribbon_width;

    g_space_manager.split_algorithm = SPLIT_ALGO_SPIRAL;
    g_window_manager.focused_window_id = 8101;
    g_window_manager.scroll_column_width = 0.5f;
    g_window_manager.scroll_reversed = false;
    g_window_manager.accordion_ribbon_width = 24;

    bool linear_ok[2] = { false, false };
    enum view_type layouts[2] = { VIEW_SCROLL, VIEW_ACCORDION };
    for (int i = 0; i < 2; ++i) {
        struct window_node *root   = calloc(1, sizeof(struct window_node));
        struct window_node *branch = calloc(1, sizeof(struct window_node));
        struct window_node *first  = calloc(1, sizeof(struct window_node));
        struct window_node *second = calloc(1, sizeof(struct window_node));
        struct window_node *third  = calloc(1, sizeof(struct window_node));
        root->left = branch;
        root->right = third;
        branch->parent = root;
        branch->split = SPLIT_X;
        branch->split_override = true;
        branch->ratio = 0.25f;
        branch->left = first;
        branch->right = second;
        first->parent = branch;
        second->parent = branch;
        third->parent = root;
        first->window_count = second->window_count = third->window_count = 1;
        first->window_list[0] = first->window_order[0] = 8101;
        second->window_list[0] = second->window_order[0] = 8102;
        third->window_list[0] = third->window_order[0] = 8103;

        struct view view = { .sid = space_manager_active_space(), .layout = layouts[i], .root = root, .window_gap = 10, .flags = VIEW_ENABLE_GAP };
        struct window third_window = { .id = 8103 };
        view_remove_window_node(&view, &third_window);

        bool split_kept = root->split == SPLIT_X;
        bool ratio_kept = fabsf(root->ratio - 0.25f) < 0.001f;
        bool order_kept = root->left == first && root->right == second;
        bool placed_in_order = layouts[i] == VIEW_SCROLL ? first->area.x < second->area.x : first->area.y < second->area.y;
        linear_ok[i] = split_kept && ratio_kept && order_kept && placed_in_order;

        free(root);
        free(first);
        free(second);
    }

    struct view *bsp = angry_split_view(998, SPLIT_ALGO_SPIRAL);
    view_clear_flag(bsp, VIEW_SPLIT_ALGO);
    bsp->root->area = (struct area) { 0, 0, 3000, 1000 };
    struct window b1 = { .id = 8157 }, b2 = { .id = 8158 }, b3 = { .id = 8159 }, b4 = { .id = 8160 };
    view_add_window_node(bsp, &b1);
    view_add_window_node(bsp, &b2);
    view_add_window_node_with_insertion_point(bsp, &b3, b1.id);
    view_add_window_node_with_insertion_point(bsp, &b4, b2.id);
    struct window_node *spiral_root = bsp->root;
    view_remove_window_node(bsp, &b3);
    bool bsp_rotated = bsp->root == spiral_root &&
                       bsp->root->split == SPLIT_Y &&
                       fabs(bsp->root->ratio - g_space_manager.split_ratio) < 0.001f;
    view_destroy(bsp);

    g_space_manager.split_algorithm = saved_algorithm;
    g_window_manager.focused_window_id = saved_focus;
    g_window_manager.scroll_column_width = saved_width;
    g_window_manager.scroll_reversed = saved_reversed;
    g_window_manager.accordion_ribbon_width = saved_ribbon;

    ANGRY_ASSERT_ALL("spiral global algorithm must not rotate linear layouts on removal but must still rotate BSP",
                     linear_ok[0],
                     linear_ok[1],
                     bsp_rotated);
}

ANGRY_TEST(reflowsDwindleSplitAxisFromLiveArea)
{
    struct view *view = angry_split_view(996, SPLIT_ALGO_DWINDLE);
    struct window first = { .id = 8161 }, second = { .id = 8162 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    enum window_node_split landscape = view->root->split;

    view->root->area = (struct area) { 0, 0, 600, 1000 };
    window_node_update(view, view->root);
    enum window_node_split portrait = view->root->split;

    view->root->area = (struct area) { 0, 0, 1600, 400 };
    window_node_update(view, view->root);
    enum window_node_split wide = view->root->split;
    view_destroy(view);

    ANGRY_ASSERT_ALL("dwindle must recompute split direction from the live area",
                     landscape == SPLIT_Y,
                     portrait == SPLIT_X,
                     wide == SPLIT_Y);
}

ANGRY_TEST(preservesExplicitSplitOverrideInDwindle)
{
    struct view *view = angry_split_view(997, SPLIT_ALGO_DWINDLE);
    struct window first = { .id = 8163 }, second = { .id = 8164 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view->root->split = SPLIT_X;
    view->root->split_override = true;
    view->root->area = (struct area) { 0, 0, 1600, 400 };
    window_node_update(view, view->root);
    enum window_node_split overridden = view->root->split;

    view->root->split_override = false;
    window_node_update(view, view->root);
    enum window_node_split dynamic = view->root->split;
    view_destroy(view);

    ANGRY_ASSERT_ALL("dwindle must preserve explicit split overrides and resume dynamic splits after clearing them",
                     overridden == SPLIT_X,
                     dynamic == SPLIT_Y);
}

ANGRY_TEST(balancesAfterSplitAlgorithmChangeWhenAutoBalanceEnabled)
{
    struct view *view = angry_split_view(1007, SPLIT_ALGO_LONGEST_SIDE);
    view->auto_balance = SPLIT_Y;
    struct window first = { .id = 8256 }, second = { .id = 8257 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_set_split_algorithm_override(view, SPLIT_ALGO_GOLDEN);
    bool balanced = fabsf(view->root->ratio - 0.5f) < 0.001f;
    view_destroy(view);
    ANGRY_ASSERT(balanced, "auto_balance must rebalance after a split algorithm change clears cached ratios");
}

ANGRY_TEST(usesDocumentedSquareTieForLongestAndShortestSide)
{
    struct view view = { .layout = VIEW_BSP, .split_algorithm = SPLIT_ALGO_LONGEST_SIDE };
    view_set_flag(&view, VIEW_SPLIT_ALGO);
    struct window_node node = { .area = { 0, 0, 600, 600 } };
    bool longest_horizontal = window_node_get_split(&view, &node) == SPLIT_X;
    view.split_algorithm = SPLIT_ALGO_SHORTEST_SIDE;
    bool shortest_vertical = window_node_get_split(&view, &node) == SPLIT_Y;
    ANGRY_ASSERT_ALL("square split tie must be horizontal for longest_side and vertical for shortest_side",
                     longest_horizontal,
                     shortest_vertical);
}

ANGRY_TEST(equalizesInternalNodeRatioOnlyForRequestedAxis)
{
    struct window_node left = { .window_count = 1 }, right = { .window_count = 1 };
    struct window_node root = { .split = SPLIT_Y, .ratio = 0.8f, .left = &left, .right = &right };
    left.parent = &root;
    right.parent = &root;
    window_node_equalize(&root, SPLIT_X);
    bool kept_other_axis = fabsf(root.ratio - 0.8f) < 0.001f;
    window_node_equalize(&root, SPLIT_Y);
    bool cleared_matching_axis = root.ratio == 0.0f;
    ANGRY_ASSERT_ALL("equalize must clear only ratios on the requested split axis",
                     kept_other_axis,
                     cleared_matching_axis);
}

ANGRY_TEST(dwindleConstraintLimitsUseProspectiveChildArea)
{
    struct window w1 = { .id = 8261, .frame = { { 0, 0 }, { 200, 100 } }, .flags = 0 };
    struct window w2 = { .id = 8262, .frame = { { 0, 0 }, { 200, 100 } }, .flags = 0 };
    table_add(&g_window_manager.window, &w1.id, &w1);
    table_add(&g_window_manager.window, &w2.id, &w2);
    struct window_node leaf1 = { .parent = NULL, .window_count = 1, .window_list = { 8261 }, .window_order = { 8261 } };
    struct window_node leaf2 = { .parent = NULL, .window_count = 1, .window_list = { 8262 }, .window_order = { 8262 } };
    struct window_node branch = { .area = { 0, 0, 400, 800 }, .split = SPLIT_X, .left = &leaf1, .right = &leaf2, .window_count = 0 };
    leaf1.parent = &branch;
    leaf2.parent = &branch;
    struct view view = { .layout = VIEW_BSP, .split_algorithm = SPLIT_ALGO_DWINDLE };
    view_set_flag(&view, VIEW_SPLIT_ALGO);
    struct size_limits limits = window_node_size_limits_in_area(&view, &branch, (struct area) { 0, 0, 800, 400 });
    table_remove(&g_window_manager.window, &w1.id);
    table_remove(&g_window_manager.window, &w2.id);
    bool used_prospective_width = fabsf(limits.min_w - 400.0f) < 0.1f && fabsf(limits.min_h - 100.0f) < 0.1f;
    ANGRY_ASSERT(used_prospective_width, "dwindle constraint limits must use the child's prospective area, not its stale cached area");
}

ANGRY_TEST(keepsFirstWindowAsMasterAndTilesNewWindowsInRemainingArea)
{
    struct view *view = angry_split_view(998, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8161 }, second = { .id = 8162 }, third = { .id = 8163 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);

    struct window_node *master = view_find_window_node(view, first.id);
    struct window_node *second_node = view_find_window_node(view, second.id);
    struct window_node *third_node = view_find_window_node(view, third.id);
    bool master_is_left_leaf = master == view->root->left;
    bool stacked = second_node != master && third_node != master && second_node != third_node;
    enum window_node_split root_split = view->root->split;
    struct window_node *stack = view->root->right;
    bool stack_splits_vertically = stack && stack->split == SPLIT_X;
    view_destroy(view);

    ANGRY_ASSERT_ALL("master must keep the first window in the left pane and tile later windows in the stack",
                     master_is_left_leaf,
                     stacked,
                     root_split == SPLIT_Y,
                     stack_splits_vertically);
}

ANGRY_TEST(promotesStackWindowWhenMasterWindowIsRemoved)
{
    struct view *view = angry_split_view(999, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8171 }, second = { .id = 8172 }, third = { .id = 8173 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);

    view_remove_window_node(view, &first);

    struct window_node *master = view_find_window_node(view, second.id);
    struct window_node *other = view_find_window_node(view, third.id);
    bool second_is_master = master == view->root->left;
    bool third_remains = other != NULL && other != master;
    bool first_gone = view_find_window_node(view, first.id) == NULL;
    view_destroy(view);

    ANGRY_ASSERT_ALL("removing the master window must promote a window from the stack",
                     second_is_master,
                     third_remains,
                     first_gone);
}

ANGRY_TEST(movesFirstWindowToMasterSlotWhenSwitchingToMasterLayout)
{
    struct view *view = angry_split_view(1000, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8181 }, second = { .id = 8182 }, third = { .id = 8183 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node_with_insertion_point(view, &third, first.id);
    view->split_algorithm = SPLIT_ALGO_MASTER;
    view_ensure_master_layout(view);

    bool first_is_master = view_find_window_node(view, first.id) == view->root->left;
    bool others_stay = view_find_window_node(view, second.id) != NULL && view_find_window_node(view, third.id) != NULL;
    bool master_is_leaf = view->root->left->left == NULL && view->root->left->right == NULL;
    view_destroy(view);

    ANGRY_ASSERT_ALL("switching an existing view to master must move the first window into a master leaf",
                     first_is_master,
                     others_stay,
                     master_is_leaf);
}

ANGRY_TEST(keepsMasterLeafWhenInsertionTargetsItOrSplitIsCached)
{
    struct view *view = angry_split_view(1001, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8201 }, second = { .id = 8202 };
    struct window third = { .id = 8203 }, fourth = { .id = 8204 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view_add_window_node_with_insertion_point(view, &fourth, first.id);

    struct window_node *master = view_find_window_node(view, first.id);
    struct window_node *fourth_node = view_find_window_node(view, fourth.id);
    bool master_kept = master == view->root->left;
    bool fourth_in_stack = fourth_node != NULL && fourth_node != master;

    view->root->split = SPLIT_X;
    view_update(view);
    bool root_vertical = view->root->split == SPLIT_Y;
    view_destroy(view);

    ANGRY_ASSERT_ALL("master must reject explicit insertion into the master leaf and force a vertical root split",
                     master_kept,
                     fourth_in_stack,
                     root_vertical);
}

ANGRY_TEST(preservesMasterRatioWhenBalancing)
{
    struct view *view = angry_split_view(1002, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8211 }, second = { .id = 8212 }, third = { .id = 8213 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view->root->ratio = 0.7f;
    view_update(view);
    view_balance_window_tree(view, SPLIT_X | SPLIT_Y);
    view_update(view);
    float ratio = view->root->ratio;
    view_destroy(view);

    ANGRY_ASSERT(ratio == 0.7f, "balancing must keep the master pane ratio instead of shrinking it by leaf count");
}

ANGRY_TEST(remapsZoomPointersWhenSwitchingToMasterLayout)
{
    struct view *view = angry_split_view(1003, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8221 }, second = { .id = 8222 }, third = { .id = 8223 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node_with_insertion_point(view, &third, first.id);
    struct window_node *old_root = view->root;
    view_find_window_node(view, first.id)->zoom = old_root;
    view_find_window_node(view, second.id)->zoom = old_root;

    view->split_algorithm = SPLIT_ALGO_MASTER;
    view_ensure_master_layout(view);

    bool master_zoom = view_find_window_node(view, first.id)->zoom == view->root;
    bool other_zoom = view_find_window_node(view, second.id)->zoom == view->root;
    view_destroy(view);

    ANGRY_ASSERT_ALL("switching to master must remap zoom pointers to the new root",
                     master_zoom,
                     other_zoom);
}

ANGRY_TEST(remapsPromotedZoomWhenMasterWindowIsRemoved)
{
    struct view *view = angry_split_view(1004, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8231 }, second = { .id = 8232 }, third = { .id = 8233 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    struct window_node *promoted = view_find_window_node(view, second.id);
    promoted->zoom = view->root;
    view_remove_window_node(view, &first);

    struct window_node *master = view_find_window_node(view, second.id);
    bool master_kept = master == view->root->left;
    bool zoom_kept = master && master->zoom == view->root;
    bool insert_cleared = master && master->insert_dir == 0 && master->split == SPLIT_NONE && master->child == CHILD_NONE;
    view_destroy(view);

    ANGRY_ASSERT_ALL("promoting a window must preserve its zoom and clear stale insertion state",
                     master_kept,
                     zoom_kept,
                     insert_cleared);
}

ANGRY_TEST(recomputesCachedSplitsAndRatiosWhenAlgorithmChanges)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.5f;

    struct view *view = angry_split_view(1005, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8241 }, second = { .id = 8242 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view->root->ratio = 0.7f;
    view_update(view);

    view_set_split_algorithm_override(view, SPLIT_ALGO_GOLDEN);
    bool golden_split = view->root->split == SPLIT_Y;
    bool golden_ratio = fabsf(view->root->ratio - 0.618f) < 0.001f;

    view_set_split_algorithm_override(view, SPLIT_ALGO_HORIZONTAL);
    bool horizontal_split = view->root->split == SPLIT_X;
    bool horizontal_ratio = fabsf(view->root->ratio - 0.5f) < 0.001f;

    view->root->ratio = 0.7f;
    view_set_split_algorithm_override(view, SPLIT_ALGO_HORIZONTAL);
    bool kept_manual_ratio = fabsf(view->root->ratio - 0.7f) < 0.001f;

    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT_ALL("changing split algorithm must recompute cached axes and ratios while reloading the same algorithm keeps overrides",
                     golden_split,
                     golden_ratio,
                     horizontal_split,
                     horizontal_ratio,
                     kept_manual_ratio);
}


ANGRY_TEST(resetsStaleLeafCacheWhenAlgorithmChanges)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.5f;
    struct view *view = angry_split_view(1006, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8251 }, second = { .id = 8252 }, third = { .id = 8253 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_remove_window_node(view, &second);
    view->root->split = SPLIT_Y;
    view->root->ratio = 0.7f;
    view->root->child = CHILD_FIRST;

    view_set_split_algorithm_override(view, SPLIT_ALGO_HORIZONTAL);
    view_add_window_node(view, &third);

    bool split_applied = view->root->split == SPLIT_X;
    bool ratio_applied = fabs(view->root->ratio - g_space_manager.split_ratio) < 0.001f;
    bool placement_applied = window_node_contains_window(view->root->left, first.id);
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT_ALL("algorithm switch must clear stale leaf layout cache",
                     split_applied,
                     ratio_applied,
                     placement_applied);
}

ANGRY_TEST(preservesPromotedSubtreeOrientationWhenLeafIsRemoved)
{
    struct view *view = angry_split_view(1007, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8261 }, second = { .id = 8262 }, third = { .id = 8263 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node_with_insertion_point(view, &third, second.id);

    struct window_node *subtree = view->root->right;
    subtree->split = SPLIT_X;
    subtree->ratio = 0.65f;
    view_update(view);
    view_remove_window_node(view, &first);

    bool split_kept = view->root->split == SPLIT_X;
    bool ratio_kept = fabs(view->root->ratio - 0.65f) < 0.001f;
    view_destroy(view);

    ANGRY_ASSERT_ALL("removing a leaf must keep the promoted subtree split and ratio",
                     split_kept,
                     ratio_kept);
}

ANGRY_TEST(preservesStackOrientationWhenMasterWindowIsRemoved)
{
    struct view *view = angry_split_view(1008, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8271 }, second = { .id = 8272 }, third = { .id = 8273 }, fourth = { .id = 8274 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node_with_insertion_point(view, &third, second.id);
    view_add_window_node_with_insertion_point(view, &fourth, second.id);

    struct window_node *stack = view->root->right;
    stack->left->parent = stack;
    stack->right->parent = stack;
    struct window_node *temp = stack->left;
    stack->left = stack->right;
    stack->right = temp;
    stack->split = SPLIT_X;
    stack->ratio = 0.4f;
    stack->right->split = SPLIT_Y;
    stack->right->ratio = 0.65f;
    view_update(view);

    enum window_node_split inner_split = stack->right->split;
    float inner_ratio = stack->right->ratio;

    view_remove_window_node(view, &first);

    bool promoted_to_master = window_node_contains_window(view->root->left, third.id);
    bool split_kept = view->root->right->split == inner_split;
    bool ratio_kept = fabs(view->root->right->ratio - inner_ratio) < 0.001f;
    view_destroy(view);

    ANGRY_ASSERT_ALL("master promotion must keep the promoted stack subtree orientation",
                     promoted_to_master,
                     split_kept,
                     ratio_kept);
}

//
// NOTE: Synthetic trees against the real usable bounds of the displays. Never
// flush these made-up windows: removing a node must refresh geometry without
// touching the desktop.
//
static struct window_node *test_removal_leaf(uint32_t wid, struct window_node *parent)
{
    struct window_node *node = calloc(1, sizeof(struct window_node));
    node->parent = parent;
    node->window_count = 1;
    node->window_list[0] = wid;
    node->window_order[0] = wid;
    return node;
}

static bool test_removal_refresh(bool remove_left, bool subtree, bool auto_balance)
{
    uint64_t sid = display_space_id(CGMainDisplayID());
    if (!sid) return false;

    struct window_node *root = calloc(1, sizeof(struct window_node));
    struct view view = {0};
    view.sid = sid;
    view.root = root;
    view.layout = VIEW_BSP;
    view.auto_balance = auto_balance ? SPLIT_X : SPLIT_NONE;
    view.left_padding = 10;
    view.right_padding = 10;
    view.top_padding = 10;
    view.bottom_padding = 10;
    view.window_gap = 6;
    view_set_flag(&view, VIEW_ENABLE_PADDING);
    view_set_flag(&view, VIEW_ENABLE_GAP);

    root->split = SPLIT_X;
    root->ratio = 0.37f;
    root->left = test_removal_leaf(0x7fffffe1, root);
    root->right = test_removal_leaf(0x7fffffe2, root);
    struct window_node *survivor = remove_left ? root->right : root->left;
    if (subtree) {
        survivor->window_count = 0;
        survivor->split = SPLIT_X;
        survivor->ratio = 0.37f;
        survivor->left = test_removal_leaf(0x7fffffe3, survivor);
        survivor->right = test_removal_leaf(0x7fffffe4, survivor);
    }

    view_update(&view);
    struct area expected = root->area;
    // NOTE: model a cached, narrower usable area left by an earlier Dock state.
    root->area.w -= 56;
    window_node_update(&view, root);
    view_clear_flag(&view, VIEW_IS_DIRTY);

    struct window removed = {0};
    removed.id = remove_left ? 0x7fffffe1 : 0x7fffffe2;
    struct window_node *changed = view_remove_window_node(&view, &removed);
    bool ok = changed == root &&
              fabsf(root->area.x - expected.x) < 0.01f &&
              fabsf(root->area.y - expected.y) < 0.01f &&
              fabsf(root->area.w - expected.w) < 0.01f &&
              fabsf(root->area.h - expected.h) < 0.01f &&
              view_is_dirty(&view) && !view_is_invalid(&view) &&
              view_find_window_node(&view, removed.id) == NULL;
    if (subtree) {
        ok = ok && root->left && root->right;
        if (root->left && root->right) {
            ok = ok && fabsf((root->right->area.x + root->right->area.w) - (expected.x + expected.w)) < 0.01f;
            if (!auto_balance) ok = ok && fabsf(root->ratio - 0.37f) < 0.001f;
            free(root->left);
            free(root->right);
        }
    } else {
        ok = ok && root->window_count == 1;
    }
    free(root);
    return ok;
}

ANGRY_TEST(refreshesLeftSurvivorAreaAfterWindowRemoval)
{
    ANGRY_ASSERT(test_removal_refresh(false, false, false), "removing the right tiled window must refresh the surviving left window area");
}

ANGRY_TEST(refreshesRightSurvivorAreaAfterWindowRemoval)
{
    ANGRY_ASSERT(test_removal_refresh(true, false, false), "removing the left tiled window must refresh the surviving right window area");
}

ANGRY_TEST(refreshesSubtreeAreaWithoutBalancingAfterWindowRemoval)
{
    ANGRY_ASSERT(test_removal_refresh(true, true, false), "removing a tiled window must refresh a surviving subtree without resetting its split ratio");
}

ANGRY_TEST(keepsExplicitAutoBalanceWhenRemovingWindow)
{
    ANGRY_ASSERT(test_removal_refresh(false, true, true), "removing a tiled window must still apply explicit auto_balance");
}

ANGRY_TEST(refreshesEntireViewAfterRemovalBelowRoot)
{
    uint64_t sid = display_space_id(CGMainDisplayID());
    struct window_node *root = calloc(1, sizeof(struct window_node));
    struct view view = {0};
    view.sid = sid;
    view.root = root;
    view.layout = VIEW_BSP;
    root->split = SPLIT_X;
    root->ratio = 0.37f;
    root->left = calloc(1, sizeof(struct window_node));
    root->left->parent = root;
    root->left->split = SPLIT_Y;
    root->left->ratio = 0.61f;
    root->left->left = test_removal_leaf(0x7fffffe1, root->left);
    root->left->right = test_removal_leaf(0x7fffffe2, root->left);
    root->right = test_removal_leaf(0x7fffffe3, root);
    view_update(&view);
    struct area expected = root->right->area;
    root->area.w -= 56;
    window_node_update(&view, root);

    struct window removed = {0};
    removed.id = 0x7fffffe1;
    bool returned_root = view_remove_window_node(&view, &removed) == root;
    bool sibling_refreshed = fabsf(root->right->area.x - expected.x) < 0.01f &&
                             fabsf(root->right->area.w - expected.w) < 0.01f;
    bool ratio_kept = fabsf(root->ratio - 0.37f) < 0.001f;
    bool promoted = root->left->window_list[0] == 0x7fffffe2;
    free(root->left);
    free(root->right);
    free(root);
    ANGRY_ASSERT_ALL("removing a leaf below the root must refresh the whole view",
                     returned_root,
                     sibling_refreshed,
                     ratio_kept,
                     promoted);
}

ANGRY_TEST(clearsStaleLeafStateWhenStacking)
{
    struct view *view = angry_split_view(1009, SPLIT_ALGO_LONGEST_SIDE);
    struct window first = { .id = 8281 }, second = { .id = 8282 };

    view_add_window_node(view, &first);
    view->root->insert_dir = STACK;
    view->root->split = SPLIT_Y;
    view->root->child = CHILD_FIRST;

    view_add_window_node_with_insertion_point(view, &second, first.id);

    bool stacked = view->root->window_count == 2;
    bool cleared_split = view->root->split == SPLIT_NONE;
    bool cleared_child = view->root->child == CHILD_NONE;
    bool cleared_insert = view->root->insert_dir == 0;
    view_destroy(view);

    ANGRY_ASSERT_ALL("stacking must clear stale leaf split and child state",
                     stacked,
                     cleared_split,
                     cleared_child,
                     cleared_insert);
}

ANGRY_TEST(orientsMasterPaneForLeftRightTopBottom)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.3f;
    bool ok = true;
    for (int i = 0; i < 4; ++i) {
        enum master_side side = (enum master_side)i;
        struct view *view = angry_split_view(1100 + i, SPLIT_ALGO_MASTER);
        view->master_side = side;
        view_set_flag(view, VIEW_MASTER_SIDE);
        struct window first = { .id = 8400 + i * 10 }, second = { .id = 8401 + i * 10 }, third = { .id = 8402 + i * 10 };
        view_add_window_node(view, &first);
        view_add_window_node(view, &second);
        view_add_window_node(view, &third);
        struct window_node *master = view_master_leaf_node(view);
        struct window_node *stack = view_master_stack_root(view);
        enum window_node_split root_expected = (side == MASTER_SIDE_TOP || side == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
        enum window_node_split stack_expected = (side == MASTER_SIDE_TOP || side == MASTER_SIDE_BOTTOM) ? SPLIT_Y : SPLIT_X;
        bool master_ok = master && window_node_contains_window(master, first.id);
        bool root_ok = view->root->split == root_expected;
        bool stack_ok = stack && stack->split == stack_expected;
        bool area_ok = false;
        if (master) {
            struct area a = master->area;
            if (side == MASTER_SIDE_LEFT)   area_ok = fabsf(a.x) < 0.1f && fabsf(a.w - 300.0f) < 0.1f;
            if (side == MASTER_SIDE_RIGHT)  area_ok = fabsf(a.x - 700.0f) < 0.1f && fabsf(a.w - 300.0f) < 0.1f;
            if (side == MASTER_SIDE_TOP)    area_ok = fabsf(a.y) < 0.1f && fabsf(a.h - 180.0f) < 0.1f;
            if (side == MASTER_SIDE_BOTTOM) area_ok = fabsf(a.y - 420.0f) < 0.1f && fabsf(a.h - 180.0f) < 0.1f;
        }
        ok = ok && master_ok && root_ok && stack_ok && area_ok;
        view_destroy(view);
    }
    g_space_manager.split_ratio = saved_ratio;
    ANGRY_ASSERT(ok, "master_side must place the master pane and stack on the requested side");
}

ANGRY_TEST(centersMasterPaneWhenThreeOrMoreWindows)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.5f;
    struct view *view = angry_split_view(1110, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8440 }, second = { .id = 8441 }, third = { .id = 8442 }, fourth = { .id = 8443 }, fifth = { .id = 8444 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    struct window_node *master = view_master_leaf_node(view);
    bool fallback_left = master && master == view->root->left && window_node_contains_window(master, first.id) &&
                         view->root->split == SPLIT_Y && fabsf(master->area.w - 500.0f) < 0.1f;

    struct window_node *third_result = view_add_window_node(view, &third);
    bool flush_covers_root = third_result == view->root;
    master = view_master_leaf_node(view);
    bool center_shape = view->root->split == SPLIT_Y && view->root->right && !window_node_is_leaf(view->root->right) &&
                        view->root->right->split == SPLIT_Y;
    bool master_inner = master && master == view->root->right->left && window_node_contains_window(master, first.id);
    bool centered = master && fabsf(master->area.x - 250.0f) < 0.1f && fabsf(master->area.w - 500.0f) < 0.1f;
    bool slaves_sides = window_node_contains_window(view->root->left, second.id) &&
                        window_node_contains_window(view->root->right->right, third.id);

    view_add_window_node_with_insertion_point(view, &fourth, second.id);
    view_add_window_node_with_insertion_point(view, &fifth, third.id);
    bool stacks_split = view->root->left->split == SPLIT_X && view->root->right->right->split == SPLIT_X;

    struct window_node *removed_result = view_remove_window_node(view, &first);
    master = view_master_leaf_node(view);
    bool promoted = master && window_node_contains_window(master, second.id);
    bool still_centered = view->root->split == SPLIT_Y && view->root->right && !window_node_is_leaf(view->root->right) &&
                          view->root->right->left == master;
    bool returns_root_for_capture = removed_result == view->root;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT(flush_covers_root, "center expansion must flush the whole layout subtree");
    ANGRY_ASSERT(returns_root_for_capture, "center rebuild on removal must return the root so all moved leaves are captured");
    ANGRY_ASSERT_ALL("center master must fall back left for two windows, center itself with slave columns, and promote on removal",
                     fallback_left,
                     center_shape,
                     master_inner,
                     centered,
                     slaves_sides,
                     stacks_split,
                     promoted,
                     still_centered);
}

ANGRY_TEST(refreshesMasterSideLayoutOnOverride)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.4f;
    struct view *view = angry_split_view(1111, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8450 }, second = { .id = 8451 }, third = { .id = 8452 }, fourth = { .id = 8453 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view_add_window_node(view, &fourth);

    struct window_node *master = view_master_leaf_node(view);
    bool initial_left = master == view->root->left && window_node_contains_window(master, first.id) && view->root->split == SPLIT_Y;

    view_set_master_side_override(view, MASTER_SIDE_RIGHT);
    master = view_master_leaf_node(view);
    bool right = view->root->split == SPLIT_Y && master == view->root->right && window_node_contains_window(master, first.id) &&
                 view_master_stack_root(view) == view->root->left && !window_node_is_leaf(view->root->left) && view->root->left->split == SPLIT_X;

    view_set_master_side_override(view, MASTER_SIDE_TOP);
    master = view_master_leaf_node(view);
    bool top = view->root->split == SPLIT_X && master == view->root->left && window_node_contains_window(master, first.id) &&
               view_master_stack_root(view) == view->root->right && !window_node_is_leaf(view->root->right) && view->root->right->split == SPLIT_Y;

    view_set_master_side_override(view, MASTER_SIDE_CENTER);
    master = view_master_leaf_node(view);
    bool center = view->root->split == SPLIT_Y && view->root->right && !window_node_is_leaf(view->root->right) &&
                  view->root->right->split == SPLIT_Y && master == view->root->right->left && window_node_contains_window(master, first.id);

    view_set_master_side_override(view, MASTER_SIDE_LEFT);
    master = view_master_leaf_node(view);
    bool back_left = view->root->split == SPLIT_Y && master == view->root->left && window_node_contains_window(master, first.id) &&
                     view_master_stack_root(view) == view->root->right && !window_node_is_leaf(view->root->right) && view->root->right->split == SPLIT_X;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT_ALL("changing master_side must rebuild the master layout and preserve the master window",
                     initial_left, right, top, center, back_left);
}

ANGRY_TEST(preservesMasterStackOnRotateAndMirrorAcrossSides)
{
    bool ok = true;
    for (int i = 0; i < 5; ++i) {
        enum master_side side = (enum master_side)i;
        struct view *view = angry_split_view(1120 + i, SPLIT_ALGO_MASTER);
        view->master_side = side;
        view_set_flag(view, VIEW_MASTER_SIDE);
        struct window first = { .id = 8460 + i * 10 }, second = { .id = 8461 + i * 10 }, third = { .id = 8462 + i * 10 }, fourth = { .id = 8463 + i * 10 };
        view_add_window_node(view, &first);
        view_add_window_node(view, &second);
        view_add_window_node(view, &third);
        view_add_window_node(view, &fourth);
        view_rotate_master_stack(view, 90);
        view_mirror_master_stack(view, SPLIT_X);
        view_update(view);
        struct window_node *master = view_master_leaf_node(view);
        enum window_node_split expected = (side == MASTER_SIDE_TOP || side == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
        bool center = side == MASTER_SIDE_CENTER;
        bool side_ok = master && window_node_contains_window(master, first.id) && view->root->split == expected;
        if (center) side_ok = side_ok && view->root->right && !window_node_is_leaf(view->root->right) && view->root->right->split == SPLIT_Y && view->root->right->left == master;
        ok = ok && side_ok;
        view_destroy(view);
    }
    ANGRY_ASSERT(ok, "rotating and mirroring must transform only the master stacks and leave the master pane in place");
}

ANGRY_TEST(redirectsMasterInsertionTargetsForSidesAndCenter)
{
    bool ok = true;
    for (int i = 0; i < 5; ++i) {
        enum master_side side = (enum master_side)i;
        struct view *view = angry_split_view(1130 + i, SPLIT_ALGO_MASTER);
        view->master_side = side;
        view_set_flag(view, VIEW_MASTER_SIDE);
        struct window first = { .id = 8480 + i * 10 }, second = { .id = 8481 + i * 10 }, third = { .id = 8482 + i * 10 }, fourth = { .id = 8483 + i * 10 };
        view_add_window_node(view, &first);
        view_add_window_node(view, &second);
        view_add_window_node(view, &third);
        view_add_window_node_with_insertion_point(view, &fourth, first.id);
        struct window_node *master = view_master_leaf_node(view);
        struct window_node *fourth_node = view_find_window_node(view, fourth.id);
        enum window_node_split expected = (side == MASTER_SIDE_TOP || side == MASTER_SIDE_BOTTOM) ? SPLIT_X : SPLIT_Y;
        bool side_ok = master && window_node_contains_window(master, first.id) && fourth_node && fourth_node != master &&
                       view->root->split == expected;
        ok = ok && side_ok;
        view_destroy(view);
    }
    ANGRY_ASSERT(ok, "insertion targeting the master must redirect into the stack for every master side");
}

ANGRY_TEST(clearsPendingInsertionStateWhenPromotingStackWindow)
{
    struct view *view = angry_split_view(1140, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8500 }, second = { .id = 8501 }, third = { .id = 8502 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    struct window_node *promoted = window_node_find_first_leaf(view_master_stack_root(view));
    promoted->insert_dir = DIR_EAST;
    promoted->split = SPLIT_Y;
    promoted->split_override = true;
    promoted->child = CHILD_SECOND;
    view->insertion_point = second.id;

    view_remove_window_node(view, &first);
    struct window_node *master = view_master_leaf_node(view);
    bool promoted_ok = master && window_node_contains_window(master, second.id);
    bool cleared = master && master->insert_dir == 0 && master->split == SPLIT_NONE && !master->split_override && master->child == CHILD_NONE;
    bool point_cleared = view->insertion_point == 0;
    view_destroy(view);
    ANGRY_ASSERT_ALL("promoting a stack window must clear its pending insertion state and insertion point",
                     promoted_ok, cleared, point_cleared);
}

ANGRY_TEST(preservesPendingInsertionStateAcrossMasterSideChange)
{
    struct view *view = angry_split_view(1141, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8510 }, second = { .id = 8511 }, third = { .id = 8512 }, fourth = { .id = 8513 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    struct window_node *second_node = view_find_window_node(view, second.id);
    second_node->insert_dir = STACK;
    view->insertion_point = second.id;

    view->master_side = MASTER_SIDE_RIGHT;
    view_set_flag(view, VIEW_MASTER_SIDE);
    view_refresh_master_layout_for_side_change(view, MASTER_SIDE_LEFT);
    second_node = view_find_window_node(view, second.id);
    struct window_node *master = view_master_leaf_node(view);
    bool side_changed = master && master == view->root->right && window_node_contains_window(master, first.id);
    bool preserved = second_node && second_node->insert_dir == STACK && view->insertion_point == second.id;

    view_add_window_node(view, &fourth);
    second_node = view_find_window_node(view, second.id);
    bool stacked = second_node && second_node->window_count == 2 && window_node_contains_window(second_node, fourth.id);
    bool cleared = second_node && second_node->insert_dir == 0 && second_node->split == SPLIT_NONE &&
                   !second_node->split_override && second_node->child == CHILD_NONE && view->insertion_point == 0;
    view_destroy(view);

    ANGRY_ASSERT_ALL("changing master_side must preserve pending stack insertion on slave leaves",
                     side_changed, preserved, stacked, cleared);
}

ANGRY_TEST(preservesMasterRatiosWhenBalancingCenterLayout)
{
    struct view *view = angry_split_view(1142, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8520 }, second = { .id = 8521 }, third = { .id = 8522 }, fourth = { .id = 8523 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view_add_window_node(view, &fourth);
    view->root->ratio = 0.3f;
    view->root->right->ratio = 0.7f;
    view_balance_window_tree(view, SPLIT_X | SPLIT_Y);
    bool root_kept = fabsf(view->root->ratio - 0.3f) < 0.001f;
    bool inner_kept = fabsf(view->root->right->ratio - 0.7f) < 0.001f;
    view_destroy(view);
    ANGRY_ASSERT_ALL("balancing center master must preserve master and inner ratios", root_kept, inner_kept);
}

ANGRY_TEST(resetsCenterFallbackRatioWhenSlaveIsRemoved)
{
    struct view *view = angry_split_view(1200, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8501 }, second = { .id = 8502 }, third = { .id = 8503 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view_remove_window_node(view, &second);
    bool fallback = view->root->split == SPLIT_Y && window_node_contains_window(view->root->left, first.id) &&
                    window_node_contains_window(view->root->right, third.id) &&
                    fabsf(view->root->ratio - g_space_manager.split_ratio) < 0.001f;
    view_destroy(view);
    ANGRY_ASSERT(fallback, "center falling back to two panes must reset the copied inner ratio to the master default");
}

ANGRY_TEST(preservesMasterRatioWhenThirdWindowIsAdded)
{
    struct view *view = angry_split_view(1201, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8511 }, second = { .id = 8512 }, third = { .id = 8513 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view->root->ratio = 0.7f;
    view->root->area = (struct area) { 0, 0, 1000, 600 };
    window_node_update(view, view->root);
    struct window_node *root_before = view->root;
    struct window_node *master_before = view_find_window_node(view, first.id);
    view_add_window_node(view, &third);
    bool preserved = view->root == root_before &&
                     view_find_window_node(view, first.id) == master_before &&
                     fabsf(view->root->ratio - 0.7f) < 0.001f &&
                     fabsf(master_before->area.w - 700.0f) < 0.1f;
    view_destroy(view);
    ANGRY_ASSERT(preserved, "adding the third master window must keep the resized master ratio and tree root");
}

ANGRY_TEST(treatsCenterFirstAndLastInsertionAsRequestedStacks)
{
    enum window_insertion_point saved_point = g_space_manager.window_insertion_point;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 0;
    struct view *view = angry_split_view(1202, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8521 }, second = { .id = 8522 }, third = { .id = 8523 };
    struct window fourth = { .id = 8524 }, fifth = { .id = 8525 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);

    g_space_manager.window_insertion_point = INSERT_LAST;
    view_add_window_node(view, &fourth);
    struct window_node *right_stack = view->root->right->right;
    bool last_on_right = right_stack && !window_node_is_leaf(right_stack) &&
                         view_find_window_node(view, third.id)->parent == right_stack &&
                         view_find_window_node(view, fourth.id)->parent == right_stack &&
                         window_node_is_leaf(view->root->left);

    g_space_manager.window_insertion_point = INSERT_FIRST;
    view_add_window_node(view, &fifth);
    struct window_node *left_stack = view->root->left;
    bool first_on_left = left_stack && !window_node_is_leaf(left_stack) &&
                         view_find_window_node(view, second.id)->parent == left_stack &&
                         view_find_window_node(view, fifth.id)->parent == left_stack;
    view_destroy(view);
    g_space_manager.window_insertion_point = saved_point;
    g_window_manager.focused_window_id = saved_focus;
    ANGRY_ASSERT_ALL("center insertion_point must target left stack for first and right stack for last",
                     last_on_right,
                     first_on_left);
}

static bool angry_master_stack_splits_match(struct window_node *node, enum window_node_split split)
{
    if (!node || (node->left == NULL && node->right == NULL)) return true;
    if (!node->split_override && node->split != split) return false;
    return angry_master_stack_splits_match(node->left, split) &&
           angry_master_stack_splits_match(node->right, split);
}

ANGRY_TEST(retunesNestedMasterStackSplitsWhenSideChanges)
{
    float saved_ratio = g_space_manager.split_ratio;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    enum window_insertion_point saved_point = g_space_manager.window_insertion_point;
    g_space_manager.split_ratio = 0.5f;
    g_window_manager.focused_window_id = 0;
    g_space_manager.window_insertion_point = INSERT_FOCUSED;

    struct view *view = angry_split_view(1230, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_LEFT;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window windows[5];
    for (int i = 0; i < 5; ++i) {
        windows[i] = (struct window) { .id = 8610 + i };
        if (i < 2) view_add_window_node(view, &windows[i]);
        else view_add_window_node_with_insertion_point(view, &windows[i], windows[1].id);
    }

    struct window_node *stack = view->root->right;
    struct window_node *nested = stack && stack->left ? stack->left->left : NULL;
    bool has_nested = nested && !window_node_is_leaf(stack->left) && !window_node_is_leaf(nested);
    if (has_nested) {
        nested->split_override = true;
        nested->split = SPLIT_X;
    }

    view_set_master_side_override(view, MASTER_SIDE_TOP);
    stack = view->root->right;
    bool top_root = view->root->split == SPLIT_X;
    bool all_retuned = has_nested && stack && stack->left && stack->split == SPLIT_Y &&
                       stack->left->split == SPLIT_Y &&
                       angry_master_stack_splits_match(stack->left->right, SPLIT_Y) &&
                       angry_master_stack_splits_match(stack->right, SPLIT_Y);
    bool override_kept = has_nested && nested->split == SPLIT_X && nested->split_override;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;
    g_window_manager.focused_window_id = saved_focus;
    g_space_manager.window_insertion_point = saved_point;

    ANGRY_ASSERT_ALL("changing master_side must retune every nested slave stack split without clearing overrides",
                     top_root,
                     all_retuned,
                     override_kept);
}

ANGRY_TEST(retunesCenterStackSplitsWhenLeavingCenter)
{
    float saved_ratio = g_space_manager.split_ratio;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    enum window_insertion_point saved_point = g_space_manager.window_insertion_point;
    g_space_manager.split_ratio = 0.5f;
    g_window_manager.focused_window_id = 0;
    g_space_manager.window_insertion_point = INSERT_FOCUSED;

    struct view *view = angry_split_view(1231, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_LEFT;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window windows[7];
    for (int i = 0; i < 7; ++i) {
        windows[i] = (struct window) { .id = 8620 + i };
        if (i < 2) view_add_window_node(view, &windows[i]);
        else view_add_window_node_with_insertion_point(view, &windows[i], windows[1].id);
    }

    view_set_master_side_override(view, MASTER_SIDE_CENTER);
    view_set_master_side_override(view, MASTER_SIDE_TOP);
    struct window_node *stack = view->root->right;
    bool top_root = view->root->split == SPLIT_X;
    bool all_retuned = stack && !window_node_is_leaf(stack) && stack->split == SPLIT_Y &&
                       angry_master_stack_splits_match(stack, SPLIT_Y);
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;
    g_window_manager.focused_window_id = saved_focus;
    g_space_manager.window_insertion_point = saved_point;

    ANGRY_ASSERT_ALL("leaving center master must retune every nested stack split to the new slave axis",
                     top_root,
                     all_retuned);
}

ANGRY_TEST(preservesMasterShareAbovePointEightWhenLeavingCenter)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.85f;
    struct view *view = angry_split_view(1232, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8630 }, second = { .id = 8631 }, third = { .id = 8632 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);

    view_set_master_side_override(view, MASTER_SIDE_LEFT);
    bool left_root = view->root->split == SPLIT_Y;
    bool share_kept = fabsf(view->root->ratio - 0.85f) < 0.001f;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT_ALL("leaving center master must keep split_ratio values above 0.8",
                     left_root,
                     share_kept);
}

ANGRY_TEST(derivesCenterMasterShareFromResizedRootRatio)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.5f;
    struct view *view = angry_split_view(1233, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8640 }, second = { .id = 8641 }, third = { .id = 8642 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view->root->ratio = 0.2f;
    view->root->right->ratio = 0.5f;

    view_set_master_side_override(view, MASTER_SIDE_LEFT);
    bool share_kept = fabsf(view->root->ratio - 0.4f) < 0.001f;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT(share_kept, "leaving center master must derive the master share from root and inner ratios");
}

ANGRY_TEST(balancesMasterStackWhenSideChangesWithAutoBalance)
{
    float saved_ratio = g_space_manager.split_ratio;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    enum window_insertion_point saved_point = g_space_manager.window_insertion_point;
    g_space_manager.split_ratio = 0.5f;
    g_window_manager.focused_window_id = 0;
    g_space_manager.window_insertion_point = INSERT_FOCUSED;

    struct view *view = angry_split_view(1234, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_LEFT;
    view_set_flag(view, VIEW_MASTER_SIDE);
    view->auto_balance = SPLIT_X | SPLIT_Y;
    struct window windows[6];
    for (int i = 0; i < 6; ++i) {
        windows[i] = (struct window) { .id = 8650 + i };
        if (i < 2) view_add_window_node(view, &windows[i]);
        else view_add_window_node_with_insertion_point(view, &windows[i], windows[1].id);
    }

    view_set_master_side_override(view, MASTER_SIDE_CENTER);
    struct window_node *left_stack = view->root->left;
    struct window_node *right_stack = view->root->right ? view->root->right->right : NULL;
    bool left_balanced = left_stack && !window_node_is_leaf(left_stack) &&
                         fabsf(left_stack->ratio - (1.0f / 3.0f)) < 0.001f &&
                         left_stack->right && !window_node_is_leaf(left_stack->right) &&
                         fabsf(left_stack->right->ratio - 0.5f) < 0.001f;
    bool right_balanced = right_stack && !window_node_is_leaf(right_stack) &&
                          fabsf(right_stack->ratio - 0.5f) < 0.001f;
    bool center_ratios_kept = fabsf(view->root->ratio - 0.25f) < 0.001f &&
                              view->root->right && fabsf(view->root->right->ratio - (2.0f / 3.0f)) < 0.001f;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;
    g_window_manager.focused_window_id = saved_focus;
    g_space_manager.window_insertion_point = saved_point;

    ANGRY_ASSERT_ALL("master_side changes must balance the rebuilt master layout when auto_balance is set",
                     left_balanced,
                     right_balanced,
                     center_ratios_kept);
}

ANGRY_TEST(doesNotUpdateNonBspViewOnMasterSideChange)
{
    struct view *view = angry_split_view(1235, SPLIT_ALGO_MASTER);
    view->layout = VIEW_FLOAT;
    view_clear_flag(view, VIEW_IS_VALID);
    view_clear_flag(view, VIEW_IS_DIRTY);

    view_set_master_side_override(view, MASTER_SIDE_RIGHT);
    bool untouched = !view_check_flag(view, VIEW_IS_VALID) && !view_check_flag(view, VIEW_IS_DIRTY);
    bool override_set = view_check_flag(view, VIEW_MASTER_SIDE) && view->master_side == MASTER_SIDE_RIGHT;
    view_destroy(view);

    ANGRY_ASSERT_ALL("changing master_side on a non-BSP view must not update or flush it",
                     untouched,
                     override_set);
}

ANGRY_TEST(clearsStaleSlaveLeafStateWhenCenterMasterExpands)
{
    struct view *view = angry_split_view(1236, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8660 }, second = { .id = 8661 }, third = { .id = 8662 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    struct window_node *slave = view_find_window_node(view, second.id);
    slave->split = SPLIT_Y;
    slave->split_override = true;
    slave->child = CHILD_SECOND;
    slave->insert_dir = DIR_EAST;
    view->insertion_point = second.id;

    view_add_window_node(view, &third);
    slave = view_find_window_node(view, second.id);
    bool expanded = view->root && view->root->split == SPLIT_Y && !window_node_is_leaf(view->root->right) &&
                    view->root->left == slave && view_master_leaf_node(view) &&
                    view_master_leaf_node(view) == view->root->right->left;
    bool cleared = slave && slave->split == SPLIT_NONE && !slave->split_override &&
                   slave->child == CHILD_NONE && slave->insert_dir == 0 && view->insertion_point == 0;
    view_destroy(view);

    ANGRY_ASSERT_ALL("center master expansion must clear stale split and insertion state from the old slave leaf",
                     expanded,
                     cleared);
}

ANGRY_TEST(addsCenterSlaveToFocusedColumnOrLeftWhenMasterFocused)
{
    uint32_t saved_focus = g_window_manager.focused_window_id;
    enum window_insertion_point saved_point = g_space_manager.window_insertion_point;
    g_window_manager.focused_window_id = 0;
    g_space_manager.window_insertion_point = INSERT_FOCUSED;
    struct view *view = angry_split_view(1237, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8670 }, second = { .id = 8671 }, third = { .id = 8672 };
    struct window fourth = { .id = 8673 }, fifth = { .id = 8674 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);

    g_window_manager.focused_window_id = third.id;
    view_add_window_node(view, &fourth);
    struct window_node *right_stack = view->root->right ? view->root->right->right : NULL;
    bool fourth_on_right = right_stack && !window_node_is_leaf(right_stack) &&
                           view_find_window_node(view, third.id)->parent == right_stack &&
                           view_find_window_node(view, fourth.id)->parent == right_stack &&
                           window_node_is_leaf(view->root->left);

    g_window_manager.focused_window_id = first.id;
    view_add_window_node(view, &fifth);
    struct window_node *left_stack = view->root->left;
    bool fifth_on_left = left_stack && !window_node_is_leaf(left_stack) &&
                         view_find_window_node(view, second.id)->parent == left_stack &&
                         view_find_window_node(view, fifth.id)->parent == left_stack;
    view_destroy(view);
    g_window_manager.focused_window_id = saved_focus;
    g_space_manager.window_insertion_point = saved_point;

    ANGRY_ASSERT_ALL("center insertion must join the focused slave column and fall back to the left column when the master is focused",
                     fourth_on_right,
                     fifth_on_left);
}

ANGRY_TEST(selectsFirstWindowWhenSwitchingToMasterFromOtherAlgorithms)
{
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 0;
    enum master_side sides[3] = { MASTER_SIDE_RIGHT, MASTER_SIDE_BOTTOM, MASTER_SIDE_CENTER };
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        struct view *view = angry_split_view(1210 + i, SPLIT_ALGO_LONGEST_SIDE);
        struct window first = { .id = 8540 + i * 10 }, second = { .id = 8541 + i * 10 }, third = { .id = 8542 + i * 10 };
        view_add_window_node(view, &first);
        view_add_window_node(view, &second);
        view_add_window_node(view, &third);
        view->master_side = sides[i];
        view_set_flag(view, VIEW_MASTER_SIDE);
        view_set_split_algorithm_override(view, SPLIT_ALGO_MASTER);
        struct window_node *master = view_master_leaf_node(view);
        ok = ok && master && window_node_contains_window(master, first.id);
        view_destroy(view);
    }
    g_window_manager.focused_window_id = saved_focus;
    ANGRY_ASSERT(ok, "switching an existing tree to master must choose the first leaf, not a new-side leaf");
}

ANGRY_TEST(preservesRatioAndStackOverrideAcrossMasterSideChange)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.5f;
    struct view *view = angry_split_view(1220, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8560 }, second = { .id = 8561 }, third = { .id = 8562 }, fourth = { .id = 8563 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view_add_window_node(view, &fourth);
    view->root->ratio = 0.7f;
    struct window_node *stack = view->root->right;
    window_node_rotate(stack, 90);
    view_update(view);

    view_set_master_side_override(view, MASTER_SIDE_RIGHT);
    bool master_right = view_master_leaf_node(view) == view->root->right &&
                        window_node_contains_window(view_master_leaf_node(view), first.id);
    bool ratio_kept = fabsf(view->root->ratio - 0.3f) < 0.001f;
    bool stack_kept = view->root->left == stack && stack->split == SPLIT_Y && stack->split_override;
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;
    ANGRY_ASSERT_ALL("changing master_side must keep the resized master share and stack override",
                     master_right,
                     ratio_kept,
                     stack_kept);
}

ANGRY_TEST(clearsZoomWhenCenterExpansionWithPersistenceDisabled)
{
    bool saved_persist = g_space_manager.window_zoom_persist;
    g_space_manager.window_zoom_persist = false;
    struct view *view = angry_split_view(1221, SPLIT_ALGO_MASTER);
    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    struct window first = { .id = 8570 }, second = { .id = 8571 }, third = { .id = 8572 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_find_window_node(view, first.id)->zoom = view->root;
    view_find_window_node(view, second.id)->zoom = view->root;
    view_add_window_node(view, &third);
    bool zoom_cleared = view_find_window_node(view, first.id)->zoom == NULL &&
                        view_find_window_node(view, second.id)->zoom == NULL &&
                        view_find_window_node(view, third.id)->zoom == NULL;
    view_destroy(view);
    g_space_manager.window_zoom_persist = saved_persist;
    ANGRY_ASSERT(zoom_cleared, "center expansion must clear zoom state when zoom persistence is disabled");
}

ANGRY_TEST(keepsMasterPaneLeftWhenRotatingOrMirroringStack)
{
    struct view *view = angry_split_view(1005, SPLIT_ALGO_MASTER);
    struct window first = { .id = 8241 }, second = { .id = 8242 }, third = { .id = 8243 };

    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    window_node_rotate(view_master_stack_root(view), 90);
    view_update(view);
    window_node_mirror(view_master_stack_root(view), SPLIT_X);
    view_update(view);

    bool master_kept = view_find_window_node(view, first.id) == view->root->left;
    bool root_vertical = view->root->split == SPLIT_Y;
    view_destroy(view);

    ANGRY_ASSERT_ALL("rotating and mirroring a master view must only transform the stack subtree",
                     master_kept,
                     root_vertical);
}

ANGRY_TEST(keepsWholeWindowListOfFullStackOutOfNextTemporaryAllocation) {
    struct view *view = view_create(997);
    view->layout = VIEW_STACK;
    struct window windows[NODE_MAX_WINDOW_COUNT];
    for (int i = 0; i < NODE_MAX_WINDOW_COUNT; ++i) {
        windows[i] = (struct window) { .id = 7300 + i };
        view_add_window_node(view, &windows[i]);
    }
    int count = 0;
    uint32_t *list = view_find_window_list(view, &count);
    uint32_t *next = ts_alloc_list(uint32_t, NODE_MAX_WINDOW_COUNT);
    memset(next, 0xff, sizeof(uint32_t) * NODE_MAX_WINDOW_COUNT);
    bool intact = count == NODE_MAX_WINDOW_COUNT;
    for (int i = 0; intact && i < count; ++i) intact = list[i] != 0xffffffff;
    view_destroy(view);
    ANGRY_ASSERT(intact, "the next temporary allocation overwrote the window list of a full stack");
}

ANGRY_TEST(keepsWantedSplitLengthWhenNeitherChildHasLimits) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 0.0f, INFINITY, 0.0f, INFINITY);
    ANGRY_ASSERT(length == 500.0f, "window_node_constrain_first_length moved a split that no limit asked to move");
}

ANGRY_TEST(growsFirstChildToItsMinSize) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 740.0f, INFINITY, 0.0f, INFINITY);
    ANGRY_ASSERT(length == 740.0f, "window_node_constrain_first_length did not give the first child its min size");
}

ANGRY_TEST(shrinksFirstChildToLeaveSecondItsMinSize) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 0.0f, INFINITY, 754.0f, INFINITY);
    ANGRY_ASSERT(length == 246.0f, "window_node_constrain_first_length did not leave the second child its min size");
}

ANGRY_TEST(shrinksFirstChildToItsMaxSize) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 0.0f, 300.0f, 0.0f, INFINITY);
    ANGRY_ASSERT(length == 300.0f, "window_node_constrain_first_length let the first child grow past its max size");
}

ANGRY_TEST(growsFirstChildWhenSecondReachesItsMaxSize) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 0.0f, INFINITY, 0.0f, 300.0f);
    ANGRY_ASSERT(length == 700.0f, "window_node_constrain_first_length did not give the room the second child can not use to the first");
}

ANGRY_TEST(splitsShortfallInProportionToMinSizesWhenTheyDoNotFit) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 900.0f, INFINITY, 600.0f, INFINITY);
    ANGRY_ASSERT(length == 600.0f, "window_node_constrain_first_length did not share the shortfall in proportion to the min sizes");
}

ANGRY_TEST(keepsFirstChildMaxWhenBothMaxSizesCanNotFillTheArea) {
    float length = window_node_constrain_first_length(1000.0f, 500.0f, 0.0f, 300.0f, 0.0f, 300.0f);
    ANGRY_ASSERT(length == 300.0f, "window_node_constrain_first_length let the first child pass its max size when neither child can fill the area");
}

ANGRY_TEST(learnsMinSizeOfWindowThatStaysLargerThanItsArea) {
    CGSize learned = window_learn_min_size(CGSizeZero, 433.0f, 534.0f, CGSizeMake(862.0f, 534.0f));
    ANGRY_ASSERT(learned.width == 862.0f && learned.height == 0.0f, "window_learn_min_size did not learn the width a window refused to give up");
}

ANGRY_TEST(ignoresOvershootOfWindowRoundingToItsSteps) {
    CGSize learned = window_learn_min_size(CGSizeZero, 822.0f, 534.5f, CGSizeMake(825.0f, 539.0f));
    ANGRY_ASSERT(CGSizeEqualToSize(learned, CGSizeZero), "window_learn_min_size took the step rounding of a terminal for a min size");
}

ANGRY_TEST(forgetsLearnedMinSizeOnceWindowFitsInLess) {
    CGSize learned = window_learn_min_size(CGSizeMake(862.0f, 0.0f), 700.0f, 534.0f, CGSizeMake(672.0f, 534.0f));
    ANGRY_ASSERT(learned.width == 0.0f, "window_learn_min_size kept a min size the window no longer needs");
}

ANGRY_TEST(keepsLearnedMinSizeWhileWindowStillNeedsIt) {
    CGSize learned = window_learn_min_size(CGSizeMake(862.0f, 0.0f), 862.0f, 534.0f, CGSizeMake(862.0f, 534.0f));
    ANGRY_ASSERT(learned.width == 862.0f, "window_learn_min_size dropped a min size the window still fills");
}

ANGRY_TEST(followsWindowThatGrowsPastItsLearnedMinSizeInSmallSteps) {
    CGSize learned = window_learn_min_size(CGSizeMake(839.0f, 0.0f), 839.0f, 534.0f, CGSizeMake(862.0f, 534.0f));
    ANGRY_ASSERT(learned.width == 862.0f, "window_learn_min_size ignored a window growing past its learned min size by less than the tolerance");
}

ANGRY_TEST(remembersSizeWindowSettlesAtWhenItRoundsToItsSteps) {
    CGSize requested = CGSizeZero, settled = CGSizeZero;
    bool changed = window_settle_size(&requested, &settled, 874.0f, 534.0f, CGSizeMake(874.0f, 539.0f));
    ANGRY_ASSERT(changed && requested.height == 534.0f && settled.height == 539.0f && requested.width == 0.0f,
                 "window_settle_size did not remember the height a terminal rounded its tile to");
}

ANGRY_TEST(keepsSettledSizeOnceWindowIsGivenIt) {
    CGSize requested = CGSizeMake(0.0f, 534.0f), settled = CGSizeMake(0.0f, 539.0f);
    bool changed = window_settle_size(&requested, &settled, 874.0f, 539.0f, CGSizeMake(874.0f, 539.0f));
    ANGRY_ASSERT(!changed && requested.height == 534.0f && settled.height == 539.0f,
                 "window_settle_size forgot the settled size of a window that now has exactly that size");
}

ANGRY_TEST(forgetsSettledSizeWhenWindowTakesAnotherSizeExactly) {
    CGSize requested = CGSizeMake(0.0f, 534.0f), settled = CGSizeMake(0.0f, 539.0f);
    window_settle_size(&requested, &settled, 874.0f, 700.0f, CGSizeMake(874.0f, 700.0f));
    ANGRY_ASSERT(requested.height == 0.0f && settled.height == 0.0f,
                 "window_settle_size kept a settled size for a window that took a new size exactly");
}

ANGRY_TEST(leavesLargeRefusalToMinSizeLearning) {
    CGSize requested = CGSizeZero, settled = CGSizeZero;
    window_settle_size(&requested, &settled, 433.0f, 534.0f, CGSizeMake(862.0f, 534.0f));
    ANGRY_ASSERT(requested.width == 0.0f && settled.width == 0.0f,
                 "window_settle_size took a min size refusal for a step");
}

static void stack_indicator_test_view_init(struct view *view, struct window_node *root, int left_padding, int right_padding) {
    memset(view, 0, sizeof(*view));
    memset(root, 0, sizeof(*root));
    view->layout = VIEW_BSP;
    view->flags = VIEW_ENABLE_PADDING;
    view->left_padding = left_padding;
    view->right_padding = right_padding;
    view->root = root;
    root->area = (struct area) { .x = 24.0f, .y = 40.0f, .w = 952.0f, .h = 600.0f };
}

ANGRY_TEST(placesStackIndicatorInLeftPaddingForLeftSideBspStack) {
    bool saved_indicator = g_window_manager.stack_indicator;
    int saved_pos = g_window_manager.stack_indicator_position;
    g_window_manager.stack_indicator = true;
    g_window_manager.stack_indicator_position = STACK_INDICATOR_MIDDLE;

    struct view view;
    struct window_node root, left = {0}, right = {0};
    stack_indicator_test_view_init(&view, &root, 24, 24);
    root.split = SPLIT_Y;
    root.left = &left;
    root.right = &right;
    left.parent = &root;
    right.parent = &root;
    left.area = (struct area) { .x = 24.0f, .y = 40.0f, .w = 472.0f, .h = 600.0f };
    right.area = (struct area) { .x = 504.0f, .y = 40.0f, .w = 472.0f, .h = 600.0f };
    left.window_count = 2;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &left, &frame);

    g_window_manager.stack_indicator = saved_indicator;
    g_window_manager.stack_indicator_position = saved_pos;

    ANGRY_ASSERT_ALL("left-side BSP stack indicator must sit centered in left_padding",
                     shown,
                     frame.origin.x == 9.0f,
                     frame.size.width == STACK_INDICATOR_WIDTH);
}

ANGRY_TEST(placesStackIndicatorInRightPaddingForRightSideBspStack) {
    bool saved_indicator = g_window_manager.stack_indicator;
    int saved_pos = g_window_manager.stack_indicator_position;
    g_window_manager.stack_indicator = true;
    g_window_manager.stack_indicator_position = STACK_INDICATOR_MIDDLE;

    struct view view;
    struct window_node root, left = {0}, right = {0};
    stack_indicator_test_view_init(&view, &root, 0, 24);
    root.split = SPLIT_Y;
    root.left = &left;
    root.right = &right;
    left.parent = &root;
    right.parent = &root;
    left.area = (struct area) { .x = 24.0f, .y = 40.0f, .w = 472.0f, .h = 600.0f };
    right.area = (struct area) { .x = 504.0f, .y = 40.0f, .w = 471.0f, .h = 600.0f };
    right.window_count = 2;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &right, &frame);

    g_window_manager.stack_indicator = saved_indicator;
    g_window_manager.stack_indicator_position = saved_pos;

    // root right edge = 24 + 952 = 976; centered in 24px right padding = 976 + 12 - 3 = 985
    ANGRY_ASSERT_ALL("right-side BSP stack indicator must sit centered in right_padding",
                     shown,
                     frame.origin.x == 985.0f,
                     frame.size.width == STACK_INDICATOR_WIDTH);
}

ANGRY_TEST(fallsBackToRightPaddingWhenFullWidthStackLacksLeftPadding) {
    bool saved_indicator = g_window_manager.stack_indicator;
    int saved_pos = g_window_manager.stack_indicator_position;
    g_window_manager.stack_indicator = true;
    g_window_manager.stack_indicator_position = STACK_INDICATOR_TOP;

    struct view view;
    struct window_node root;
    stack_indicator_test_view_init(&view, &root, 0, 24);
    view.layout = VIEW_STACK;
    root.window_count = 3;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &root, &frame);

    g_window_manager.stack_indicator = saved_indicator;
    g_window_manager.stack_indicator_position = saved_pos;

    ANGRY_ASSERT_ALL("full-width stack without left_padding must fall back to right_padding",
                     shown,
                     frame.origin.x == 985.0f,
                     frame.origin.y == 40.0f);
}

ANGRY_TEST(prefersLeftPaddingWhenFullWidthStackHasBothPaddings) {
    bool saved_indicator = g_window_manager.stack_indicator;
    int saved_pos = g_window_manager.stack_indicator_position;
    g_window_manager.stack_indicator = true;
    g_window_manager.stack_indicator_position = STACK_INDICATOR_TOP;

    struct view view;
    struct window_node root;
    stack_indicator_test_view_init(&view, &root, 24, 24);
    view.layout = VIEW_STACK;
    root.window_count = 2;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &root, &frame);

    g_window_manager.stack_indicator = saved_indicator;
    g_window_manager.stack_indicator_position = saved_pos;

    ANGRY_ASSERT_ALL("full-width stack with both paddings must prefer left_padding",
                     shown,
                     frame.origin.x == 9.0f);
}

ANGRY_TEST(hidesStackIndicatorForMiddleColumnBspStack) {
    bool saved_indicator = g_window_manager.stack_indicator;
    g_window_manager.stack_indicator = true;

    struct view view;
    struct window_node root, left = {0}, right_branch = {0}, middle = {0}, right = {0};
    stack_indicator_test_view_init(&view, &root, 24, 24);
    root.split = SPLIT_Y;
    root.left = &left;
    root.right = &right_branch;
    left.parent = &root;
    right_branch.parent = &root;
    right_branch.split = SPLIT_Y;
    right_branch.left = &middle;
    right_branch.right = &right;
    middle.parent = &right_branch;
    right.parent = &right_branch;
    middle.area = (struct area) { .x = 340.0f, .y = 40.0f, .w = 300.0f, .h = 600.0f };
    middle.window_count = 2;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &middle, &frame);

    g_window_manager.stack_indicator = saved_indicator;

    ANGRY_ASSERT(!shown, "middle-column BSP stack touching neither edge must not show an indicator");
}

ANGRY_TEST(hidesRightSideStackIndicatorWhenRightPaddingIsTooSmall) {
    bool saved_indicator = g_window_manager.stack_indicator;
    g_window_manager.stack_indicator = true;

    struct view view;
    struct window_node root, left = {0}, right = {0};
    stack_indicator_test_view_init(&view, &root, 24, 4);
    root.split = SPLIT_Y;
    root.left = &left;
    root.right = &right;
    left.parent = &root;
    right.parent = &root;
    right.area = (struct area) { .x = 504.0f, .y = 40.0f, .w = 472.0f, .h = 600.0f };
    right.window_count = 2;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &right, &frame);

    g_window_manager.stack_indicator = saved_indicator;

    ANGRY_ASSERT(!shown, "right-side BSP stack must stay hidden when right_padding is below minimum");
}

ANGRY_TEST(configuresStackIndicatorStyleBetweenBarAndIcons) {
    int saved_style = g_window_manager.stack_indicator_style;
    bool saved_indicator = g_window_manager.stack_indicator;
    g_window_manager.stack_indicator = false;
    g_window_manager.stack_indicator_style = STACK_INDICATOR_STYLE_BAR;

    char set_icons[] = "config\0stack_indicator_style\0icons\0";
    char query_style[] = "config\0stack_indicator_style\0";
    char set_bar[] = "config\0stack_indicator_style\0bar\0";
    char set_bad[] = "config\0stack_indicator_style\0dots\0";

    char q1[64] = {0}, q2[64] = {0}, err[256] = {0}, sink[64] = {0};
    FILE *f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_icons); fclose(f);
    int after_icons = g_window_manager.stack_indicator_style;
    f = fmemopen(q1, sizeof(q1), "w"); handle_message(f, query_style); fclose(f);

    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_bar); fclose(f);
    int after_bar = g_window_manager.stack_indicator_style;
    f = fmemopen(q2, sizeof(q2), "w"); handle_message(f, query_style); fclose(f);

    f = fmemopen(err, sizeof(err), "w"); handle_message(f, set_bad); fclose(f);

    g_window_manager.stack_indicator_style = saved_style;
    g_window_manager.stack_indicator = saved_indicator;

    ANGRY_ASSERT_ALL("stack_indicator_style config must switch between bar and icons and reject unknown values",
                     after_icons == STACK_INDICATOR_STYLE_ICONS,
                     strstr(q1, "icons") != NULL,
                     after_bar == STACK_INDICATOR_STYLE_BAR,
                     strstr(q2, "bar") != NULL,
                     strstr(err, "unknown value") != NULL);
}

ANGRY_TEST(sizesIconsStackIndicatorFromPaddingAndCapsAtMax) {
    bool saved_indicator = g_window_manager.stack_indicator;
    int saved_pos = g_window_manager.stack_indicator_position;
    int saved_style = g_window_manager.stack_indicator_style;
    g_window_manager.stack_indicator = true;
    g_window_manager.stack_indicator_position = STACK_INDICATOR_TOP;
    g_window_manager.stack_indicator_style = STACK_INDICATOR_STYLE_ICONS;

    struct view view;
    struct window_node root;
    stack_indicator_test_view_init(&view, &root, 12, 0);
    view.layout = VIEW_STACK;
    root.window_count = 2;

    CGRect frame_small = CGRectZero, frame_24 = CGRectZero, frame_48 = CGRectZero;
    bool shown_small = stack_indicator_frame(&view, &root, &frame_small);

    view.left_padding = 24;
    bool shown_24 = stack_indicator_frame(&view, &root, &frame_24);

    view.left_padding = 48;
    root.area.x = 48.0f;
    bool shown_48 = stack_indicator_frame(&view, &root, &frame_48);

    g_window_manager.stack_indicator = saved_indicator;
    g_window_manager.stack_indicator_position = saved_pos;
    g_window_manager.stack_indicator_style = saved_style;

    // padding 24 -> width 22, height = 2*22 + 4 = 48
    // padding 48 -> width capped at 28, height = 2*28 + 4 = 60, x = 48 - 24 - 14 = 10
    ANGRY_ASSERT_ALL("icons stack indicator must require min padding 16, size to padding - 2, and cap at 28",
                     !shown_small,
                     shown_24,
                     frame_24.size.width == 22.0f,
                     frame_24.size.height == 48.0f,
                     shown_48,
                     frame_48.size.width == STACK_INDICATOR_ICON_MAX_SIZE,
                     frame_48.size.height == 60.0f,
                     frame_48.origin.x == 10.0f);
}

ANGRY_TEST(placesIconsStackIndicatorInRightPaddingForRightSideStack) {
    bool saved_indicator = g_window_manager.stack_indicator;
    int saved_pos = g_window_manager.stack_indicator_position;
    int saved_style = g_window_manager.stack_indicator_style;
    g_window_manager.stack_indicator = true;
    g_window_manager.stack_indicator_position = STACK_INDICATOR_MIDDLE;
    g_window_manager.stack_indicator_style = STACK_INDICATOR_STYLE_ICONS;

    struct view view;
    struct window_node root, left = {0}, right = {0};
    stack_indicator_test_view_init(&view, &root, 24, 24);
    root.split = SPLIT_Y;
    root.left = &left;
    root.right = &right;
    left.parent = &root;
    right.parent = &root;
    left.area = (struct area) { .x = 24.0f, .y = 40.0f, .w = 472.0f, .h = 600.0f };
    right.area = (struct area) { .x = 504.0f, .y = 40.0f, .w = 472.0f, .h = 600.0f };
    right.window_count = 3;

    CGRect frame = CGRectZero;
    bool shown = stack_indicator_frame(&view, &right, &frame);

    g_window_manager.stack_indicator = saved_indicator;
    g_window_manager.stack_indicator_position = saved_pos;
    g_window_manager.stack_indicator_style = saved_style;

    // root right edge = 976; right_padding = 24 -> w = 22, x = 976 + 12 - 11 = 977; h = 3*22 + 2*4 = 74
    ANGRY_ASSERT_ALL("right-side icons stack indicator must sit centered in right_padding",
                     shown,
                     frame.origin.x == 977.0f,
                     frame.size.width == 22.0f,
                     frame.size.height == 74.0f);
}

ANGRY_TEST(drawsStackIndicatorIconsForFocusedAndUnfocusedWindows) {
    uint8_t src_px[16] = {
        255, 0, 0, 255,  255, 0, 0, 255,
        255, 0, 0, 255,  255, 0, 0, 255
    };
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef icon_ctx = CGBitmapContextCreate(src_px, 2, 2, 8, 8, cs, (CGBitmapInfo) kCGImageAlphaPremultipliedLast);
    CGImageRef fake_icon = CGBitmapContextCreateImage(icon_ctx);
    CGContextRelease(icon_ctx);

    struct application app = { .pid = -1, .icon = fake_icon, .icon_loaded = true };
    struct window w1 = { .id = 91001, .application = &app };
    struct window w2 = { .id = 91002, .application = NULL };
    window_manager_add_window(&g_window_manager, &w1);
    window_manager_add_window(&g_window_manager, &w2);

    struct window_node node = { .window_count = 2, .window_list = { w1.id, w2.id }, .window_order = { w1.id, w2.id } };

    int w = 22, h = 48;
    uint8_t *buf = calloc((size_t)(w * h * 4), 1);
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs, (CGBitmapInfo) kCGImageAlphaPremultipliedLast);
    stack_indicator_draw_icons(ctx, &node, CGRectMake(0, 0, w, h), w1.id);
    CGContextRelease(ctx);

    // Top slot (w1, focused, red icon) is at top of bitmap (row ~11); bottom slot (w2, unfocused fallback) is near bottom (row ~37).
    uint8_t *top_center = buf + (11 * w + 11) * 4;
    uint8_t *bot_center = buf + (37 * w + 11) * 4;
    bool top_is_red = top_center[0] > 200 && top_center[3] > 200;
    bool bot_is_grey = bot_center[3] > 100 && bot_center[0] == bot_center[1];

    window_manager_remove_window(&g_window_manager, w1.id);
    window_manager_remove_window(&g_window_manager, w2.id);
    free(buf);
    CGImageRelease(fake_icon);
    CGColorSpaceRelease(cs);

    ANGRY_ASSERT_ALL("stack_indicator_draw_icons must draw the app icon for the focused slot and fallback marker when icon is missing",
                     top_is_red,
                     bot_is_grey);
}

static struct window_node *angry_leaf_window_node(struct window_node *parent, uint32_t wid)
{
    struct window_node *node = calloc(1, sizeof(struct window_node));
    node->parent = parent;
    node->window_count = 1;
    node->window_list[0] = wid;
    node->window_order[0] = wid;
    return node;
}

ANGRY_TEST(clearsDragFeedbackWhenItsWindowNodeIsFreed)
{
    struct window_node root = { .split = SPLIT_Y, .ratio = 0.5f };
    struct window_node *left = angry_leaf_window_node(&root, 10);
    struct window_node *right = angry_leaf_window_node(&root, 20);
    left->insert_dir = DIR_EAST;
    root.left = left;
    root.right = right;
    struct view view = { .layout = VIEW_BSP, .root = &root };
    struct window win = { .id = 10 };

    g_mouse_state.feedback_node = left;
    view_remove_window_node(&view, &win);
    bool cleared = g_mouse_state.feedback_node == NULL;
    bool kept = root.window_count == 1 && root.window_list[0] == 20;
    g_mouse_state.feedback_node = NULL;

    ANGRY_ASSERT_ALL("expected removing a window node to clear its drag feedback pointer", cleared, kept);
}

ANGRY_TEST(clearsDragFeedbackWhenItsContentMovesToParent)
{
    struct window_node root = { .split = SPLIT_Y, .ratio = 0.5f };
    struct window_node *left = angry_leaf_window_node(&root, 10);
    struct window_node *right = angry_leaf_window_node(&root, 20);
    root.left = left;
    root.right = right;
    struct view view = { .layout = VIEW_BSP, .root = &root };
    struct window win = { .id = 20 };

    g_mouse_state.feedback_node = left;
    view_remove_window_node(&view, &win);
    bool cleared = g_mouse_state.feedback_node == NULL;
    bool kept = root.window_count == 1 && root.window_list[0] == 10;
    g_mouse_state.feedback_node = NULL;

    ANGRY_ASSERT_ALL("expected replacing a sibling node to clear drag feedback on its child", cleared, kept);
}

static struct window_node *angry_zoom_test_split(struct window_node *root, struct window_node *node, struct window_node *zoom, bool *saved_persist, float *saved_ratio)
{
    *saved_persist = g_space_manager.window_zoom_persist;
    *saved_ratio = g_space_manager.split_ratio;
    g_space_manager.window_zoom_persist = true;
    g_space_manager.split_ratio = 0.5f;

    struct view view = { .root = root, .layout = VIEW_BSP };
    struct window win = { .id = 40 };
    uint32_t wid = node->window_list[0];
    node->zoom = zoom;
    window_node_split(&view, node, &win);
    return view_find_window_node(&view, wid);
}

ANGRY_TEST(keepsFullscreenZoomWhenRootChildSplits)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y, .ratio = 0.5f };
    struct window_node *left = angry_leaf_window_node(&root, 10);
    struct window_node *right = angry_leaf_window_node(&root, 20);
    left->area = (struct area) { 0, 0, 500, 600 };
    right->area = (struct area) { 500, 0, 500, 600 };
    root.left = left;
    root.right = right;
    bool saved_persist = false;
    float saved_ratio = 0;

    struct window_node *node = angry_zoom_test_split(&root, left, &root, &saved_persist, &saved_ratio);
    bool kept = node && node->zoom == &root;
    g_space_manager.window_zoom_persist = saved_persist;
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT(kept, "expected a fullscreen zoom to stay on the root when its child splits");
}

ANGRY_TEST(keepsFullscreenZoomWhenDeeperNodeSplits)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y, .ratio = 0.5f };
    struct window_node *left = angry_leaf_window_node(&root, 10);
    struct window_node *right = angry_leaf_window_node(&root, 20);
    left->area = (struct area) { 0, 0, 500, 600 };
    right->area = (struct area) { 500, 0, 500, 600 };
    root.left = left;
    root.right = right;

    struct window_node *inner_left = angry_leaf_window_node(right, 20);
    struct window_node *inner_right = angry_leaf_window_node(right, 30);
    inner_left->area = (struct area) { 500, 0, 250, 600 };
    inner_right->area = (struct area) { 750, 0, 250, 600 };
    right->split = SPLIT_Y;
    right->ratio = 0.5f;
    right->window_count = 0;
    right->left = inner_left;
    right->right = inner_right;
    bool saved_persist = false;
    float saved_ratio = 0;

    struct window_node *node = angry_zoom_test_split(&root, inner_left, &root, &saved_persist, &saved_ratio);
    bool kept = node && node->zoom == &root;
    g_space_manager.window_zoom_persist = saved_persist;
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT(kept, "expected a fullscreen zoom to stay on the root when a deeper node splits");
}

ANGRY_TEST(movesParentZoomToNewParentWhenDeeperNodeSplits)
{
    struct window_node root = { .area = { 0, 0, 1000, 600 }, .split = SPLIT_Y, .ratio = 0.5f };
    struct window_node *left = angry_leaf_window_node(&root, 10);
    struct window_node *right = angry_leaf_window_node(&root, 20);
    left->area = (struct area) { 0, 0, 500, 600 };
    right->area = (struct area) { 500, 0, 500, 600 };
    root.left = left;
    root.right = right;

    struct window_node *inner_left = angry_leaf_window_node(right, 20);
    struct window_node *inner_right = angry_leaf_window_node(right, 30);
    inner_left->area = (struct area) { 500, 0, 250, 600 };
    inner_right->area = (struct area) { 750, 0, 250, 600 };
    right->split = SPLIT_Y;
    right->ratio = 0.5f;
    right->window_count = 0;
    right->left = inner_left;
    right->right = inner_right;
    bool saved_persist = false;
    float saved_ratio = 0;

    struct window_node *node = angry_zoom_test_split(&root, inner_left, right, &saved_persist, &saved_ratio);
    bool moved = node && node->zoom == inner_left;
    g_space_manager.window_zoom_persist = saved_persist;
    g_space_manager.split_ratio = saved_ratio;

    ANGRY_ASSERT(moved, "expected a parent zoom to move with the split node");
}
