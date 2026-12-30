#include <ApplicationServices/ApplicationServices.h>
#include <Cocoa/Cocoa.h>
#include "../../src/layout_store.h"

ANGRY_TEST(resolvesLayoutStorePathForNullAndCustomPaths) {
    uint64_t sid = space_manager_active_space();
    NSString *p1 = layout_store_resolve_path(NULL, sid);
    NSString *p2 = layout_store_resolve_path("~/test_layout.json", sid);
    ANGRY_ASSERT_ALL("layout_store_resolve_path failed",
                     [p1 containsString:@".config/yabai/layouts"],
                     [p2 containsString:@"test_layout.json"]);
}

ANGRY_TEST(resolvesLayoutStoreSessionPathForNullAndCustomPaths) {
    NSString *p1 = layout_store_resolve_session_path(NULL);
    NSString *p2 = layout_store_resolve_session_path("/tmp/session.json");
    ANGRY_ASSERT_ALL("layout_store_resolve_session_path failed",
                     [p1 hasSuffix:@"session.json"],
                     [p2 isEqualToString:@"/tmp/session.json"]);
}

ANGRY_TEST(ensuresDirectoryExistsForTargetFilePath) {
    NSString *test_p = @"/tmp/yabai_test_dir_angry/test.json";
    bool ok = layout_store_ensure_dir(test_p);
    [[NSFileManager defaultManager] removeItemAtPath:@"/tmp/yabai_test_dir_angry" error:nil];
    ANGRY_ASSERT(ok, "layout_store_ensure_dir failed to ensure directory");
}

ANGRY_TEST(serializesLeafAndBranchWindowNodesToDictionary) {
    struct window_node leaf = { .window_count = 0 };
    struct window_node branch = { .split = SPLIT_X, .ratio = 0.5f, .left = &leaf };
    NSDictionary *d_leaf = layout_store_serialize_node(&leaf);
    NSDictionary *d_branch = layout_store_serialize_node(&branch);
    ANGRY_ASSERT_ALL("serialize_node failed",
                     [d_leaf[@"type"] isEqualToString:@"leaf"],
                     [d_branch[@"type"] isEqualToString:@"branch"]);
}

ANGRY_TEST(collectsAppNamesRecursivelyFromSerializedNodeDictionary) {
    NSDictionary *d = @{ @"type": @"leaf", @"apps": @[@"Finder", @"Terminal"] };
    NSMutableArray *apps = [NSMutableArray array];
    layout_store_collect_tree_apps(d, apps);
    ANGRY_ASSERT_ALL("layout_store_collect_tree_apps failed",
                     [apps count] == 2,
                     [apps containsObject:@"Finder"]);
}

ANGRY_TEST(reconstructsWindowNodeHierarchyFromSerializedDictionary) {
    NSDictionary *d = @{ @"type": @"branch", @"split": @"horizontal", @"ratio": @0.5f };
    struct window *avail[1] = {NULL};
    bool used[1] = {false};
    struct window_node *n = layout_store_reconstruct_node(d, avail, used, 0, NULL, CHILD_NONE);
    ANGRY_ASSERT(n == NULL, "reconstruct_node with no windows correctly returned NULL");
}

ANGRY_TEST(reconstructsWindowNodeFromDictionaryWithWrongValueTypes) {
    NSDictionary *d = @{ @"type": @"branch", @"split": @7, @"ratio": [NSNull null],
                         @"left": @{ @"type": @"leaf", @"apps": @[ @3, [NSNull null] ] },
                         @"right": @{ @"type": @42 } };
    struct window w = { .id = 7401 };
    struct window *avail[1] = { &w };
    bool used[1] = { false };
    NSMutableArray *apps = [NSMutableArray array];
    layout_store_collect_tree_apps(d, apps);
    struct window_node *n = layout_store_reconstruct_node(d, avail, used, 1, NULL, CHILD_NONE);
    bool ok = n && n->window_count == 1 && n->window_list[0] == 7401 && [apps count] == 0;
    free(n);
    ANGRY_ASSERT(ok, "reconstruct_node did not skip values of the wrong JSON type");
}


ANGRY_TEST(reconstructsLeafWithoutCachedLayoutState) {
    NSDictionary *d = @{ @"type": @"leaf", @"apps": @[] };
    struct window w = { .id = 7402 };
    struct window *avail[1] = { &w };
    bool used[1] = { false };
    struct window_node *n = layout_store_reconstruct_node(d, avail, used, 1, NULL, CHILD_FIRST);
    bool cleared = n && n->child == CHILD_NONE && n->ratio == 0.0f && n->split == SPLIT_NONE;
    free(n);
    ANGRY_ASSERT(cleared, "reconstructed leaf must not retain cached split, ratio or child");
}

ANGRY_TEST(reconstructsBranchWithExplicitSplitOverride)
{
    NSDictionary *d = @{
        @"type": @"branch", @"split": @"horizontal", @"ratio": @0.4,
        @"left": @{ @"type": @"leaf", @"apps": @[] },
        @"right": @{ @"type": @"leaf", @"apps": @[] }
    };
    struct window w1 = { .id = 7404 }, w2 = { .id = 7405 };
    struct window *avail[2] = { &w1, &w2 };
    bool used[2] = { false, false };
    struct window_node *n = layout_store_reconstruct_node(d, avail, used, 2, NULL, CHILD_NONE);
    bool ok = n && !window_node_is_leaf(n) && n->split == SPLIT_X && n->split_override && fabsf(n->ratio - 0.4f) < 0.0001f;
    window_node_destroy(n);
    ANGRY_ASSERT(ok, "restored branch must mark its saved split as an explicit override");
}

ANGRY_TEST(preparesRestoredMasterLayoutFromSavedMetadata)
{
    float saved_ratio = g_space_manager.split_ratio;
    g_space_manager.split_ratio = 0.5f;
    struct view *view = view_create(1230);
    view->layout = VIEW_BSP;
    view->split_algorithm = SPLIT_ALGO_MASTER;
    view_set_flag(view, VIEW_SPLIT_ALGO);
    view->root->area = (struct area) { 0, 0, 1000, 600 };
    struct window first = { .id = 8580 }, second = { .id = 8581 }, third = { .id = 8582 };
    view_add_window_node(view, &first);
    view_add_window_node(view, &second);
    view_add_window_node(view, &third);
    view->root->ratio = 0.7f;
    view_update(view);
    view->master_layout_valid = false;

    NSDictionary *same_side = @{ @"master_layout": @YES, @"master_side": @"left" };
    layout_store_prepare_restored_master(view, same_side);
    bool kept = view_master_leaf_node(view) && window_node_contains_window(view_master_leaf_node(view), first.id) &&
                fabsf(view->root->ratio - 0.7f) < 0.001f;

    view->master_side = MASTER_SIDE_CENTER;
    view_set_flag(view, VIEW_MASTER_SIDE);
    view->master_layout_valid = false;
    layout_store_prepare_restored_master(view, same_side);
    bool converted = view_master_leaf_node(view) && window_node_contains_window(view_master_leaf_node(view), first.id) &&
                     view_master_center_active(view);
    view_destroy(view);
    g_space_manager.split_ratio = saved_ratio;
    ANGRY_ASSERT_ALL("restored master layout must preserve ratios for the same side and convert using the saved master",
                     kept,
                     converted);
}

ANGRY_TEST(collapsesSingleChildBranchWithoutStaleLeafChild)
{
    NSDictionary *d = @{
        @"type": @"branch", @"split": @"vertical", @"ratio": @0.5,
        @"left": @{ @"type": @"leaf", @"apps": @[] },
        @"right": @{
            @"type": @"branch", @"split": @"horizontal", @"ratio": @0.5,
            @"left": @{ @"type": @"leaf", @"apps": @[] },
            @"right": @{ @"type": @"leaf", @"apps": @[] }
        }
    };
    struct window w = { .id = 7403 };
    struct window *avail[1] = { &w };
    bool used[1] = { false };
    struct window_node *n = layout_store_reconstruct_node(d, avail, used, 1, NULL, CHILD_SECOND);
    bool cleared = n && window_node_is_leaf(n) && n->child == CHILD_NONE && n->ratio == 0.0f;
    window_node_destroy(n);
    ANGRY_ASSERT(cleared, "collapsed single-child branch must not copy a stale child onto its surviving leaf");
}

ANGRY_TEST(buildsSessionDictionaryCapturingDisplaysAndSpaces) {
    NSDictionary *dict = layout_store_build_session_dict();
    ANGRY_ASSERT_ALL("build_session_dict failed",
                     dict != nil,
                     [dict[@"type"] isEqualToString:@"session"]);
}

ANGRY_TEST(refusesToSaveLayoutOfFloatingSpace) {
    char out_p[256] = {0}, err[256] = {0};
    uint64_t sid = 0x7E573001ULL;
    space_manager_find_view(&g_space_manager, sid)->layout = VIEW_FLOAT;
    bool saved = layout_store_save(sid, "/tmp/yabai_layout_test.json", out_p, sizeof(out_p), err, sizeof(err));
    ANGRY_ASSERT_ALL("expected saving a floating space to be refused",
                     !saved,
                     strstr(err, "BSP") != NULL);
}

ANGRY_TEST(refusesToDumpLayoutOfFloatingSpace) {
    char buf[1024] = {0}, err[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    uint64_t sid = 0x7E573002ULL;
    space_manager_find_view(&g_space_manager, sid)->layout = VIEW_FLOAT;
    bool dumped = layout_store_dump(sid, f, err, sizeof(err));
    fclose(f);
    ANGRY_ASSERT_ALL("expected dumping a floating space to be refused",
                     !dumped,
                     strcmp(err, "can only dump layout for BSP spaces") == 0);
}

ANGRY_TEST(restoresSpaceLayoutFromFileHandlingMissingFile) {
    char out_p[256] = {0}, err[256] = {0};
    uint64_t sid = space_manager_active_space();
    bool res = layout_store_restore(sid, "/tmp/nonexistent_yabai_layout_store.json", out_p, sizeof(out_p), err, sizeof(err));
    ANGRY_ASSERT_ALL("layout_store_restore failed to detect missing file",
                     !res,
                     strstr(err, "not found"));
}

ANGRY_TEST(savesSessionStateToFileHandlingErrors) {
    char out_p[256] = {0}, err[256] = {0};
    bool ok = layout_store_save_session("/tmp/yabai_session_test.json", out_p, sizeof(out_p), err, sizeof(err));
    [[NSFileManager defaultManager] removeItemAtPath:@"/tmp/yabai_session_test.json" error:nil];
    ANGRY_ASSERT(ok, "layout_store_save_session failed to save session file");
}

ANGRY_TEST(dumpsSessionStateToJsonStreamHandlingErrors) {
    char buf[4096] = {0}, err[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    bool ok = layout_store_dump_session(f, err, sizeof(err));
    fclose(f);
    ANGRY_ASSERT_ALL("layout_store_dump_session failed emitting JSON",
                     ok,
                     strstr(buf, "\"type\" : \"session\""));
}

ANGRY_TEST(readsEveryLayoutNameFromSession) {
    ANGRY_ASSERT_ALL("expected each saved layout name to be restored as itself, and an unknown one as bsp",
                     layout_store_view_type(@"bsp")       == VIEW_BSP,
                     layout_store_view_type(@"stack")     == VIEW_STACK,
                     layout_store_view_type(@"float")     == VIEW_FLOAT,
                     layout_store_view_type(@"scroll")    == VIEW_SCROLL,
                     layout_store_view_type(@"accordion") == VIEW_ACCORDION,
                     layout_store_view_type(@"nonsense")  == VIEW_BSP,
                     layout_store_view_type(nil)          == VIEW_BSP);
}

ANGRY_TEST(restoresSessionStateFromFileHandlingMissingFile) {
    char out_p[256] = {0}, err[256] = {0};
    bool res = layout_store_restore_session("/tmp/nonexistent_yabai_session_store.json", out_p, sizeof(out_p), err, sizeof(err));
    ANGRY_ASSERT_ALL("layout_store_restore_session failed to detect missing file",
                     !res,
                     strstr(err, "not found"));
}
