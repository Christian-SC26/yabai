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
    struct window_node node = { .split = SPLIT_Y, .ratio = 0.8f };
    g_space_manager.split_ratio = 0.5f;
    window_node_equalize(&node, SPLIT_Y);
    ANGRY_ASSERT(node.ratio == 0.5f, "window_node_equalize failed to reset node ratio");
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
