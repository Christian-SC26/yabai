#ifndef RFS_H
#define RFS_H

//
// NOTE: real fullscreen. yabai loads src/osax/rfs_payload.m into an app with `sudo yabai --load-rfs <pid>`
// and talks to it over distributed notifications; see the payload for the commands.
//

#define RFS_CHANNEL_FMT "com.asmvik.yabai.rfs.%d"
#define RFS_LOADED_NOTIFICATION "com.asmvik.yabai.rfs.loaded"

// NOTE: zero means unset, so a rule or an app that says nothing falls back to the config.
enum rfs_bar
{
    RFS_BAR_UNSET = 0,
    RFS_BAR_HIDE  = 1,
    RFS_BAR_HOVER = 2,
    RFS_BAR_SHOW  = 3
};

enum rfs_state
{
    RFS_STATE_NONE,
    RFS_STATE_LOADING,
    RFS_STATE_LOADED,
    RFS_STATE_FAILED
};

enum rfs_new_window
{
    RFS_NEW_WINDOW_LEGACY = 0,
    RFS_NEW_WINDOW_SUSPEND,
    RFS_NEW_WINDOW_ABOVE
};

enum rfs_load_status
{
    RFS_LOAD_OK,
    RFS_LOAD_FAILED,
    RFS_LOAD_TIMEOUT,
    RFS_LOAD_START
};

struct rfs_load_result
{
    pid_t pid;
    uint64_t generation;
    int status; // enum rfs_load_status
};

enum rfs_support
{
    RFS_SUPPORT_UNKNOWN,
    RFS_SUPPORT_YES,
    RFS_SUPPORT_NO
};

enum rfs_check_status
{
    RFS_CHECK_OK,
    RFS_CHECK_NEEDS_AMFI_BYPASS,
    RFS_CHECK_ROSETTA,
    RFS_CHECK_NOT_A_BUNDLE
};

struct rfs_options
{
    int8_t menubar; // enum rfs_bar
    int8_t dock;    // enum rfs_bar
};

struct rfs_defaults
{
    int8_t menubar;  // enum rfs_bar
    int8_t dock;     // enum rfs_bar
    int8_t titlebar; // RULE_PROP_*, on shows the title bar
};

struct application;
struct window;
struct rule_effects;

extern struct rfs_defaults g_rfs_defaults;
extern enum rfs_new_window g_rfs_new_window;

int rfs_bar_from_string(char *value);
char *rfs_bar_to_string(int bar);
bool rfs_parse_pid(const char *target, pid_t *out_pid);
bool rfs_signing_allows_payload(uint32_t flags, bool amfi_bypass);
enum rfs_check_status rfs_classify_signing(uint32_t flags, bool is_rosetta, bool amfi_bypass, bool *has_library_validation);
int rfs_check_stream(FILE *out, FILE *err, const char *target);
int rfs_check(const char *target);
char *rfs_load(struct application *application);
char *rfs_toggle_window(struct window *window);
void rfs_did_load(pid_t pid);
void rfs_did_destroy_window(struct window *window);
void rfs_did_focus_window(struct window *window);
void rfs_did_create_window(struct window *window, uint64_t sid);
void rfs_did_leave_real_fullscreen(struct window *window);
void rfs_did_finish_load(struct rfs_load_result *result);
void rfs_apply_rule_effects(struct application *application, struct rule_effects *effects);
void rfs_recompute_rule_off(void);
void rfs_recompute_titlebars(void);
void rfs_apply_window_titlebar(struct window *window, int titlebar, bool one_shot);
void rfs_reconfigure_all(void);
void rfs_observe(void);

#endif
