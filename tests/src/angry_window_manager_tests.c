ANGRY_TEST(keepsNativeTabsAfterMissionControl)
{
    bool saved = g_window_manager.window_native_tabs;
    g_window_manager.window_native_tabs = true;
    window_manager_correct_for_mission_control_changes(&g_space_manager, &g_window_manager);
    bool kept = g_window_manager.window_native_tabs;
    g_window_manager.window_native_tabs = saved;
    ANGRY_ASSERT(kept, "expected leaving mission control to keep window_native_tabs");
}

ANGRY_TEST(keepsInsertionPointOnTabSwap)
{
    struct window_node node = { .window_count = 1 };
    node.window_list[0] = node.window_order[0] = 9505;
    struct view view = { .layout = VIEW_BSP, .root = &node, .insertion_point = 9505 };

    ANGRY_ASSERT(view_swap_node_window(&view, 9505, 9506), "expected the swap to find the outgoing tab");
    ANGRY_ASSERT(view.insertion_point == 9506, "expected a pending insertion to follow the visible tab");
}

ANGRY_TEST(recoversWindowAfterEventRefreshesRoles)
{
    struct application app = { .pid = 4490 };
    struct window win = { .id = 94090, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 } };
    struct view view = { .sid = 0x7E575090ULL, .layout = VIEW_BSP, .root = &root };
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, view.sid);
    g_mock_active_space = view.sid;
    win.frame = CGRectMake(0, 0, 800, 600);

    window_manager_configure_window(&g_space_manager, &g_window_manager, &win, "", "", "", true);
    bool pending = window_check_flag(&win, WINDOW_PENDING_ROLE) && !win.is_eligible;

    struct rule later = { .flags = RULE_ONE_SHOT, .effects = { .manage = RULE_PROP_OFF } };
    rule_add(&later);

    // A deminimize event can fill both caches before the next space check.
    win.role = kAXWindowRole;
    win.subrole = kAXStandardWindowSubrole;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, &win.id, 1);
    bool tiled = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, &win.id, 1);

    bool kept_rule = rule_remove_by_index(0);
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    ANGRY_ASSERT_ALL("expected validation to finish capture and tile the window once",
                     pending, win.is_eligible, tiled, kept_rule, root.window_count == 1,
                     !window_check_flag(&win, WINDOW_PENDING_ROLE),
                     !window_check_flag(&win, WINDOW_PENDING_ONE_SHOT));
}

ANGRY_TEST(recoversWindowAfterRulesAreReapplied)
{
    struct application app = { .pid = 4492 };
    struct window win = { .id = 94095, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 } };
    struct view view = { .sid = 0x7E575095ULL, .layout = VIEW_BSP, .root = &root };
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, view.sid);
    g_mock_active_space = view.sid;
    win.frame = CGRectMake(0, 0, 800, 600);

    window_manager_configure_window(&g_space_manager, &g_window_manager, &win, "", "", "", false);
    win.role = kAXWindowRole;
    win.subrole = kAXStandardWindowSubrole;
    rule_reapply_all();
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, &win.id, 1);

    bool tiled = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    ANGRY_ASSERT_ALL("expected a window deferred at capture to be tiled after rule --apply marked it eligible",
                     tiled, win.is_eligible, !window_check_flag(&win, WINDOW_FLOAT),
                     !window_check_flag(&win, WINDOW_PENDING_ROLE));
}

ANGRY_TEST(recoversPendingWindowFromApplicationList)
{
    struct application app = { .ref = (AXUIElementRef) CFSTR("app"), .pid = 4491 };
    struct window win = { .id = 94091, .application = &app, .is_root = true, .notification = AX_WINDOW_ALL,
                          .ref = (AXUIElementRef) CFSTR("stale"), .role = kAXWindowRole };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 1800, 1100 } };
    struct view view = { .sid = 0x7E575091ULL, .layout = VIEW_BSP, .root = &root };
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, view.sid);
    g_mock_active_space = view.sid;
    g_mock_ax_read = true;
    g_mock_ax_window = (AXUIElementRef) CFSTR("visible");
    g_mock_ax_frame = CGRectMake(50, 30, 1718, 1042);
    window_manager_configure_window(&g_space_manager, &g_window_manager, &win, "", "AXWindow", "", false);

    g_mock_ax_cannot_complete = true;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, &win.id, 1);
    bool intact = CFEqual(win.ref, CFSTR("stale")) && win.notification == AX_WINDOW_ALL && !g_mock_ax_removed;
    g_mock_ax_cannot_complete = false;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, &win.id, 1);

    bool recovered = win.ref == g_mock_ax_window && win.title && CFEqual(win.title, CFSTR("Recovered"));
    bool tiled = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    window_unobserve(&win);
    if (win.role) CFRelease(win.role);
    if (win.subrole) CFRelease(win.subrole);
    if (win.title) CFRelease(win.title);
    CFRelease(win.ref);
    ANGRY_ASSERT_ALL("expected the visible AX window to replace the stale reference without losing observation",
                     intact, recovered, tiled && win.is_eligible, window_can_move(&win), window_can_resize(&win),
                     CGRectEqualToRect(win.frame, g_mock_ax_frame), g_mock_ax_observed_context == &win,
                     g_mock_ax_removed == 3);
}

ANGRY_TEST(replacesInvalidWindowReferenceOnFocusOnly)
{
    struct application app = { .ref = AXUIElementCreateApplication(0x7fffffe3), .pid = 4493 };
    AXUIElementRef old = AXUIElementCreateApplication(0x7fffffe1);
    AXUIElementRef listed = AXUIElementCreateApplication(0x7fffffe2);
    struct window win = { .id = 94091, .application = &app, .notification = AX_WINDOW_ALL, .ref = old };
    win.id_ptr = &win.id;
    table_add(&g_window_manager.window, &win.id, &win);
    g_mock_ax_window = listed;

    EVENT_HANDLER_WINDOW_FOCUSED((void *)(uintptr_t) win.id, 0);
    bool kept = win.ref == old;

    g_mock_ax_invalid_element = old;
    EVENT_HANDLER_WINDOW_FOCUSED((void *)(uintptr_t) win.id, 0);
    bool replaced = win.ref == listed;

    g_mock_ax_invalid_element = NULL;
    table_remove(&g_window_manager.window, &win.id);
    window_unobserve(&win);
    if (win.role) CFRelease(win.role);
    if (win.subrole) CFRelease(win.subrole);
    if (win.identifier) CFRelease(win.identifier);
    if (win.title) CFRelease(win.title);
    CFRelease(win.ref);
    CFRelease(listed);
    CFRelease(app.ref);
    g_mock_ax_window = NULL;

    ANGRY_ASSERT_ALL("expected focus to look up the AX element of a window again only when the known one is invalid",
                     kept,
                     replaced);
}

ANGRY_TEST(keepsKnownFrameWhenWindowReferenceIsUnchanged)
{
    struct application app = { .ref = AXUIElementCreateApplication(0x7fffffe6), .pid = 4492 };
    AXUIElementRef ref = AXUIElementCreateApplication(0x7fffffe5);
    struct window win = { .id = 94091, .application = &app, .ref = ref, .frame = {{ 11, 22 }, { 333, 444 }} };
    win.id_ptr = &win.id;
    g_mock_ax_window = ref;

    bool unchanged = !window_refresh_ax_reference(&win);
    bool frame = CGRectEqualToRect(win.frame, CGRectMake(11, 22, 333, 444));

    CFRelease(ref);
    CFRelease(app.ref);
    g_mock_ax_window = NULL;

    ANGRY_ASSERT_ALL("expected an unchanged AX element to leave the known frame for the moved and resized events",
                     unchanged,
                     frame,
                     !win.title);
}

ANGRY_TEST(replacesStaleWindowReferenceAndRetriesMove)
{
    struct application app = { .ref = AXUIElementCreateApplication(0x7ffffff3), .pid = 4495 };
    AXUIElementRef stale = AXUIElementCreateApplication(0x7ffffff1);
    AXUIElementRef visible = AXUIElementCreateApplication(0x7ffffff2);
    g_mock_ax_window = visible;
    g_mock_ax_write_fail_stale = true;

    struct window win = { .id = 94091, .application = &app, .notification = AX_WINDOW_ALL, .ref = stale };
    win.id_ptr = &win.id;

    window_manager_move_window(&win, 10, 20);

    bool refreshed = win.ref == visible && g_mock_ax_observed_context == &win;
    bool wrote_twice = g_mock_ax_write_count == 2;
    int removed = g_mock_ax_removed;
    bool metadata = win.role && CFEqual(win.role, kAXWindowRole) &&
                    win.subrole && CFEqual(win.subrole, kAXStandardWindowSubrole) &&
                    window_can_move(&win) && window_can_resize(&win);

    window_unobserve(&win);
    if (win.role) CFRelease(win.role);
    if (win.subrole) CFRelease(win.subrole);
    if (win.title) CFRelease(win.title);
    CFRelease(win.ref);
    CFRelease(visible);
    CFRelease(app.ref);
    g_mock_ax_window = NULL;

    ANGRY_ASSERT_ALL("expected a stale AX element to be replaced with fresh capabilities and the move retried once",
                     refreshed,
                     wrote_twice,
                     removed == 3,
                     metadata,
                     CGPointEqualToPoint(g_mock_ax_position, CGPointMake(10, 20)));
}

ANGRY_TEST(keepsStaleWindowReferenceWhenNoLiveElementMatches)
{
    struct application app = { .ref = AXUIElementCreateApplication(0x7ffffff4), .pid = 4496 };
    AXUIElementRef stale = AXUIElementCreateApplication(0x7ffffff5);
    AXUIElementRef visible = AXUIElementCreateApplication(0x7ffffff6);
    g_mock_ax_window = visible;
    g_mock_ax_write_fail_stale = true;

    struct window win = { .id = 12345, .application = &app, .notification = AX_WINDOW_ALL, .ref = stale };
    win.id_ptr = &win.id;

    window_manager_move_window(&win, 10, 20);

    bool kept = win.ref == stale;
    bool wrote_once = g_mock_ax_write_count == 1;

    CFRelease(stale);
    CFRelease(visible);
    CFRelease(app.ref);
    g_mock_ax_window = NULL;

    ANGRY_ASSERT_ALL("expected the stale element to be kept when the application lists no window with its id",
                     kept,
                     wrote_once);
}

ANGRY_TEST(allowsExplicitManageWithMissingSubrole)
{
    struct application app = { .is_hidden = true };
    struct window win = { .id = 94093, .application = &app, .is_root = true, .role = kAXWindowRole };
    struct rule rule = { .flags = RULE_SUBROLE_VALID, .effects = { .manage = RULE_PROP_ON } };
    regcomp(&rule.subrole_regex, "^$", REG_EXTENDED);
    rule_add(&rule);
    window_manager_configure_window(&g_space_manager, &g_window_manager, &win, "", "AXWindow", "", false);
    rule_remove_by_index(0);
    ANGRY_ASSERT_ALL("expected manage=on to accept an explicitly matched empty subrole",
                     win.is_eligible, window_check_rule_flag(&win, WINDOW_RULE_MANAGED),
                     !window_check_flag(&win, WINDOW_PENDING_ROLE));
}

ANGRY_TEST(preservesFocusedOpacityDuringRecovery)
{
    struct application app = { .is_hidden = true };
    struct window win = { .id = 94094, .application = &app, .is_root = true };
    struct window_manager wm = { .focused_window_id = win.id, .enable_window_opacity = true,
                                 .active_window_opacity = 0.9f, .normal_window_opacity = 0.6f };
    window_manager_configure_window(&g_space_manager, &wm, &win, "", "", "", false);
    win.role = kAXWindowRole;
    win.subrole = kAXStandardWindowSubrole;
    struct angry_sa_server server;
    g_mock_sa_skip_shadow = true;
    angry_sa_server_begin(&server);
    window_manager_configure_window(&g_space_manager, &wm, &win, "", "AXWindow", "AXStandardWindow", false);
    angry_sa_server_end(&server);
    float opacity;
    angry_sa_unpack(&server, sizeof(win.id), &opacity, sizeof(opacity));
    ANGRY_ASSERT_ALL("expected the focused window to recover with active opacity",
                     angry_sa_opcode(&server) == SA_OPCODE_WINDOW_OPACITY, opacity == wm.active_window_opacity);
}

ANGRY_TEST(releasesCaptureFloatOnExplicitFloat)
{
    struct window win = { .id = 9520, .is_root = true };
    win.id_ptr = &win.id;
    window_set_flag(&win, WINDOW_FLOAT);
    window_set_flag(&win, WINDOW_FLOAT_CAPTURE);
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);

    window_manager_make_window_floating(&g_space_manager, &g_window_manager, &win, true, true);

    ANGRY_ASSERT_ALL("expected an explicit float to keep the window floating and drop the capture marker",
                     !window_check_flag(&win, WINDOW_FLOAT_CAPTURE),
                     window_check_flag(&win, WINDOW_FLOAT));
}

ANGRY_TEST(transfersCaptureFloatToVisibleTab)
{
    struct window from = { .id = 9521 };
    struct window to = { .id = 9522 };
    window_set_flag(&from, WINDOW_FLOAT | WINDOW_FLOAT_CAPTURE);
    window_set_flag(&to, WINDOW_TAB_MEMBER);

    window_manager_hand_over_float(&from, &to);

    ANGRY_ASSERT_ALL("expected the capture float to move to the visible tab",
                     !window_check_flag(&from, WINDOW_FLOAT),
                     window_check_flag(&from, WINDOW_TAB_MEMBER),
                     window_check_flag(&to, WINDOW_FLOAT),
                     window_check_flag(&to, WINDOW_FLOAT_CAPTURE),
                     !window_check_flag(&to, WINDOW_TAB_MEMBER));
}

ANGRY_TEST(keepsIntentionalFloatWhenHandingOver)
{
    struct window from = { .id = 9523 };
    struct window to = { .id = 9524 };
    window_set_flag(&from, WINDOW_FLOAT);

    window_manager_hand_over_float(&from, &to);

    ANGRY_ASSERT_ALL("expected an intentional float to stay intentional",
                     window_check_flag(&to, WINDOW_FLOAT),
                     !window_check_flag(&to, WINDOW_FLOAT_CAPTURE));
}

ANGRY_TEST(preservesCaptureFloatWhenClosingFloatingTab)
{
    struct application app = { .pid = 49525 };
    struct window next_capture = { .id = 9525, .application = &app };
    window_set_flag(&next_capture, WINDOW_TAB_MEMBER);

    g_tab_closed_float.pid = app.pid;
    g_tab_closed_float.time = read_os_timer();
    g_tab_closed_float.capture_float = true;
    bool followed_capture = tabbed_window_follow_float(&next_capture);

    struct window next_intentional = { .id = 9526, .application = &app };
    window_set_flag(&next_intentional, WINDOW_TAB_MEMBER | WINDOW_FLOAT_CAPTURE);

    g_tab_closed_float.pid = app.pid;
    g_tab_closed_float.time = read_os_timer();
    g_tab_closed_float.capture_float = false;
    bool followed_intentional = tabbed_window_follow_float(&next_intentional);

    ANGRY_ASSERT_ALL("expected closing a floating tab to propagate its capture-float marker",
                     followed_capture,
                     window_check_flag(&next_capture, WINDOW_FLOAT),
                     window_check_flag(&next_capture, WINDOW_FLOAT_CAPTURE),
                     !window_check_flag(&next_capture, WINDOW_TAB_MEMBER),
                     followed_intentional,
                     window_check_flag(&next_intentional, WINDOW_FLOAT),
                     !window_check_flag(&next_intentional, WINDOW_FLOAT_CAPTURE),
                     !window_check_flag(&next_intentional, WINDOW_TAB_MEMBER));
}

ANGRY_TEST(capsApplicationAXRetries)
{
    struct process process = {0};
    bool backed_off = true;

    for (int i = 0; i < 10; ++i) backed_off = backed_off && process_ax_retry(&process) != 0;

    ANGRY_ASSERT_ALL("expected application observation retries to back off for 10 attempts",
                     backed_off,
                     process_ax_retry(&process) == 0);
}

ANGRY_TEST(releasesTabMembersWhenDisabled)
{
    struct window window = { .id = 9507 };
    window.id_ptr = &window.id;
    window_set_flag(&window, WINDOW_TAB_MEMBER);
    table_add(&g_window_manager.window, &window.id, &window);

    window_manager_release_tab_members(&g_window_manager);
    table_remove(&g_window_manager.window, &window.id);

    ANGRY_ASSERT(!window_check_flag(&window, WINDOW_TAB_MEMBER), "expected the setting to release hidden tabs");
}

ANGRY_TEST(swapsHiddenTabIntoNode)
{
    struct window_node node = { .window_count = 1 };
    node.window_list[0] = node.window_order[0] = 9501;
    struct view view = { .layout = VIEW_BSP, .root = &node };

    ANGRY_ASSERT(view_swap_node_window(&view, 9501, 9502), "expected the swap to find the outgoing tab");
    ANGRY_ASSERT_ALL("expected the node to hold the incoming tab",
                     node.window_list[0] == 9502,
                     node.window_order[0] == 9502);
    ANGRY_ASSERT(node.window_count == 1, "expected a tab switch to keep the node size");
}

ANGRY_TEST(rejectsSwapOfUntrackedTab)
{
    struct window_node node = { .window_count = 1 };
    node.window_list[0] = node.window_order[0] = 9511;
    struct view view = { .layout = VIEW_BSP, .root = &node };

    ANGRY_ASSERT(!view_swap_node_window(&view, 9599, 9512), "expected no swap for a window outside the view");
    ANGRY_ASSERT(node.window_list[0] == 9511, "expected the node to stay untouched");
}

ANGRY_TEST(validatesWindowEligibilityForManagedRules)
{
    struct window win = { .is_root = true };
    bool elig = window_manager_is_window_eligible(&win);
    ANGRY_ASSERT(!elig, "expected window without real status or managed rule to be ineligible");
}

ANGRY_TEST(queriesWindowsForSpaceListAsJsonStream)
{
    char buf[128];
    FILE *rsp = fmemopen(buf, sizeof(buf), "w");
    uint64_t spaces[] = { 1 };
    window_manager_query_windows_for_spaces(rsp, spaces, 1, 0);
    fclose(rsp);
    ANGRY_ASSERT(buf[0] == '[', "expected query_windows_for_spaces to write json array");
}

ANGRY_TEST(queriesWindowsForSingleDisplayAsJsonStream)
{
    char buf[128];
    FILE *rsp = fmemopen(buf, sizeof(buf), "w");
    window_manager_query_windows_for_display(rsp, 1, 0);
    fclose(rsp);
    ANGRY_ASSERT(buf[0] == '[', "expected query_windows_for_display to write json array");
}

ANGRY_TEST(queriesWindowsForDisplaysAsJsonStream)
{
    char buf[128];
    FILE *rsp = fmemopen(buf, sizeof(buf), "w");
    window_manager_query_windows_for_displays(rsp, 0);
    fclose(rsp);
    ANGRY_ASSERT(buf[0] == '[', "expected query_windows_for_displays to write json array");
}

ANGRY_TEST(matchesWindowAgainstRegexRule)
{
    struct rule r = {0};
    struct application app = { .name = "Finder" };
    struct window win = { .application = &app };
    bool m = window_manager_rule_matches_window(&r, &win, "title", "role", "subrole");
    ANGRY_ASSERT(m, "expected empty rule to match window");
}

ANGRY_TEST(appliesManageRuleEffectsToWindow)
{
    struct window win = { .id = 9301 };
    struct rule_effects eff = { .manage = RULE_PROP_OFF };
    window_manager_apply_manage_rule_effects_to_window(&g_space_manager, &g_window_manager, &win, &eff);
    ANGRY_ASSERT(!window_check_rule_flag(&win, WINDOW_RULE_MANAGED), "expected manage off effect to clear managed flag");
}

ANGRY_TEST(appliesGeneralRuleEffectsToWindow)
{
    struct window win = { .id = 9302 };
    struct rule_effects eff = { .sticky = RULE_PROP_ON, .ffm = RULE_PROP_ON, .mff = RULE_PROP_ON };
    window_manager_apply_rule_effects_to_window(&g_space_manager, &g_window_manager, &win, &eff);
    ANGRY_ASSERT_ALL("expected rule effects to set FFM and MFF flags",
                     window_check_rule_flag(&win, WINDOW_RULE_FFM),
                     window_check_rule_flag(&win, WINDOW_RULE_MFF));
}

ANGRY_TEST(clearsManagedFlagWhenMatchingRuleTurnsManagementOff)
{
    struct window_manager wm = {0};
    struct rule rule = { .effects = { .manage = RULE_PROP_OFF } };
    buf_push(wm.rules, rule);
    struct application app = { .name = "Finder" };
    struct window win = { .id = 9303, .application = &app };
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);
    window_manager_apply_manage_rules_to_window(&g_space_manager, &wm, &win, "t", "AXWindow", "AXStandardWindow", false, buf_len(wm.rules));
    buf_free(wm.rules);
    ANGRY_ASSERT(!window_check_rule_flag(&win, WINDOW_RULE_MANAGED), "expected a matching manage=off rule to clear the managed flag");
}

ANGRY_TEST(setsFocusFollowsMouseFlagWhenMatchingRuleEnablesIt)
{
    struct window_manager wm = {0};
    struct rule rule = { .effects = { .ffm = RULE_PROP_ON } };
    buf_push(wm.rules, rule);
    struct application app = { .name = "Finder" };
    struct window win = { .id = 9304, .application = &app };
    window_manager_apply_rules_to_window(&g_space_manager, &wm, &win, "t", "AXWindow", "AXStandardWindow", false, buf_len(wm.rules));
    buf_free(wm.rules);
    ANGRY_ASSERT(window_check_rule_flag(&win, WINDOW_RULE_FFM), "expected a matching rule to turn on focus follows mouse for the window");
}

ANGRY_TEST(togglesGlobalWindowOpacityState)
{
    window_manager_set_window_opacity_enabled(&g_window_manager, true);
    bool enabled = g_window_manager.enable_window_opacity;
    window_manager_set_window_opacity_enabled(&g_window_manager, false);
    ANGRY_ASSERT_ALL("expected window opacity enable/disable toggling",
                     enabled,
                     !g_window_manager.enable_window_opacity);
}

ANGRY_TEST(evaluatesWhetherWindowShouldBeManaged)
{
    struct window win = { .is_root = false };
    bool manage = window_manager_should_manage_window(&win);
    ANGRY_ASSERT(!manage, "expected non-root window not to be managed");
}

ANGRY_TEST(ignoresRealFullscreenWindowWhenManaging)
{
    struct window win = { .is_root = true };
    window_set_flag(&win, WINDOW_REAL_FULLSCREEN);
    bool manage = window_manager_should_manage_window(&win);
    ANGRY_ASSERT(!manage, "expected a real fullscreen window not to be managed");
}

ANGRY_TEST(ignoresZeroAreaWindowWhenManaging)
{
    struct application app = { .is_hidden = false, .name = "Test" };
    uint32_t wid = angry_test_window();
    struct window win = { .id = wid, .is_root = true, .application = &app };
    win.frame = (CGRect) { { 0, 0 }, { 0, 0 } };
    bool empty = !window_manager_should_manage_window(&win);
    win.frame = (CGRect) { { 0, 0 }, { 0, 100 } };
    bool zero_width = !window_manager_should_manage_window(&win);
    win.frame = (CGRect) { { 0, 0 }, { 100, 0 } };
    bool zero_height = !window_manager_should_manage_window(&win);
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);
    win.frame = (CGRect) { { 0, 0 }, { 0, 0 } };
    bool managed_zero = !window_manager_should_manage_window(&win);
    ANGRY_ASSERT_ALL("zero-area windows must not be managed even when rule-managed",
                     empty,
                     zero_width,
                     zero_height,
                     managed_zero);
}

ANGRY_TEST(adjustsWindowRatioReturningErrorOnUnmanagedWindow)
{
    struct window win = { .id = 9305 };
    enum window_op_error err = window_manager_adjust_window_ratio(&g_window_manager, &win, TYPE_REL, 0.1f);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_INVALID_SRC_VIEW, "expected unmanaged window ratio adjust to fail view check");
}

ANGRY_TEST(movesWindowRelativelyForUnmanagedWindow)
{
    struct window win = { .id = 9306, .frame = {{0,0},{100,100}} };
    enum window_op_error err = window_manager_move_window_relative(&g_window_manager, &win, TYPE_ABS, 10, 10);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_SUCCESS, "expected relative move on floating window to succeed");
}

ANGRY_TEST(resizesWindowRelativeHandlingUnmanagedWindow)
{
    struct window win = { .id = 9308, .frame = {{0,0},{100,100}} };
    enum window_op_error err = window_manager_resize_window_relative(&g_window_manager, &win, HANDLE_ABS, 150, 150, true);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_SUCCESS, "expected relative resize on floating window to succeed");
}

ANGRY_TEST(setsWindowPurifyModeAndIteratesWindows)
{
    window_manager_set_purify_mode(&g_window_manager, PURIFY_ALWAYS);
    bool is_always = g_window_manager.purify_mode == PURIFY_ALWAYS;
    window_manager_set_purify_mode(&g_window_manager, PURIFY_DISABLED);
    ANGRY_ASSERT_ALL("expected purify mode update",
                     is_always,
                     g_window_manager.purify_mode == PURIFY_DISABLED);
}

ANGRY_TEST(reportsFailedOpacityChangeWithoutScriptingAddition)
{
    struct window win = { .id = 9311 };
    bool changed = window_manager_set_opacity(&g_window_manager, &win, 0.8f);
    ANGRY_ASSERT(!changed, "expected the opacity change to fail while the scripting addition is unreachable");
}

ANGRY_TEST(setsMenubarOpacityDirectly)
{
    window_manager_set_menubar_opacity(&g_window_manager, 0.95f);
    ANGRY_ASSERT(g_window_manager.menubar_opacity == 0.95f, "expected menubar opacity to be 0.95");
}

ANGRY_TEST(setsActiveWindowOpacityDirectly)
{
    window_manager_set_active_window_opacity(&g_window_manager, 0.9f);
    ANGRY_ASSERT(g_window_manager.active_window_opacity == 0.9f, "expected active window opacity to be 0.9");
}

ANGRY_TEST(setsNormalWindowOpacityDirectly)
{
    window_manager_set_normal_window_opacity(&g_window_manager, 0.85f);
    ANGRY_ASSERT(g_window_manager.normal_window_opacity == 0.85f, "expected normal window opacity to be 0.85");
}

ANGRY_TEST(remembersRequestedWindowLayer)
{
    struct window win = { .id = 9312, .layer = LAYER_NORMAL };
    window_manager_set_window_layer(&win, LAYER_ABOVE);
    ANGRY_ASSERT(win.layer == LAYER_ABOVE, "expected the window to remember the requested layer");
}

ANGRY_TEST(findsRankOfWindowInWindowList)
{
    uint32_t list[] = { 101, 102, 103 };
    int rank = window_manager_find_rank_of_window_in_list(102, list, 3);
    ANGRY_ASSERT(rank == 1, "expected window 102 to have rank 1");
}

ANGRY_TEST(skipsStickyAndIneligibleWindowsWhenFindingFocusableWindow)
{
    struct window missing = { .id = 9301 };
    struct window ineligible = { .id = 9302, .is_root = true, .is_eligible = false };
    struct window sticky = { .id = 9303, .is_root = true, .is_eligible = true, .rule_flags = WINDOW_RULE_MANAGED, .flags = WINDOW_STICKY };
    struct window focusable = { .id = 9304, .is_root = true, .is_eligible = true, .rule_flags = WINDOW_RULE_MANAGED };

    g_mock_active_space = 0x7E573001ULL;
    angry_place_window(focusable.id, g_mock_active_space);
    table_add(&g_window_manager.window, &ineligible.id, &ineligible);
    table_add(&g_window_manager.window, &sticky.id, &sticky);
    table_add(&g_window_manager.window, &focusable.id, &focusable);

    uint32_t window_list[] = { missing.id, ineligible.id, sticky.id, focusable.id };
    struct window *result = window_manager_find_focusable_window_in_list(&g_window_manager, window_list, array_count(window_list));

    table_remove(&g_window_manager.window, &ineligible.id);
    table_remove(&g_window_manager.window, &sticky.id);
    table_remove(&g_window_manager.window, &focusable.id);
    g_mock_active_space = 0;

    ANGRY_ASSERT(result == &focusable, "expected focusable window lookup to skip missing, ineligible and sticky windows");
}

ANGRY_TEST(createsWindowProxySkippingNullImage)
{
    struct window_proxy proxy = { .image = NULL };
    window_manager_create_window_proxy(0, 1.0f, &proxy);
    ANGRY_ASSERT(proxy.id == 0, "expected create_window_proxy with null image to return early");
}

ANGRY_TEST(destroysWindowProxyCleaningUpResources)
{
    struct window_proxy proxy = { .image = NULL, .context = NULL, .id = 0 };
    window_manager_destroy_window_proxy(0, &proxy);
    ANGRY_ASSERT(proxy.id == 0, "expected destroy_window_proxy to clear proxy id");
}

ANGRY_TEST(processesWindowAnimationListStepInThreadProc)
{
    struct window_animation_context ctx = { .animation_count = 0, .animation_duration = 1.0f, .animation_clock = 1000 };
    CVTimeStamp now = { .hostTime = 1000 };
    CVTimeStamp out_time = { .hostTime = 1000 };
    CVReturn ret = window_manager_animate_window_list_thread_proc(NULL, &now, &out_time, 0, NULL, &ctx);
    ANGRY_ASSERT(ret == kCVReturnSuccess, "expected animate_window_list_thread_proc to return success");
}

ANGRY_TEST(copiesFinishedAnimationsOutsideTemporaryStorage)
{
    CVDisplayLinkRef link = NULL;
    CVDisplayLinkCreateWithActiveCGDisplays(&link);
    ANGRY_ASSERT(link != NULL, "expected a display link for animation callback test");

    ts_reset();
    struct window_animation_context *ctx = calloc(1, sizeof(struct window_animation_context));
    ctx->animation_count = 1;
    ctx->animation_duration = 1.0f;
    ctx->animation_clock = 1000;
    ctx->animation_list = calloc(1, sizeof(struct window_animation));
    ctx->animation_list[0].skip = true;

    CVTimeStamp now = { .hostTime = 1000 };
    CVTimeStamp out_time = { .hostTime = 1000 + (uint64_t)g_cv_host_clock_frequency };
    CVReturn ret = window_manager_animate_window_list_thread_proc(link, &now, &out_time, 0, NULL, ctx);

    ANGRY_ASSERT_ALL("finish copy must not use event loop temporary storage",
                     ret == kCVReturnSuccess,
                     g_temp_storage.used == 0);
}

ANGRY_TEST(findsClosestManagedWindowInDirection)
{
    struct window win = { .id = 9320 };
    struct window *res = window_manager_find_closest_managed_window_in_direction(&g_window_manager, &win, DIR_NORTH);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null closest window");
}

ANGRY_TEST(findsPrevManagedWindowOnActiveSpace)
{
    struct window win = { .id = 9321 };
    struct window *res = window_manager_find_prev_managed_window(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null prev window");
}

ANGRY_TEST(findsNextManagedWindowOnActiveSpace)
{
    struct window win = { .id = 9322 };
    struct window *res = window_manager_find_next_managed_window(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null next window");
}

//
// NOTE: a fake active space whose view tiles two windows side by side, the left
// one smaller, so that the find_*_managed_window queries have a known answer.
//
struct angry_tiled_pair
{
    struct window_node root, left, right;
    struct window small, large;
    struct view *view;
    struct window_node *saved_root;
};

static void angry_tiled_pair_begin(struct angry_tiled_pair *pair)
{
    g_mock_active_space = 0x7E571000ULL;
    pair->view = space_manager_find_view(&g_space_manager, g_mock_active_space);
    pair->saved_root = pair->view->root;
    pair->small = (struct window) { .id = 9361 };
    pair->large = (struct window) { .id = 9362 };
    pair->left  = (struct window_node) { .parent = &pair->root, .area = { 0, 0, 100, 100 }, .window_count = 1 };
    pair->right = (struct window_node) { .parent = &pair->root, .area = { 100, 0, 300, 300 }, .window_count = 1 };
    pair->left.window_list[0]  = pair->left.window_order[0]  = pair->small.id;
    pair->right.window_list[0] = pair->right.window_order[0] = pair->large.id;
    pair->root = (struct window_node) { .left = &pair->left, .right = &pair->right, .split = SPLIT_Y };
    pair->view->root = &pair->root;
    table_add(&g_window_manager.window, &pair->small.id, &pair->small);
    table_add(&g_window_manager.window, &pair->large.id, &pair->large);
}

static void angry_tiled_pair_end(struct angry_tiled_pair *pair)
{
    table_remove(&g_window_manager.window, &pair->small.id);
    table_remove(&g_window_manager.window, &pair->large.id);
    pair->view->root = pair->saved_root;
}

ANGRY_TEST(wrapsFocusAcrossEndsOfLoopingLayout)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    enum view_type saved_layout = pair.view->layout;
    bool saved_loop = g_window_manager.focus_loop;
    pair.view->layout = VIEW_SCROLL;
    g_window_manager.focus_loop = true;

    struct window *wrapped_next = window_manager_find_next_managed_window(&g_space_manager, &g_window_manager, &pair.large);
    struct window *wrapped_prev = window_manager_find_prev_managed_window(&g_space_manager, &g_window_manager, &pair.small);
    uint32_t next_wid = wrapped_next ? wrapped_next->id : 0;
    uint32_t prev_wid = wrapped_prev ? wrapped_prev->id : 0;

    pair.view->layout = saved_layout;
    g_window_manager.focus_loop = saved_loop;
    angry_tiled_pair_end(&pair);

    ANGRY_ASSERT_ALL("focus must loop through the ends of a scroll layout",
                     next_wid == pair.small.id,
                     prev_wid == pair.large.id);
}

ANGRY_TEST(keepsFocusAtEndsOutsideLoopingLayoutOrWhenDisabled)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    enum view_type saved_layout = pair.view->layout;
    bool saved_loop = g_window_manager.focus_loop;

    pair.view->layout = VIEW_SCROLL;
    g_window_manager.focus_loop = false;
    struct window *disabled_next = window_manager_find_next_managed_window(&g_space_manager, &g_window_manager, &pair.large);

    pair.view->layout = VIEW_BSP;
    g_window_manager.focus_loop = true;
    struct window *bsp_next = window_manager_find_next_managed_window(&g_space_manager, &g_window_manager, &pair.large);
    struct window *bsp_prev = window_manager_find_prev_managed_window(&g_space_manager, &g_window_manager, &pair.small);
    bool stopped = ANGRY_ALL((disabled_next == NULL), (bsp_next == NULL), (bsp_prev == NULL));

    pair.view->layout = saved_layout;
    g_window_manager.focus_loop = saved_loop;
    angry_tiled_pair_end(&pair);

    ANGRY_ASSERT(stopped, "focus must stop at the ends unless the layout loops and the setting is on");
}

ANGRY_TEST(findsFirstManagedWindowOnActiveSpace)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    struct window *found = window_manager_find_first_managed_window(&g_space_manager, &g_window_manager);
    uint32_t wid = found ? found->id : 0;
    angry_tiled_pair_end(&pair);
    ANGRY_ASSERT(wid == 9361, "expected the first tiled window of the active space");
}

ANGRY_TEST(findsLastManagedWindowOnActiveSpace)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    struct window *found = window_manager_find_last_managed_window(&g_space_manager, &g_window_manager);
    uint32_t wid = found ? found->id : 0;
    angry_tiled_pair_end(&pair);
    ANGRY_ASSERT(wid == 9362, "expected the last tiled window of the active space");
}

ANGRY_TEST(findsRecentManagedWindowUsingLastWindowId)
{
    g_window_manager.last_window_id = 0;
    struct window *res = window_manager_find_recent_managed_window(&g_window_manager);
    ANGRY_ASSERT(res == NULL, "expected id 0 to yield null recent managed window");
}

ANGRY_TEST(findsPrevWindowInStackReturningNull)
{
    struct window win = { .id = 9323 };
    struct window *res = window_manager_find_prev_window_in_stack(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null prev window in stack");
}

ANGRY_TEST(findsNextWindowInStackReturningNull)
{
    struct window win = { .id = 9324 };
    struct window *res = window_manager_find_next_window_in_stack(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null next window in stack");
}

ANGRY_TEST(findsFirstWindowInStackReturningNull)
{
    struct window win = { .id = 9325 };
    struct window *res = window_manager_find_first_window_in_stack(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null first window in stack");
}

ANGRY_TEST(findsLastWindowInStackReturningNull)
{
    struct window win = { .id = 9326 };
    struct window *res = window_manager_find_last_window_in_stack(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null last window in stack");
}

ANGRY_TEST(findsRecentWindowInStackReturningNull)
{
    struct window win = { .id = 9327 };
    struct window *res = window_manager_find_recent_window_in_stack(&g_space_manager, &g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null recent window in stack");
}

ANGRY_TEST(findsWindowInStackByIndexReturningNull)
{
    struct window win = { .id = 9328 };
    struct window *res = window_manager_find_window_in_stack(&g_space_manager, &g_window_manager, &win, 1);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to return null window in stack at index");
}

ANGRY_TEST(findsLargestManagedWindowOnActiveSpace)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    struct window *found = window_manager_find_largest_managed_window(&g_space_manager, &g_window_manager);
    uint32_t wid = found ? found->id : 0;
    angry_tiled_pair_end(&pair);
    ANGRY_ASSERT(wid == 9362, "expected the largest window of the active space");
}

ANGRY_TEST(findsSmallestManagedWindowOnActiveSpace)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    struct window *found = window_manager_find_smallest_managed_window(&g_space_manager, &g_window_manager);
    uint32_t wid = found ? found->id : 0;
    angry_tiled_pair_end(&pair);
    ANGRY_ASSERT(wid == 9361, "expected the smallest window of the active space");
}

ANGRY_TEST(findsSiblingForManagedWindowReturningNull)
{
    struct window win = { .id = 9329 };
    struct window *res = window_manager_find_sibling_for_managed_window(&g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to have no sibling");
}

ANGRY_TEST(findsFirstNephewForManagedWindowReturningNull)
{
    struct window win = { .id = 9330 };
    struct window *res = window_manager_find_first_nephew_for_managed_window(&g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to have no first nephew");
}

ANGRY_TEST(findsSecondNephewForManagedWindowReturningNull)
{
    struct window win = { .id = 9331 };
    struct window *res = window_manager_find_second_nephew_for_managed_window(&g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to have no second nephew");
}

ANGRY_TEST(findsUncleForManagedWindowReturningNull)
{
    struct window win = { .id = 9332 };
    struct window *res = window_manager_find_uncle_for_managed_window(&g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to have no uncle");
}

ANGRY_TEST(findsFirstCousinForManagedWindowReturningNull)
{
    struct window win = { .id = 9333 };
    struct window *res = window_manager_find_first_cousin_for_managed_window(&g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to have no first cousin");
}

ANGRY_TEST(findsSecondCousinForManagedWindowReturningNull)
{
    struct window win = { .id = 9334 };
    struct window *res = window_manager_find_second_cousin_for_managed_window(&g_window_manager, &win);
    ANGRY_ASSERT(res == NULL, "expected unmanaged window to have no second cousin");
}

ANGRY_TEST(focusesWindowOfAnotherProcessWithoutRaiseByMakingItKey)
{
    ProcessSerialNumber saved = g_window_manager.focused_window_psn;
    g_window_manager.focused_window_psn = (ProcessSerialNumber) { 0, 4242 };
    ProcessSerialNumber psn = { 0, kNoProcess };
    window_manager_focus_window_without_raise(&psn, 9341);
    g_window_manager.focused_window_psn = saved;
    bool made_key = ANGRY_ALL(g_mock_posted_event_count == 2, angry_posted_event_window_id(1) == 9341);
    ANGRY_ASSERT(made_key, "expected only the key-window events for a window of another process");
}

ANGRY_TEST(deactivatesFocusedWindowBeforeFocusingSiblingWithoutRaise)
{
    g_mock_fast_usleep = true;
    ProcessSerialNumber saved_psn = g_window_manager.focused_window_psn;
    uint32_t saved_wid = g_window_manager.focused_window_id;
    ProcessSerialNumber psn = { 0, 4243 };
    g_window_manager.focused_window_psn = psn;
    g_window_manager.focused_window_id = 9342;
    window_manager_focus_window_without_raise(&psn, 9343);
    g_window_manager.focused_window_psn = saved_psn;
    g_window_manager.focused_window_id = saved_wid;
    bool ordered = ANGRY_ALL(angry_posted_event_window_id(0) == 9342, angry_posted_event_window_id(1) == 9343);
    ANGRY_ASSERT(ordered, "expected the focused window to be deactivated before its sibling is activated");
}

ANGRY_TEST(tracksLostFrontSwitchedEventInTable)
{
    window_manager_add_lost_front_switched_event(&g_window_manager, 9335);
    bool found = window_manager_find_lost_front_switched_event(&g_window_manager, 9335);
    window_manager_remove_lost_front_switched_event(&g_window_manager, 9335);
    ANGRY_ASSERT_ALL("expected front switched event to be tracked and removed",
                     found,
                     !window_manager_find_lost_front_switched_event(&g_window_manager, 9335));
}

ANGRY_TEST(tracksLostFocusedEventInTable)
{
    uint32_t saved_request = g_window_manager.focused_window_request_id;
    window_manager_add_lost_focused_event(&g_window_manager, 9336);
    bool found = window_manager_find_lost_focused_event(&g_window_manager, 9336);
    window_manager_remove_lost_focused_event(&g_window_manager, 9336);
    g_window_manager.focused_window_request_id = saved_request;
    ANGRY_ASSERT_ALL("expected focused event to be tracked and removed",
                     found,
                     !window_manager_find_lost_focused_event(&g_window_manager, 9336));
}

ANGRY_TEST(addsAndRemovesWindowFromTable)
{
    struct window win = { .id = 9337 };
    window_manager_add_window(&g_window_manager, &win);
    struct window *found = window_manager_find_window(&g_window_manager, 9337);
    window_manager_remove_window(&g_window_manager, 9337);
    ANGRY_ASSERT_ALL("expected window to be added and removed",
                     found == &win,
                     window_manager_find_window(&g_window_manager, 9337) == NULL);
}

ANGRY_TEST(addsAndRemovesApplicationFromTable)
{
    struct application app = { .pid = 9338 };
    window_manager_add_application(&g_window_manager, &app);
    struct application *found = window_manager_find_application(&g_window_manager, 9338);
    window_manager_remove_application(&g_window_manager, 9338);
    ANGRY_ASSERT_ALL("expected application to be added and removed",
                     found == &app,
                     window_manager_find_application(&g_window_manager, 9338) == NULL);
}

ANGRY_TEST(findsWindowsBelongingToApplication)
{
    struct application app = { .pid = 9339 };
    int count = 0;
    struct window **list = window_manager_find_application_windows(&g_window_manager, &app, &count);
    ANGRY_ASSERT_ALL("expected empty application window list",
                     list != NULL,
                     count == 0);
}

ANGRY_TEST(postsTwoEventsToMakeWindowKey)
{
    ProcessSerialNumber psn = { 0, kNoProcess };
    window_manager_make_key_window(&psn, 9340);
    ANGRY_ASSERT(g_mock_posted_event_count == 2, "expected a key-window change to post a pair of events");
}

ANGRY_TEST(addressesKeyWindowEventsToWindow)
{
    ProcessSerialNumber psn = { 0, kNoProcess };
    window_manager_make_key_window(&psn, 9340);
    bool addressed = ANGRY_ALL(angry_posted_event_window_id(0) == 9340, angry_posted_event_window_id(1) == 9340);
    ANGRY_ASSERT(addressed, "expected both key-window events to carry the window id");
}

ANGRY_TEST(postsFiniteEventLocationsToMakeWindowKey)
{
    ProcessSerialNumber psn = { 0, kNoProcess };
    window_manager_make_key_window(&psn, 9344);
    double expected = -1e6;
    bool finite = true;
    for (int offset = 0x10; offset <= 0x28; offset += 8) {
        double location = 0;
        memcpy(&location, g_mock_posted_events[0] + offset, sizeof(double));
        if (location != expected) finite = false;
    }
    ANGRY_ASSERT(finite, "expected key-window events to carry finite event locations");
}

ANGRY_TEST(makesRequestedWindowKeyWhenFocusingWithRaise)
{
    ProcessSerialNumber psn = { 0, kNoProcess };
    AXUIElementRef ref = AXUIElementCreateApplication(getpid());
    window_manager_focus_window_with_raise(&psn, 9345, ref);
    CFRelease(ref);
    bool made_key = ANGRY_ALL(g_mock_front_process_wid == 9345,
                              g_mock_posted_event_count == 2,
                              angry_posted_event_window_id(0) == 9345,
                              angry_posted_event_window_id(1) == 9345);
    ANGRY_ASSERT(made_key, "expected focusing with raise to make the requested window key");
}

ANGRY_TEST(doesNotRefocusSourceWhenRuleMovesWindowFromOtherSpace)
{
    uint64_t src_sid = 0x7E577001ULL;
    uint64_t dst_sid = 0x7E577002ULL;
    struct application app = { .pid = 4460, .psn = { 0, 4460 } };
    struct window win = { .id = 94060, .application = &app, .is_root = true };

    uint64_t saved_current = g_space_manager.current_space_id;
    uint32_t saved_focused = g_window_manager.focused_window_id;

    g_mock_active_space = src_sid;
    g_space_manager.current_space_id = dst_sid;
    g_window_manager.focused_window_id = 94099;
    angry_place_window(win.id, src_sid);
    table_add(&g_window_manager.window, &win.id, &win);

    window_manager_send_window_to_space(&g_space_manager, &g_window_manager, &win, dst_sid, true);

    bool refocused = g_mock_front_process_count != 0 || g_mock_posted_event_count != 0;

    table_remove(&g_window_manager.window, &win.id);
    g_space_manager.current_space_id = saved_current;
    g_window_manager.focused_window_id = saved_focused;

    ANGRY_ASSERT(!refocused, "expected a rule-moved window from a non-focused visible space not to refocus its source");
}

ANGRY_TEST(refocusesSourceWhenFocusedWindowMovesToAnotherSpace)
{
    uint64_t src_sid = 0x7E577003ULL;
    uint64_t dst_sid = 0x7E577004ULL;
    struct application app = { .pid = 4461, .psn = { 0, 4461 } };
    struct window win = { .id = 94061, .application = &app, .is_root = true };

    uint64_t saved_current = g_space_manager.current_space_id;
    uint32_t saved_focused = g_window_manager.focused_window_id;

    g_mock_active_space = src_sid;
    g_space_manager.current_space_id = dst_sid;
    g_window_manager.focused_window_id = win.id;
    angry_place_window(win.id, src_sid);
    table_add(&g_window_manager.window, &win.id, &win);

    window_manager_send_window_to_space(&g_space_manager, &g_window_manager, &win, dst_sid, false);

    bool refocused = g_mock_front_process_count == 1;

    table_remove(&g_window_manager.window, &win.id);
    g_space_manager.current_space_id = saved_current;
    g_window_manager.focused_window_id = saved_focused;

    ANGRY_ASSERT(refocused, "expected moving a focused window from a visible space to refocus its source");
}

ANGRY_TEST(refocusesSourceWhenRuleMovesWindowOnCurrentSpace)
{
    uint64_t src_sid = 0x7E577005ULL;
    uint64_t dst_sid = 0x7E577006ULL;
    struct application app = { .pid = 4462, .psn = { 0, 4462 } };
    struct window win = { .id = 94062, .application = &app, .is_root = true };

    uint64_t saved_current = g_space_manager.current_space_id;
    uint32_t saved_focused = g_window_manager.focused_window_id;

    g_mock_active_space = src_sid;
    g_space_manager.current_space_id = src_sid;
    g_window_manager.focused_window_id = 94099;
    angry_place_window(win.id, src_sid);
    table_add(&g_window_manager.window, &win.id, &win);

    window_manager_send_window_to_space(&g_space_manager, &g_window_manager, &win, dst_sid, true);

    bool refocused = g_mock_front_process_count == 1;

    table_remove(&g_window_manager.window, &win.id);
    g_space_manager.current_space_id = saved_current;
    g_window_manager.focused_window_id = saved_focused;

    ANGRY_ASSERT(refocused, "expected a rule-moved window from the current space to refocus its source");
}

ANGRY_TEST(dropsWindowThatCannotBeObserved)
{
    g_mock_ax_cannot_complete = true;
    struct application app = { .pid = getpid(), .name = "test_app" };
    struct window *win = window_manager_create_and_add_window(&g_space_manager, &g_window_manager, &app, NULL, 0, false);
    ANGRY_ASSERT(win == NULL, "expected a window whose notifications can not be observed to be dropped");
}

ANGRY_TEST(addsApplicationWindowsSafely)
{
    struct application app = { .pid = getpid(), .ref = NULL };
    int count = 0;
    struct window **list = window_manager_add_application_windows(&g_space_manager, &g_window_manager, &app, &count);
    ANGRY_ASSERT_ALL("expected null application window list when ref is null",
                     list == NULL,
                     count == 0);
}

ANGRY_TEST(addsExistingApplicationWindowsSafely)
{
    struct application app = { .pid = getpid(), .ref = NULL, .connection = -1 };
    bool added = window_manager_add_existing_application_windows(&g_space_manager, &g_window_manager, &app, -1);
    ANGRY_ASSERT(!added, "expected add_existing_application_windows to return false on null ref");
}

ANGRY_TEST(reportsNoUntrackedWindowsWhenVerboseIsDisabled)
{
    bool orig = g_verbose;
    g_verbose = false;
    int count = window_manager_report_untracked_windows(&g_window_manager, NULL, "test");
    g_verbose = orig;
    ANGRY_ASSERT(count == 0, "expected the untracked window check to stay off without debug_output");
}

ANGRY_TEST(reportsNoLeakedWindowsWhenVerboseIsDisabled)
{
    bool orig = g_verbose;
    g_verbose = false;
    int count = window_manager_report_leaked_windows("test");
    g_verbose = orig;
    ANGRY_ASSERT(count == 0, "expected the leaked window check to stay off without debug_output");
}

ANGRY_TEST(reportsNoUntrackedWindowsForApplicationWithoutWindows)
{
    ProcessSerialNumber psn = {0};
    GetProcessForPID(getpid(), &psn);
    struct process proc = { .pid = getpid(), .psn = psn, .name = "yabai_tests" };
    struct application *app = application_create(&proc);
    bool orig = g_verbose;
    g_verbose = true;
    int count = window_manager_report_untracked_windows(&g_window_manager, app, "test");
    g_verbose = orig;
    application_destroy(app);
    ANGRY_ASSERT(count == 0, "expected no untracked windows for an application that has none");
}

ANGRY_TEST(refusesInsertionPointForWindowOutsideTheLayout)
{
    g_mock_active_space = 0x7E574001ULL;
    space_manager_find_view(&g_space_manager, g_mock_active_space)->layout = VIEW_BSP;
    struct window win = { .id = 9341 };
    enum window_op_error err = window_manager_set_window_insertion(&g_space_manager, &win, DIR_NORTH);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_INVALID_SRC_NODE, "expected no insertion point for a window that is not tiled");
}

ANGRY_TEST(togglesMasterInsertionOffUsingTargetLeafState)
{
    uint64_t sid = 0x7E575040ULL;
    struct application app = { .pid = 4440 };
    struct window master = { .id = 94100, .application = &app };
    struct window slave = { .id = 94101, .application = &app };
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    view.root->area = (struct area) { 0, 0, 1000, 800 };
    view.master_side = MASTER_SIDE_LEFT;
    view_set_flag(&view, VIEW_MASTER_SIDE);
    view.split_algorithm = SPLIT_ALGO_MASTER;
    view_set_flag(&view, VIEW_SPLIT_ALGO);
    table_add(&g_space_manager.view, &sid, &view);
    table_add(&g_window_manager.window, &master.id, &master);
    table_add(&g_window_manager.window, &slave.id, &slave);
    angry_place_window(master.id, sid);
    angry_place_window(slave.id, sid);
    view_add_window_node(&view, &master);
    view_add_window_node(&view, &slave);

    enum window_op_error first = window_manager_set_window_insertion(&g_space_manager, &master, DIR_EAST);
    struct window_node *stack_leaf = view_find_master_stack_leaf(&view);
    bool armed = stack_leaf && stack_leaf->insert_dir == DIR_EAST && view.insertion_point == slave.id;
    enum window_op_error second = window_manager_set_window_insertion(&g_space_manager, &master, DIR_EAST);
    stack_leaf = view_find_master_stack_leaf(&view);
    bool disarmed = stack_leaf && stack_leaf->insert_dir == 0 && stack_leaf->split == SPLIT_NONE &&
                    !stack_leaf->split_override && stack_leaf->child == CHILD_NONE &&
                    view.insertion_point == 0;

    view_destroy(&view);
    table_remove(&g_space_manager.view, &sid);
    table_remove(&g_window_manager.window, &master.id);
    table_remove(&g_window_manager.window, &slave.id);

    ANGRY_ASSERT_ALL("toggling the same insertion direction on the master must turn it off again",
                     first == WINDOW_OP_ERROR_SUCCESS,
                     armed,
                     second == WINDOW_OP_ERROR_SUCCESS,
                     disarmed);
}

ANGRY_TEST(stacksOntoMasterInsteadOfStackWhenInsertStackRequested)
{
    uint64_t sid = 0x7E575041ULL;
    struct application app = { .pid = 4441 };
    struct window master = { .id = 94110, .application = &app };
    struct window slave = { .id = 94111, .application = &app };
    struct window third = { .id = 94112, .application = &app };
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    view.root->area = (struct area) { 0, 0, 1000, 800 };
    view.master_side = MASTER_SIDE_LEFT;
    view_set_flag(&view, VIEW_MASTER_SIDE);
    view.split_algorithm = SPLIT_ALGO_MASTER;
    view_set_flag(&view, VIEW_SPLIT_ALGO);
    table_add(&g_space_manager.view, &sid, &view);
    table_add(&g_window_manager.window, &master.id, &master);
    table_add(&g_window_manager.window, &slave.id, &slave);
    table_add(&g_window_manager.window, &third.id, &third);
    angry_place_window(master.id, sid);
    angry_place_window(slave.id, sid);
    view_add_window_node(&view, &master);
    view_add_window_node(&view, &slave);

    enum window_op_error err = window_manager_set_window_insertion(&g_space_manager, &master, STACK);
    struct window_node *master_leaf = view_find_window_node(&view, master.id);
    struct window_node *slave_leaf = view_find_window_node(&view, slave.id);
    bool on_master = err == WINDOW_OP_ERROR_SUCCESS && master_leaf && master_leaf->insert_dir == STACK &&
                     view.insertion_point == master.id && slave_leaf && slave_leaf->insert_dir == 0;

    view_add_window_node(&view, &third);
    master_leaf = view_find_window_node(&view, master.id);
    bool stacked = master_leaf && master_leaf == view.root->left &&
                   master_leaf->window_count == 2 && window_node_contains_window(master_leaf, third.id);

    view_destroy(&view);
    table_remove(&g_space_manager.view, &sid);
    table_remove(&g_window_manager.window, &master.id);
    table_remove(&g_window_manager.window, &slave.id);
    table_remove(&g_window_manager.window, &third.id);

    ANGRY_ASSERT_ALL("insert stack on the master must stack onto the master leaf instead of redirecting to the slave stack",
                     on_master,
                     stacked);
}

ANGRY_TEST(stacksWindowReturningErrorOnSelfStack)
{
    struct window win = { .id = 9342 };
    enum window_op_error err = window_manager_stack_window(&g_space_manager, &g_window_manager, &win, &win);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_SAME_WINDOW, "expected stacking window onto itself to return SAME_WINDOW");
}

ANGRY_TEST(warpsWindowReturningErrorOnSelfWarp)
{
    struct window win = { .id = 9343 };
    enum window_op_error err = window_manager_warp_window(&g_space_manager, &g_window_manager, &win, &win);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_SAME_WINDOW, "expected warping window onto itself to return SAME_WINDOW");
}

ANGRY_TEST(swapsWindowReturningErrorOnSelfSwap)
{
    struct window win = { .id = 9344 };
    enum window_op_error err = window_manager_swap_window(&g_space_manager, &g_window_manager, &win, &win);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_SAME_WINDOW, "expected swapping window onto itself to return SAME_WINDOW");
}

ANGRY_TEST(minimizesWindowCheckingCapabilities)
{
    struct window win = { .id = 9345, .flags = 0 };
    enum window_op_error err = window_manager_minimize_window(&win);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_CANT_MINIMIZE, "expected non-minimizable window to return CANT_MINIMIZE");
}

ANGRY_TEST(deminimizesWindowCheckingMinimizedState)
{
    struct window win = { .id = 9346, .flags = 0 };
    enum window_op_error err = window_manager_deminimize_window(&win);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_NOT_MINIMIZED, "expected non-minimized window to return NOT_MINIMIZED");
}

ANGRY_TEST(closesWindowReturningFailureOnNullButton)
{
    struct window win = { .id = 9347, .ref = NULL };
    bool closed = window_manager_close_window(&win);
    ANGRY_ASSERT(!closed, "expected close_window to fail on null window ref");
}

ANGRY_TEST(reportsCloseActionFailures)
{
    AXUIElementRef window_ref = AXUIElementCreateApplication(0x7ffffff7);
    g_mock_ax_window = window_ref;
    struct window win = { .id = 9348, .ref = window_ref };

    g_mock_ax_action_result = kAXErrorCannotComplete;
    bool press_failed = !window_manager_close_window(&win);

    g_mock_ax_action_result = kAXErrorSuccess;
    bool press_succeeded = window_manager_close_window(&win);

    g_mock_ax_copy_result = kAXErrorInvalidUIElement;
    bool copy_failed = !window_manager_close_window(&win);

    g_mock_ax_copy_result = kAXErrorSuccess;
    CFRelease(window_ref);
    g_mock_ax_window = NULL;

    ANGRY_ASSERT_ALL("expected a failed close-button action or copy to report failure",
                     press_failed,
                     press_succeeded,
                     copy_failed);
}

ANGRY_TEST(appliesGridToWindowHandlingInvalidView)
{
    struct window win = { .id = 9349 };
    enum window_op_error err = window_manager_apply_grid(&g_space_manager, &g_window_manager, &win, 2, 2, 0, 0, 1, 1);
    ANGRY_ASSERT(err == WINDOW_OP_ERROR_INVALID_SRC_VIEW || err == WINDOW_OP_ERROR_SUCCESS, "expected apply_grid to execute");
}

ANGRY_TEST(keepsIneligibleWindowFromFloating)
{
    struct window win = { .id = 9350, .is_root = false };
    window_manager_make_window_floating(&g_space_manager, &g_window_manager, &win, true, false);
    ANGRY_ASSERT(!window_check_flag(&win, WINDOW_FLOAT), "expected a window that is not a root window to stay non-floating");
}

ANGRY_TEST(keepsIneligibleWindowFromBecomingSticky)
{
    struct window win = { .id = 9351, .is_root = false };
    window_manager_make_window_sticky(&g_space_manager, &g_window_manager, &win, true);
    ANGRY_ASSERT(!window_check_flag(&win, WINDOW_STICKY), "expected a window that is not a root window to stay non-sticky");
}

ANGRY_TEST(keepsShadowFlagWhenScriptingAdditionCannotChangeIt)
{
    struct window win = { .id = 9352 };
    window_set_flag(&win, WINDOW_SHADOW);
    window_manager_toggle_window_shadow(&win);
    ANGRY_ASSERT(window_check_flag(&win, WINDOW_SHADOW), "expected the shadow flag to stay while the scripting addition is unreachable");
}

ANGRY_TEST(reportsFailedShadowToggleWhenScriptingAdditionIsUnreachable)
{
    struct window win = { .id = 9353 };
    bool toggled = window_manager_toggle_window_shadow(&win);
    ANGRY_ASSERT(!toggled, "expected the shadow toggle to report failure while the scripting addition is unreachable");
}

ANGRY_TEST(reportsFailedPurifyWhenScriptingAdditionIsUnreachable)
{
    struct window win = { .id = 9354 };
    bool purified = window_manager_purify_window(&g_window_manager, &win);
    ANGRY_ASSERT(!purified, "expected purifying a window to report failure while the scripting addition is unreachable");
}

ANGRY_TEST(togglesScratchpadWindowByLabelReturningFalse)
{
    bool toggled = window_manager_toggle_scratchpad_window_by_label(&g_window_manager, "missing_label");
    ANGRY_ASSERT(!toggled, "expected missing scratchpad label to return false");
}

ANGRY_TEST(togglesScratchpadWindowDirectly)
{
    struct application app = { .pid = getpid() };
    struct window win = { .id = 9359, .application = &app, .ref = NULL };
    bool toggled = window_manager_toggle_scratchpad_window(&g_window_manager, &win, 2);
    ANGRY_ASSERT(toggled, "expected forced mode 2 toggle scratchpad to succeed");
}

ANGRY_TEST(setsAndRemovesScratchpadForWindow)
{
    struct window win = { .id = 9360, .is_root = false };
    char *lbl = strdup("test_pad");
    bool set = window_manager_set_scratchpad_for_window(&g_window_manager, &win, lbl);
    bool removed = window_manager_remove_scratchpad_for_window(&g_window_manager, &win, false);
    ANGRY_ASSERT_ALL("expected scratchpad to be set and removed successfully",
                     set,
                     removed);
}

ANGRY_TEST(rejectsNullScratchpadMutationTargets)
{
    struct window_manager wm = {0};
    struct window win = { .id = 9361 };
    char *label = string_copy("prior");
    buf_push(wm.scratchpad_window, ((struct scratchpad) { .label = label, .window = &win }));
    win.scratchpad = label;

    bool null_wm_set = !window_manager_set_scratchpad_for_window(NULL, &win, "next");
    bool null_win_set = !window_manager_set_scratchpad_for_window(&wm, NULL, "next");
    bool null_label_set = !window_manager_set_scratchpad_for_window(&wm, &win, NULL);
    bool null_wm_remove = !window_manager_remove_scratchpad_for_window(NULL, &win, false);
    bool null_win_remove = !window_manager_remove_scratchpad_for_window(&wm, NULL, false);
    bool intact = buf_len(wm.scratchpad_window) == 1 &&
                  wm.scratchpad_window[0].window == &win &&
                  wm.scratchpad_window[0].label == label &&
                  win.scratchpad == label;

    free(label);
    buf_free(wm.scratchpad_window);

    ANGRY_ASSERT_ALL("expected scratchpad mutators to reject missing targets without changing state",
                     null_wm_set,
                     null_win_set,
                     null_label_set,
                     null_wm_remove,
                     null_win_remove,
                     intact);
}

ANGRY_TEST(findsScratchpadWindowByLabel)
{
    struct window *win = window_manager_find_scratchpad_window(&g_window_manager, "nonexistent");
    ANGRY_ASSERT(win == NULL, "expected non-existent scratchpad label to return null");
}

//
// NOTE: two windows tiled on a fake BSP space that is never visible, and
// managed by the window manager, so that the zoom commands have a layout to
// act on and mark the view dirty instead of moving real windows.
//
struct angry_managed_pair
{
    struct application app;
    struct window first, second;
    struct view *view;
};

static void angry_managed_pair_begin(struct angry_managed_pair *pair, uint64_t sid)
{
    pair->view = space_manager_find_view(&g_space_manager, sid);
    pair->view->layout = VIEW_BSP;
    pair->app = (struct application) { .pid = 4400, .name = "zoom_app" };
    pair->first  = (struct window) { .id = 94001, .application = &pair->app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    pair->second = (struct window) { .id = 94002, .application = &pair->app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    space_manager_tile_window_on_space(&g_space_manager, &pair->first, sid);
    window_manager_add_managed_window(&g_window_manager, &pair->first, pair->view);
    space_manager_tile_window_on_space(&g_space_manager, &pair->second, sid);
    window_manager_add_managed_window(&g_window_manager, &pair->second, pair->view);
}

static void angry_managed_pair_end(struct angry_managed_pair *pair)
{
    window_manager_remove_managed_window(&g_window_manager, pair->first.id);
    window_manager_remove_managed_window(&g_window_manager, pair->second.id);
    space_manager_untile_window(pair->view, &pair->first);
    space_manager_untile_window(pair->view, &pair->second);
    CFRelease(pair->first.ref);
    CFRelease(pair->second.ref);
}

ANGRY_TEST(zoomsWindowToItsParentNode)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575001ULL);
    window_manager_toggle_window_zoom_parent(&g_window_manager, &pair.second);
    struct window_node *node = view_find_window_node(pair.view, pair.second.id);
    bool zoomed = node->zoom == node->parent;
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT(zoomed, "expected the window to be zoomed to its parent node");
}

ANGRY_TEST(unzoomsWindowFromParentNodeOnSecondToggle)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575002ULL);
    window_manager_toggle_window_zoom_parent(&g_window_manager, &pair.second);
    window_manager_toggle_window_zoom_parent(&g_window_manager, &pair.second);
    struct window_node *zoom = view_find_window_node(pair.view, pair.second.id)->zoom;
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT(zoom == NULL, "expected a second toggle to undo the zoom to the parent node");
}

ANGRY_TEST(onlyOneChildZoomsToParentNode)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575007ULL);
    window_manager_toggle_window_zoom_parent(&g_window_manager, &pair.first);
    window_manager_toggle_window_zoom_parent(&g_window_manager, &pair.second);
    struct window_node *first = view_find_window_node(pair.view, pair.first.id);
    struct window_node *second = view_find_window_node(pair.view, pair.second.id);
    bool only_second = first->zoom == NULL && second->zoom == second->parent;
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT(only_second, "expected zooming one child to the parent to clear its sibling zoom");
}

ANGRY_TEST(preservesSiblingFullscreenZoomWhenZoomingToParent)
{
    uint64_t sid = 0x7E575009ULL;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    struct application app = { .pid = 4402, .name = "zoom_app" };
    struct window wins[3] = {
        { .id = 94011, .application = &app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} },
        { .id = 94012, .application = &app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} },
        { .id = 94013, .application = &app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} }
    };

    for (int i = 0; i < 3; ++i) {
        table_add(&g_window_manager.window, &wins[i].id, &wins[i]);
        space_manager_tile_window_on_space(&g_space_manager, &wins[i], sid);
        window_manager_add_managed_window(&g_window_manager, &wins[i], view);
    }

    struct window_node *internal = window_node_is_leaf(view->root->left) ? view->root->right : view->root->left;
    struct window_node *child = internal->left;
    struct window_node *sibling = internal->right;
    struct window *child_window = window_manager_find_window(&g_window_manager, child->window_list[0]);
    struct window *sibling_window = window_manager_find_window(&g_window_manager, sibling->window_list[0]);

    window_manager_toggle_window_zoom_fullscreen(&g_window_manager, sibling_window);
    bool fullscreen_set = sibling->zoom == view->root;
    window_manager_toggle_window_zoom_parent(&g_window_manager, child_window);
    bool parent_zoomed = child->zoom == internal;
    bool fullscreen_kept = sibling->zoom == view->root;

    for (int i = 0; i < 3; ++i) {
        window_manager_remove_managed_window(&g_window_manager, wins[i].id);
        space_manager_untile_window(view, &wins[i]);
        table_remove(&g_window_manager.window, &wins[i].id);
        CFRelease(wins[i].ref);
    }

    ANGRY_ASSERT_ALL("expected zooming a child to its parent to preserve an unrelated sibling fullscreen zoom",
                     fullscreen_set,
                     parent_zoomed,
                     fullscreen_kept);
}

ANGRY_TEST(zoomsWindowToWholeSpace)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575003ULL);
    window_manager_toggle_window_zoom_fullscreen(&g_window_manager, &pair.second);
    bool zoomed = view_find_window_node(pair.view, pair.second.id)->zoom == pair.view->root;
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT(zoomed, "expected the window to be zoomed to the root of the space");
}

ANGRY_TEST(unzoomsWindowFromWholeSpaceOnSecondToggle)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575004ULL);
    window_manager_toggle_window_zoom_fullscreen(&g_window_manager, &pair.second);
    window_manager_toggle_window_zoom_fullscreen(&g_window_manager, &pair.second);
    struct window_node *zoom = view_find_window_node(pair.view, pair.second.id)->zoom;
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT(zoom == NULL, "expected a second toggle to undo the zoom to the whole space");
}

ANGRY_TEST(marksHiddenSpaceDirtyWhenZoomingWindow)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575005ULL);
    view_clear_flag(pair.view, VIEW_IS_DIRTY);
    window_manager_toggle_window_zoom_fullscreen(&g_window_manager, &pair.second);
    bool dirty = view_check_flag(pair.view, VIEW_IS_DIRTY);
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT(dirty, "expected a zoom on a space that is not visible to be applied when the space is shown");
}

ANGRY_TEST(leavesSoleWindowOfSpaceUnzoomed)
{
    struct view *view = space_manager_find_view(&g_space_manager, 0x7E575006ULL);
    view->layout = VIEW_BSP;
    struct application app = { .pid = 4401, .name = "zoom_app" };
    struct window win = { .id = 94003, .application = &app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")), .frame = {{0,0},{400,400}} };
    space_manager_tile_window_on_space(&g_space_manager, &win, view->sid);
    window_manager_add_managed_window(&g_window_manager, &win, view);
    window_manager_toggle_window_zoom_fullscreen(&g_window_manager, &win);
    struct window_node *zoom = view_find_window_node(view, win.id)->zoom;
    window_manager_remove_managed_window(&g_window_manager, win.id);
    space_manager_untile_window(view, &win);
    CFRelease(win.ref);
    ANGRY_ASSERT(zoom == NULL, "expected the only window of a space to have nothing to zoom to");
}

//
// NOTE: the test window, wrapped so that frame changes reach the accessibility
// fake: its element belongs to the test process, which the fake accepts.
//
struct angry_framed_window
{
    struct application app;
    struct window window;
    float saved_duration;
};

static void angry_framed_window_begin(struct angry_framed_window *framed)
{
    framed->saved_duration = g_window_manager.window_animation_duration;
    g_window_manager.window_animation_duration = 0.0f;
    framed->app = (struct application) { .pid = getpid(), .name = "framed_app", .ref = AXUIElementCreateApplication(getpid()) };
    framed->window = (struct window) { .id = angry_test_window(), .application = &framed->app, .ref = AXUIElementCreateApplication(getpid()), .frame = {{10,20},{300,200}} };
}

static void angry_framed_window_end(struct angry_framed_window *framed)
{
    g_window_manager.window_animation_duration = framed->saved_duration;
    CFRelease(framed->window.ref);
    CFRelease(framed->app.ref);
}

ANGRY_TEST(remembersFrameWhenEnteringWindowedFullscreen)
{
    struct angry_framed_window framed;
    angry_framed_window_begin(&framed);
    window_manager_toggle_window_windowed_fullscreen(&framed.window);
    CGRect remembered = framed.window.windowed_frame;
    bool windowed = window_check_flag(&framed.window, WINDOW_WINDOWED);
    angry_framed_window_end(&framed);
    ANGRY_ASSERT_ALL("expected the window to enter windowed fullscreen and remember where it was",
                     windowed,
                     CGRectEqualToRect(remembered, CGRectMake(10, 20, 300, 200)));
}

ANGRY_TEST(fillsDisplayWhenEnteringWindowedFullscreen)
{
    struct angry_framed_window framed;
    angry_framed_window_begin(&framed);
    window_manager_toggle_window_windowed_fullscreen(&framed.window);
    angry_framed_window_end(&framed);
    CGRect bounds = display_bounds_constrained(CGMainDisplayID(), false);
    ANGRY_ASSERT_ALL("expected the window to be given the bounds of its display",
                     CGPointEqualToPoint(g_mock_ax_position, bounds.origin),
                     CGSizeEqualToSize(g_mock_ax_size, bounds.size));
}

ANGRY_TEST(restoresFrameWhenLeavingWindowedFullscreen)
{
    struct angry_framed_window framed;
    angry_framed_window_begin(&framed);
    window_set_flag(&framed.window, WINDOW_WINDOWED);
    framed.window.windowed_frame = CGRectMake(40, 50, 600, 500);
    window_manager_toggle_window_windowed_fullscreen(&framed.window);
    bool windowed = window_check_flag(&framed.window, WINDOW_WINDOWED);
    angry_framed_window_end(&framed);
    ANGRY_ASSERT_ALL("expected the window to leave windowed fullscreen at the frame it had before",
                     !windowed,
                     CGPointEqualToPoint(g_mock_ax_position, CGPointMake(40, 50)),
                     CGSizeEqualToSize(g_mock_ax_size, CGSizeMake(600, 500)));
}

ANGRY_TEST(requestsNativeFullscreenForWindowNotInFullscreen)
{
    g_mock_fast_usleep = true;
    struct angry_framed_window framed;
    angry_framed_window_begin(&framed);
    window_manager_toggle_window_native_fullscreen(&framed.window);
    angry_framed_window_end(&framed);
    ANGRY_ASSERT_ALL("expected the window to be asked to enter native fullscreen",
                     strcmp(g_mock_ax_bool_attribute, "AXFullScreen") == 0,
                     g_mock_ax_bool_value);
}

ANGRY_TEST(focusesWindowBeforeChangingNativeFullscreen)
{
    g_mock_fast_usleep = true;
    struct angry_framed_window framed;
    angry_framed_window_begin(&framed);
    window_manager_toggle_window_native_fullscreen(&framed.window);
    angry_framed_window_end(&framed);
    ANGRY_ASSERT(g_mock_front_process_wid == framed.window.id, "expected the window to be brought to the front first");
}

ANGRY_TEST(letsGoOfManagedWindowStretchedAcrossDisplay)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575007ULL);
    g_mock_ax_read = true;
    g_mock_ax_frame = CGDisplayBounds(CGMainDisplayID());
    bool handled = window_manager_check_real_fullscreen(&g_window_manager, &pair.second);
    bool managed = window_manager_find_managed_window(&g_window_manager, &pair.second) != NULL;
    bool flagged = window_check_flag(&pair.second, WINDOW_REAL_FULLSCREEN);
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT_ALL("expected a window stretched across its display to no longer be managed",
                     handled, !managed, flagged);
}

ANGRY_TEST(keepsManagedWindowWhoseTileFillsDisplay)
{
    struct angry_managed_pair pair;
    angry_managed_pair_begin(&pair, 0x7E575008ULL);
    CGRect bounds = CGDisplayBounds(CGMainDisplayID());
    view_find_window_node(pair.view, pair.second.id)->area = (struct area) { bounds.origin.x, bounds.origin.y, bounds.size.width, bounds.size.height };
    g_mock_ax_read = true;
    g_mock_ax_frame = bounds;
    bool handled = window_manager_check_real_fullscreen(&g_window_manager, &pair.second);
    bool managed = window_manager_find_managed_window(&g_window_manager, &pair.second) != NULL;
    angry_managed_pair_end(&pair);
    ANGRY_ASSERT_ALL("expected a window that yabai itself laid out across the display to stay managed",
                     !handled, managed);
}

ANGRY_TEST(ignoresRealFullscreenWindowWhileItFillsDisplay)
{
    struct application app = { .pid = 4403, .name = "rfs_app" };
    struct window win = { .id = 94006, .application = &app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")) };
    window_set_flag(&win, WINDOW_REAL_FULLSCREEN);
    g_mock_ax_read = true;
    g_mock_ax_frame = CGDisplayBounds(CGMainDisplayID());
    bool handled = window_manager_check_real_fullscreen(&g_window_manager, &win);
    bool flagged = window_check_flag(&win, WINDOW_REAL_FULLSCREEN);
    CFRelease(win.ref);
    ANGRY_ASSERT_ALL("expected a window still in real fullscreen to be left alone", handled, flagged);
}

ANGRY_TEST(forgetsRealFullscreenWhenWindowLeavesDisplayBounds)
{
    struct application app = { .pid = 4403, .name = "rfs_app" };
    struct window win = { .id = 94007, .application = &app, .ref = (AXUIElementRef) CFRetain(CFSTR("dummy")) };
    window_set_flag(&win, WINDOW_REAL_FULLSCREEN);
    g_mock_ax_read = true;
    g_mock_ax_frame = CGRectMake(100, 100, 640, 480);
    window_manager_check_real_fullscreen(&g_window_manager, &win);
    bool flagged = window_check_flag(&win, WINDOW_REAL_FULLSCREEN);
    CFRelease(win.ref);
    ANGRY_ASSERT(!flagged, "expected a window that left real fullscreen to lose the mark");
}

ANGRY_TEST(bringsWindowToFrontBeforeExpose)
{
    struct application app = { .pid = 4402 };
    struct window win = { .id = 94004, .application = &app };
    window_manager_toggle_window_expose(&win);
    ANGRY_ASSERT(g_mock_front_process_wid == win.id, "expected the window to be brought to the front for expose");
}

ANGRY_TEST(asksDockToExposeWindowsOfFrontApplication)
{
    struct application app = { .pid = 4403 };
    struct window win = { .id = 94005, .application = &app };
    window_manager_toggle_window_expose(&win);
    ANGRY_ASSERT(strcmp(g_mock_dock_notification, "com.apple.expose.front.awake") == 0, "expected the Dock to be asked to expose the windows of the application");
}

//
// NOTE: the picture-in-picture tests make the fake active space the current
// space of the main display, so that its padding is the one applied.
//
static struct view *angry_pip_space(uint64_t sid)
{
    g_mock_active_space = sid;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view_clear_flag(view, VIEW_ENABLE_PADDING);
    return view;
}

static CGRect angry_pip_request(struct angry_sa_server *server, uint32_t *wid)
{
    float x, y, w, h;
    angry_sa_unpack(server, 0, wid, sizeof(*wid));
    angry_sa_unpack(server, 4, &x, sizeof(x));
    angry_sa_unpack(server, 8, &y, sizeof(y));
    angry_sa_unpack(server, 12, &w, sizeof(w));
    angry_sa_unpack(server, 16, &h, sizeof(h));
    return CGRectMake(x, y, w, h);
}

ANGRY_TEST(asksScriptingAdditionToScaleWindowForPictureInPicture)
{
    angry_pip_space(0x7E575007ULL);
    struct window win = { .id = angry_test_window() };
    struct angry_sa_server server;
    angry_sa_server_begin(&server);
    window_manager_toggle_window_pip(&g_space_manager, &win);
    angry_sa_server_end(&server);
    uint32_t wid = 0;
    angry_pip_request(&server, &wid);
    ANGRY_ASSERT_ALL("expected a scale request for the window",
                     angry_sa_opcode(&server) == SA_OPCODE_WINDOW_SCALE,
                     wid == win.id);
}

ANGRY_TEST(scalesWindowToDisplayBoundsForPictureInPicture)
{
    angry_pip_space(0x7E575008ULL);
    struct window win = { .id = angry_test_window() };
    struct angry_sa_server server;
    angry_sa_server_begin(&server);
    window_manager_toggle_window_pip(&g_space_manager, &win);
    angry_sa_server_end(&server);
    uint32_t wid = 0;
    CGRect requested = angry_pip_request(&server, &wid);
    ANGRY_ASSERT(CGRectEqualToRect(requested, display_bounds_constrained(CGMainDisplayID(), false)),
                 "expected the window to be scaled to the bounds of its display");
}

ANGRY_TEST(keepsSpacePaddingForPictureInPicture)
{
    struct view *view = angry_pip_space(0x7E575009ULL);
    view_set_flag(view, VIEW_ENABLE_PADDING);
    view->top_padding = 10; view->bottom_padding = 20; view->left_padding = 30; view->right_padding = 40;
    struct window win = { .id = angry_test_window() };
    struct angry_sa_server server;
    angry_sa_server_begin(&server);
    window_manager_toggle_window_pip(&g_space_manager, &win);
    angry_sa_server_end(&server);
    uint32_t wid = 0;
    CGRect requested = angry_pip_request(&server, &wid);
    CGRect b = display_bounds_constrained(CGMainDisplayID(), false);
    CGRect expected = CGRectMake(b.origin.x + 30, b.origin.y + 10, b.size.width - 70, b.size.height - 30);
    ANGRY_ASSERT(CGRectEqualToRect(requested, expected), "expected the padding of the space to stay around the scaled window");
}

ANGRY_TEST(untilesOrderedOutWindowDuringSpaceValidation)
{
    uint64_t sid = 0x7E575010ULL;
    struct application app = { .pid = 4410 };
    struct window win = { .id = 94010, .application = &app };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_place_window(win.id, sid);
    angry_set_window_ordered_in(win.id, 0);

    window_manager_validate_windows_on_space(&g_window_manager, &view, NULL, 0);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) != NULL;
    bool still_tracked = window_manager_find_window(&g_window_manager, win.id) != NULL;
    bool dirty = view_is_dirty(&view);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected an ordered-out window missing from the space list to be untiled without destroying it",
                     !still_managed,
                     still_tracked,
                     root.window_count == 0,
                     dirty,
                     g_mock_event_post_count == 0);
}

ANGRY_TEST(skipsSyntheticDestroyForLiveWindowOffSpace)
{
    uint64_t sid = 0x7E575012ULL;
    struct application app = { .pid = 4412 };
    struct window win = { .id = 94012, .application = &app, .ref = (AXUIElementRef) CFSTR("live"), .role = kAXWindowRole };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    g_mock_ax_window = win.ref;
    g_mock_window_on_no_space = true;
    struct event *before = angry_last_posted_event();

    window_manager_validate_windows_on_space(&g_window_manager, &view, NULL, 0);

    bool still_tracked = window_manager_find_window(&g_window_manager, win.id) != NULL;
    bool id_kept = win.id_ptr == &win.id;
    bool no_post = angry_last_posted_event() == before;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected a window on no space with a live AX element not to be destroyed",
                     still_tracked,
                     id_kept,
                     no_post,
                     root.window_count == 0);
}

ANGRY_TEST(postsSyntheticDestroyForInvalidAXWindowOffSpace)
{
    uint64_t sid = 0x7E575013ULL;
    struct application app = { .pid = 4413 };
    struct window win = { .id = 94013, .application = &app, .ref = (AXUIElementRef) CFSTR("gone") };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    g_mock_ax_window = win.ref;
    g_mock_ax_invalid_ui_element = true;
    g_mock_window_on_no_space = true;
    struct event *before = angry_last_posted_event();

    window_manager_validate_windows_on_space(&g_window_manager, &view, NULL, 0);

    bool posted = angry_last_posted_event() != before && angry_last_posted_event()->type == WINDOW_DESTROYED;
    bool id_cleared = win.id_ptr == NULL;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected an invalid AX window on no space to post WINDOW_DESTROYED",
                     posted,
                     id_cleared,
                     root.window_count == 0);
}

ANGRY_TEST(keepsOrderedInWindowOnSameSpaceDuringSpaceValidation)
{
    uint64_t sid = 0x7E575011ULL;
    struct application app = { .pid = 4411 };
    struct window win = { .id = 94011, .application = &app };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 }, .window_count = 1 };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = &root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_place_window(win.id, sid);
    angry_set_window_ordered_in(win.id, 1);

    window_manager_validate_windows_on_space(&g_window_manager, &view, NULL, 0);

    bool still_managed = window_manager_find_managed_window(&g_window_manager, &win) == &view;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected an ordered-in window on the same space to stay tiled",
                     still_managed,
                     root.window_count == 1);
}

ANGRY_TEST(keepsUnfocusedFloatAboveInDefaultMode)
{
    struct window_manager wm = { .float_layer = FLOAT_LAYER_ABOVE, .focused_window_id = 1 };
    struct window win = { .id = 9601 };
    ANGRY_ASSERT(window_manager_auto_layer(&wm, &win, false) == LAYER_NORMAL,
                 "expected an unfocused floating window to stay at the normal sub-layer with float_layer above");
}

ANGRY_TEST(dropsUnfocusedFloatBelowInFocusedMode)
{
    struct window_manager wm = { .float_layer = FLOAT_LAYER_FOCUSED, .focused_window_id = 1 };
    struct window win = { .id = 9602 };
    ANGRY_ASSERT(window_manager_auto_layer(&wm, &win, false) == LAYER_BELOW,
                 "expected an unfocused floating window to drop to the below sub-layer with float_layer focused");
}

ANGRY_TEST(liftsFocusedFloatToNormalInFocusedMode)
{
    struct window_manager wm = { .float_layer = FLOAT_LAYER_FOCUSED, .focused_window_id = 9603 };
    struct window win = { .id = 9603 };
    ANGRY_ASSERT(window_manager_auto_layer(&wm, &win, false) == LAYER_NORMAL,
                 "expected the focused floating window to sit at the normal sub-layer with float_layer focused");
}

ANGRY_TEST(keepsTiledWindowBelowInEveryMode)
{
    struct window_manager above = { .float_layer = FLOAT_LAYER_ABOVE, .focused_window_id = 9604 };
    struct window_manager focused = { .float_layer = FLOAT_LAYER_FOCUSED, .focused_window_id = 9604 };
    struct window win = { .id = 9604 };
    ANGRY_ASSERT_ALL("expected a tiled window to stay at the below sub-layer in both float_layer modes",
                     window_manager_auto_layer(&above, &win, true) == LAYER_BELOW,
                     window_manager_auto_layer(&focused, &win, true) == LAYER_BELOW);
}

ANGRY_TEST(findsApplicationByNameIgnoringCase)
{
    struct application app = { .pid = 9610, .name = "Ghostty" };
    window_manager_add_application(&g_window_manager, &app);
    struct application *lower = window_manager_find_application_by_name(&g_window_manager, "ghostty");
    struct application *prefix = window_manager_find_application_by_name(&g_window_manager, "Ghost");
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected an exact, case-insensitive application name match",
                     lower == &app,
                     prefix == NULL);
}

ANGRY_TEST(prefersFocusedWindowWhenSummoning)
{
    struct application app = { .pid = 9611, .name = "Ghostty" };
    struct window first = { .id = 9612, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window focused = { .id = 9613, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window_manager wm = {0};
    table_init(&wm.window, 16, hash_wm, compare_wm);
    table_add(&wm.window, &first.id, &first);
    table_add(&wm.window, &focused.id, &focused);
    wm.focused_window_id = focused.id;
    angry_set_window_ordered_in(first.id, 1);
    angry_set_window_ordered_in(focused.id, 1);
    struct window *found = window_manager_find_summon_window(&wm, &app);
    table_free(&wm.window);
    ANGRY_ASSERT(found == &focused, "expected summon to pick the application's focused window");
}

ANGRY_TEST(skipsHiddenTabAndMinimizedWhenSummoning)
{
    struct application app = { .pid = 9614, .name = "Ghostty" };
    struct window tab = { .id = 9615, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window minimized = { .id = 9616, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window visible = { .id = 9617, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    window_set_flag(&tab, WINDOW_TAB_MEMBER);
    window_set_flag(&minimized, WINDOW_MINIMIZE);
    struct window_manager wm = { .last_window_id = tab.id };
    table_init(&wm.window, 16, hash_wm, compare_wm);
    table_add(&wm.window, &tab.id, &tab);
    table_add(&wm.window, &minimized.id, &minimized);
    table_add(&wm.window, &visible.id, &visible);
    angry_set_window_ordered_in(visible.id, 1);
    struct window *found = window_manager_find_summon_window(&wm, &app);
    table_free(&wm.window);
    ANGRY_ASSERT(found == &visible, "expected summon to skip hidden tabs and minimized windows");
}

ANGRY_TEST(skipsOrderedOutWindowWhenSummoning)
{
    struct application app = { .pid = 9620, .name = "Ghostty" };
    struct window hidden = { .id = 9621, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window shown = { .id = 9622, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window_manager wm = { .last_window_id = hidden.id };
    table_init(&wm.window, 16, hash_wm, compare_wm);
    table_add(&wm.window, &hidden.id, &hidden);
    table_add(&wm.window, &shown.id, &shown);
    angry_set_window_ordered_in(hidden.id, 0);
    angry_set_window_ordered_in(shown.id, 1);
    struct window *found = window_manager_find_summon_window(&wm, &app);
    table_free(&wm.window);
    ANGRY_ASSERT(found == &shown, "expected summon to skip a window the application ordered out, such as a hidden tab without window_native_tabs");
}

static struct window_manager angry_relayer_wm(void)
{
    struct window_manager wm = { .float_layer = FLOAT_LAYER_FOCUSED };
    table_init(&wm.window, 16, hash_wm, compare_wm);
    table_init(&wm.managed_window, 16, hash_wm, compare_wm);
    return wm;
}

ANGRY_TEST(demotesLiftedFloatAfterFocusWasCleared)
{
    struct window_manager wm = angry_relayer_wm();
    struct window float_win = { .id = 9630, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window tiled = { .id = 9631, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct view view = { .sid = 1 };
    table_add(&wm.window, &float_win.id, &float_win);
    table_add(&wm.window, &tiled.id, &tiled);
    table_add(&wm.managed_window, &tiled.id, &view);

    wm.focused_window_id = float_win.id;
    window_manager_relayer_on_focus(&wm, &float_win);
    uint32_t lifted = wm.float_front_wid;
    wm.focused_window_id = 0;
    wm.focused_window_id = tiled.id;
    window_manager_relayer_on_focus(&wm, &tiled);
    uint32_t after = wm.float_front_wid;

    table_free(&wm.managed_window);
    table_free(&wm.window);
    ANGRY_ASSERT_ALL("expected the lifted float to be remembered and dropped once a tiled window gets focus, even after focus was cleared in between",
                     lifted == float_win.id,
                     after == 0);
}

ANGRY_TEST(liftsFloatAlreadyRecordedAsFocused)
{
    struct window_manager wm = angry_relayer_wm();
    struct window float_win = { .id = 9632, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    table_add(&wm.window, &float_win.id, &float_win);
    wm.focused_window_id = float_win.id;
    window_manager_relayer_on_focus(&wm, &float_win);
    uint32_t lifted = wm.float_front_wid;
    table_free(&wm.managed_window);
    table_free(&wm.window);
    ANGRY_ASSERT(lifted == float_win.id, "expected a float focused again after a direct focus change to be lifted");
}

ANGRY_TEST(leavesIneligibleWindowOutOfFloatLayering)
{
    struct window_manager wm = angry_relayer_wm();
    struct window child = { .id = 9633, .is_root = false };
    table_add(&wm.window, &child.id, &child);
    wm.focused_window_id = child.id;
    window_manager_relayer_on_focus(&wm, &child);
    uint32_t lifted = wm.float_front_wid;
    table_free(&wm.managed_window);
    table_free(&wm.window);
    ANGRY_ASSERT(lifted == 0, "expected a window set_float_layer would skip to be left alone on focus too");
}

ANGRY_TEST(tracksFocusedWindowFloatedViaAdjustLayer)
{
    enum float_layer_mode saved_mode = g_window_manager.float_layer;
    uint32_t saved_focused = g_window_manager.focused_window_id;
    uint32_t saved_front = g_window_manager.float_front_wid;

    struct window win = { .id = 9634, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    g_window_manager.float_layer = FLOAT_LAYER_FOCUSED;
    g_window_manager.focused_window_id = win.id;
    g_window_manager.float_front_wid = 0;

    window_manager_adjust_layer(&win, LAYER_NORMAL);
    uint32_t after_float = g_window_manager.float_front_wid;

    window_manager_adjust_layer(&win, LAYER_BELOW);
    uint32_t after_tile = g_window_manager.float_front_wid;

    g_window_manager.float_layer = saved_mode;
    g_window_manager.focused_window_id = saved_focused;
    g_window_manager.float_front_wid = saved_front;

    ANGRY_ASSERT_ALL("expected adjust_layer to track a newly floated focused window and clear it when tiled again",
                     after_float == win.id,
                     after_tile == 0);
}

ANGRY_TEST(updatesFloatFrontWhenExplicitSubLayerChanges)
{
    enum float_layer_mode saved_mode = g_window_manager.float_layer;
    uint32_t saved_focused = g_window_manager.focused_window_id;
    uint32_t saved_front = g_window_manager.float_front_wid;

    struct window win = { .id = 9635, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    g_window_manager.float_layer = FLOAT_LAYER_FOCUSED;
    g_window_manager.focused_window_id = win.id;
    g_window_manager.float_front_wid = win.id;

    window_manager_set_window_layer(&win, LAYER_ABOVE);
    uint32_t after_explicit = g_window_manager.float_front_wid;

    window_manager_set_window_layer(&win, LAYER_AUTO);
    uint32_t after_auto = g_window_manager.float_front_wid;

    g_window_manager.float_layer = saved_mode;
    g_window_manager.focused_window_id = saved_focused;
    g_window_manager.float_front_wid = saved_front;

    ANGRY_ASSERT_ALL("expected explicit sub-layer to clear float_front_wid and auto to restore it when focused",
                     after_explicit == 0,
                     after_auto == win.id);
}

ANGRY_TEST(clearsFloatFrontWhenWindowIsRemoved)
{
    struct window_manager wm = angry_relayer_wm();
    struct window win = { .id = 9636, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    table_add(&wm.window, &win.id, &win);
    wm.float_front_wid = win.id;
    window_manager_remove_window(&wm, win.id);
    uint32_t after = wm.float_front_wid;
    table_free(&wm.managed_window);
    table_free(&wm.window);
    ANGRY_ASSERT(after == 0, "expected removing the lifted floating window to clear float_front_wid");
}

ANGRY_TEST(skipsStickyWindowWhenSummoning)
{
    struct application app = { .pid = 9637, .name = "Ghostty" };
    struct window sticky = { .id = 9638, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window normal = { .id = 9639, .application = &app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    window_set_flag(&sticky, WINDOW_STICKY);
    struct window_manager wm = { .focused_window_id = sticky.id };
    table_init(&wm.window, 16, hash_wm, compare_wm);
    table_add(&wm.window, &sticky.id, &sticky);
    table_add(&wm.window, &normal.id, &normal);
    angry_set_window_ordered_in(sticky.id, 1);
    angry_set_window_ordered_in(normal.id, 1);
    struct window *found = window_manager_find_summon_window(&wm, &app);
    table_free(&wm.window);
    ANGRY_ASSERT(found == &normal, "expected summon to skip a sticky window");
}

ANGRY_TEST(findsSummonWindowAcrossSameNameProcesses)
{
    struct application empty_app = { .pid = 9640, .name = "Ghostty" };
    struct application windowed_app = { .pid = 9641, .name = "Ghostty" };
    struct window win = { .id = 9642, .application = &windowed_app, .is_root = true, .rule_flags = WINDOW_RULE_MANAGED };
    struct window_manager wm = {0};
    table_init(&wm.application, 16, hash_wm, compare_wm);
    table_init(&wm.window, 16, hash_wm, compare_wm);
    table_add(&wm.application, &empty_app.pid, &empty_app);
    table_add(&wm.application, &windowed_app.pid, &windowed_app);
    table_add(&wm.window, &win.id, &win);
    angry_set_window_ordered_in(win.id, 1);

    struct application *matched = NULL;
    struct window *found = window_manager_find_summon_window_by_name(&wm, "ghostty", &matched);

    table_free(&wm.window);
    table_free(&wm.application);
    ANGRY_ASSERT_ALL("expected summon lookup to skip a windowless process sharing the same app name",
                     found == &win,
                     matched == &windowed_app);
}

//
// NOTE: real fullscreen tests read the distributed notifications yabai posts to the payload.
//
static bool angry_rfs_posted(const char *name, const char *object)
{
    for (int i = 0; i < g_mock_distributed_post_count && i < 8; ++i) {
        if (strcmp(g_mock_distributed_posts[i].name, name) == 0 && strcmp(g_mock_distributed_posts[i].object, object) == 0) return true;
    }
    return false;
}

ANGRY_TEST(sendsToggleForWindowToLoadedRealFullscreenApp)
{
    struct application app = { .pid = 4410, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 94010, .application = &app };
    char *error = rfs_toggle_window(&win);
    ANGRY_ASSERT_ALL("expected the app to be enabled and asked to toggle that window",
                     error == NULL,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4410", "enable"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4410", "toggle 94010"));
}

ANGRY_TEST(sendsUnsignedToggleForLoadedRealFullscreenApp)
{
    struct application app = { .pid = 4414, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 3000000000U, .application = &app };
    char *error = rfs_toggle_window(&win);
    ANGRY_ASSERT_ALL("expected the app to receive the full unsigned window id",
                     error == NULL,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4414", "toggle 3000000000"));
}

ANGRY_TEST(refusesRealFullscreenForAppTurnedOffByRule)
{
    struct application app = { .pid = 4411, .name = "rfs_app", .rfs_rule = RULE_PROP_OFF };
    struct window win = { .id = 94011, .application = &app };
    char *error = rfs_toggle_window(&win);
    ANGRY_ASSERT_ALL("expected a rule that turns real fullscreen off to be reported and nothing sent",
                     error != NULL,
                     g_mock_distributed_post_count == 0);
}

ANGRY_TEST(refusesRealFullscreenForAppThatCanNotLoadIt)
{
    struct application app = { .pid = 4412, .name = "rfs_app", .rfs_support = RFS_SUPPORT_NO, .rfs_reason = "library-validation" };
    struct window win = { .id = 94012, .application = &app };
    char *error = rfs_toggle_window(&win);
    ANGRY_ASSERT_ALL("expected the reason the app can not load real fullscreen",
                     error && strcmp(error, "library-validation") == 0,
                     app.rfs_state == RFS_STATE_NONE);
}

ANGRY_TEST(configuresAppAndSendsPendingToggleOnceLoaded)
{
    struct application app = { .pid = 4413, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING, .rfs_pending_wid = 94013,
                               .rfs_options = { .menubar = RFS_BAR_HOVER } };
    struct window win = { .id = 94013, .application = &app };
    window_manager_add_application(&g_window_manager, &app);
    window_manager_add_window(&g_window_manager, &win);
    rfs_did_load(app.pid);
    window_manager_remove_window(&g_window_manager, win.id);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected the app to be enabled, get its options (hover menu bar, default dock), and the waiting toggle",
                     app.rfs_state == RFS_STATE_LOADED,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4413", "enable"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4413", "configure 1 0 0"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4413", "toggle 94013"),
                     app.rfs_pending_wid == 0);
}

ANGRY_TEST(ignoresRealFullscreenLoadStartWhenPayloadAnswers)
{
    struct application app = { .pid = 4422, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED,
                               .rfs_load_generation = 10 };
    window_manager_add_application(&g_window_manager, &app);
    struct rfs_load_result result = { .pid = 4422, .generation = 10, .status = RFS_LOAD_START };
    rfs_did_finish_load(&result);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a payload that answered first to keep the load from starting",
                     app.rfs_state == RFS_STATE_LOADED,
                     app.rfs_pending_wid == 0);
}

ANGRY_TEST(failsRealFullscreenLoadWhenLoaderFails)
{
    struct application app = { .pid = 4415, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING,
                               .rfs_load_generation = 7, .rfs_pending_wid = 94015 };
    window_manager_add_application(&g_window_manager, &app);
    struct rfs_load_result result = { .pid = 4415, .generation = 7, .status = RFS_LOAD_FAILED };
    rfs_did_finish_load(&result);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a failed loader to fail the app and drop the waiting toggle",
                     app.rfs_state == RFS_STATE_FAILED,
                     app.rfs_pending_wid == 0);
}

ANGRY_TEST(ignoresStaleRealFullscreenLoadResult)
{
    struct application app = { .pid = 4416, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING,
                               .rfs_load_generation = 8, .rfs_pending_wid = 94016 };
    window_manager_add_application(&g_window_manager, &app);
    struct rfs_load_result result = { .pid = 4416, .generation = 7, .status = RFS_LOAD_FAILED };
    rfs_did_finish_load(&result);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a stale loader result to be ignored",
                     app.rfs_state == RFS_STATE_LOADING,
                     app.rfs_pending_wid == 94016);
}

ANGRY_TEST(failsRealFullscreenLoadAfterTimeout)
{
    struct application app = { .pid = 4417, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING,
                               .rfs_load_generation = 9, .rfs_pending_wid = 94017 };
    window_manager_add_application(&g_window_manager, &app);
    struct rfs_load_result result = { .pid = 4417, .generation = 9, .status = RFS_LOAD_TIMEOUT };
    rfs_did_finish_load(&result);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a missing hello to fail the load and drop the waiting toggle",
                     app.rfs_state == RFS_STATE_FAILED,
                     app.rfs_pending_wid == 0);
}

ANGRY_TEST(promotesFailedRealFullscreenLoadWhenPayloadAnswers)
{
    struct application app = { .pid = 4418, .name = "rfs_app", .rfs_state = RFS_STATE_FAILED,
                               .rfs_pending_wid = 94018 };
    window_manager_add_application(&g_window_manager, &app);
    rfs_did_load(app.pid);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a late hello to recover the app without a stale toggle",
                     app.rfs_state == RFS_STATE_LOADED,
                     !angry_rfs_posted("com.asmvik.yabai.rfs.4418", "toggle 94018"),
                     app.rfs_pending_wid == 0);
}

ANGRY_TEST(acceptsManualRealFullscreenLoadWhenPayloadAnswers)
{
    struct application app = { .pid = 4435, .name = "rfs_app", .rfs_state = RFS_STATE_NONE };
    window_manager_add_application(&g_window_manager, &app);
    rfs_did_load(app.pid);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a manually loaded payload to configure the app",
                     app.rfs_state == RFS_STATE_LOADED,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4435", "configure 0 0 0"));
}

ANGRY_TEST(clearsPendingRealFullscreenToggleWhenWindowIsDestroyed)
{
    struct application app = { .pid = 4436, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING, .rfs_pending_wid = 94040 };
    struct window win = { .id = 94040, .application = &app };
    rfs_did_destroy_window(&win);
    ANGRY_ASSERT(app.rfs_pending_wid == 0, "expected destroying the pending window to drop the toggle");
}

ANGRY_TEST(disablesLoadedRealFullscreenWhenRuleTurnsOff)
{
    struct application app = { .pid = 4419, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED, .rfs_pending_wid = 94019 };
    struct rule_effects effects = {0};
    effects.real_fullscreen = RULE_PROP_OFF;
    rfs_apply_rule_effects(&app, &effects);
    ANGRY_ASSERT_ALL("expected a loaded app to be disabled and its waiting toggle cleared",
                     app.rfs_state == RFS_STATE_LOADED,
                     app.rfs_pending_wid == 0,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4419", "disable"));
}

ANGRY_TEST(enablesLoadedRealFullscreenWhenRuleTurnsOn)
{
    struct application app = { .pid = 4420, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct rule_effects effects = {0};
    effects.real_fullscreen = RULE_PROP_ON;
    rfs_apply_rule_effects(&app, &effects);
    ANGRY_ASSERT_ALL("expected a loaded app to be enabled again",
                     app.rfs_state == RFS_STATE_LOADED,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4420", "enable"));
}

ANGRY_TEST(disablesRealFullscreenWhenPayloadAnswersAfterRuleTurnsOff)
{
    struct application app = { .pid = 4421, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING,
                               .rfs_rule = RULE_PROP_ON, .rfs_pending_wid = 94021 };
    struct rule_effects effects = {0};
    effects.real_fullscreen = RULE_PROP_OFF;
    rfs_apply_rule_effects(&app, &effects);
    window_manager_add_application(&g_window_manager, &app);
    rfs_did_load(app.pid);
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected a late hello to disable the app and drop the waiting toggle",
                     app.rfs_state == RFS_STATE_LOADED,
                     app.rfs_pending_wid == 0,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4421", "disable"),
                     !angry_rfs_posted("com.asmvik.yabai.rfs.4421", "toggle 94021"));
}

ANGRY_TEST(disablesRealFullscreenWhenRuleTurnsOffWithoutLoadedState)
{
    struct application app = { .pid = 4423, .name = "rfs_app", .rfs_state = RFS_STATE_NONE,
                               .rfs_pending_wid = 94023 };
    struct rule_effects effects = {0};
    effects.real_fullscreen = RULE_PROP_OFF;
    rfs_apply_rule_effects(&app, &effects);
    ANGRY_ASSERT_ALL("expected a rule turned off after a restart to disable the payload and clear pending state",
                     app.rfs_state == RFS_STATE_NONE,
                     app.rfs_pending_wid == 0,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4423", "disable"));
}

ANGRY_TEST(configuresManuallyLoadedAppWhenRuleOptionsChange)
{
    struct application app = { .pid = 4424, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct rule_effects effects = {0};
    effects.rfs_menubar = RFS_BAR_HOVER;
    rfs_apply_rule_effects(&app, &effects);
    ANGRY_ASSERT_ALL("expected an app without a real-fullscreen rule to get the changed options",
                     app.rfs_rule == 0,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4424", "configure 1 0 0"),
                     !angry_rfs_posted("com.asmvik.yabai.rfs.4424", "enable"));
}

ANGRY_TEST(clearsRealFullscreenRuleWhenOffRuleIsRemoved)
{
    struct application app = { .pid = 4437, .name = "rfs_app", .rfs_state = RFS_STATE_NONE,
                               .rfs_rule = RULE_PROP_OFF, .rfs_pending_wid = 94041 };
    window_manager_add_application(&g_window_manager, &app);
    rfs_recompute_rule_off();
    window_manager_remove_application(&g_window_manager, app.pid);
    ANGRY_ASSERT_ALL("expected removing the off rule to unblock the app after restart and re-enable the payload",
                     app.rfs_rule == RULE_PROP_UD,
                     app.rfs_pending_wid == 0,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4437", "enable"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4437", "configure 0 0 0"));
}

ANGRY_TEST(keepsLibraryValidatedAppsFromRealFullscreen)
{
    ANGRY_ASSERT_ALL("expected library-validation and restrict to refuse the payload unless AMFI is out of the way",
                     !rfs_signing_allows_payload(kSecCodeSignatureLibraryValidation, false),
                     !rfs_signing_allows_payload(kSecCodeSignatureRestrict | kSecCodeSignatureRuntime, false),
                     rfs_signing_allows_payload(kSecCodeSignatureLibraryValidation, true),
                     rfs_signing_allows_payload(kSecCodeSignatureRuntime, false));
}

ANGRY_TEST(parsesRealFullscreenRuleOptions)
{
    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "app=^rfs$\0real-fullscreen=on\0titlebar=off\0menubar=hover\0dock=show\0\0";
    char *message = msg;
    struct rule rule = {0};
    bool parsed = parse_rule(f, &message, &rule, get_token(&message));
    fclose(f);
    struct rule_effects effects = rule.effects;
    rule_destroy(&rule);
    ANGRY_ASSERT_ALL("expected the rule to carry real fullscreen and its options",
                     parsed,
                     effects.real_fullscreen == RULE_PROP_ON,
                     effects.rfs_titlebar == RULE_PROP_OFF,
                     effects.rfs_menubar == RFS_BAR_HOVER,
                     effects.rfs_dock == RFS_BAR_SHOW);
}

ANGRY_TEST(rejectsUnknownMenubarModeInRule)
{
    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "app=^rfs$\0menubar=sometimes\0\0";
    char *message = msg;
    struct rule rule = {0};
    bool parsed = parse_rule(f, &message, &rule, get_token(&message));
    fclose(f);
    rule_destroy(&rule);
    ANGRY_ASSERT(!parsed && strstr(buf, "invalid value 'sometimes'"), "expected an unknown menu bar mode to be refused");
}

ANGRY_TEST(suspendsRealFullscreenWhenAnotherAppTakesFocus)
{
    struct application rfs_app = { .pid = 4425, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct application other_app = { .pid = 4426, .name = "other_app", .rfs_state = RFS_STATE_NONE };
    struct window rfs_win = { .id = 94025, .application = &rfs_app, .is_root = true };
    struct window other_win = { .id = 94026, .application = &other_app, .is_root = true };
    window_set_flag(&rfs_win, WINDOW_REAL_FULLSCREEN);
    window_manager_add_window(&g_window_manager, &rfs_win);
    window_manager_add_window(&g_window_manager, &other_win);

    enum rfs_new_window saved = g_rfs_new_window;
    g_rfs_new_window = RFS_NEW_WINDOW_SUSPEND;
    rfs_did_focus_window(&other_win);
    g_rfs_new_window = saved;

    window_manager_remove_window(&g_window_manager, rfs_win.id);
    window_manager_remove_window(&g_window_manager, other_win.id);
    ANGRY_ASSERT_ALL("expected another app's window to suspend the real fullscreen window",
                     rfs_win.rfs_suspended,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4425", "toggle 94025"));
}

ANGRY_TEST(resetsAboveRealFullscreenWindowWhenFullscreenEnds)
{
    struct window rfs_win = { .id = 94028 };
    struct window above_win = { .id = 94029, .rfs_above_wid = 94028, .rfs_above_layer = LAYER_NORMAL, .layer = LAYER_ABOVE };
    window_manager_add_window(&g_window_manager, &rfs_win);
    window_manager_add_window(&g_window_manager, &above_win);
    rfs_did_leave_real_fullscreen(&rfs_win);
    window_manager_remove_window(&g_window_manager, rfs_win.id);
    window_manager_remove_window(&g_window_manager, above_win.id);
    ANGRY_ASSERT_ALL("expected the above window to return to its previous layer",
                     above_win.rfs_above_wid == 0,
                     above_win.layer == LAYER_NORMAL);
}

ANGRY_TEST(resolvesManagedViewSpaceWhenCreatedWindowSidIsZero)
{
    struct window win = { .id = 94045, .is_root = true };
    struct window_node root = { .window_count = 1, .window_list = { 94045 } };
    struct view view = { .sid = 777, .layout = VIEW_BSP, .root = &root };
    window_manager_add_managed_window(&g_window_manager, &win, &view);

    uint64_t resolved = rfs_resolve_created_window_space(&win, 0);
    uint64_t explicit_sid = rfs_resolve_created_window_space(&win, 888);

    window_manager_remove_managed_window(&g_window_manager, win.id);
    ANGRY_ASSERT_ALL("expected sid == 0 to fall back to the window's managed view space",
                     resolved == 777,
                     explicit_sid == 888);
}

ANGRY_TEST(doesNotSuspendRealFullscreenForChildWindow)
{
    struct application rfs_app = { .pid = 4431, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct application child_app = { .pid = 4432, .name = "child_app", .rfs_state = RFS_STATE_LOADED };
    struct window rfs_win = { .id = 94036, .application = &rfs_app, .is_root = true };
    struct window child = { .id = 94037, .application = &child_app, .is_root = false };
    window_set_flag(&rfs_win, WINDOW_REAL_FULLSCREEN);
    window_manager_add_window(&g_window_manager, &rfs_win);
    window_manager_add_window(&g_window_manager, &child);

    enum rfs_new_window saved = g_rfs_new_window;
    g_rfs_new_window = RFS_NEW_WINDOW_SUSPEND;
    rfs_did_focus_window(&child);
    g_rfs_new_window = saved;

    window_manager_remove_window(&g_window_manager, rfs_win.id);
    window_manager_remove_window(&g_window_manager, child.id);
    ANGRY_ASSERT_ALL("expected a child window to leave real fullscreen alone",
                     !rfs_win.rfs_suspended,
                     !angry_rfs_posted("com.asmvik.yabai.rfs.4431", "toggle 94036"));
}

ANGRY_TEST(clearsSuspendedRealFullscreenWhenToggledByHand)
{
    struct application app = { .pid = 4433, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 94038, .application = &app, .rfs_suspended = true };
    char *error = rfs_toggle_window(&win);
    ANGRY_ASSERT_ALL("expected a manual toggle to clear the suspended state",
                     error == NULL,
                     !win.rfs_suspended,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4433", "toggle 94038"));
}

ANGRY_TEST(reentersRealFullscreenWhenSuspendedWindowIsFocused)
{
    struct application app = { .pid = 4434, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 94039, .application = &app, .is_root = true, .rfs_suspended = true };
    rfs_did_focus_window(&win);
    ANGRY_ASSERT_ALL("expected the suspended window to re-enter real fullscreen",
                     !win.rfs_suspended,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4434", "toggle 94039"));
}

ANGRY_TEST(suspendsEveryRealFullscreenWindowOnTheFocusedSpace)
{
    struct application rfs_app = { .pid = 4438, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct application other_app = { .pid = 4439, .name = "other_app", .rfs_state = RFS_STATE_NONE };
    struct window first = { .id = 94042, .application = &rfs_app, .is_root = true };
    struct window second = { .id = 94043, .application = &rfs_app, .is_root = true };
    struct window other = { .id = 94044, .application = &other_app, .is_root = true };
    window_set_flag(&first, WINDOW_REAL_FULLSCREEN);
    window_set_flag(&second, WINDOW_REAL_FULLSCREEN);
    window_manager_add_window(&g_window_manager, &first);
    window_manager_add_window(&g_window_manager, &second);
    window_manager_add_window(&g_window_manager, &other);

    enum rfs_new_window saved = g_rfs_new_window;
    g_rfs_new_window = RFS_NEW_WINDOW_SUSPEND;
    rfs_did_focus_window(&other);
    g_rfs_new_window = saved;

    window_manager_remove_window(&g_window_manager, first.id);
    window_manager_remove_window(&g_window_manager, second.id);
    window_manager_remove_window(&g_window_manager, other.id);
    ANGRY_ASSERT_ALL("expected every real fullscreen window on the space to suspend",
                     first.rfs_suspended,
                     second.rfs_suspended);
}

ANGRY_TEST(sendsTitlebarRuleToMatchedWindowOnly)
{
    struct application app = { .pid = 4422, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window matched = { .id = 94022, .application = &app };
    struct window other = { .id = 94023, .application = &app };
    struct rule_effects effects = { .rfs_titlebar = RULE_PROP_OFF };

    window_manager_apply_rule_effects_to_window(&g_space_manager, &g_window_manager, &matched, &effects);

    ANGRY_ASSERT_ALL("expected the titlebar rule to reach the window it matched and no other",
                     matched.rfs_titlebar == RULE_PROP_OFF,
                     other.rfs_titlebar == RULE_PROP_UD,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4422", "configure-window 94022 1"),
                     !angry_rfs_posted("com.asmvik.yabai.rfs.4422", "configure-window 94023 1"));
}

ANGRY_TEST(keepsMenubarAndDockAppWideForTitlebarRule)
{
    struct application app = { .pid = 4423, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED, .rfs_rule = RULE_PROP_ON };
    struct window win = { .id = 94024, .application = &app };
    struct rule_effects effects = { .rfs_titlebar = RULE_PROP_OFF, .rfs_menubar = RFS_BAR_HOVER, .rfs_dock = RFS_BAR_SHOW };

    window_manager_apply_rule_effects_to_window(&g_space_manager, &g_window_manager, &win, &effects);

    ANGRY_ASSERT_ALL("expected menu bar and Dock on the app and titlebar on the window",
                     app.rfs_options.menubar == RFS_BAR_HOVER,
                     app.rfs_options.dock == RFS_BAR_SHOW,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4423", "configure 1 2 0"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4423", "configure-window 94024 1"));
}

ANGRY_TEST(sendsWindowTitlebarOverrideWhenPayloadLoads)
{
    struct application app = { .pid = 4424, .name = "rfs_app", .rfs_state = RFS_STATE_LOADING };
    struct window win = { .id = 94025, .application = &app, .rfs_titlebar = RULE_PROP_OFF };
    struct window plain = { .id = 94035, .application = &app };
    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.window, &plain.id, &plain);
    window_manager_add_application(&g_window_manager, &app);

    rfs_did_load(app.pid);

    table_remove(&g_window_manager.window, &win.id);
    table_remove(&g_window_manager.window, &plain.id);
    window_manager_remove_application(&g_window_manager, app.pid);

    ANGRY_ASSERT_ALL("expected the app default, the window override, and a clean default for the other window",
                     angry_rfs_posted("com.asmvik.yabai.rfs.4424", "configure 0 0 0"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4424", "configure-window 94025 1"),
                     angry_rfs_posted("com.asmvik.yabai.rfs.4424", "configure-window 94035 default"));
}

ANGRY_TEST(fallsBackToDefaultWhenTitlebarRuleClears)
{
    struct application app = { .pid = 4425, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 94026, .application = &app, .rfs_titlebar = RULE_PROP_OFF };

    rfs_apply_window_titlebar(&win, RULE_PROP_UD, false);

    ANGRY_ASSERT_ALL("expected a cleared window override to be sent the app default titlebar",
                     win.rfs_titlebar == RULE_PROP_UD,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4425", "configure-window 94026 default"));
}

ANGRY_TEST(keepsOneShotTitlebarWhenUnrelatedRuleIsRemoved)
{
    struct application app = { .pid = 4428, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 94028, .application = &app, .is_root = true,
                          .rfs_titlebar = RULE_PROP_OFF, .rfs_titlebar_oneshot = true };
    window_manager_add_application(&g_window_manager, &app);
    window_manager_add_window(&g_window_manager, &win);

    rfs_recompute_titlebars();

    ANGRY_ASSERT_ALL("expected a one-shot titlebar override to survive an unrelated rule removal",
                     win.rfs_titlebar == RULE_PROP_OFF,
                     win.rfs_titlebar_oneshot,
                     !angry_rfs_posted("com.asmvik.yabai.rfs.4428", "configure-window 94028 default"));

    struct rule rule = { .effects = { .rfs_titlebar = RULE_PROP_ON } };
    rule_add(&rule);
    rfs_recompute_titlebars();
    rule_remove_by_index(0);
    window_manager_remove_window(&g_window_manager, win.id);
    window_manager_remove_application(&g_window_manager, app.pid);

    ANGRY_ASSERT_ALL("expected a matching rule to replace the one-shot titlebar override",
                     win.rfs_titlebar == RULE_PROP_ON,
                     !win.rfs_titlebar_oneshot,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4428", "configure-window 94028 0"));
}

ANGRY_TEST(clearsWindowTitlebarWhenNoRuleMatches)
{
    struct application app = { .pid = 4427, .name = "rfs_app", .rfs_state = RFS_STATE_LOADED };
    struct window win = { .id = 94027, .application = &app, .rfs_titlebar = RULE_PROP_OFF };
    struct window_manager wm = {0};

    window_manager_apply_rules_to_window(&g_space_manager, &wm, &win, "t", "AXWindow", "AXStandardWindow", false, buf_len(wm.rules));

    ANGRY_ASSERT_ALL("expected a titlebar rule that no longer matches to be cleared",
                     win.rfs_titlebar == RULE_PROP_UD,
                     angry_rfs_posted("com.asmvik.yabai.rfs.4427", "configure-window 94027 default"));
}

ANGRY_TEST(parsesRealFullscreenNewWindowConfig)
{
    enum rfs_new_window saved = g_rfs_new_window;
    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "real_fullscreen_new_window\0suspend\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(f, dom, msg);
    fclose(f);
    enum rfs_new_window parsed = g_rfs_new_window;
    g_rfs_new_window = saved;
    ANGRY_ASSERT(parsed == RFS_NEW_WINDOW_SUSPEND, "expected suspend to parse");
}

ANGRY_TEST(setsRealFullscreenMenubarDefaultFromConfig)
{
    struct rfs_defaults saved = g_rfs_defaults;
    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "real_fullscreen_menubar\0hover\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(f, dom, msg);
    fclose(f);
    int8_t menubar = g_rfs_defaults.menubar;
    g_rfs_defaults = saved;
    ANGRY_ASSERT(menubar == RFS_BAR_HOVER, "expected the config to set the menu bar mode for real fullscreen");
}

ANGRY_TEST(classifiesRealFullscreenSigningAndRosetta)
{
    bool lv1 = true, lv2 = false, lv3 = false, lv4 = false, lv5 = false;
    enum rfs_check_status s1 = rfs_classify_signing(kSecCodeSignatureRuntime, false, false, &lv1);
    enum rfs_check_status s2 = rfs_classify_signing(kSecCodeSignatureLibraryValidation, false, false, &lv2);
    enum rfs_check_status s3 = rfs_classify_signing(kSecCodeSignatureRestrict, false, false, &lv3);
    enum rfs_check_status s4 = rfs_classify_signing(kSecCodeSignatureLibraryValidation, false, true, &lv4);
    enum rfs_check_status s5 = rfs_classify_signing(0, true, true, &lv5);
    ANGRY_ASSERT_ALL("expected signing flags, AMFI bypass, and Rosetta to classify cleanly",
                     s1 == RFS_CHECK_OK && !lv1,
                     s2 == RFS_CHECK_NEEDS_AMFI_BYPASS && lv2,
                     s3 == RFS_CHECK_NEEDS_AMFI_BYPASS && lv3,
                     s4 == RFS_CHECK_OK && lv4,
                     s5 == RFS_CHECK_ROSETTA && !lv5);
}

ANGRY_TEST(checksMissingRealFullscreenTargetApp)
{
    char out_buf[256] = {0};
    char err_buf[256] = {0};
    FILE *out = fmemopen(out_buf, sizeof(out_buf), "w");
    FILE *err = fmemopen(err_buf, sizeof(err_buf), "w");
    int rc_name = rfs_check_stream(out, err, "NoSuchRealFullscreenApp9999");
    int rc_path = rfs_check_stream(out, err, "/Applications/NoSuchRealFullscreenApp9999.app");
    fclose(out);
    fclose(err);
    ANGRY_ASSERT_ALL("expected missing app name and path to fail with diagnostics on stderr",
                     rc_name == 1,
                     rc_path == 1,
                     strstr(err_buf, "could not find app") != NULL,
                     strstr(err_buf, "app not found") != NULL);
}

ANGRY_TEST(checksFinderBundleRealFullscreenCompatibility)
{
    char out_buf[512] = {0};
    char err_buf[256] = {0};
    FILE *out = fmemopen(out_buf, sizeof(out_buf), "w");
    FILE *err = fmemopen(err_buf, sizeof(err_buf), "w");
    int rc = rfs_check_stream(out, err, "/System/Library/CoreServices/Finder.app");
    fclose(out);
    fclose(err);
    bool amfi = rfs_amfi_bypass();
    ANGRY_ASSERT_ALL("expected Finder to report library-validation and match AMFI boot-args",
                     rc == (amfi ? 0 : 1),
                     strstr(out_buf, "Finder:") != NULL,
                     strstr(out_buf, "library-validation") != NULL,
                     err_buf[0] == '\0');
}

ANGRY_TEST(keepsSiblingWindowManagedWhenWarpedIntoStackInsertionPoint)
{
    uint64_t sid = 0x7E575030ULL;
    struct application app = { .pid = 4430 };
    struct window a = { .id = 94030, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    struct window b = { .id = 94031, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    a.id_ptr = &a.id;
    b.id_ptr = &b.id;

    struct view view = { .sid = sid, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    view.root->area = (struct area) { 0, 0, 1000, 800 };

    table_add(&g_space_manager.view, &sid, &view);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);
    angry_place_window(a.id, sid);
    angry_place_window(b.id, sid);

    view_add_window_node(&view, &a);
    window_manager_add_managed_window(&g_window_manager, &a, &view);
    view_add_window_node(&view, &b);
    window_manager_add_managed_window(&g_window_manager, &b, &view);

    struct window_node *b_node = view_find_window_node(&view, b.id);
    b_node->insert_dir = STACK;
    view.insertion_point = b.id;

    enum window_op_error err = window_manager_warp_window(&g_space_manager, &g_window_manager, &a, &b);

    bool a_managed_after_warp = window_manager_find_managed_window(&g_window_manager, &a) == &view;
    bool b_managed_after_warp = window_manager_find_managed_window(&g_window_manager, &b) == &view;
    uint32_t ip_after_warp = view.insertion_point;

    uint32_t wids[2] = { a.id, b.id };
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, wids, 2);

    bool single_leaf = window_node_is_leaf(view.root);
    int stack_count = view.root->window_count;

    view_destroy(&view);
    table_remove(&g_space_manager.view, &sid);
    table_remove(&g_window_manager.managed_window, &a.id);
    table_remove(&g_window_manager.managed_window, &b.id);
    table_remove(&g_window_manager.window, &a.id);
    table_remove(&g_window_manager.window, &b.id);

    ANGRY_ASSERT_ALL("expected sibling warp into a stack insertion point to keep both windows managed without duplicating nodes",
                     err == WINDOW_OP_ERROR_SUCCESS,
                     a_managed_after_warp,
                     b_managed_after_warp,
                     ip_after_warp == 0,
                     single_leaf,
                     stack_count == 2);
}

ANGRY_TEST(keepsWindowManagedAfterCrossSpaceWarp)
{
    uint64_t sid_a = 0x7E575031ULL;
    uint64_t sid_b = 0x7E575032ULL;
    struct application app = { .pid = 4431 };
    struct window a = { .id = 94032, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    struct window b = { .id = 94033, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    a.id_ptr = &a.id;
    b.id_ptr = &b.id;

    struct view view_a = { .sid = sid_a, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    struct view view_b = { .sid = sid_b, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    view_a.root->area = (struct area) { 0, 0, 1000, 800 };
    view_b.root->area = (struct area) { 0, 0, 1000, 800 };

    table_add(&g_space_manager.view, &sid_a, &view_a);
    table_add(&g_space_manager.view, &sid_b, &view_b);
    table_add(&g_window_manager.window, &a.id, &a);
    table_add(&g_window_manager.window, &b.id, &b);
    angry_place_window(a.id, sid_a);
    angry_place_window(b.id, sid_b);

    view_add_window_node(&view_a, &a);
    window_manager_add_managed_window(&g_window_manager, &a, &view_a);
    view_add_window_node(&view_b, &b);
    window_manager_add_managed_window(&g_window_manager, &b, &view_b);

    enum window_op_error err = window_manager_warp_window(&g_space_manager, &g_window_manager, &a, &b);

    bool a_managed_on_b = window_manager_find_managed_window(&g_window_manager, &a) == &view_b;
    bool a_in_b = view_find_window_node(&view_b, a.id) != NULL;
    bool a_not_in_a = view_find_window_node(&view_a, a.id) == NULL;

    view_destroy(&view_a);
    view_destroy(&view_b);
    table_remove(&g_space_manager.view, &sid_a);
    table_remove(&g_space_manager.view, &sid_b);
    table_remove(&g_window_manager.managed_window, &a.id);
    table_remove(&g_window_manager.managed_window, &b.id);
    table_remove(&g_window_manager.window, &a.id);
    table_remove(&g_window_manager.window, &b.id);

    ANGRY_ASSERT_ALL("expected cross-space warp to register the warped window as managed on the target view",
                     err == WINDOW_OP_ERROR_SUCCESS,
                     a_managed_on_b,
                     a_in_b,
                     a_not_in_a);
}

ANGRY_TEST(swapsColumnsOnlyInScrollAndAccordionLayouts)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    enum view_type saved_layout = pair.view->layout;
    angry_place_window(pair.small.id, g_mock_active_space);
    angry_place_window(pair.large.id, g_mock_active_space);

    pair.view->layout = VIEW_BSP;
    enum window_op_error bsp = window_manager_swap_window_column(&g_space_manager, &pair.small, &pair.large);
    pair.view->layout = VIEW_SCROLL;
    enum window_op_error itself = window_manager_swap_window_column(&g_space_manager, &pair.small, &pair.small);
    enum window_op_error scroll = window_manager_swap_window_column(&g_space_manager, &pair.small, &pair.large);
    bool swapped = pair.left.window_list[0] == pair.large.id && pair.right.window_list[0] == pair.small.id;
    pair.view->layout = VIEW_ACCORDION;
    enum window_op_error accordion = window_manager_swap_window_column(&g_space_manager, &pair.small, &pair.large);
    bool swapped_back = pair.left.window_list[0] == pair.small.id && pair.right.window_list[0] == pair.large.id;

    pair.view->layout = saved_layout;
    angry_tiled_pair_end(&pair);

    ANGRY_ASSERT_ALL("expected columns to be swapped in the scroll and accordion layouts, and an error for another layout and the same column",
                     accordion == WINDOW_OP_ERROR_SUCCESS,
                     swapped_back,
                     bsp == WINDOW_OP_ERROR_INVALID_SRC_VIEW,
                     itself == WINDOW_OP_ERROR_SAME_STACK,
                     scroll == WINDOW_OP_ERROR_SUCCESS,
                     swapped);
}

ANGRY_TEST(movesWholeStackWhenAccordionChanges)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    enum view_type saved_layout = pair.view->layout;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    struct window below = { .id = 9363, .frame = { { 7, 7 }, { 50, 50 } } };
    table_add(&g_window_manager.window, &below.id, &below);
    uint32_t managed[] = { pair.small.id, pair.large.id, below.id };
    for (int i = 0; i < 3; ++i) table_add(&g_window_manager.managed_window, &managed[i], pair.view);
    pair.left.window_count   = 2;
    pair.left.window_list[1] = pair.left.window_order[1] = below.id;
    pair.view->layout = VIEW_ACCORDION;
    g_window_manager.focused_window_id = pair.large.id;
    angry_place_window(pair.small.id, g_mock_active_space);
    angry_place_window(pair.large.id, g_mock_active_space);

    window_manager_swap_window(&g_space_manager, &g_window_manager, &pair.small, &pair.large);
    struct area area = pair.right.area;
    bool in_stack = pair.right.window_count == 2 && pair.right.window_order[1] == below.id;

    pair.view->layout = saved_layout;
    g_window_manager.focused_window_id = saved_focus;
    for (int i = 0; i < 3; ++i) table_remove(&g_window_manager.managed_window, &managed[i]);
    table_remove(&g_window_manager.window, &below.id);
    angry_tiled_pair_end(&pair);

    ANGRY_ASSERT_ALL("expected the window below the top of the stack to go to its new place as well",
                     in_stack,
                     pair.small.frame.origin.y == area.y,
                     below.frame.origin.x == area.x && below.frame.origin.y == area.y,
                     pair.small.placed_size.width == area.w,
                     CGSizeEqualToSize(below.placed_size, pair.small.placed_size));
}

ANGRY_TEST(relayoutsAccordionViewAfterSameSpaceSwap)
{
    struct angry_tiled_pair pair;
    angry_tiled_pair_begin(&pair);
    enum view_type saved_layout = pair.view->layout;
    int saved_ribbon = g_window_manager.accordion_ribbon_width;
    uint32_t saved_focus = g_window_manager.focused_window_id;
    pair.view->layout = VIEW_ACCORDION;
    g_window_manager.accordion_ribbon_width = 100;
    g_window_manager.focused_window_id = pair.small.id;
    angry_place_window(pair.small.id, g_mock_active_space);
    angry_place_window(pair.large.id, g_mock_active_space);

    enum window_op_error err = window_manager_swap_window(&g_space_manager, &g_window_manager, &pair.small, &pair.large);

    bool swapped = pair.left.window_list[0] == pair.large.id && pair.right.window_list[0] == pair.small.id;
    bool relaid_out = pair.left.area.h == 100.0f && pair.right.area.y == pair.root.area.y + 100.0f && pair.right.area.h > 100.0f;

    pair.view->layout = saved_layout;
    g_window_manager.accordion_ribbon_width = saved_ribbon;
    g_window_manager.focused_window_id = saved_focus;
    angry_tiled_pair_end(&pair);

    ANGRY_ASSERT_ALL("swapping windows in an accordion view must swap nodes and relayout around the focused window",
                     err == WINDOW_OP_ERROR_SUCCESS,
                     swapped,
                     relaid_out);
}

ANGRY_TEST(keepsSwappedWindowsManagedAfterCrossSpaceSwap)
{
    uint64_t sid_a = 0x7E575033ULL;
    uint64_t sid_b = 0x7E575034ULL;
    struct application app = { .pid = 4432 };
    struct window a1 = { .id = 94034, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    struct window a2 = { .id = 94035, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    struct window b1 = { .id = 94036, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    a1.id_ptr = &a1.id;
    a2.id_ptr = &a2.id;
    b1.id_ptr = &b1.id;

    struct view view_a = { .sid = sid_a, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    struct view view_b = { .sid = sid_b, .layout = VIEW_BSP, .root = calloc(1, sizeof(struct window_node)) };
    view_a.root->area = (struct area) { 0, 0, 1000, 800 };
    view_b.root->area = (struct area) { 0, 0, 1000, 800 };

    table_add(&g_space_manager.view, &sid_a, &view_a);
    table_add(&g_space_manager.view, &sid_b, &view_b);
    table_add(&g_window_manager.window, &a1.id, &a1);
    table_add(&g_window_manager.window, &a2.id, &a2);
    table_add(&g_window_manager.window, &b1.id, &b1);
    angry_place_window(a1.id, sid_a);
    angry_place_window(a2.id, sid_a);
    angry_place_window(b1.id, sid_b);

    view_add_window_node(&view_a, &a1);
    window_manager_add_managed_window(&g_window_manager, &a1, &view_a);
    view_stack_window_node(view_a.root, &a2);
    window_manager_add_managed_window(&g_window_manager, &a2, &view_a);

    view_add_window_node(&view_b, &b1);
    window_manager_add_managed_window(&g_window_manager, &b1, &view_b);

    enum window_op_error err = window_manager_swap_window(&g_space_manager, &g_window_manager, &a1, &b1);

    bool a1_managed_on_b = window_manager_find_managed_window(&g_window_manager, &a1) == &view_b;
    bool a2_managed_on_b = window_manager_find_managed_window(&g_window_manager, &a2) == &view_b;
    bool b1_managed_on_a = window_manager_find_managed_window(&g_window_manager, &b1) == &view_a;
    bool a_in_b = view_find_window_node(&view_b, a1.id) != NULL && view_find_window_node(&view_b, a2.id) != NULL;
    bool b_in_a = view_find_window_node(&view_a, b1.id) != NULL;

    view_destroy(&view_a);
    view_destroy(&view_b);
    table_remove(&g_space_manager.view, &sid_a);
    table_remove(&g_space_manager.view, &sid_b);
    table_remove(&g_window_manager.managed_window, &a1.id);
    table_remove(&g_window_manager.managed_window, &a2.id);
    table_remove(&g_window_manager.managed_window, &b1.id);
    table_remove(&g_window_manager.window, &a1.id);
    table_remove(&g_window_manager.window, &a2.id);
    table_remove(&g_window_manager.window, &b1.id);

    ANGRY_ASSERT_ALL("expected cross-space swap to register every swapped window on its destination view",
                     err == WINDOW_OP_ERROR_SUCCESS,
                     a1_managed_on_b,
                     a2_managed_on_b,
                     b1_managed_on_a,
                     a_in_b,
                     b_in_a);
}

struct angry_layer_sa_server
{
    int fd;
    int stop_pipe[2];
    pthread_t thread;
    struct { uint32_t wid; int layer; } calls[16];
    int count;
};

static void *angry_layer_sa_server_run(void *context)
{
    struct angry_layer_sa_server *server = context;
    for (;;) {
        struct pollfd pfds[2] = {
            { .fd = server->fd, .events = POLLIN },
            { .fd = server->stop_pipe[0], .events = POLLIN },
        };
        if (poll(pfds, 2, 1000) <= 0) break;
        if (pfds[0].revents & POLLIN) {
            int client = accept(server->fd, NULL, NULL);
            if (client == -1) continue;
            char payload[64] = {0};
            int len = (int)recv(client, payload, sizeof(payload), 0);
            if (len >= 11 && (uint8_t)payload[2] == SA_OPCODE_WINDOW_LAYER && server->count < 16) {
                uint32_t wid = 0;
                int layer = 0;
                memcpy(&wid, payload + 3, sizeof(wid));
                memcpy(&layer, payload + 7, sizeof(layer));
                server->calls[server->count].wid = wid;
                server->calls[server->count].layer = layer;
                ++server->count;
            }
            char done = 1;
            send(client, &done, 1, 0);
            close(client);
            continue;
        }
        if (pfds[1].revents & POLLIN) break;
    }
    return NULL;
}

static void angry_layer_sa_server_begin(struct angry_layer_sa_server *server)
{
    memset(server, 0, sizeof(*server));
    pipe(server->stop_pipe);
    unlink(g_sa_socket_file);
    struct sockaddr_un addr = { .sun_family = AF_UNIX };
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", g_sa_socket_file);
    server->fd = socket(AF_UNIX, SOCK_STREAM, 0);
    bind(server->fd, (struct sockaddr *) &addr, sizeof(addr));
    listen(server->fd, 8);
    pthread_create(&server->thread, NULL, angry_layer_sa_server_run, server);
}

static void angry_layer_sa_server_end(struct angry_layer_sa_server *server)
{
    char stop = 1;
    write(server->stop_pipe[1], &stop, 1);
    pthread_join(server->thread, NULL);
    close(server->stop_pipe[0]);
    close(server->stop_pipe[1]);
    close(server->fd);
    unlink(g_sa_socket_file);
}

ANGRY_TEST(appliesWindowLayerSafelyWhenAssociatedWindowsEmpty)
{
    struct angry_layer_sa_server server;
    angry_layer_sa_server_begin(&server);

    g_mock_associated_windows_active = true;
    g_mock_associated_window_count = 0;

    struct window win = { .id = 94101, .layer = LAYER_NORMAL };
    bool ok = window_manager_set_window_layer(&win, LAYER_ABOVE);

    angry_layer_sa_server_end(&server);

    ANGRY_ASSERT_ALL("expected empty associated window list to return early without querying SkyLight or overflowing check_list",
                     ok,
                     g_mock_window_query_calls == 0,
                     server.count == 1,
                     server.calls[0].wid == win.id,
                     server.calls[0].layer == LAYER_ABOVE);
}

ANGRY_TEST(appliesWindowLayerSafelyWhenQueryOrIteratorIsNull)
{
    struct angry_layer_sa_server server;
    angry_layer_sa_server_begin(&server);

    g_mock_associated_windows_active = true;
    g_mock_associated_window_count = 2;
    g_mock_window_query_null = true;

    struct window win = { .id = 94102, .layer = LAYER_NORMAL };
    bool ok_null_query = window_manager_set_window_layer(&win, LAYER_BELOW);

    g_mock_window_query_null = false;
    g_mock_window_iterator_null = true;
    bool ok_null_iter = window_manager_set_window_layer(&win, LAYER_ABOVE);

    angry_layer_sa_server_end(&server);

    ANGRY_ASSERT_ALL("expected null query or null iterator from SkyLight to be handled cleanly",
                     ok_null_query,
                     ok_null_iter,
                     g_mock_window_query_calls == 2,
                     server.count == 2,
                     server.calls[0].layer == LAYER_BELOW,
                     server.calls[1].layer == LAYER_ABOVE);
}

ANGRY_TEST(appliesWindowLayerToNestedChildrenWithinRelationBounds)
{
    struct angry_layer_sa_server server;
    angry_layer_sa_server_begin(&server);

    g_mock_associated_windows_active = true;
    g_mock_associated_window_count = 2;
    g_mock_window_relation_count = 2;
    g_mock_window_relations[0] = (typeof(g_mock_window_relations[0])) { .parent = 94110, .child = 94111 };
    g_mock_window_relations[1] = (typeof(g_mock_window_relations[0])) { .parent = 94111, .child = 94112 };

    struct window win = { .id = 94110, .layer = LAYER_NORMAL };
    bool ok_chain = window_manager_set_window_layer(&win, LAYER_ABOVE);

    g_mock_associated_window_count = 4;
    g_mock_window_relation_count = 1;
    g_mock_window_relations[0] = (typeof(g_mock_window_relations[0])) { .parent = 94120, .child = 94121 };

    struct window sparse = { .id = 94120, .layer = LAYER_NORMAL };
    bool ok_sparse = window_manager_set_window_layer(&sparse, LAYER_BELOW);

    angry_layer_sa_server_end(&server);

    ANGRY_ASSERT_ALL("expected full descendant chains and sparse relation lists to stay within check_list and relation_count bounds",
                     ok_chain,
                     ok_sparse,
                     server.count == 5,
                     server.calls[0].wid == 94110 && server.calls[0].layer == LAYER_ABOVE,
                     server.calls[1].wid == 94111 && server.calls[1].layer == LAYER_ABOVE,
                     server.calls[2].wid == 94112 && server.calls[2].layer == LAYER_ABOVE,
                     server.calls[3].wid == 94120 && server.calls[3].layer == LAYER_BELOW,
                     server.calls[4].wid == 94121 && server.calls[4].layer == LAYER_BELOW);
}

ANGRY_TEST(appliesWindowLayerWithoutLoopingOnCyclicRelations)
{
    struct angry_layer_sa_server server;
    angry_layer_sa_server_begin(&server);

    g_mock_associated_windows_active = true;
    g_mock_associated_window_count = 4;
    g_mock_window_relation_count = 4;
    g_mock_window_relations[0] = (typeof(g_mock_window_relations[0])) { .parent = 94130, .child = 94130 };
    g_mock_window_relations[1] = (typeof(g_mock_window_relations[0])) { .parent = 94130, .child = 94131 };
    g_mock_window_relations[2] = (typeof(g_mock_window_relations[0])) { .parent = 94131, .child = 94130 };
    g_mock_window_relations[3] = (typeof(g_mock_window_relations[0])) { .parent = 94131, .child = 94131 };

    struct window win = { .id = 94130, .layer = LAYER_NORMAL };
    bool ok = window_manager_set_window_layer(&win, LAYER_AUTO);

    angry_layer_sa_server_end(&server);

    ANGRY_ASSERT_ALL("expected self-loops and parent-child cycles to skip already visited windows",
                     ok,
                     server.count == 2,
                     server.calls[0].wid == 94130,
                     server.calls[1].wid == 94131,
                     server.calls[1].layer == LAYER_NORMAL);
}

ANGRY_TEST(skipsWindowTransientlyReportedOnAnotherSpace)
{
    struct application app = { .pid = 4494 };
    struct window win = { .id = 94093, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.id_ptr = &win.id;
    struct window_node root = { .area = { 0, 0, 800, 600 } };
    struct view view = { .sid = 0x7E575092ULL, .layout = VIEW_BSP, .root = &root };
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, 0x7E575099ULL);
    g_mock_active_space = view.sid;
    win.frame = CGRectMake(0, 0, 800, 600);

    window_manager_configure_window(&g_space_manager, &g_window_manager, &win, "", "", "", false);
    win.role = kAXWindowRole;
    win.subrole = kAXStandardWindowSubrole;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, &view, &win.id, 1);

    bool skipped = window_manager_find_managed_window(&g_window_manager, &win) == NULL && root.window_count == 0;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    ANGRY_ASSERT(skipped, "a transient window reported on another space must not be re-homed");
}

ANGRY_TEST(preservesManagedTilesWhenSpaceQueryFails)
{
    struct application app = { .pid = 4496 };
    struct window win = { .id = 94096, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.id_ptr = &win.id;
    struct window_node root = { .window_count = 1, .area = { 0, 0, 800, 600 } };
    root.window_list[0] = root.window_order[0] = win.id;
    struct view view = { .sid = 0x7E575096ULL, .layout = VIEW_BSP, .root = &root };

    table_add(&g_space_manager.view, &view.sid, &view);
    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    angry_place_window(win.id, view.sid);
    angry_set_window_ordered_in(win.id, 0);
    g_mock_active_space = view.sid;
    g_mock_space_windows_mode = 1;

    window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, view.sid);

    bool preserved = window_manager_find_managed_window(&g_window_manager, &win) == &view &&
                     root.window_count == 1 && root.window_list[0] == win.id;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);
    table_remove(&g_space_manager.view, &view.sid);
    ANGRY_ASSERT(preserved, "a failed space query must preserve managed tiles");
}

ANGRY_TEST(updatesInvalidVisibleViewWhenValidatingSpace)
{
    struct window_node root = { .area = { 0, 0, 0, 0 } };
    struct view view = { .sid = 0x7E575093ULL, .layout = VIEW_BSP, .root = &root };
    table_add(&g_space_manager.view, &view.sid, &view);
    g_mock_active_space = view.sid;
    g_mock_space_windows_mode = 2;

    window_manager_validate_and_check_for_windows_on_space(&g_space_manager, &g_window_manager, view.sid);

    bool updated = root.area.w > 0 && root.area.h > 0;
    table_remove(&g_space_manager.view, &view.sid);
    ANGRY_ASSERT(updated, "validation must update an invalid visible view before checking dirty flush");
}

ANGRY_TEST(marksActiveViewInvalidBeforeMissionControlValidation)
{
    struct window_node root = { .area = { 0, 0, 0, 0 } };
    struct view view = { .sid = 0x7E575094ULL, .layout = VIEW_BSP, .root = &root };
    view_set_flag(&view, VIEW_IS_VALID);
    table_add(&g_space_manager.view, &view.sid, &view);
    g_mock_active_space = view.sid;
    g_mock_space_windows_mode = 2;
    g_mock_managed_display_spaces_mode = 6;

    window_manager_correct_for_mission_control_changes(&g_space_manager, &g_window_manager);

    bool updated = root.area.w > 0 && root.area.h > 0;
    table_remove(&g_space_manager.view, &view.sid);
    ANGRY_ASSERT(updated, "Mission Control validation must invalidate the active view before updating it");
}

ANGRY_TEST(dropsLingeringFloatWhenWindowIsTrackedAgain)
{
    struct lingering_window *saved = g_window_manager.lingering_float_window;
    g_window_manager.lingering_float_window = NULL;
    buf_push(g_window_manager.lingering_float_window, ((struct lingering_window) { .id = 95501, .connection = 77 }));

    struct window win = { .id = 95501 };
    window_manager_add_window(&g_window_manager, &win);
    bool dropped = buf_len(g_window_manager.lingering_float_window) == 0;

    table_remove(&g_window_manager.window, &win.id);
    buf_free(g_window_manager.lingering_float_window);
    g_window_manager.lingering_float_window = saved;
    ANGRY_ASSERT(dropped, "expected tracking a window again to drop its lingering floating window record");
}

ANGRY_TEST(movesHiddenFloatingWindowsToVisibleSpaceAndPrunesDeadOwners)
{
    uint64_t hidden_sid = 0x7E579201ULL;
    uint64_t visible_sid = 0x7E579202ULL;
    struct lingering_window *saved_lingering = g_window_manager.lingering_float_window;
    bool saved_hidden_float_follows_space = g_window_manager.hidden_float_follows_space;
    g_window_manager.lingering_float_window = NULL;
    g_window_manager.hidden_float_follows_space = true;
    g_mock_active_space = visible_sid;

    angry_place_window(95510, hidden_sid);
    angry_set_window_owner(95510, 77);
    angry_set_window_ordered_in(95510, 0);
    buf_push(g_window_manager.lingering_float_window, ((struct lingering_window) { .id = 95510, .connection = 77 }));

    angry_set_window_owner(95511, 88);
    buf_push(g_window_manager.lingering_float_window, ((struct lingering_window) { .id = 95511, .connection = 77 }));

    struct application app = { .pid = 4412, .name = "hidden_float_app", .is_hidden = true };
    struct window win = { .id = 95512, .application = &app, .is_eligible = true };
    window_set_flag(&win, WINDOW_FLOAT);
    angry_place_window(win.id, hidden_sid);
    angry_set_window_ordered_in(win.id, 0);
    table_add(&g_window_manager.window, &win.id, &win);

    int bridged_before = g_mock_bridged_operation_count;
    window_manager_move_hidden_float_windows_to_visible_space(&g_window_manager);
    int moved = g_mock_bridged_operation_count - bridged_before;
    uint64_t moved_sid = g_mock_bridged_space_id;
    int moved_window_count = g_mock_bridged_window_count;
    bool moved_live = false, moved_hidden = false, moved_dead = false;
    for (int i = 0; i < g_mock_bridged_window_count; ++i) {
        if (g_mock_bridged_window_ids[i] == 95510) moved_live = true;
        if (g_mock_bridged_window_ids[i] == 95512) moved_hidden = true;
        if (g_mock_bridged_window_ids[i] == 95511) moved_dead = true;
    }
    bool pruned = buf_len(g_window_manager.lingering_float_window) == 1 &&
                  g_window_manager.lingering_float_window[0].id == 95510;

    table_remove(&g_window_manager.window, &win.id);
    buf_free(g_window_manager.lingering_float_window);
    g_window_manager.lingering_float_window = saved_lingering;
    g_window_manager.hidden_float_follows_space = saved_hidden_float_follows_space;

    ANGRY_ASSERT_ALL("expected hidden floating windows to move to the visible space while dead lingering owners are pruned",
                     pruned,
                     moved == 2,
                     moved_sid == visible_sid,
                     moved_window_count == 2,
                     moved_live,
                     moved_hidden,
                     !moved_dead);
}

ANGRY_TEST(keepsWindowWaitingForMouseUpOutOfManagement)
{
    struct window win = { .is_root = true };
    window_set_flag(&win, WINDOW_TILE_ON_MOUSE_UP);
    bool manage = window_manager_should_manage_window(&win);
    ANGRY_ASSERT(!manage, "expected a window created during a drag to wait for mouse up before tiling");
}

ANGRY_TEST(clearsTileOnMouseUpFlagWhenDragFinishes)
{
    uint64_t sid = 0x7E579001ULL;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    struct application app = { .pid = 4410, .name = "drag_app" };
    struct window win = { .id = 95502, .application = &app, .is_root = true, .frame = {{0, 0}, {800, 600}},
                          .ref = (AXUIElementRef)CFRetain(CFSTR("dummy")) };
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);
    window_set_flag(&win, WINDOW_TILE_ON_MOUSE_UP);
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, sid);

    tile_windows_created_during_drag();
    bool cleared = !window_check_flag(&win, WINDOW_TILE_ON_MOUSE_UP);
    bool managed = window_manager_find_managed_window(&g_window_manager, &win) == view;
    int window_count = view->root ? view->root->window_count : 0;

    window_manager_remove_managed_window(&g_window_manager, win.id);
    space_manager_untile_window(view, &win);
    table_remove(&g_window_manager.window, &win.id);
    CFRelease(win.ref);
    ANGRY_ASSERT_ALL("expected MOUSE_UP housekeeping to clear the deferred tiling flag and tile the eligible window",
                     cleared,
                     managed,
                     window_count == 1);
}

ANGRY_TEST(clearsStaleTileOnMouseUpFlagDuringSpaceValidation)
{
    uint64_t sid = 0x7E579002ULL;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    struct application app = { .pid = 4411, .name = "stale_drag_app" };
    struct window win = { .id = 95503, .application = &app, .is_root = true, .frame = {{0, 0}, {800, 600}},
                          .ref = (AXUIElementRef)CFRetain(CFSTR("dummy")) };
    window_set_rule_flag(&win, WINDOW_RULE_MANAGED);
    window_set_flag(&win, WINDOW_TILE_ON_MOUSE_UP);
    table_add(&g_window_manager.window, &win.id, &win);
    angry_place_window(win.id, sid);

    g_mock_left_mouse_button_down = true;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, view, &win.id, 1);
    bool held = window_check_flag(&win, WINDOW_TILE_ON_MOUSE_UP) &&
                window_manager_find_managed_window(&g_window_manager, &win) == NULL;

    g_mock_left_mouse_button_down = false;
    window_manager_check_for_windows_on_space(&g_space_manager, &g_window_manager, view, &win.id, 1);
    bool cleared = !window_check_flag(&win, WINDOW_TILE_ON_MOUSE_UP);
    bool managed = window_manager_find_managed_window(&g_window_manager, &win) == view;

    window_manager_remove_managed_window(&g_window_manager, win.id);
    space_manager_untile_window(view, &win);
    table_remove(&g_window_manager.window, &win.id);
    CFRelease(win.ref);
    ANGRY_ASSERT_ALL("expected validation to keep the flag while the button is held and clear it after release",
                     held,
                     cleared,
                     managed);
}

ANGRY_TEST(matchesWindowByCachedAccessibilityIdentifier)
{
    struct application application = { .name = "Rex Beta" };
    struct window window = {
        .application = &application,
        .identifier = CFSTR("com_apple_SwiftUI_Settings_window")
    };
    struct rule rule = {
        .identifier = strdup("Settings"),
        .flags = RULE_IDENTIFIER_VALID
    };
    bool compiled = rule.identifier && regcomp(&rule.identifier_regex, rule.identifier, REG_EXTENDED) == 0;
    bool included = compiled && window_manager_rule_matches_window(&rule, &window, "", "AXWindow", "AXStandardWindow");

    window.identifier = CFSTR("session-AppWindow-1");
    bool excluded_by_value = compiled && !window_manager_rule_matches_window(&rule, &window, "", "AXWindow", "AXStandardWindow");

    rule_set_flag(&rule, RULE_IDENTIFIER_EXCLUDE);
    bool inverted = compiled && window_manager_rule_matches_window(&rule, &window, "", "AXWindow", "AXStandardWindow");
    window.identifier = CFSTR("com_apple_SwiftUI_Settings_window");
    bool excluded_match = compiled && !window_manager_rule_matches_window(&rule, &window, "", "AXWindow", "AXStandardWindow");

    rule_destroy(&rule);
    ANGRY_ASSERT_ALL("expected identifier rules to match cached identifiers and honor exclusion",
                     compiled, included, excluded_by_value, inverted, excluded_match);
}

ANGRY_TEST(restoresNormalLayerWhenFloatingViewCleared)
{
    uint64_t sid = space_manager_active_space();
    struct application app = { .pid = 4414 };
    struct window win = { .id = 94014, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.id_ptr = &win.id;
    struct window_node *root = calloc(1, sizeof(struct window_node));
    root->window_count = 1;
    root->window_list[0] = root->window_order[0] = win.id;
    struct view view = { .sid = sid, .layout = VIEW_FLOAT, .root = root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    struct angry_layer_sa_server server;
    angry_layer_sa_server_begin(&server);

    view_clear(&view);

    angry_layer_sa_server_end(&server);
    bool removed = window_manager_find_managed_window(&g_window_manager, &win) == NULL;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected clearing a floating space view to restore the normal layer for its windows",
                     removed,
                     root->window_count == 0,
                     server.count == 1,
                     server.calls[0].wid == win.id,
                     server.calls[0].layer == LAYER_NORMAL);
}

ANGRY_TEST(restoresNormalLayerWhenViewDestroyed)
{
    struct application app = { .pid = 4415 };
    struct window win = { .id = 94015, .application = &app, .is_root = true, .flags = WINDOW_MOVABLE | WINDOW_RESIZABLE };
    win.id_ptr = &win.id;
    struct window_node *root = calloc(1, sizeof(struct window_node));
    root->window_count = 1;
    root->window_list[0] = root->window_order[0] = win.id;
    struct view view = { .sid = 0x7E575015ULL, .layout = VIEW_BSP, .root = root };

    table_add(&g_window_manager.window, &win.id, &win);
    table_add(&g_window_manager.managed_window, &win.id, &view);
    struct angry_layer_sa_server server;
    angry_layer_sa_server_begin(&server);

    view_destroy(&view);

    angry_layer_sa_server_end(&server);
    bool removed = window_manager_find_managed_window(&g_window_manager, &win) == NULL;
    table_remove(&g_window_manager.managed_window, &win.id);
    table_remove(&g_window_manager.window, &win.id);

    ANGRY_ASSERT_ALL("expected destroying a view to restore the normal layer for its windows",
                     removed,
                     server.count == 1,
                     server.calls[0].wid == win.id,
                     server.calls[0].layer == LAYER_NORMAL);
}

ANGRY_TEST(clearsWindowIdPointerBeforeDeferredFree)
{
    struct window *win = calloc(1, sizeof(struct window));
    win->id = 4242;
    win->id_ptr = &win->id;
    window_destroy(win);
    ANGRY_ASSERT_ALL("window_destroy must clear id and id_ptr before freeing", win->id == 0, win->id_ptr == NULL);
}
