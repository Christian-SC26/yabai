//
// NOTE: real fullscreen, loaded into an app by `yabai --load-rfs <pid>`. A port of RealFullScreen
// (rfs): a window is stretched across the whole display, menu bar and camera notch included, on the
// space it is on, and the app hides (or auto-hides) the menu bar and Dock while it has focus.
//
// The green button, ctrl+cmd+f and View > Enter Full Screen all go through -toggleFullScreen:, which
// is taken over only for windows this payload installed itself on; other windows keep the native
// behaviour. yabai talks to the payload over distributed notifications named after the pid of the
// app, carrying a short command as the object:
//
//     hello                     -> the payload answers with com.asmvik.yabai.rfs.loaded
//     configure <m> <d> <t>     -> menu bar and Dock (0 hide, 1 hover, 2 show), title bar (1 hide)
//     configure-window <w> <t>  -> title bar of one window (1 hide, default clears it), over the configured default
//     toggle <wid>              -> toggle real fullscreen for the window with that window number
//     disable                   -> stop installing, leave real fullscreen
//     enable                    -> install eligible windows again
//

#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>

#define RFS_CHANNEL_FORMAT @"com.asmvik.yabai.rfs.%d"
#define RFS_LOADED         @"com.asmvik.yabai.rfs.loaded"

enum rfs_bar_mode { RFS_BAR_HIDE = 0, RFS_BAR_HOVER = 1, RFS_BAR_SHOW = 2 };

@interface RFSSavedState : NSObject
@property NSRect frame;
@property NSSize minSize;
@property NSSize maxSize;
@property BOOL hasShadow;
@property BOOL isMovable;
@property NSWindowLevel level;
@property NSWindowStyleMask styleMask;
@property (strong) NSToolbar *toolbar;
@property BOOL hadToolbar;
@property BOOL toolbarWasVisible;
@property BOOL isTitlebarHidden;
@end
@implementation RFSSavedState
@end

@interface RFSRegistration : NSObject
@property (strong) RFSSavedState *saved;
@end
@implementation RFSRegistration
@end

static int g_menubar = RFS_BAR_HIDE;
static int g_dock = RFS_BAR_HIDE;
static bool g_hide_titlebar = false;
static bool g_auto_install = false;
static bool g_observers_installed = false;
static bool g_applying_locked_bounds = false;
static NSMapTable<NSWindow *, RFSRegistration *> *g_registrations;
static NSMutableDictionary<NSNumber *, NSNumber *> *g_window_titlebar;
static NSMutableSet<NSString *> *g_hooked;

static RFSRegistration *rfs_registration(NSWindow *window)
{
    return window ? [g_registrations objectForKey:window] : nil;
}

static bool rfs_is_installed(NSWindow *window) { return rfs_registration(window) != nil; }
static bool rfs_is_active(NSWindow *window)    { return rfs_registration(window).saved != nil; }
static bool rfs_titlebar_hidden(NSWindow *window) { return rfs_registration(window).saved.isTitlebarHidden; }

//
// NOTE: a window with an override (a titlebar rule matched it) keeps that value over the configured
// default; every other window follows the default.
//
static bool rfs_effective_titlebar_hidden(NSWindow *window)
{
    NSNumber *override = window ? [g_window_titlebar objectForKey:@((unsigned int) window.windowNumber)] : nil;
    return override ? override.boolValue : g_hide_titlebar;
}

//
// NOTE: a popover, menu or sheet of a window in real fullscreen keeps the menu bar and Dock hidden.
//
static bool rfs_belongs_to_active_window(NSWindow *window)
{
    for (NSWindow *current = window; current; current = current.parentWindow ? current.parentWindow : current.sheetParent) {
        if (rfs_is_active(current)) return true;
    }
    return false;
}

static bool rfs_is_eligible(NSWindow *window)
{
    NSWindowStyleMask mask = window.styleMask;
    return !(mask & NSWindowStyleMaskFullScreen) && (mask & NSWindowStyleMaskTitled) && (mask & NSWindowStyleMaskResizable) && (mask & NSWindowStyleMaskClosable) &&
           ![window isKindOfClass:[NSPanel class]] && window.level == NSNormalWindowLevel;
}

//
// NOTE: a window can be in native fullscreen although it is registered, such as one that macOS restores. It has to be able
// to leave it.
//
static bool rfs_can_toggle(NSWindow *window)
{
    return rfs_is_installed(window) && !(window.styleMask & NSWindowStyleMaskFullScreen);
}

//
// NOTE: AppKit throws when the menu bar is hidden without the Dock, or auto-hides without the Dock
// hidden or auto-hidden, so those pairs fall back to the closest valid one.
//
static NSApplicationPresentationOptions rfs_presentation_options(void)
{
    if (g_menubar == RFS_BAR_HIDE)  return NSApplicationPresentationHideMenuBar | NSApplicationPresentationHideDock;
    if (g_menubar == RFS_BAR_HOVER) {
        if (g_dock == RFS_BAR_HIDE) return NSApplicationPresentationAutoHideMenuBar | NSApplicationPresentationHideDock;
        return NSApplicationPresentationAutoHideMenuBar | NSApplicationPresentationAutoHideDock;
    }
    if (g_dock == RFS_BAR_HIDE)     return NSApplicationPresentationHideDock;
    if (g_dock == RFS_BAR_HOVER)    return NSApplicationPresentationAutoHideDock;
    return NSApplicationPresentationDefault;
}

static void rfs_sync_presentation_options(void)
{
    NSApplication *app = NSApp;
    if (!app) return;

    NSApplicationPresentationOptions desired = NSApplicationPresentationDefault;
    if (app.isActive) {
        NSWindow *key = app.keyWindow;
        if (rfs_belongs_to_active_window(key) || (!key && rfs_belongs_to_active_window(app.mainWindow))) {
            desired = rfs_presentation_options();
        }
    }

    // NOTE: the options of an application that sets its own, or is in native fullscreen, are left as they are.
    static bool is_ours;
    if (desired == NSApplicationPresentationDefault && !is_ours) return;

    if (app.presentationOptions != desired) {
        @try { app.presentationOptions = desired; } @catch (NSException *exception) {}
    }
    is_ours = desired != NSApplicationPresentationDefault;
}

static NSScreen *rfs_screen(NSWindow *window)
{
    if (window.screen) return window.screen;
    if (NSScreen.mainScreen) return NSScreen.mainScreen;
    return NSScreen.screens.firstObject;
}

static void rfs_keep_first_responder(NSWindow *window, void (^change)(void))
{
    NSResponder *responder = window.firstResponder;
    change();
    if (responder && responder != window && window.firstResponder != responder) {
        [window makeFirstResponder:responder];
    }
}

//
// NOTE: without .titled (and .fullSizeContentView) the title bar slot is gone, so the content and
// scroll view insets reach the top edge. Changing the style mask resets the first responder.
//
static void rfs_hide_titlebar(NSWindow *window)
{
    if (window.toolbar) window.toolbar.visible = NO;
    NSWindowStyleMask stripped = window.styleMask & ~(NSWindowStyleMaskTitled | NSWindowStyleMaskFullSizeContentView);
    if (window.styleMask != stripped) {
        rfs_keep_first_responder(window, ^{ window.styleMask = stripped; });
    }
    window.contentView.needsLayout = YES;
}

static void rfs_restore_titlebar(NSWindow *window, RFSSavedState *saved)
{
    if (window.styleMask != saved.styleMask) {
        rfs_keep_first_responder(window, ^{ window.styleMask = saved.styleMask; });
    }
    if (!window.toolbar && saved.toolbar) window.toolbar = saved.toolbar;
    if (saved.hadToolbar) window.toolbar.visible = saved.toolbarWasVisible;
    window.contentView.needsLayout = YES;
}

//
// NOTE: the size limits are opened so the frame can grow, then pinned to the frame so the edges can
// not be dragged. Removing .resizable would disable the green button instead.
//
static void rfs_apply_locked_frame(NSWindow *window, NSRect frame)
{
    if (g_applying_locked_bounds) return;
    g_applying_locked_bounds = true;
    window.minSize = NSZeroSize;
    window.maxSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    if (!NSEqualRects(window.frame, frame)) [window setFrame:frame display:YES animate:NO];
    window.minSize = frame.size;
    window.maxSize = frame.size;
    g_applying_locked_bounds = false;
}

static void rfs_enforce_active_bounds(NSWindow *window)
{
    if (g_applying_locked_bounds || !rfs_is_active(window)) return;
    NSScreen *screen = rfs_screen(window);
    if (!screen) return;

    NSRect frame = screen.frame;
    if (!NSEqualRects(window.frame, frame) || !NSEqualSizes(window.minSize, frame.size) || !NSEqualSizes(window.maxSize, frame.size)) {
        rfs_apply_locked_frame(window, frame);
    }
}

static void rfs_install(NSWindow *window);

static void rfs_enter(NSWindow *window)
{
    if (!rfs_is_eligible(window)) return;
    if (!rfs_is_installed(window)) rfs_install(window);
    RFSRegistration *registration = rfs_registration(window);
    if (!registration || registration.saved) return;

    NSScreen *screen = rfs_screen(window);
    if (!screen) return;

    RFSSavedState *saved = [RFSSavedState new];
    saved.frame = window.frame;
    saved.minSize = window.minSize;
    saved.maxSize = window.maxSize;
    saved.hasShadow = window.hasShadow;
    saved.isMovable = window.isMovable;
    saved.level = window.level;
    saved.styleMask = window.styleMask;
    saved.toolbar = window.toolbar;
    saved.hadToolbar = window.toolbar != nil;
    saved.toolbarWasVisible = window.toolbar.isVisible;
    saved.isTitlebarHidden = rfs_effective_titlebar_hidden(window);
    registration.saved = saved;

    window.hasShadow = NO;
    window.movable = NO;
    if (saved.isTitlebarHidden) rfs_hide_titlebar(window);

    // NOTE: the presentation options change first, so AppKit knows the menu bar is gone.
    rfs_sync_presentation_options();
    rfs_apply_locked_frame(window, screen.frame);

    if (saved.isTitlebarHidden && !window.isKeyWindow) {
        rfs_keep_first_responder(window, ^{ [window makeKeyAndOrderFront:nil]; });
    }
    [window resetCursorRects];

    // NOTE: once more on the next tick, in case a hosting view clamps the frame after the toolbar changed.
    __weak NSWindow *weak_window = window;
    dispatch_async(dispatch_get_main_queue(), ^{
        NSWindow *window = weak_window;
        RFSRegistration *registration = rfs_registration(window);
        if (!registration.saved) return;
        if (registration.saved.isTitlebarHidden) rfs_hide_titlebar(window);
        NSScreen *target = window.screen ? window.screen : screen;
        rfs_apply_locked_frame(window, target.frame);
        [window resetCursorRects];
        rfs_sync_presentation_options();
    });
}

static void rfs_exit(NSWindow *window)
{
    RFSRegistration *registration = rfs_registration(window);
    RFSSavedState *saved = registration.saved;
    if (!saved) return;
    registration.saved = nil;

    if (saved.isTitlebarHidden) rfs_restore_titlebar(window, saved);

    // NOTE: the size limits go back before the frame, so the pinned min size does not stop it shrinking.
    g_applying_locked_bounds = true;
    window.minSize = saved.minSize;
    window.maxSize = saved.maxSize;
    g_applying_locked_bounds = false;

    window.hasShadow = saved.hasShadow;
    window.movable = saved.isMovable;
    window.level = saved.level;
    [window setFrame:saved.frame display:YES animate:NO];
    [window resetCursorRects];

    rfs_sync_presentation_options();
}

static void rfs_toggle(NSWindow *window)
{
    if (rfs_is_active(window)) {
        rfs_exit(window);
    } else {
        rfs_enter(window);
    }
}

static void rfs_uninstall(NSWindow *window)
{
    if (rfs_is_active(window)) rfs_exit(window);
    [g_registrations removeObjectForKey:window];
    rfs_sync_presentation_options();
}

static void rfs_apply_titlebar(NSWindow *window, bool hide)
{
    RFSRegistration *registration = rfs_registration(window);
    RFSSavedState *saved = registration.saved;
    if (!saved) return;

    if (hide) {
        saved.isTitlebarHidden = YES;
        rfs_hide_titlebar(window);
    } else if (saved.isTitlebarHidden) {
        saved.isTitlebarHidden = NO;
        rfs_restore_titlebar(window, saved);
    }
}

static void rfs_apply_configuration(void)
{
    for (NSWindow *window in g_registrations.keyEnumerator.allObjects) {
        if (!rfs_is_active(window)) continue;
        rfs_apply_titlebar(window, rfs_effective_titlebar_hidden(window));
    }
    rfs_sync_presentation_options();
}

//
// NOTE: each selector is hooked once in the class that defines it (which can be a subclass that
// overrides it, such as the SwiftUI window class), and only if the type encoding matches.
//
static Method rfs_hook_target(Class cls, SEL selector, char encoding_prefix)
{
    Method method = class_getInstanceMethod(cls, selector);
    if (!method) return NULL;

    Class owner = cls, super_class;
    while ((super_class = class_getSuperclass(owner)) && class_getInstanceMethod(super_class, selector) == method) {
        owner = super_class;
    }

    if (encoding_prefix) {
        const char *encoding = method_getTypeEncoding(method);
        if (!encoding || encoding[0] != encoding_prefix) return NULL;
    }

    NSString *key = [NSString stringWithFormat:@"%p:%s", (__bridge void *) owner, sel_getName(selector)];
    if ([g_hooked containsObject:key]) return NULL;
    [g_hooked addObject:key];
    return method;
}

static void rfs_install_hooks(Class cls)
{
    Method method;

    SEL constrain_sel = @selector(constrainFrameRect:toScreen:);
    if ((method = rfs_hook_target(cls, constrain_sel, 0))) {
        NSRect (*original)(id, SEL, NSRect, NSScreen *) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^NSRect(NSWindow *window, NSRect rect, NSScreen *screen) {
            if (rfs_is_active(window)) {
                NSScreen *target = window.screen ? window.screen : (screen ? screen : NSScreen.mainScreen);
                return target ? target.frame : rect;
            }
            return original(window, constrain_sel, rect, screen);
        }));
    }

    SEL toggle_sel = @selector(toggleFullScreen:);
    if ((method = rfs_hook_target(cls, toggle_sel, 0))) {
        void (*original)(id, SEL, id) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^(NSWindow *window, id sender) {
            if (rfs_can_toggle(window)) {
                rfs_toggle(window);
            } else {
                original(window, toggle_sel, sender);
            }
        }));
    }

    // NOTE: layout passes (such as a SwiftUI min frame) must not unlock the edges while active.
    SEL size_sels[] = { @selector(setMinSize:), @selector(setMaxSize:) };
    for (int i = 0; i < 2; ++i) {
        SEL size_sel = size_sels[i];
        if ((method = rfs_hook_target(cls, size_sel, 0))) {
            void (*original)(id, SEL, NSSize) = (void *) method_getImplementation(method);
            method_setImplementation(method, imp_implementationWithBlock(^(NSWindow *window, NSSize size) {
                if (!g_applying_locked_bounds && rfs_is_active(window)) return;
                original(window, size_sel, size);
            }));
        }
    }

    // NOTE: without .titled AppKit refuses key and main status, which a window with its title bar hidden keeps.
    SEL focus_sels[] = { @selector(canBecomeKeyWindow), @selector(canBecomeMainWindow) };
    for (int i = 0; i < 2; ++i) {
        SEL focus_sel = focus_sels[i];
        if ((method = rfs_hook_target(cls, focus_sel, 0))) {
            BOOL (*original)(id, SEL) = (void *) method_getImplementation(method);
            method_setImplementation(method, imp_implementationWithBlock(^BOOL(NSWindow *window) {
                if (rfs_titlebar_hidden(window)) return YES;
                return original(window, focus_sel);
            }));
        }
    }

    SEL validate_sel = @selector(validateUserInterfaceItem:);
    if ((method = rfs_hook_target(cls, validate_sel, 0))) {
        BOOL (*original)(id, SEL, id) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^BOOL(NSWindow *window, id<NSValidatedUserInterfaceItem> item) {
            if ([item action] == toggle_sel && rfs_titlebar_hidden(window)) return YES;
            return original(window, validate_sel, item);
        }));
    }

    // NOTE: no edge resize cursors or resize tracking while active, with .resizable left in place.
    SEL edge_cursor_sel = NSSelectorFromString(@"_edgeResizingCursorUpdate:atLocation:");
    if ((method = rfs_hook_target(cls, edge_cursor_sel, 'B'))) {
        BOOL (*original)(id, SEL, id, NSPoint) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^BOOL(NSWindow *window, id event, NSPoint location) {
            if (rfs_is_active(window)) return NO;
            return original(window, edge_cursor_sel, event, location);
        }));
    }

    SEL resize_cursor_sel = NSSelectorFromString(@"_cursorForResizeDirection:");
    if ((method = rfs_hook_target(cls, resize_cursor_sel, '@'))) {
        id (*original)(id, SEL, NSInteger) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^id(NSWindow *window, NSInteger direction) {
            if (rfs_is_active(window)) return nil;
            return original(window, resize_cursor_sel, direction);
        }));
    }

    SEL resize_loop_sel = NSSelectorFromString(@"_attemptResizeUsingTrackingLoopWithEvent:");
    if ((method = rfs_hook_target(cls, resize_loop_sel, 'B'))) {
        BOOL (*original)(id, SEL, id) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^BOOL(NSWindow *window, id event) {
            if (rfs_is_active(window)) return NO;
            return original(window, resize_loop_sel, event);
        }));
    }
}

static void rfs_install_observers(void);

static void rfs_install(NSWindow *window)
{
    rfs_install_hooks([window class]);
    rfs_install_observers();
    if (rfs_is_installed(window)) return;

    if ((window.styleMask & NSWindowStyleMaskTitled) && !(window.collectionBehavior & NSWindowCollectionBehaviorFullScreenPrimary)) {
        window.collectionBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;
    }
    [g_registrations setObject:[RFSRegistration new] forKey:window];
}

static void rfs_install_if_eligible(NSWindow *window)
{
    if (g_auto_install && window && rfs_is_eligible(window)) rfs_install(window);
}

static void rfs_install_observers(void)
{
    if (g_observers_installed) return;
    g_observers_installed = true;

    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    NSOperationQueue *main = [NSOperationQueue mainQueue];

    [center addObserverForName:NSApplicationDidBecomeActiveNotification object:nil queue:main usingBlock:^(NSNotification *note) {
        rfs_sync_presentation_options();
    }];
    [center addObserverForName:NSApplicationDidResignActiveNotification object:nil queue:main usingBlock:^(NSNotification *note) {
        rfs_sync_presentation_options();
    }];
    for (NSNotificationName name in @[NSWindowDidBecomeKeyNotification, NSWindowDidBecomeMainNotification]) {
        [center addObserverForName:name object:nil queue:main usingBlock:^(NSNotification *note) {
            rfs_install_if_eligible(note.object);
            rfs_sync_presentation_options();
        }];
    }
    [center addObserverForName:NSWindowWillCloseNotification object:nil queue:main usingBlock:^(NSNotification *note) {
        NSWindow *window = note.object;
        if (window) [g_window_titlebar removeObjectForKey:@((unsigned int) window.windowNumber)];
        rfs_uninstall(window);
    }];
    for (NSNotificationName name in @[NSWindowDidResizeNotification, NSWindowDidMoveNotification]) {
        [center addObserverForName:name object:nil queue:main usingBlock:^(NSNotification *note) {
            rfs_enforce_active_bounds(note.object);
        }];
    }
    [center addObserverForName:NSApplicationDidChangeScreenParametersNotification object:nil queue:main usingBlock:^(NSNotification *note) {
        for (NSWindow *window in g_registrations.keyEnumerator.allObjects) {
            if (!rfs_is_active(window)) continue;
            NSScreen *screen = rfs_screen(window);
            if (screen) rfs_apply_locked_frame(window, screen.frame);
        }
    }];

    // NOTE: ctrl+cmd+f by key code, so it works on any keyboard layout and while the menu bar is hidden.
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent *(NSEvent *event) {
        NSEventModifierFlags relevant = NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption | NSEventModifierFlagShift;
        if (event.keyCode != 3 || (event.modifierFlags & relevant) != (NSEventModifierFlagControl | NSEventModifierFlagCommand)) return event;

        NSWindow *window = event.window ? event.window : (NSApp.keyWindow ? NSApp.keyWindow : NSApp.mainWindow);
        if (!rfs_can_toggle(window)) return event;

        rfs_toggle(window);
        return nil;
    }];
}

//
// NOTE: windows that are ordered in later are picked up as they appear.
//
static void rfs_install_visibility_hooks(void)
{
    SEL sels[] = { @selector(makeKeyAndOrderFront:), @selector(orderFront:) };
    for (int i = 0; i < 2; ++i) {
        SEL sel = sels[i];
        Method method = rfs_hook_target([NSWindow class], sel, 0);
        if (!method) continue;

        void (*original)(id, SEL, id) = (void *) method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^(NSWindow *window, id sender) {
            original(window, sel, sender);
            rfs_install_if_eligible(window);
        }));
    }
}

static void rfs_handle_command(NSString *command)
{
    NSArray<NSString *> *parts = [command componentsSeparatedByString:@" "];
    if (!parts.count) return;

    if ([parts[0] isEqualToString:@"hello"]) {
        [[NSDistributedNotificationCenter defaultCenter] postNotificationName:RFS_LOADED object:[NSString stringWithFormat:@"%d", getpid()] userInfo:nil deliverImmediately:YES];
    } else if ([parts[0] isEqualToString:@"configure"] && parts.count == 4) {
        g_menubar = parts[1].intValue;
        g_dock = parts[2].intValue;
        g_hide_titlebar = parts[3].intValue != 0;
        rfs_apply_configuration();
    } else if ([parts[0] isEqualToString:@"configure-window"] && parts.count == 3) {
        unsigned int wid = (unsigned int) parts[1].longLongValue;
        bool clear = [parts[2] isEqualToString:@"default"];
        if (clear) [g_window_titlebar removeObjectForKey:@(wid)];
        else [g_window_titlebar setObject:@(parts[2].intValue != 0) forKey:@(wid)];
        for (NSWindow *window in NSApp.windows) {
            if ((unsigned int) window.windowNumber != wid) continue;
            rfs_apply_titlebar(window, clear ? rfs_effective_titlebar_hidden(window) : parts[2].intValue != 0);
            break;
        }
    } else if ([parts[0] isEqualToString:@"toggle"] && parts.count == 2) {
        if (!g_auto_install) return;
        unsigned int wid = (unsigned int) parts[1].longLongValue;
        for (NSWindow *window in NSApp.windows) {
            if ((unsigned int) window.windowNumber != wid) continue;
            if (!(window.styleMask & NSWindowStyleMaskFullScreen)) rfs_toggle(window);
            break;
        }
    } else if ([parts[0] isEqualToString:@"disable"] && parts.count == 1) {
        g_auto_install = false;
        for (NSWindow *window in g_registrations.keyEnumerator.allObjects) rfs_uninstall(window);
    } else if ([parts[0] isEqualToString:@"enable"] && parts.count == 1) {
        g_auto_install = true;
        for (NSWindow *window in NSApp.windows) rfs_install_if_eligible(window);
    }
}

__attribute__((constructor))
static void rfs_payload_load(void)
{
    dispatch_async(dispatch_get_main_queue(), ^{
        static bool loaded = false;
        if (loaded || !NSApp) return;
        loaded = true;

        g_registrations = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsWeakMemory | NSPointerFunctionsObjectPointerPersonality
                                                valueOptions:NSPointerFunctionsStrongMemory];
        g_window_titlebar = [NSMutableDictionary dictionary];
        g_hooked = [NSMutableSet set];

        NSString *channel = [NSString stringWithFormat:RFS_CHANNEL_FORMAT, getpid()];
        [[NSDistributedNotificationCenter defaultCenter] addObserverForName:channel object:nil queue:[NSOperationQueue mainQueue] usingBlock:^(NSNotification *note) {
            if ([note.object isKindOfClass:[NSString class]]) rfs_handle_command(note.object);
        }];

        g_auto_install = true;
        rfs_install_visibility_hooks();
        rfs_install_observers();
        for (NSWindow *window in NSApp.windows) rfs_install_if_eligible(window);

        rfs_handle_command(@"hello");
    });
}
