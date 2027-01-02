#include <ApplicationServices/ApplicationServices.h>
#include <Cocoa/Cocoa.h>
#include "../../src/display.h"

ANGRY_TEST(advancesTokenPointerAndExtractsTokenText) {
    char msg[] = "foo\0bar\0\0";
    char *p = msg;
    struct token t1 = get_token(&p);
    struct token t2 = get_token(&p);
    ANGRY_ASSERT_ALL("get_token failed extraction",
                     string_equals(t1.text, "foo"),
                     string_equals(t2.text, "bar"));
}

ANGRY_TEST(evaluatesTokenPrefixMatchingStartOfString) {
    struct token tok = { .text = "config", .length = 6 };
    bool pre = token_prefix(tok, "con");
    bool no_pre = !token_prefix(tok, "bar");
    ANGRY_ASSERT_ALL("token_prefix failed matching",
                     pre,
                     no_pre);
}

ANGRY_TEST(evaluatesTokenEqualsAgainstExactStrings) {
    struct token tok = { .text = "window", .length = 6 };
    bool eq = token_equals(tok, "window");
    bool neq = !token_equals(tok, "space");
    ANGRY_ASSERT_ALL("token_equals failed exact comparison",
                     eq,
                     neq);
}

ANGRY_TEST(evaluatesTokenIsValidCheckingLengthAndPointer) {
    struct token valid = { .text = "a", .length = 1 };
    struct token invalid = { .text = NULL, .length = 0 };
    ANGRY_ASSERT_ALL("token_is_valid evaluation failed",
                     token_is_valid(valid),
                     !token_is_valid(invalid));
}

ANGRY_TEST(evaluatesTokenIsPositiveIntegerForValidAndInvalidStrings) {
    int val = 0;
    struct token tok_num = { .text = "42", .length = 2 };
    struct token tok_bad = { .text = "-5", .length = 2 };
    bool ok_num = token_is_positive_integer(tok_num, &val) && val == 42;
    bool ok_bad = !token_is_positive_integer(tok_bad, &val);
    ANGRY_ASSERT_ALL("token_is_positive_integer failed parsing",
                     ok_num,
                     ok_bad);
}

ANGRY_TEST(evaluatesTokenIsHexadecimalForPrefixedNumbers) {
    uint32_t val = 0;
    struct token tok_hex = { .text = "0x2A", .length = 4 };
    struct token tok_bad = { .text = "2A", .length = 2 };
    bool ok_hex = token_is_hexadecimal(tok_hex, &val) && val == 42;
    bool ok_bad = !token_is_hexadecimal(tok_bad, &val);
    ANGRY_ASSERT_ALL("token_is_hexadecimal failed parsing",
                     ok_hex,
                     ok_bad);
}

ANGRY_TEST(evaluatesTokenIsFloatForValidFloatingPointNumbers) {
    float val = 0.0f;
    struct token tok_flt = { .text = "0.75", .length = 4 };
    struct token tok_bad = { .text = "abc", .length = 3 };
    bool ok_flt = token_is_float(tok_flt, &val) && val == 0.75f;
    bool ok_bad = !token_is_float(tok_bad, &val);
    ANGRY_ASSERT_ALL("token_is_float failed parsing",
                     ok_flt,
                     ok_bad);
}

ANGRY_TEST(convertsTokenToTypedTokenValue) {
    struct token tok_int = { .text = "10", .length = 2 };
    struct token tok_str = { .text = "bsp", .length = 3 };
    struct token_value val_int = token_to_value(tok_int);
    struct token_value val_str = token_to_value(tok_str);
    ANGRY_ASSERT_ALL("token_to_value failed conversion",
                     val_int.type == TOKEN_TYPE_INT,
                     val_str.type == TOKEN_TYPE_STRING);
}

ANGRY_TEST(parsesKeyValuePairExtractingKeyAndValueAndExclusion) {
    char s1[] = "app=Finder";
    char s2[] = "title!=Zoom";
    char *k1 = NULL, *v1 = NULL, *k2 = NULL, *v2 = NULL;
    bool e1 = false, e2 = false;
    parse_key_value_pair(s1, &k1, &v1, &e1);
    parse_key_value_pair(s2, &k2, &v2, &e2);
    ANGRY_ASSERT_ALL("parse_key_value_pair failed",
                     string_equals(k1, "app"),
                     !e1,
                     string_equals(k2, "title"),
                     e2);
}

ANGRY_TEST(parsesValueTypeForAbsAndRelModifiers) {
    uint8_t t_abs = parse_value_type("abs");
    uint8_t t_rel = parse_value_type("rel");
    uint8_t t_inv = parse_value_type("inv");
    ANGRY_ASSERT_ALL("parse_value_type returned mismatched types",
                     t_abs == TYPE_ABS,
                     t_rel == TYPE_REL,
                     t_inv == 0);
}

ANGRY_TEST(parsesResizeHandleForCardinalAndCornerDirections) {
    uint8_t top = parse_resize_handle("top");
    uint8_t tl = parse_resize_handle("top_left");
    uint8_t abs_h = parse_resize_handle("abs");
    ANGRY_ASSERT_ALL("parse_resize_handle failed",
                     top == HANDLE_TOP,
                     tl == (HANDLE_TOP | HANDLE_LEFT),
                     abs_h == HANDLE_ABS);
}

ANGRY_TEST(parsesResizeAmountsInPointsAndPercentOfExtent) {
    float amount = 0.0f;
    bool points = parse_resize_amount("25.5", 1000.0f, &amount) && amount == 25.5f;
    bool percent = parse_resize_amount("25%", 1000.0f, &amount) && amount == 250.0f;
    bool negative = parse_resize_amount("-10%", 800.0f, &amount) && amount == -80.0f;
    bool malformed = !parse_resize_amount("10%%", 800.0f, &amount) &&
                     !parse_resize_amount("abc", 800.0f, &amount);

    char handle[MAXLEN] = {0};
    float dx = 0.0f, dy = 0.0f;
    struct window win = { .id = angry_test_window() };
    bool parsed = parse_resize_value("top:10%:5", &win, handle, &dx, &dy);
    CGRect bounds = CGDisplayBounds(window_display_id(win.id));

    ANGRY_ASSERT_ALL("expected resize amounts to accept points and display percentages and reject malformed values",
                     points,
                     percent,
                     negative,
                     malformed,
                     parsed && string_equals(handle, "top"),
                     fabs((double)dx - bounds.size.width * 0.10) < 0.01,
                     fabs((double)dy - 5.0) < 0.001);
}

ANGRY_TEST(parsesLabelValidatingReservedIdentifiers) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char *lbl = NULL;
    struct token tok_valid = { .text = "my_space", .length = 8 };
    bool ok = parse_label(f, tok_valid, LABEL_SPACE, &lbl);
    fclose(f);
    ANGRY_ASSERT_ALL("parse_label failed extraction",
                     ok,
                     string_equals(lbl, "my_space"));
}

ANGRY_TEST(parsesPropertiesFromCommaSeparatedToken) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char p_text[] = "id,uuid";
    struct token tok = { .text = p_text, .length = (int)strlen(p_text) };
    struct properties props = parse_properties(f, tok, display_property_val, display_property_str, array_count(display_property_val));
    fclose(f);
    ANGRY_ASSERT_ALL("parse_properties failed parsing display property flags",
                     props.did_parse,
                     !props.did_error);
}

ANGRY_TEST(parsesDisplaySelectorForIndexAndDirections) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "1\0";
    char *p = msg;
    struct selector sel = parse_display_selector(f, &p, 1, false);
    fclose(f);
    ANGRY_ASSERT_ALL("parse_display_selector failed index selection",
                     sel.did_parse,
                     sel.did > 0);
}

ANGRY_TEST(parsesSpaceSelectorForIndexAndRelativeSelectors) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "1\0";
    char *p = msg;
    struct selector sel = parse_space_selector(f, &p, space_manager_active_space(), false);
    fclose(f);
    ANGRY_ASSERT_ALL("parse_space_selector failed index selection",
                     sel.did_parse,
                     sel.sid > 0);
}

ANGRY_TEST(parsesWindowSelectorForKeywordsAndWindowIds) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "mouse\0";
    char *p = msg;
    struct selector sel = parse_window_selector(f, &p, NULL, false);
    fclose(f);
    ANGRY_ASSERT(sel.did_parse, "parse_window_selector failed mouse selection");
}

ANGRY_TEST(parsesInsertSelectorForCardinalDirectionsAndStack) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "north\0";
    char *p = msg;
    struct selector sel = parse_insert_selector(f, &p);
    fclose(f);
    ANGRY_ASSERT_ALL("parse_insert_selector failed direction parsing",
                     sel.did_parse,
                     sel.dir == DIR_NORTH);
}

ANGRY_TEST(parsesRuleSpecifyingAppFilterAndManageEffect) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "app=Finder\0manage=on\0\0";
    char *p = msg;
    struct token tok = get_token(&p);
    struct rule r = {0};
    bool ok = parse_rule(f, &p, &r, tok);
    rule_destroy(&r);
    fclose(f);
    ANGRY_ASSERT(ok, "parse_rule failed to parse valid rule arguments");
}

ANGRY_TEST(dispatchesConfigDomainModifyingRuntimeSettings) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "window_gap\0" "12\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(g_space_manager.window_gap == 12, "handle_domain_config failed setting window_gap");
}

ANGRY_TEST(configuresSpaceGestureNaturalScrollingMode) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "space_gesture_natural_scrolling\0" "off\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(g_space_manager.gesture_natural_scrolling == SPACE_GESTURE_NATURAL_SCROLL_OFF, "handle_domain_config failed setting natural scrolling");
}

//
// NOTE: the column width is a ratio of the display width. A value outside the
// supported range must be clamped instead of making columns absurdly narrow or
// wider than the display.
//
ANGRY_TEST(clampsScrollColumnWidthConfigToSupportedRange)
{
    float saved = g_window_manager.scroll_column_width;

    char wide_buf[64] = {0};
    FILE *wide = fmemopen(wide_buf, sizeof(wide_buf), "w");
    char wide_msg[] = "scroll_column_width\0" "0.95\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(wide, dom, wide_msg);
    fclose(wide);
    float wide_ratio = g_window_manager.scroll_column_width;

    char narrow_buf[64] = {0};
    FILE *narrow = fmemopen(narrow_buf, sizeof(narrow_buf), "w");
    char narrow_msg[] = "scroll_column_width\0" "0.05\0\0";
    handle_domain_config(narrow, dom, narrow_msg);
    fclose(narrow);
    float narrow_ratio = g_window_manager.scroll_column_width;

    g_window_manager.scroll_column_width = saved;

    ANGRY_ASSERT_ALL("scroll_column_width must stay within the supported tenth-to-nine-tenths range",
                     wide_ratio == 0.9f,
                     narrow_ratio == 0.1f);
}

ANGRY_TEST(parsesSignedIntegerTokensAndRejectsOverflowOrJunk)
{
    int value = 0;
    bool negative = token_is_integer((struct token) { .text = "-12", .length = 3 }, &value) && value == -12;
    bool minimum = token_is_integer((struct token) { .text = "-2147483648", .length = 11 }, &value) && value == -2147483648;
    bool junk = !token_is_integer((struct token) { .text = "12x", .length = 3 }, &value);
    bool dash = !token_is_integer((struct token) { .text = "-", .length = 1 }, &value);
    bool overflow = !token_is_integer((struct token) { .text = "2147483648", .length = 10 }, &value);

    ANGRY_ASSERT_ALL("signed integer token parser must accept valid bounds and reject junk or overflow",
                     negative,
                     minimum,
                     junk,
                     dash,
                     overflow);
}

ANGRY_TEST(mapsSplitAlgorithmAliasesAndRejectsUnknownTokens)
{
    enum split_algorithm algorithm = SPLIT_ALGO_LONGEST_SIDE;
    bool dwindle = token_to_split_algorithm((struct token) { .text = "dwindle", .length = 7 }, &algorithm) && algorithm == SPLIT_ALGO_DWINDLE;
    bool longest = token_to_split_algorithm((struct token) { .text = "longest_side", .length = 12 }, &algorithm) && algorithm == SPLIT_ALGO_LONGEST_SIDE;
    bool automatic = token_to_split_algorithm((struct token) { .text = "auto", .length = 4 }, &algorithm) && algorithm == SPLIT_ALGO_LONGEST_SIDE;
    bool vertical = token_to_split_algorithm((struct token) { .text = "vertical", .length = 8 }, &algorithm) && algorithm == SPLIT_ALGO_VERTICAL;
    bool horizontal = token_to_split_algorithm((struct token) { .text = "horizontal", .length = 10 }, &algorithm) && algorithm == SPLIT_ALGO_HORIZONTAL;
    bool master = token_to_split_algorithm((struct token) { .text = "master", .length = 6 }, &algorithm) && algorithm == SPLIT_ALGO_MASTER;
    bool unknown = !token_to_split_algorithm((struct token) { .text = "balanced", .length = 8 }, &algorithm);

    ANGRY_ASSERT_ALL("split algorithm token mapping must handle aliases and reject unknown values",
                     dwindle,
                     longest,
                     automatic,
                     vertical,
                     horizontal,
                     master,
                     unknown);
}

ANGRY_TEST(unifiesSplitAlgorithmWithLegacySplitTypeAlias)
{
    enum split_algorithm saved = g_space_manager.split_algorithm;
    struct token dom = { .text = "config", .length = 6 };
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char vertical_msg[] = "split_algorithm\0" "vertical\0\0";
    handle_domain_config(f, dom, vertical_msg);
    fclose(f);
    bool vertical = g_space_manager.split_algorithm == SPLIT_ALGO_VERTICAL;

    f = fmemopen(buf, sizeof(buf), "w");
    char auto_msg[] = "split_type\0" "auto\0\0";
    handle_domain_config(f, dom, auto_msg);
    fclose(f);
    bool auto_to_longest = g_space_manager.split_algorithm == SPLIT_ALGO_LONGEST_SIDE;

    f = fmemopen(buf, sizeof(buf), "w");
    char golden_msg[] = "split_algorithm\0" "golden\0\0";
    handle_domain_config(f, dom, golden_msg);
    fclose(f);
    f = fmemopen(buf, sizeof(buf), "w");
    handle_domain_config(f, dom, auto_msg);
    fclose(f);
    bool auto_keeps_golden = g_space_manager.split_algorithm == SPLIT_ALGO_GOLDEN;

    space_manager_set_split_algorithm_for_all_spaces(&g_space_manager, saved);
    ANGRY_ASSERT_ALL("legacy split_type must map to the unified split algorithm without disturbing non-axis modes",
                     vertical,
                     auto_to_longest,
                     auto_keeps_golden);
}

ANGRY_TEST(mapsMasterSideTokensAndConfig)
{
    enum master_side side = MASTER_SIDE_LEFT;
    bool left = token_to_master_side((struct token) { .text = "left", .length = 4 }, &side) && side == MASTER_SIDE_LEFT;
    bool right = token_to_master_side((struct token) { .text = "right", .length = 5 }, &side) && side == MASTER_SIDE_RIGHT;
    bool top = token_to_master_side((struct token) { .text = "top", .length = 3 }, &side) && side == MASTER_SIDE_TOP;
    bool bottom = token_to_master_side((struct token) { .text = "bottom", .length = 6 }, &side) && side == MASTER_SIDE_BOTTOM;
    bool center = token_to_master_side((struct token) { .text = "center", .length = 6 }, &side) && side == MASTER_SIDE_CENTER;
    bool unknown = !token_to_master_side((struct token) { .text = "middle", .length = 6 }, &side);

    enum master_side saved = g_space_manager.master_side;
    struct token dom = { .text = "config", .length = 6 };
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char set_msg[] = "master_side\0" "right\0\0";
    handle_domain_config(f, dom, set_msg);
    fclose(f);
    bool configured = g_space_manager.master_side == MASTER_SIDE_RIGHT;

    memset(buf, 0, sizeof(buf));
    f = fmemopen(buf, sizeof(buf), "w");
    char query_msg[] = "master_side\0\0";
    handle_domain_config(f, dom, query_msg);
    fclose(f);
    bool queried = strstr(buf, "right") != NULL;

    space_manager_set_master_side_for_all_spaces(&g_space_manager, saved);
    ANGRY_ASSERT_ALL("master_side token mapping, config set, and config query must work",
                     left, right, top, bottom, center, unknown, configured, queried);
}

ANGRY_TEST(setsFloatLayerToFocused) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "float_layer\0" "focused\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(f, dom, msg);
    fclose(f);
    enum float_layer_mode mode = g_window_manager.float_layer;
    g_window_manager.float_layer = FLOAT_LAYER_ABOVE;
    ANGRY_ASSERT(mode == FLOAT_LAYER_FOCUSED, "handle_domain_config failed setting float_layer to focused");
}

ANGRY_TEST(configuresNotchReservationAndRejectsUnknownValue) {
    bool saved = g_display_manager.notch;
    g_display_manager.notch = true;

    char query_on[64] = {0}, query_off[64] = {0}, err[256] = {0}, sink[64] = {0};
    char query[] = "notch\0\0";
    char set_off[] = "notch\0" "off\0\0";
    char set_on[]  = "notch\0" "on\0\0";
    char set_bad[] = "notch\0" "sideways\0\0";
    struct token dom = { .text = "config", .length = 6 };

    FILE *f;
    f = fmemopen(query_on, sizeof(query_on), "w"); handle_domain_config(f, dom, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_domain_config(f, dom, set_off); fclose(f);
    bool off = !g_display_manager.notch;
    f = fmemopen(query_off, sizeof(query_off), "w"); handle_domain_config(f, dom, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_domain_config(f, dom, set_on); fclose(f);
    bool on = g_display_manager.notch;
    f = fmemopen(err, sizeof(err), "w"); handle_domain_config(f, dom, set_bad); fclose(f);
    bool kept = g_display_manager.notch;

    g_display_manager.notch = saved;
    ANGRY_ASSERT_ALL("expected notch config to query, toggle and refuse unknown values",
                     strstr(query_on, "on") != NULL,
                     off,
                     strstr(query_off, "off") != NULL,
                     on,
                     strstr(err, "unknown value 'sideways'") != NULL,
                     kept);
}

ANGRY_TEST(rejectsUnknownFloatLayerValue) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "float_layer\0" "sideways\0\0";
    struct token dom = { .text = "config", .length = 6 };
    handle_domain_config(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT_ALL("expected float_layer to refuse an unknown value and keep the default",
                     strstr(buf, "unknown value 'sideways'") != NULL,
                     g_window_manager.float_layer == FLOAT_LAYER_ABOVE);
}

ANGRY_TEST(refusesToSummonApplicationWithoutWindow) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--summon\0" "NoSuchAngryApp\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "could not locate a window for application 'NoSuchAngryApp'") != NULL,
                 "expected --summon to fail for an application with no window");
}

ANGRY_TEST(refusesToReturnApplicationWithoutHomeSpace) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--return\0" "NoSuchAngryApp\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "no rule assigns a space to application 'NoSuchAngryApp'") != NULL,
                 "expected --return to fail for an application no rule places");
}

ANGRY_TEST(requiresApplicationNameForSummon) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--summon\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "must be an application name") != NULL,
                 "expected --summon without an application name to fail");
}

ANGRY_TEST(refusesToReturnWhenHomeSpaceNoLongerExists) {
    struct rule *saved = g_window_manager.rules;
    g_window_manager.rules = NULL;
    struct rule rule = { .effects = { .sid = 999999999ULL } };
    regcomp(&rule.app_regex, "^StaleSpaceApp$", REG_EXTENDED);
    rule_set_flag(&rule, RULE_APP_VALID);
    buf_push(g_window_manager.rules, rule);

    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--return\0" "StaleSpaceApp\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);

    regfree(&g_window_manager.rules[0].app_regex);
    buf_free(g_window_manager.rules);
    g_window_manager.rules = saved;

    ANGRY_ASSERT(strstr(buf, "could not locate the home space for application 'StaleSpaceApp'") != NULL,
                 "expected --return to fail cleanly when the rule's home space no longer exists");
}

ANGRY_TEST(rejectsFocusOfMissingDisplay) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--focus\099\0\0";
    struct token dom = { .text = "display", .length = 7 };
    handle_domain_display(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "could not locate display with arrangement index '99'") != NULL, "expected focusing a display that does not exist to be refused");
}

ANGRY_TEST(rejectsLayoutChangeOfMissingSpace) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "99\0--layout\0bsp\0\0";
    struct token dom = { .text = "space", .length = 5 };
    handle_domain_space(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "could not locate the space to act on") != NULL, "expected changing the layout of a space that does not exist to be refused");
}

ANGRY_TEST(rejectsToggleOfMissingWindow) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "2147483000\0--toggle\0float\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "could not locate the window to act on") != NULL, "expected toggling a window that does not exist to be refused");
}

ANGRY_TEST(rejectsWindowRefreshWithExtraArguments) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--refresh\0" "extra\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "does not accept additional arguments") != NULL,
                 "expected window --refresh to reject extra arguments");
}

ANGRY_TEST(queuesUntrackedWindowsOnWindowRefreshWithoutFocusedWindow) {
    uint32_t saved_focus = g_window_manager.focused_window_id;
    g_window_manager.focused_window_id = 0;

    struct application app = { .pid = 4497, .ref = AXUIElementCreateApplication(0x7ffffff8) };
    AXUIElementRef visible = AXUIElementCreateApplication(0x7ffffff9);
    struct window tracked = { .id = 94092 };
    table_add(&g_window_manager.application, &app.pid, &app);
    table_add(&g_window_manager.window, &tracked.id, &tracked);
    g_mock_ax_window = visible;

    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--refresh\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);

    struct event *e = angry_last_posted_event();
    bool queued = strstr(buf, "queued 1 previously untracked window(s)") != NULL;
    bool posted = e && e->type == WINDOW_CREATED && e->context == (void *) visible;
    bool identified = e && e->param1 != 0 && (uint32_t) e->param1 == ax_window_id(visible);

    table_remove(&g_window_manager.window, &tracked.id);
    table_remove(&g_window_manager.application, &app.pid);
    CFRelease(app.ref);
    CFRelease(visible);
    g_mock_ax_window = NULL;
    g_window_manager.focused_window_id = saved_focus;

    ANGRY_ASSERT_ALL("expected window --refresh to queue missing windows without a focused window",
                     queued,
                     posted,
                     identified);
}

ANGRY_TEST(dispatchesQueryDomainEmittingFormattedJson) {
    char buf[4096] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--displays\0\0";
    struct token dom = { .text = "query", .length = 5 };
    handle_domain_query(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "\"id\":"), "handle_domain_query failed emitting displays JSON");
}

ANGRY_TEST(dispatchesRuleDomainListingActiveRules) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--list\0\0";
    struct token dom = { .text = "rule", .length = 4 };
    handle_domain_rule(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "[") != NULL, "handle_domain_rule failed listing rules");
}

ANGRY_TEST(dispatchesSignalDomainListingRegisteredSignals) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--list\0\0";
    struct token dom = { .text = "signal", .length = 6 };
    handle_domain_signal(f, dom, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "[") != NULL, "handle_domain_signal failed listing signals");
}

ANGRY_TEST(rejectsSignalFiltersUnsupportedByEventType) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--add\0event=window_destroyed\0title=Foo\0action=true\0label=unsupported-title\0\0";
    struct token dom = { .text = "signal", .length = 6 };
    handle_domain_signal(f, dom, msg);
    fclose(f);
    bool rejected = strstr(buf, "event 'window_destroyed' does not support the 'title' filter\n") != NULL;
    bool not_added = !event_signal_remove("unsupported-title");

    char active_buf[512] = {0};
    FILE *active_file = fmemopen(active_buf, sizeof(active_buf), "w");
    char active_msg[] = "--add\0event=window_created\0active=yes\0action=true\0label=unsupported-active\0\0";
    handle_domain_signal(active_file, dom, active_msg);
    fclose(active_file);
    bool active_rejected = strstr(active_buf, "event 'window_created' does not support the 'active' filter\n") != NULL;
    bool active_not_added = !event_signal_remove("unsupported-active");

    char app_buf[512] = {0};
    FILE *app_file = fmemopen(app_buf, sizeof(app_buf), "w");
    char app_msg[] = "--add\0event=space_changed\0app=Finder\0action=true\0label=unsupported-app\0\0";
    handle_domain_signal(app_file, dom, app_msg);
    fclose(app_file);
    bool app_rejected = strstr(app_buf, "event 'space_changed' does not support the 'app' filter\n") != NULL;
    bool app_not_added = !event_signal_remove("unsupported-app");

    ANGRY_ASSERT_ALL("signal --add must reject filters the event does not report",
                     rejected, not_added,
                     active_rejected, active_not_added,
                     app_rejected, app_not_added);
}

ANGRY_TEST(acceptsSignalFiltersSupportedByEventType) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "--add\0event=window_focused\0title=Foo\0action=true\0label=supported-title\0\0";
    struct token dom = { .text = "signal", .length = 6 };
    handle_domain_signal(f, dom, msg);
    fclose(f);
    bool accepted = strstr(buf, "does not support") == NULL;
    bool added = event_signal_remove("supported-title");
    ANGRY_ASSERT_ALL("signal --add must accept filters the event reports",
                     accepted, added);
}

ANGRY_TEST(dispatchesMessageHandlingForInvalidDomain) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "nonexistent_domain\0\0";
    handle_message(f, msg);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "unknown domain"), "handle_message failed error dispatch on unknown domain");
}

ANGRY_TEST(formatsDaemonFailureMessageToJsonStream) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    daemon_fail(f, "test error %d\n", 42);
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "test error 42"), "daemon_fail failed formatting message");
}

ANGRY_TEST(formatsDaemonDeprecatedWarningToJsonStream) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    daemon_deprecated(f, "old command '%s'\n", "opt");
    fclose(f);
    ANGRY_ASSERT(strstr(buf, "deprecation warning: old command 'opt'"), "daemon_deprecated failed formatting");
}

ANGRY_TEST(terminatesMessageLoopImmediatelyWhenNotRunning) {
    g_message_loop.is_running = false;
    void *res = message_loop_run(NULL);
    ANGRY_ASSERT(res == NULL, "message_loop_run failed returning NULL when stopped");
}

ANGRY_TEST(initializesAndTerminatesMessageLoopSocket) {
    char *path = "/tmp/yabai_test_angry_sock.socket";
    bool ok = message_loop_begin(path);
    g_message_loop.is_running = false;
    close(g_message_loop.sockfd);
    unlink(path);
    ANGRY_ASSERT(ok, "message_loop_begin failed to create unix socket");
}

ANGRY_TEST(configuresFocusFollowsMouseDelayWithFloatAndInt) {
    float saved_delay = g_window_manager.ffm_delay;
    g_window_manager.ffm_delay = 0.0f;
    g_mouse_state.ffm_pending_window_id = 94200;

    char q0[64] = {0}, q1[64] = {0}, q2[64] = {0}, q3[64] = {0}, err1[256] = {0}, err2[256] = {0}, sink[128] = {0};
    char query[]    = "config\0focus_follows_mouse_delay\0\0";
    char set_flt[]  = "config\0focus_follows_mouse_delay\0" "0.15\0\0";
    char set_int[]  = "config\0focus_follows_mouse_delay\0" "1\0\0";
    char set_zero[] = "config\0focus_follows_mouse_delay\0" "0\0\0";
    char set_neg[]  = "config\0focus_follows_mouse_delay\0-0.1\0\0";
    char set_bad[]  = "config\0focus_follows_mouse_delay\0abc\0\0";

    FILE *f;
    f = fmemopen(q0, sizeof(q0), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_flt); fclose(f);
    uint32_t pending_after_set = g_mouse_state.ffm_pending_window_id;
    f = fmemopen(q1, sizeof(q1), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_int); fclose(f);
    f = fmemopen(q2, sizeof(q2), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_zero); fclose(f);
    f = fmemopen(q3, sizeof(q3), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(err1, sizeof(err1), "w"); handle_message(f, set_neg); fclose(f);
    f = fmemopen(err2, sizeof(err2), "w"); handle_message(f, set_bad); fclose(f);

    g_window_manager.ffm_delay = saved_delay;

    ANGRY_ASSERT_ALL("expected focus_follows_mouse_delay to accept non-negative floats and ints, cancel pending hover, and reject invalid values",
                     strncmp(q0, "0.000000", 8) == 0,
                     pending_after_set == 0,
                     strncmp(q1, "0.150000", 8) == 0,
                     strncmp(q2, "1.000000", 8) == 0,
                     strncmp(q3, "0.000000", 8) == 0,
                     strstr(err1, "unknown value") != NULL,
                     strstr(err2, "unknown value") != NULL);
}

ANGRY_TEST(togglesFloatingWindowIntoTileWithManagedRule)
{
    uint64_t sid = 0x7E576001ULL;
    g_mock_active_space = sid;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    struct application app = { .pid = getpid(), .name = "float_app" };
    struct window win = { .id = 95601, .application = &app, .is_root = true, .frame = {{0, 0}, {800, 600}} };
    window_set_flag(&win, WINDOW_FLOAT);
    table_add(&g_window_manager.window, &win.id, &win);

    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "95601\0--toggle\0float\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);

    bool managed_rule = window_check_rule_flag(&win, WINDOW_RULE_MANAGED);
    bool explicit_tile = window_check_rule_flag(&win, WINDOW_RULE_EXPLICIT_TILE);
    bool tiled = window_manager_find_managed_window(&g_window_manager, &win) == view;
    bool floated = window_check_flag(&win, WINDOW_FLOAT);

    window_manager_remove_managed_window(&g_window_manager, win.id);
    space_manager_untile_window(view, &win);
    table_remove(&g_window_manager.window, &win.id);
    g_mock_active_space = 0;

    ANGRY_ASSERT_ALL("expected toggling a floating window to tile it with the managed rule set",
                     managed_rule,
                     explicit_tile,
                     tiled,
                     !floated);
}

ANGRY_TEST(preservesManageOnRuleAfterFloatToggle)
{
    uint64_t sid = 0x7E576002ULL;
    g_mock_active_space = sid;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    struct application app = { .pid = getpid(), .name = "managed_app" };
    struct window win = { .id = 95602, .application = &app, .is_root = true, .frame = {{0, 0}, {800, 600}}, .role = kAXWindowRole, .subrole = CFSTR("AXUnknown") };
    window_set_flag(&win, WINDOW_FLOAT);
    table_add(&g_window_manager.window, &win.id, &win);

    struct rule rule = { .flags = RULE_ROLE_VALID | RULE_SUBROLE_VALID, .effects = { .manage = RULE_PROP_ON } };
    regcomp(&rule.role_regex, "^AXWindow$", REG_EXTENDED);
    regcomp(&rule.subrole_regex, "^AXUnknown$", REG_EXTENDED);
    rule_add(&rule);
    window_manager_apply_manage_rules_to_window(&g_space_manager, &g_window_manager, &win, "", "AXWindow", "AXUnknown", false, buf_len(g_window_manager.rules));
    int rule_index = buf_len(g_window_manager.rules) - 1;
    rule_remove_by_index(rule_index);

    bool tiled_by_rule = window_manager_find_managed_window(&g_window_manager, &win) == view &&
                         window_check_rule_flag(&win, WINDOW_RULE_MANAGED) &&
                         !window_check_rule_flag(&win, WINDOW_RULE_EXPLICIT_TILE);

    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "95602\0--toggle\0float\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);

    bool managed_rule = window_check_rule_flag(&win, WINDOW_RULE_MANAGED);
    bool explicit_tile = window_check_rule_flag(&win, WINDOW_RULE_EXPLICIT_TILE);
    bool tiled = window_manager_find_managed_window(&g_window_manager, &win) != NULL;
    bool floated = window_check_flag(&win, WINDOW_FLOAT);
    bool eligible = window_manager_is_window_eligible(&win);

    window_manager_remove_managed_window(&g_window_manager, win.id);
    space_manager_untile_window(view, &win);
    table_remove(&g_window_manager.window, &win.id);
    g_mock_active_space = 0;

    ANGRY_ASSERT_ALL("expected a manage=on nonstandard window to stay eligible after toggling it to float",
                     tiled_by_rule,
                     managed_rule,
                     !explicit_tile,
                     !tiled,
                     floated,
                     eligible);
}

ANGRY_TEST(clearsExplicitManagedRuleAfterFloatRoundTrip)
{
    uint64_t sid = 0x7E576003ULL;
    g_mock_active_space = sid;
    struct view *view = space_manager_find_view(&g_space_manager, sid);
    view->layout = VIEW_BSP;
    struct application app = { .pid = getpid(), .name = "float_app" };
    struct window win = { .id = 95603, .application = &app, .is_root = true, .frame = {{0, 0}, {800, 600}} };
    window_set_flag(&win, WINDOW_FLOAT);
    table_add(&g_window_manager.window, &win.id, &win);

    char buf[256] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "95603\0--toggle\0float\0\0";
    struct token dom = { .text = "window", .length = 6 };
    handle_domain_window(f, dom, msg);
    fclose(f);

    bool tiled_with_explicit_rule = window_manager_find_managed_window(&g_window_manager, &win) == view &&
                                    window_check_rule_flag(&win, WINDOW_RULE_MANAGED) &&
                                    window_check_rule_flag(&win, WINDOW_RULE_EXPLICIT_TILE) &&
                                    !window_check_flag(&win, WINDOW_FLOAT);

    f = fmemopen(buf, sizeof(buf), "w");
    handle_domain_window(f, dom, msg);
    fclose(f);

    bool managed_rule = window_check_rule_flag(&win, WINDOW_RULE_MANAGED);
    bool explicit_tile = window_check_rule_flag(&win, WINDOW_RULE_EXPLICIT_TILE);
    bool tiled = window_manager_find_managed_window(&g_window_manager, &win) != NULL;
    bool floated = window_check_flag(&win, WINDOW_FLOAT);
    bool eligible = window_manager_is_window_eligible(&win);

    window_manager_remove_managed_window(&g_window_manager, win.id);
    space_manager_untile_window(view, &win);
    table_remove(&g_window_manager.window, &win.id);
    g_mock_active_space = 0;

    ANGRY_ASSERT_ALL("expected a second float toggle to clear only the explicit managed rule",
                     tiled_with_explicit_rule,
                     !managed_rule,
                     !explicit_tile,
                     !tiled,
                     floated,
                     !eligible);
}

ANGRY_TEST(detectsActiveMessageLoopSocket)
{
    char *path = "/tmp/yabai_test_angry_active_sock.socket";
    unlink(path);
    bool before = message_loop_is_active(path);
    bool started = message_loop_begin(path);
    bool active = message_loop_is_active(path);
    g_message_loop.is_running = false;
    close(g_message_loop.sockfd);
    unlink(path);
    ANGRY_ASSERT_ALL("expected message_loop_is_active to detect a listening yabai socket",
                     !before,
                     started,
                     active);
}


ANGRY_TEST(configuresScrollEdgeSwitchOnAndOff) {
    bool saved = g_window_manager.scroll_edge_switch;
    window_manager_set_scroll_edge_switch(&g_window_manager, false);

    char q0[64] = {0}, q1[64] = {0}, q2[64] = {0}, err[256] = {0}, sink[128] = {0};
    char query[]   = "config\0scroll_edge_switch\0\0";
    char set_on[]  = "config\0scroll_edge_switch\0on\0\0";
    char set_off[] = "config\0scroll_edge_switch\0off\0\0";
    char set_bad[] = "config\0scroll_edge_switch\0maybe\0\0";

    FILE *f;
    f = fmemopen(q0, sizeof(q0), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_on); fclose(f);
    bool enabled_on = g_mouse_state.edge_switch_enabled;
    f = fmemopen(q1, sizeof(q1), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_off); fclose(f);
    bool enabled_off = g_mouse_state.edge_switch_enabled;
    f = fmemopen(q2, sizeof(q2), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(err, sizeof(err), "w"); handle_message(f, set_bad); fclose(f);

    window_manager_set_scroll_edge_switch(&g_window_manager, saved);

    ANGRY_ASSERT_ALL("expected scroll_edge_switch to toggle on/off and reject unknown values",
                     strcmp(q0, "off\n") == 0,
                     enabled_on == true,
                     strcmp(q1, "on\n") == 0,
                     enabled_off == false,
                     strcmp(q2, "off\n") == 0,
                     strstr(err, "unknown value") != NULL);
}

ANGRY_TEST(ignoresCommandsAfterAnUnknownOne) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "space\0mail\0--label\0angry_after_unknown\0";
    handle_message(f, msg);
    fclose(f);
    ANGRY_ASSERT_ALL("a command after an unknown one must not act on the active space",
                     strstr(buf, "unknown command 'mail'") != NULL,
                     space_manager_get_space_for_label(&g_space_manager, "angry_after_unknown") == NULL);
}

ANGRY_TEST(acceptsWholeNumbersForFractionalOptions) {
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    float duration = g_window_manager.window_opacity_duration;
    char whole[] = "config\0window_opacity_duration\0002\0", negative[] = "config\0window_opacity_duration\0-1.0\0", endless[] = "config\0window_opacity_duration\0inf\0";
    handle_message(f, whole);
    handle_message(f, negative);
    handle_message(f, endless);
    fclose(f);
    float result = g_window_manager.window_opacity_duration;
    g_window_manager.window_opacity_duration = duration;
    ANGRY_ASSERT_ALL("a duration must take a whole number, and refuse a negative or infinite one",
                     result == 2.0f,
                     strstr(buf, "'-1.0'") != NULL,
                     strstr(buf, "'inf'") != NULL);
}

ANGRY_TEST(escapesLabelsInJson) {
    char buf[2048] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    struct rule rule = { .label = "a\"b", .effects.scratchpad = "c\\d" };
    rule_serialize(f, &rule, 0);
    fclose(f);
    ANGRY_ASSERT_ALL("labels and scratchpad names must be escaped",
                     strstr(buf, "\"label\":\"a\\\"b\"") != NULL,
                     strstr(buf, "\"scratchpad\":\"c\\\\d\"") != NULL);
}

ANGRY_TEST(configuresFocusRestoreOnOffAndReportsIt)
{
    bool saved = g_space_manager.focus_restore;
    g_space_manager.focus_restore = false;

    char q0[64] = {0}, q1[64] = {0}, q2[64] = {0}, err[256] = {0}, sink[128] = {0};
    char query[] = "config\0focus_restore\0\0";
    char set_on[] = "config\0focus_restore\0on\0\0";
    char set_off[] = "config\0focus_restore\0off\0\0";
    char set_bad[] = "config\0focus_restore\0maybe\0\0";

    FILE *f;
    f = fmemopen(q0, sizeof(q0), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_on); fclose(f);
    bool enabled_on = g_space_manager.focus_restore;
    f = fmemopen(q1, sizeof(q1), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_off); fclose(f);
    bool enabled_off = g_space_manager.focus_restore;
    f = fmemopen(q2, sizeof(q2), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(err, sizeof(err), "w"); handle_message(f, set_bad); fclose(f);

    g_space_manager.focus_restore = saved;

    ANGRY_ASSERT_ALL("expected focus_restore to report off by default, toggle on/off, and reject unknown values",
                     strcmp(q0, "off\n") == 0,
                     enabled_on == true,
                     strcmp(q1, "on\n") == 0,
                     enabled_off == false,
                     strcmp(q2, "off\n") == 0,
                     strstr(err, "unknown value") != NULL);
}

ANGRY_TEST(configuresHiddenFloatFollowsSpaceOnOffAndReportsIt)
{
    bool saved = g_window_manager.hidden_float_follows_space;
    g_window_manager.hidden_float_follows_space = false;

    char q0[64] = {0}, q1[64] = {0}, q2[64] = {0}, err[256] = {0}, sink[128] = {0};
    char query[] = "config\0window_hidden_float_follows_space\0\0";
    char set_on[] = "config\0window_hidden_float_follows_space\0on\0\0";
    char set_off[] = "config\0window_hidden_float_follows_space\0off\0\0";
    char set_bad[] = "config\0window_hidden_float_follows_space\0maybe\0\0";

    FILE *f;
    f = fmemopen(q0, sizeof(q0), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_on); fclose(f);
    bool enabled_on = g_window_manager.hidden_float_follows_space;
    f = fmemopen(q1, sizeof(q1), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(sink, sizeof(sink), "w"); handle_message(f, set_off); fclose(f);
    bool enabled_off = g_window_manager.hidden_float_follows_space;
    f = fmemopen(q2, sizeof(q2), "w"); handle_message(f, query); fclose(f);
    f = fmemopen(err, sizeof(err), "w"); handle_message(f, set_bad); fclose(f);

    g_window_manager.hidden_float_follows_space = saved;

    ANGRY_ASSERT_ALL("expected window_hidden_float_follows_space to report off by default, toggle on/off, and reject unknown values",
                     strcmp(q0, "off\n") == 0,
                     enabled_on == true,
                     strcmp(q1, "on\n") == 0,
                     enabled_off == false,
                     strcmp(q2, "off\n") == 0,
                     strstr(err, "unknown value") != NULL);
}

ANGRY_TEST(parsesRuleSpecifyingIdentifierFilter)
{
    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "identifier=Settings\0manage=off\0\0";
    char *p = msg;
    struct token tok = get_token(&p);
    struct rule r = {0};
    bool ok = parse_rule(f, &p, &r, tok);
    bool flagged = rule_check_flag(&r, RULE_IDENTIFIER_VALID) && rule_check_flag(&r, RULE_IDENTIFIER_EXCLUDE) == false;
    bool stored = r.identifier && strcmp(r.identifier, "Settings") == 0;
    rule_destroy(&r);
    fclose(f);
    ANGRY_ASSERT_ALL("parse_rule failed to parse an identifier matcher", ok, flagged, stored);
}

ANGRY_TEST(deminimizesLastMinimizedWindowAndFocusesIt)
{
    struct application app = { .pid = getpid(), .name = "deminimize_app" };
    AXUIElementRef ref = AXUIElementCreateApplication(getpid());
    struct window win = { .id = 95201, .application = &app, .ref = ref };
    window_set_flag(&win, WINDOW_MINIMIZE);
    table_add(&g_window_manager.window, &win.id, &win);

    int saved_count = g_window_manager.minimized_window_count;
    uint32_t saved_stack[array_count(g_window_manager.minimized_window_stack)];
    memcpy(saved_stack, g_window_manager.minimized_window_stack, sizeof(saved_stack));
    window_manager_push_minimized_window(&g_window_manager, win.id);

    char buf[512] = {0};
    FILE *f = fmemopen(buf, sizeof(buf), "w");
    char msg[] = "window\0--deminimize\0last\0\0";
    handle_message(f, msg);
    fclose(f);

    bool deminimized = strcmp(g_mock_ax_bool_attribute, "AXMinimized") == 0 && !g_mock_ax_bool_value;
    bool focused = g_mock_front_process_wid == win.id;

    table_remove(&g_window_manager.window, &win.id);
    g_window_manager.minimized_window_count = saved_count;
    memcpy(g_window_manager.minimized_window_stack, saved_stack, sizeof(saved_stack));
    CFRelease(ref);

    ANGRY_ASSERT_ALL("expected --deminimize last to restore the most recently minimized window and focus it",
                     deminimized,
                     focused,
                     strstr(buf, "error") == NULL);
}
