#include <Foundation/Foundation.h>

#include <mach-o/getsect.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_map.h>
#include <mach/vm_page_size.h>
#include <objc/message.h>
#include <objc/runtime.h>

#include <CoreGraphics/CoreGraphics.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/un.h>
#include <unistd.h>
#include <netdb.h>
#include <dlfcn.h>

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "common.h"

#ifdef __x86_64__
#include "x64_payload.m"
#elif __arm64__
#include "arm64_payload.m"
#include <ptrauth.h>
#endif

#define HASHTABLE_IMPLEMENTATION
#include "../misc/hashtable.h"
#undef HASHTABLE_IMPLEMENTATION

#define page_align(addr) (vm_address_t)((uintptr_t)(addr) & (~(vm_page_size - 1)))
#define unpack(v) memcpy(&v, message, sizeof(v)); message += sizeof(v)

//
// NOTE: never unpack past the bytes actually received. A handler checks that the
// fixed part of its message arrived, and reads the entries of a list only as far
// as those bytes go, whatever the count in the message says.
//
#define has_bytes(n) ((size_t)(end - message) >= (size_t)(n))
#define lerp(a, t, b) (((1.0-t)*a) + (t*b))

extern int SLSMainConnectionID(void);
extern CGError SLSGetConnectionPSN(int cid, ProcessSerialNumber *psn);
extern CGError SLSGetWindowAlpha(int cid, uint32_t wid, float *alpha);
extern CGError SLSSetWindowAlpha(int cid, uint32_t wid, float alpha);
extern OSStatus SLSMoveWindowWithGroup(int cid, uint32_t wid, CGPoint *point);
extern CGError SLSReassociateWindowsSpacesByGeometry(int cid, CFArrayRef window_list);
extern CGError SLSGetWindowOwner(int cid, uint32_t wid, int *window_cid);
extern CGError SLSSetWindowTags(int cid, uint32_t wid, uint64_t *tags, size_t tag_size);
extern CGError SLSClearWindowTags(int cid, uint32_t wid, uint64_t *tags, size_t tag_size);
extern CGError SLSGetWindowBounds(int cid, uint32_t wid, CGRect *frame);
extern CGError SLSGetWindowTransform(int cid, uint32_t wid, CGAffineTransform *t);
extern CGError SLSSetWindowTransform(int cid, uint32_t wid, CGAffineTransform t);
extern CGError SLSOrderWindow(int cid, uint32_t wid, int order, uint32_t rel_wid);
extern void SLSManagedDisplaySetCurrentSpace(int cid, CFStringRef display_ref, uint64_t sid);
extern uint64_t SLSManagedDisplayGetCurrentSpace(int cid, CFStringRef display_ref);
extern CFStringRef SLSCopyManagedDisplayForSpace(int cid, uint64_t sid);
extern void SLSMoveWindowsToManagedSpace(int cid, CFArrayRef window_list, uint64_t sid);
extern void SLSShowSpaces(int cid, CFArrayRef space_list);
extern void SLSHideSpaces(int cid, CFArrayRef space_list);
extern CFArrayRef SLSCopyManagedDisplaySpaces(int cid);
extern CGError SLSMoveManagedSpaceToDisplayIndex(int cid, uint64_t sid, CFStringRef display_ref, int index);
extern CFTypeRef SLSTransactionCreate(int cid);
extern CGError SLSTransactionCommit(CFTypeRef transaction, int synchronous);
extern CGDirectDisplayID CGDisplayGetDisplayIDFromUUID(CFUUIDRef uuid);
extern CGError SLSTransactionAddWindowToSpace(CFTypeRef transaction, uint32_t wid, uint64_t sid);
extern CGError SLSTransactionRemoveWindowFromSpace(CFTypeRef transaction, uint32_t wid, uint64_t sid);
extern CGError SLSTransactionSetSpaceAbsoluteLevel(CFTypeRef transaction, uint64_t sid, int level);
extern CFArrayRef SLSCopyWindowsWithOptionsAndTags(int cid, uint32_t owner, CFArrayRef spaces, uint32_t options, uint64_t *set_tags, uint64_t *clear_tags);
extern uint64_t SLSSpaceCreate(int cid, int flags, CFDictionaryRef options);
extern CGError SLSTransactionShowSpace(CFTypeRef transaction, uint64_t sid);
extern CGError SLSTransactionHideSpace(CFTypeRef transaction, uint64_t sid);
extern CGError SLSTransactionSetSpaceTransform(CFTypeRef transaction, uint64_t sid, int options, CGAffineTransform transform);
extern CGError SLSTransactionSetSpaceShape(CFTypeRef transaction, uint64_t sid, CFTypeRef region);
extern CFTypeRef CGRegionCreateWithRect(CGRect rect);
extern CGError SLSGetWindowLevel(int cid, uint32_t wid, int *level);
extern CGError SLSTransactionSetSpaceAlpha(CFTypeRef transaction, uint64_t sid, float alpha);
extern CGError SLSTransactionMoveWindowWithGroup(CFTypeRef transaction, uint32_t wid, CGPoint point);
extern CGError SLSTransactionOrderWindowGroup(CFTypeRef transaction, uint32_t wid, int order, uint32_t rel_wid);
extern CGError SLSTransactionSetWindowSystemAlpha(CFTypeRef transaction, uint32_t wid, float alpha);
extern CGError SLSSetWindowSubLevel(int cid, uint32_t wid, int level);

struct window_fade_context
{
    pthread_t thread;
    uint32_t wid;
    volatile float alpha;
    volatile float duration;
    volatile bool skip;
};

pthread_mutex_t window_fade_lock;
struct table window_fade_table;

static id dock_spaces;
static id dp_desktop_picture_manager;
static uint64_t add_space_fp;
static uint64_t remove_space_fp;
static uint64_t move_space_fp;
static uint64_t set_front_window_fp;
static uint64_t animation_time_addr;
static bool sls_space_move;
static bool macOSSequoia;

static pthread_t daemon_thread;
static int daemon_sockfd;

static void dump_class_info(Class c)
{
    const char *name = class_getName(c);
    unsigned int count = 0;

    Ivar *ivar_list = class_copyIvarList(c, &count);
    for (int i = 0; i < count; i++) {
        Ivar ivar = ivar_list[i];
        const char *ivar_name = ivar_getName(ivar);
        NSLog(@"%s ivar: %s", name, ivar_name);
    }
    if (ivar_list) free(ivar_list);

    objc_property_t *property_list = class_copyPropertyList(c, &count);
    for (int i = 0; i < count; i++) {
        objc_property_t property = property_list[i];
        const char *prop_name = property_getName(property);
        NSLog(@"%s property: %s", name, prop_name);
    }
    if (property_list) free(property_list);

    Method *method_list = class_copyMethodList(c, &count);
    for (int i = 0; i < count; i++) {
        Method method = method_list[i];
        const char *method_name = sel_getName(method_getName(method));
        NSLog(@"%s method: %s", name, method_name);
    }
    if (method_list) free(method_list);
}

static Class dump_class_info_by_name(const char *name)
{
    Class c = objc_getClass(name);
    if (c != nil) {
        dump_class_info(c);
    }
    return c;
}

static uint64_t static_base_address(void)
{
    const struct segment_command_64 *command = getsegbyname("__TEXT");
    uint64_t addr = command->vmaddr;
    return addr;
}

static uint64_t image_slide(void)
{
    char path[1024];
    uint32_t size = sizeof(path);

    if (_NSGetExecutablePath(path, &size) != 0) {
        return -1;
    }

    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        if (strcmp(_dyld_get_image_name(i), path) == 0) {
            return _dyld_get_image_vmaddr_slide(i);
        }
    }

    return 0;
}

static uint64_t hex_find_seq(uint64_t baddr, const char *c_pattern, uint64_t end)
{
    if (!baddr || !c_pattern || baddr >= end) return 0;

    uint64_t addr = baddr;
    uint64_t pattern_length = (strlen(c_pattern) + 1) / 3;
    if (end - baddr < pattern_length) return 0;
    uint64_t last = end - pattern_length;
    char buffer_a[pattern_length];
    char buffer_b[pattern_length];
    memset(buffer_a, 0, sizeof(buffer_a));
    memset(buffer_b, 0, sizeof(buffer_b));

    char *pattern = (char *) c_pattern + 1;
    for (int i = 0; i < pattern_length; ++i) {
        char c = pattern[-1];
        if (c == '?') {
            buffer_b[i] = 1;
        } else {
            int temp = c <= '9' ? 0 : 9;
            temp = (temp + c) << 0x4;
            c = pattern[0];
            int temp2 = c <= '9' ? 0xd0 : 0xc9;
            buffer_a[i] = temp2 + c + temp;
        }
        pattern += 3;
    }

loop:
    for (int counter = 0; counter < pattern_length; ++counter) {
        if ((buffer_b[counter] == 0) && (((char *)addr)[counter] != buffer_a[counter])) {
            addr = (uint64_t)((char *)addr + 1);
            if (addr - baddr < 0x1286a0 && addr <= last) {
                goto loop;
            } else {
                return 0;
            }
        }
    }

    return addr;
}

#if __arm64__
uint64_t decode_adrp_add(uint64_t addr, uint64_t offset)
{
    uint32_t adrp_instr = *(uint32_t *) addr;

    uint32_t immlo = (0x60000000 & adrp_instr) >> 29;
    uint32_t immhi = (0xffffe0 & adrp_instr) >> 3;

    int32_t value = (immhi | immlo) << 12;
    int64_t value_64 = value;

    uint32_t add_instr = *(uint32_t *) (addr + 4);
    uint64_t imm12 = (add_instr & 0x3ffc00) >> 10;

    if (add_instr & 0xc00000) {
        imm12 <<= 12;
    }

    return (offset & 0xfffffffffffff000) + value_64 + imm12;
}
#endif

static bool verify_os_version(NSOperatingSystemVersion os_version)
{
    NSLog(@"[yabai-sa] checking for macOS %ld.%ld.%ld compatibility!", os_version.majorVersion, os_version.minorVersion, os_version.patchVersion);

#ifdef __x86_64__
    if (os_version.majorVersion == 11) {
        return true; // Big Sur 11.0
    } else if (os_version.majorVersion == 12) {
        return true; // Monterey 12.0
    } else if (os_version.majorVersion == 13) {
        return true; // Ventura 13.0
    } else if (os_version.majorVersion == 14) {
        return true; // Sonoma 14.0
    } else if (os_version.majorVersion == 15) {
        macOSSequoia = true;
        return true; // Sequoia 15.0
    } else if (os_version.majorVersion == 26) {

        NSLog(@"[yabai-sa] Detected Tahoe Preview... flagging 'macOSSequoia=true.'");
        macOSSequoia = true;
        return true; // Tahoe preview
    } else if (os_version.majorVersion == 27) {

        NSLog(@"[yabai-sa] Detected Golden Gate... flagging 'macOSSequoia=true.'");
        macOSSequoia = true;
        return true; // Golden Gate
    }

    NSLog(@"[yabai-sa] spaces functionality is only supported on macOS Big Sur 11.0.0+, Monterey 12.0.0+, Ventura 13.0.0+, Sonoma 14.0.0+, Sequoia 15.0, Tahoe 26.0, and Golden Gate 27.0");
#elif __arm64__
    if (os_version.majorVersion == 12) {
        return true; // Monterey 12.0
    } else if (os_version.majorVersion == 13) {
        return true; // Ventura 13.0
    } else if (os_version.majorVersion == 14) {
        return true; // Sonoma 14.0
    } else if (os_version.majorVersion == 15) {
        macOSSequoia = true;
        return true; // Sequoia 15.0
    } else if (os_version.majorVersion == 26) {

        NSLog(@"[yabai-sa] Detected Tahoe Preview... flagging 'macOSSequoia=true.'");
        macOSSequoia = true;
        return true; // Tahoe preview
    } else if (os_version.majorVersion == 27) {

        NSLog(@"[yabai-sa] Detected Golden Gate... flagging 'macOSSequoia=true.'");
        macOSSequoia = true;
        return true; // Golden Gate
    }

    NSLog(@"[yabai-sa] spaces functionality is only supported on macOS Monterey 12.0.0+, Ventura 13.0.0+, Sonoma 14.0.0+, Sequoia 15.0, Tahoe 26.0, and Golden Gate 27.0");
#endif

    return false;
}

static void init_instances()
{
    NSOperatingSystemVersion os_version = [[NSProcessInfo processInfo] operatingSystemVersion];
    if (!verify_os_version(os_version)) return;

    uint64_t slide = image_slide();
    const struct section_64 *text = getsectbyname("__TEXT", "__text");
    if (!text) {
        NSLog(@"[yabai-sa] could not locate __TEXT,__text section! spaces functionality will not work!");
        return;
    }
    uint64_t text_end = text->addr + slide + text->size;
    uint64_t baseaddr = static_base_address() + slide;

    uint64_t dock_spaces_addr = hex_find_seq(baseaddr + get_dock_spaces_offset(os_version), get_dock_spaces_pattern(os_version), text_end);
    if (dock_spaces_addr == 0) {
        dock_spaces = nil;
        NSLog(@"[yabai-sa] could not locate pointer to dock.spaces! spaces functionality will not work!");
    } else {
#ifdef __x86_64__
        uint32_t dock_spaces_offset = *(int32_t *)dock_spaces_addr;
        NSLog(@"[yabai-sa] (0x%llx) dock.spaces found at address 0x%llX (0x%llx)", baseaddr, dock_spaces_addr, dock_spaces_addr - baseaddr);
        dock_spaces = [(*(id *)(dock_spaces_addr + dock_spaces_offset + 0x4)) retain];
#elif __arm64__
        uint64_t dock_spaces_offset = decode_adrp_add(dock_spaces_addr, dock_spaces_addr - baseaddr);
        NSLog(@"[yabai-sa] (0x%llx) dock.spaces found at address 0x%llX (0x%llx)", baseaddr, dock_spaces_offset, dock_spaces_offset - baseaddr);
        dock_spaces = [(*(id *)(baseaddr + dock_spaces_offset)) retain];
#endif
    }

    uint64_t dppm_addr = hex_find_seq(baseaddr + get_dppm_offset(os_version), get_dppm_pattern(os_version), text_end);
    if (dppm_addr == 0) {
        dp_desktop_picture_manager = nil;
        NSLog(@"[yabai-sa] could not locate pointer to dppm! moving spaces will not work!");
    } else {
#ifdef __x86_64__
        uint32_t dppm_offset = *(int32_t *)dppm_addr;
        NSLog(@"[yabai-sa] (0x%llx) dppm found at address 0x%llX (0x%llx)", baseaddr, dppm_addr, dppm_addr - baseaddr);
        dp_desktop_picture_manager = [(*(id *)(dppm_addr + dppm_offset + 0x4)) retain];
#elif __arm64__
        uint64_t dppm_offset = decode_adrp_add(dppm_addr, dppm_addr - baseaddr);
        NSLog(@"[yabai-sa] (0x%llx) dppm found at address 0x%llX (0x%llx)", baseaddr, dppm_offset, dppm_offset - baseaddr);
        dp_desktop_picture_manager = [(*(id *)(baseaddr + dppm_offset)) retain];
#endif

        //
        // @hack
        //
        // NOTE(asmvik): For whatever reason, in Sonoma, DPDesktopPictureManager is initialized and swapped
        // to an alternate storage location instead of where it used to be stored in previous macOS versions..
        //
        // This alternate storage location resides 8-bytes before the usual location, so we simply do
        // the subtract to arrive at the correct location in cases where the usual location is null.
        //

#ifdef __x86_64__
        if (dp_desktop_picture_manager == nil) {
            dp_desktop_picture_manager = [(*(id *)(dppm_addr + dppm_offset + 0x4 - 0x8)) retain];
        }
#elif __arm64__
        if (dp_desktop_picture_manager == nil) {
            dp_desktop_picture_manager = [(*(id *)(baseaddr + dppm_offset - 0x8)) retain];
        }
#endif
    }

    uint64_t add_space_addr = hex_find_seq(baseaddr + get_add_space_offset(os_version), get_add_space_pattern(os_version), text_end);
    if (add_space_addr == 0x0) {
        NSLog(@"[yabai-sa] failed to get pointer to addSpace function..");
        add_space_fp = 0;
    } else {
        NSLog(@"[yabai-sa] (0x%llx) addSpace found at address 0x%llX (0x%llx)", baseaddr, add_space_addr, add_space_addr - baseaddr);
#ifdef __x86_64__
        add_space_fp = add_space_addr;
#elif __arm64__
        add_space_fp = (uint64_t) ptrauth_sign_unauthenticated((void *) add_space_addr, ptrauth_key_asia, 0);
#endif
    }

    uint64_t remove_space_addr = hex_find_seq(baseaddr + get_remove_space_offset(os_version), get_remove_space_pattern(os_version), text_end);
    if (remove_space_addr == 0x0) {
        NSLog(@"[yabai-sa] failed to get pointer to removeSpace function..");
        remove_space_fp = 0;
    } else {
        NSLog(@"[yabai-sa] (0x%llx) removeSpace found at address 0x%llX (0x%llx)", baseaddr, remove_space_addr, remove_space_addr - baseaddr);
#ifdef __x86_64__
        remove_space_fp = remove_space_addr;
#elif __arm64__
        remove_space_fp = (uint64_t) ptrauth_sign_unauthenticated((void *) remove_space_addr, ptrauth_key_asia, 0);
#endif
    }

    uint64_t move_space_addr = hex_find_seq(baseaddr + get_move_space_offset(os_version), get_move_space_pattern(os_version), text_end);
    if (move_space_addr == 0x0) {
        NSLog(@"[yabai-sa] failed to get pointer to moveSpace function..");
        move_space_fp = 0;
    } else {
        NSLog(@"[yabai-sa] (0x%llx) moveSpace found at address 0x%llX (0x%llx)", baseaddr, move_space_addr, move_space_addr - baseaddr);
#ifdef __x86_64__
        move_space_fp = move_space_addr;
#elif __arm64__
        move_space_fp = (uint64_t) ptrauth_sign_unauthenticated((void *) move_space_addr, ptrauth_key_asia, 0);
#endif
    }

    uint64_t set_front_window_addr = hex_find_seq(baseaddr + get_set_front_window_offset(os_version), get_set_front_window_pattern(os_version), text_end);
    if (set_front_window_addr == 0x0) {
        NSLog(@"[yabai-sa] failed to get pointer to setFrontWindow function..");
        set_front_window_fp = 0;
    } else {
        NSLog(@"[yabai-sa] (0x%llx) setFrontWindow found at address 0x%llX (0x%llx)", baseaddr, set_front_window_addr, set_front_window_addr - baseaddr);
#ifdef __x86_64__
        set_front_window_fp = set_front_window_addr;
#elif __arm64__
        set_front_window_fp = (uint64_t) ptrauth_sign_unauthenticated((void *) set_front_window_addr, ptrauth_key_asia, 0);
#endif
    }

    //
    // NOTE: macOS 27.2 no longer has the Dock function (and desktop picture manager) we used to move spaces.
    // The Dock keeps its own space list in sync with the WindowServer, so we can move the space there directly.
    //

    bool is_macos_27_2 = os_version.majorVersion > 27 || (os_version.majorVersion == 27 && os_version.minorVersion >= 2);
    sls_space_move = is_macos_27_2 && dock_spaces != nil && move_space_fp == 0;
    if (sls_space_move) NSLog(@"[yabai-sa] moving spaces through the WindowServer..");

    animation_time_addr = hex_find_seq(baseaddr + get_fix_animation_offset(os_version), get_fix_animation_pattern(os_version), text_end);
    if (animation_time_addr == 0x0) {
        NSLog(@"[yabai-sa] failed to get pointer to animation-time..");
    } else {
        NSLog(@"[yabai-sa] (0x%llx) animation_time_addr found at address 0x%llX (0x%llx)", baseaddr, animation_time_addr, animation_time_addr - baseaddr);
        if (vm_protect(mach_task_self(), page_align(animation_time_addr), vm_page_size, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) == KERN_SUCCESS) {
#ifdef __x86_64__
            *(uint64_t *) animation_time_addr = 0x660fefc0660fefc0;
#elif __arm64__
            *(uint32_t *) animation_time_addr = 0x2f00e400;
#endif
            vm_protect(mach_task_self(), page_align(animation_time_addr), vm_page_size, 0, VM_PROT_READ | VM_PROT_EXECUTE);
        } else {
            NSLog(@"[yabai-sa] animation_time_addr vm_protect failed; unable to patch instruction!");
        }
    }
}

static inline id get_ivar_value(id instance, const char *name)
{
    id result = nil;
    object_getInstanceVariable(instance, name, (void **) &result);
    return result;
}

static inline void set_ivar_value(id instance, const char *name, id value)
{
    object_setInstanceVariable(instance, name, value);
}

static inline uint64_t get_space_id(id space)
{
    return ((uint64_t (*)(id, SEL)) objc_msgSend)(space, @selector(spid));
}

static inline id space_for_display_with_id(CFStringRef display_uuid, uint64_t space_id)
{
    if (!display_uuid) return nil;
    NSArray *spaces_for_display = ((NSArray *(*)(id, SEL, CFStringRef)) objc_msgSend)(dock_spaces, @selector(spacesForDisplay:), display_uuid);
    for (id space in spaces_for_display) {
        if (space_id == get_space_id(space)) {
            return space;
        }
    }
    return nil;
}

static inline id get_current_space_for_display_space(id display_space)
{
    id space = get_ivar_value(display_space, "_currentSpace");
    if (space == nil && [display_space respondsToSelector:@selector(currentSpace)]) {
        space = ((id (*)(id, SEL)) objc_msgSend)(display_space, @selector(currentSpace));
    }
    return space;
}

static inline id current_space_for_display(CFStringRef display_uuid, uint64_t space_id)
{
    SEL selector = macOSSequoia ? @selector(currentSpaceForDisplayUUID:) : @selector(currentSpaceforDisplayUUID:);
    if ([dock_spaces respondsToSelector:selector]) {
        return ((id (*)(id, SEL, CFStringRef)) objc_msgSend)(dock_spaces, selector, display_uuid);
    }

    //
    // NOTE: macOS 27.2 replaced currentSpaceForDisplayUUID: with currentSpaceForDisplay:,
    // which takes a CGDirectDisplayID instead of the display uuid string.
    //

    if ([dock_spaces respondsToSelector:@selector(displayForSPID:)] &&
        [dock_spaces respondsToSelector:@selector(currentSpaceForDisplay:)]) {
        uint32_t display_id = ((uint32_t (*)(id, SEL, uint64_t)) objc_msgSend)(dock_spaces, @selector(displayForSPID:), space_id);
        return ((id (*)(id, SEL, uint32_t)) objc_msgSend)(dock_spaces, @selector(currentSpaceForDisplay:), display_id);
    }

    return nil;
}

static inline id display_space_for_display_uuid(CFStringRef display_uuid)
{
    if (!display_uuid) return nil;
    NSArray *display_spaces = get_ivar_value(dock_spaces, "_displaySpaces");
    if (display_spaces != nil) {
        for (id display_space in display_spaces) {
            CFStringRef uuid = (CFStringRef) get_ivar_value(display_space, "_displayUUID");
            if (uuid != NULL && CFEqual(uuid, display_uuid)) {
                return display_space;
            }
            id display_source_space = get_current_space_for_display_space(display_space);
            uint64_t sid = get_space_id(display_source_space);
            uuid = SLSCopyManagedDisplayForSpace(SLSMainConnectionID(), sid);
            if (uuid != NULL) {
                bool match = CFEqual(uuid, display_uuid);
                CFRelease(uuid);
                if (match) {
                    return display_space;
                }
            }
        }
    }

    return nil;
}

static inline id display_space_for_space_with_id(uint64_t space_id)
{
    NSArray *display_spaces = get_ivar_value(dock_spaces, "_displaySpaces");
    if (display_spaces != nil) {
        for (id display_space in display_spaces) {
            id display_source_space = get_current_space_for_display_space(display_space);
            if (get_space_id(display_source_space) == space_id) {
                return display_space;
            }
        }
    }
    return nil;
}


static int managed_space_index(CFArrayRef display_spaces_ref, CFStringRef display_uuid, uint64_t sid)
{
    int display_spaces_count = CFArrayGetCount(display_spaces_ref);
    for (int i = 0; i < display_spaces_count; ++i) {
        CFDictionaryRef display_ref = CFArrayGetValueAtIndex(display_spaces_ref, i);
        CFStringRef identifier = CFDictionaryGetValue(display_ref, CFSTR("Display Identifier"));
        if (!identifier || !CFEqual(identifier, display_uuid)) continue;

        CFArrayRef spaces_ref = CFDictionaryGetValue(display_ref, CFSTR("Spaces"));
        int spaces_count = CFArrayGetCount(spaces_ref);
        for (int j = 0; j < spaces_count; ++j) {
            CFDictionaryRef space_ref = CFArrayGetValueAtIndex(spaces_ref, j);
            CFNumberRef sid_ref = CFDictionaryGetValue(space_ref, CFSTR("ManagedSpaceID"));
            if (!sid_ref) sid_ref = CFDictionaryGetValue(space_ref, CFSTR("id64"));
            if (!sid_ref) continue;

            uint64_t result = 0;
            CFNumberGetValue(sid_ref, CFNumberGetType(sid_ref), &result);
            if (result == sid) return j;
        }
    }

    return -1;
}

static bool sls_move_space_after_space(uint64_t source_space_id, uint64_t dest_space_id, CFStringRef dest_display_uuid)
{
    CFArrayRef display_spaces_ref = SLSCopyManagedDisplaySpaces(SLSMainConnectionID());
    if (!display_spaces_ref) return false;

    int dest_index = managed_space_index(display_spaces_ref, dest_display_uuid, dest_space_id);
    int source_index = managed_space_index(display_spaces_ref, dest_display_uuid, source_space_id);
    CFRelease(display_spaces_ref);
    if (dest_index == -1) return false;

    //
    // NOTE: The index is the final position of the space on the destination display.
    // Removing a space that sits before the destination shifts the destination down by one.
    //

    int index = (source_index != -1 && source_index < dest_index) ? dest_index : dest_index + 1;
    return SLSMoveManagedSpaceToDisplayIndex(SLSMainConnectionID(), source_space_id, dest_display_uuid, index) == kCGErrorSuccess;
}

static void do_space_move(char *message, char *end)
{
    if (dock_spaces == nil) return;
    if (!sls_space_move && (dp_desktop_picture_manager == nil || move_space_fp == 0)) return;
    if (!has_bytes(3 * sizeof(uint64_t) + sizeof(bool))) return;

    uint64_t source_space_id, dest_space_id, source_prev_space_id;
    unpack(source_space_id);
    unpack(dest_space_id);
    unpack(source_prev_space_id);

    bool focus_dest_space;
    unpack(focus_dest_space);

    CFStringRef source_display_uuid = SLSCopyManagedDisplayForSpace(SLSMainConnectionID(), source_space_id);
    if (!source_display_uuid) return;

    CFStringRef dest_display_uuid = SLSCopyManagedDisplayForSpace(SLSMainConnectionID(), dest_space_id);
    if (!dest_display_uuid) {
        CFRelease(source_display_uuid);
        return;
    }

    id source_space = space_for_display_with_id(source_display_uuid, source_space_id);
    id source_display_space = display_space_for_display_uuid(source_display_uuid);

    id dest_space = space_for_display_with_id(dest_display_uuid, dest_space_id);
    unsigned dest_display_id = ((unsigned (*)(id, SEL, id)) objc_msgSend)(dock_spaces, @selector(displayIDForSpace:), dest_space);
    id dest_display_space = display_space_for_display_uuid(dest_display_uuid);

    if (source_prev_space_id) {
        NSArray *ns_source_space = @[ @(source_space_id) ];
        NSArray *ns_dest_space = @[ @(source_prev_space_id) ];
        id new_source_space = space_for_display_with_id(source_display_uuid, source_prev_space_id);
        SLSShowSpaces(SLSMainConnectionID(), (__bridge CFArrayRef) ns_dest_space);
        SLSHideSpaces(SLSMainConnectionID(), (__bridge CFArrayRef) ns_source_space);
        SLSManagedDisplaySetCurrentSpace(SLSMainConnectionID(), source_display_uuid, source_prev_space_id);
        set_ivar_value(source_display_space, "_currentSpace", [new_source_space retain]);
    }

    if (sls_space_move) {
        sls_move_space_after_space(source_space_id, dest_space_id, dest_display_uuid);
    } else {
        asm__call_move_space(source_space, dest_space, dest_display_uuid, dock_spaces, move_space_fp);

        dispatch_sync(dispatch_get_main_queue(), ^{
            ((void (*)(id, SEL, id, unsigned, CFStringRef)) objc_msgSend)(dp_desktop_picture_manager, @selector(moveSpace:toDisplay:displayUUID:), source_space, dest_display_id, dest_display_uuid);
        });
    }

    if (focus_dest_space) {
        uint64_t new_source_space_id = SLSManagedDisplayGetCurrentSpace(SLSMainConnectionID(), source_display_uuid);
        id new_source_space = space_for_display_with_id(source_display_uuid, new_source_space_id);
        set_ivar_value(source_display_space, "_currentSpace", [new_source_space retain]);

        NSArray *ns_dest_monitor_space = @[ @(dest_space_id) ];
        SLSHideSpaces(SLSMainConnectionID(), (__bridge CFArrayRef) ns_dest_monitor_space);
        SLSManagedDisplaySetCurrentSpace(SLSMainConnectionID(), dest_display_uuid, source_space_id);
        set_ivar_value(dest_display_space, "_currentSpace", [source_space retain]);
    }

    CFRelease(source_display_uuid);
    CFRelease(dest_display_uuid);
}

typedef void (*remove_space_call)(id space, id display_space, id dock_spaces, uint64_t space_id1, uint64_t space_id2);
static void do_space_destroy(char *message, char *end)
{
    if (dock_spaces == nil || remove_space_fp == 0) return;
    if (!has_bytes(sizeof(uint64_t))) return;

    uint64_t space_id;
    unpack(space_id);

    CFStringRef display_uuid = SLSCopyManagedDisplayForSpace(SLSMainConnectionID(), space_id);
    if (!display_uuid) return;

    //
    // NOTE: the Dock changes its spaces on the main thread, and can replace the object of a display when one of its spaces
    // is removed. Look everything up there, hold on to it during the call, and look the display up again afterwards: the
    // Dock crashes when the current space is written to an object that is gone.
    //

    dispatch_sync(dispatch_get_main_queue(), ^{
        id space = [space_for_display_with_id(display_uuid, space_id) retain];
        id display_space = [display_space_for_display_uuid(display_uuid) retain];

        if (space != nil && display_space != nil) {
            bool is_active = SLSManagedDisplayGetCurrentSpace(SLSMainConnectionID(), display_uuid) == space_id;

            ((remove_space_call) remove_space_fp)(space, display_space, dock_spaces, space_id, space_id);

            if (is_active) {
                uint64_t dest_space_id = SLSManagedDisplayGetCurrentSpace(SLSMainConnectionID(), display_uuid);
                id dest_space = space_for_display_with_id(display_uuid, dest_space_id);
                id dest_display_space = display_space_for_display_uuid(display_uuid);
                if (dest_space != nil && dest_display_space != nil) {
                    set_ivar_value(dest_display_space, "_currentSpace", [dest_space retain]);
                }
            }
        }

        [display_space release];
        [space release];
    });

    CFRelease(display_uuid);
}

static void do_space_create(char *message, char *end)
{
    if (dock_spaces == nil || add_space_fp == 0) return;
    if (!has_bytes(sizeof(uint64_t))) return;

    uint64_t space_id;
    unpack(space_id);

    CFStringRef __block display_uuid = SLSCopyManagedDisplayForSpace(SLSMainConnectionID(), space_id);
    if (!display_uuid) return;

    dispatch_sync(dispatch_get_main_queue(), ^{
        id display_space = display_space_for_display_uuid(display_uuid);
        if (display_space != nil) {
            Class space_class = objc_getClass("ManagedSpace");
            if (space_class == nil) {
                space_class = objc_getClass("Dock.ManagedSpace");
            }
            id new_space = [[space_class alloc] init];
            asm__call_add_space(new_space, display_space, add_space_fp);
            [new_space release];
        }
        CFRelease(display_uuid);
    });
}

//
// NOTE: animates the switch to another space by changing the spaces themselves. Everything on them follows: windows with
// their shadows, and the wallpaper. An animation that starts during another one goes on from what is on the display, and
// all spaces stay shown until it stops, so that no part of the display is left empty.
//
// slide: the spaces lie next to each other on a strip, and the display scrolls over it. The transform maps from the
// display to the space, so its translation is negated; the Dock always passes 4 for the options.
//
// Windows can reach past the edge of the display, such as the columns of the scroll layout, and would lie on top of the
// space beside theirs. So a space is only shown on its own part of the strip. That shape is in display coordinates and
// does not move along with the transform.
//
// fade: the spaces lie on top of each other, in the order of the array, and the lowest one is opaque. The spaces up to
// the focused one fade in, and those above it fade out. Spaces with the same wallpaper have one window for it, which is on
// one of them, and the others show a copy that follows the alpha of that space. So that space goes to the bottom, or the
// wallpaper would turn black everywhere.
//
// A window that is on both spaces has to stay as it is, so it is also added to a space of our own above the others.
//
#define SPACE_ANIMATION_MAX         16
#define SPACE_ANIMATION_MAX_WINDOWS 64
#define SPACE_ANIMATION_DECAY       10.0

struct space_animation
{
    bool is_running;
    int type;
    uintptr_t generation;
    uint32_t did;
    CGRect bounds;
    int count;
    uint64_t sid[SPACE_ANIMATION_MAX];
    double offset[SPACE_ANIMATION_MAX];
    double alpha[SPACE_ANIMATION_MAX];
    double from_alpha[SPACE_ANIMATION_MAX];
    int window_count;
    uint32_t window[SPACE_ANIMATION_MAX_WINDOWS];
    uint64_t still_sid;
    uint64_t dst_sid;
    double from;
    double to;
    double x;
    double start_velocity;
    double velocity;
    double duration;
    uint64_t start;
};

static pthread_mutex_t space_animation_lock = PTHREAD_MUTEX_INITIALIZER;
static struct space_animation space_animation;

static void space_animation_transform(CFTypeRef transaction, uint64_t sid, double x)
{
    SLSTransactionSetSpaceTransform(transaction, sid, 4, CGAffineTransformMakeTranslation(-x, 0));
}

static void space_animation_clip(CFTypeRef transaction, uint64_t sid, double x)
{
    CGRect display = space_animation.bounds;
    CGRect shape = CGRectIntersection(display, CGRectOffset(display, x, 0));
    if (CGRectIsNull(shape)) shape = CGRectMake(display.origin.x, display.origin.y, 0, 0);

    CFTypeRef region = CGRegionCreateWithRect(shape);
    SLSTransactionSetSpaceShape(transaction, sid, region);
    CFRelease(region);
}

static void space_animation_fade(CFTypeRef transaction, uint64_t sid, int level, double alpha)
{
    SLSTransactionSetSpaceAbsoluteLevel(transaction, sid, level);
    SLSTransactionSetSpaceAlpha(transaction, sid, alpha);
}

static void space_animation_reset(CFTypeRef transaction, uint64_t sid)
{
    if (space_animation.type == SPACE_ANIMATION_FADE) {
        space_animation_fade(transaction, sid, 0, 1.0);
    } else {
        space_animation_transform(transaction, sid, 0);
        SLSTransactionSetSpaceShape(transaction, sid, NULL);
    }
}

static void space_animation_place(CFTypeRef transaction)
{
    if (space_animation.type == SPACE_ANIMATION_FADE) {
        for (int i = 0; i < space_animation.count; ++i) {
            space_animation_fade(transaction, space_animation.sid[i], i, space_animation.alpha[i]);
        }
        return;
    }

    double x = round(space_animation.x);
    for (int i = 0; i < space_animation.count; ++i) {
        space_animation_transform(transaction, space_animation.sid[i], space_animation.offset[i] - x);
        space_animation_clip(transaction, space_animation.sid[i], space_animation.offset[i] - x);
    }
}

static void space_animation_remove(CFTypeRef transaction, int index)
{
    SLSTransactionHideSpace(transaction, space_animation.sid[index]);
    space_animation_reset(transaction, space_animation.sid[index]);
    --space_animation.count;
    space_animation.sid[index]    = space_animation.sid[space_animation.count];
    space_animation.offset[index] = space_animation.offset[space_animation.count];
}

static void space_animation_finish(CFTypeRef transaction)
{
    for (int i = space_animation.count - 1; i >= 0; --i) {
        if (space_animation.sid[i] != space_animation.dst_sid) space_animation_remove(transaction, i);
    }
    space_animation_reset(transaction, space_animation.dst_sid);

    for (int i = 0; i < space_animation.window_count; ++i) {
        SLSTransactionRemoveWindowFromSpace(transaction, space_animation.window[i], space_animation.still_sid);
    }
    if (space_animation.window_count) SLSTransactionHideSpace(transaction, space_animation.still_sid);

    space_animation.window_count = 0;
    space_animation.count        = 0;
    space_animation.velocity     = 0;
    space_animation.is_running   = false;
}

static int space_animation_find(uint64_t sid)
{
    for (int i = 0; i < space_animation.count; ++i) {
        if (space_animation.sid[i] == sid) return i;
    }

    return -1;
}

static int space_animation_add(uint64_t sid, double offset)
{
    space_animation.sid[space_animation.count]    = sid;
    space_animation.offset[space_animation.count] = offset;
    space_animation.alpha[space_animation.count]  = space_animation.count ? 0.0 : 1.0;
    return space_animation.count++;
}

static NSArray *space_animation_copy_windows(uint64_t sid)
{
    uint64_t set_tags = 0;
    uint64_t clear_tags = 0;
    return (__bridge NSArray *) SLSCopyWindowsWithOptionsAndTags(SLSMainConnectionID(), 0, (__bridge CFArrayRef) @[ @(sid) ], 0x7, &set_tags, &clear_tags);
}

static bool space_animation_has_wallpaper(uint64_t sid)
{
    bool result = false;
    int wallpaper_level = CGWindowLevelForKey(kCGDesktopWindowLevelKey) - 2;
    NSArray *windows = space_animation_copy_windows(sid);

    for (NSNumber *window in windows) {
        int level = 0;
        SLSGetWindowLevel(SLSMainConnectionID(), [window unsignedIntValue], &level);
        if (level == wallpaper_level) { result = true; break; }
    }

    [windows release];
    return result;
}

static int space_animation_add_below(uint64_t sid)
{
    memmove(space_animation.sid + 1, space_animation.sid, space_animation.count * sizeof(space_animation.sid[0]));
    memmove(space_animation.alpha + 1, space_animation.alpha, space_animation.count * sizeof(space_animation.alpha[0]));
    space_animation.sid[0]   = sid;
    space_animation.alpha[0] = 1.0;
    ++space_animation.count;
    return 0;
}

static void space_animation_hold_shared_windows(CFTypeRef transaction, uint64_t src_sid, uint64_t dst_sid)
{
    NSArray *src_windows = space_animation_copy_windows(src_sid);
    NSArray *dst_windows = space_animation_copy_windows(dst_sid);
    NSSet *src_set = [NSSet setWithArray:src_windows ? src_windows : @[]];

    for (NSNumber *window in dst_windows) {
        if (![src_set containsObject:window]) continue;
        if (space_animation.window_count == SPACE_ANIMATION_MAX_WINDOWS) break;

        uint32_t wid = [window unsignedIntValue];
        bool is_held = false;
        for (int i = 0; i < space_animation.window_count; ++i) {
            if (space_animation.window[i] == wid) is_held = true;
        }
        if (is_held) continue;

        if (!space_animation.still_sid) space_animation.still_sid = SLSSpaceCreate(SLSMainConnectionID(), 1, NULL);
        if (!space_animation.still_sid) break;

        if (!space_animation.window_count) {
            SLSTransactionSetSpaceAbsoluteLevel(transaction, space_animation.still_sid, SPACE_ANIMATION_MAX);
            SLSTransactionShowSpace(transaction, space_animation.still_sid);
        }
        SLSTransactionAddWindowToSpace(transaction, wid, space_animation.still_sid);
        space_animation.window[space_animation.window_count++] = wid;
    }

    [src_windows release];
    [dst_windows release];
}

static uint64_t space_animation_interval(uint32_t did)
{
    double rate = 0;
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(did);
    if (mode) {
        rate = CGDisplayModeGetRefreshRate(mode);
        CGDisplayModeRelease(mode);
    }

    return NSEC_PER_SEC / (rate >= 30.0 ? rate : 60.0);
}

static void *space_animation_thread_proc(void *data)
{
    uintptr_t generation = (uintptr_t) data;
    uint64_t interval = space_animation_interval(space_animation.did);

    for (;;) {
        @autoreleasepool {
        pthread_mutex_lock(&space_animation_lock);
        if (!space_animation.is_running || space_animation.generation != generation) {
            pthread_mutex_unlock(&space_animation_lock);
            break;
        }

        //
        // NOTE: changing the current space keeps the window server busy for a few frames. Ask it something and wait for
        // the answer before the clock starts, so that these frames are not skipped. The time is read while holding the
        // lock, or a slide that started while we waited for it would lie in the future.
        //
        if (!space_animation.start) {
            uint64_t set_tags = 0, clear_tags = 0;
            CFArrayRef windows = SLSCopyWindowsWithOptionsAndTags(SLSMainConnectionID(), 0, (__bridge CFArrayRef) @[ @(space_animation.dst_sid) ], 0x2, &set_tags, &clear_tags);
            if (windows) CFRelease(windows);
            space_animation.start = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        }

        uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        double t = (double)(now - space_animation.start) / NSEC_PER_SEC;

        CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
        if (t < space_animation.duration) {
            // NOTE: a critically damped spring starts softly, does not overshoot from rest, and can take over a speed.
            double w = SPACE_ANIMATION_DECAY / space_animation.duration;
            double d = space_animation.from - space_animation.to;
            double c = space_animation.start_velocity + w * d;
            double e = exp(-w * t);
            space_animation.x        = space_animation.to + (d + c * t) * e;
            space_animation.velocity = (c - w * (d + c * t)) * e;

            double rest = (1.0 + w * t) * e;
            int dst = space_animation_find(space_animation.dst_sid);
            for (int i = 0; i < space_animation.count; ++i) {
                double alpha = i <= dst ? 1.0 : 0.0;
                space_animation.alpha[i] = alpha + (space_animation.from_alpha[i] - alpha) * rest;
            }
            space_animation_place(transaction);
        } else {
            space_animation_finish(transaction);
        }
        SLSTransactionCommit(transaction, 0);
        CFRelease(transaction);
        pthread_mutex_unlock(&space_animation_lock);

        uint64_t elapsed = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - now;
        if (elapsed < interval) usleep((interval - elapsed) / 1000);
        }
    }

    return NULL;
}

static void space_animation_stop(void)
{
    pthread_mutex_lock(&space_animation_lock);
    if (space_animation.is_running) {
        CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
        space_animation_finish(transaction);
        SLSTransactionCommit(transaction, 0);
        CFRelease(transaction);
    }
    pthread_mutex_unlock(&space_animation_lock);
}

static int space_animation_direction(uint64_t src_sid, uint64_t dst_sid)
{
    int result = 1;
    NSArray *displays = (__bridge NSArray *) SLSCopyManagedDisplaySpaces(SLSMainConnectionID());

    for (NSDictionary *display in displays) {
        for (NSDictionary *space in display[@"Spaces"]) {
            uint64_t sid = [space[@"id64"] unsignedLongLongValue];
            if (sid == src_sid) goto out;
            if (sid == dst_sid) { result = -1; goto out; }
        }
    }

out:
    [displays release];
    return result;
}

static void space_animation_to(CFStringRef display_uuid, uint64_t src_sid, uint64_t dst_sid, double duration, int type)
{
    CFUUIDRef uuid = CFUUIDCreateFromString(NULL, display_uuid);
    uint32_t did = uuid ? CGDisplayGetDisplayIDFromUUID(uuid) : 0;
    if (uuid) CFRelease(uuid);
    if (!did) did = CGMainDisplayID();
    CGRect bounds = CGDisplayBounds(did);

    pthread_mutex_lock(&space_animation_lock);
    CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());

    if (space_animation.is_running && (space_animation.type != type || space_animation.did != did || space_animation.dst_sid != src_sid || space_animation.count == SPACE_ANIMATION_MAX)) {
        space_animation_finish(transaction);
    }

    bool was_running = space_animation.is_running;
    space_animation.type = type;
    int src = space_animation_find(src_sid);
    if (src == -1) {
        space_animation.x = 0;
        src = space_animation_add(src_sid, 0);
    }

    int dst = space_animation_find(dst_sid);
    if (dst == -1) {
        double offset = space_animation.offset[src] + bounds.size.width * space_animation_direction(src_sid, dst_sid);
        for (int i = space_animation.count - 1; type == SPACE_ANIMATION_SLIDE && i >= 0; --i) {
            if (space_animation.offset[i] == offset) space_animation_remove(transaction, i);
        }

        bool is_below = false;
        if (type == SPACE_ANIMATION_FADE) {
            @autoreleasepool { is_below = space_animation_has_wallpaper(dst_sid) && !space_animation_has_wallpaper(space_animation.sid[0]); }
        }
        dst = is_below ? space_animation_add_below(dst_sid) : space_animation_add(dst_sid, offset);
    }

    space_animation.is_running     = true;
    space_animation.did            = did;
    space_animation.bounds         = bounds;
    space_animation.dst_sid        = dst_sid;
    space_animation.from           = space_animation.x;
    space_animation.to             = space_animation.offset[dst];
    space_animation.start_velocity = space_animation.velocity;
    space_animation.duration       = duration;
    space_animation.start          = 0;
    memcpy(space_animation.from_alpha, space_animation.alpha, sizeof(space_animation.alpha));

    @autoreleasepool { space_animation_hold_shared_windows(transaction, src_sid, dst_sid); }
    space_animation_place(transaction);
    SLSTransactionShowSpace(transaction, dst_sid);
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
    SLSManagedDisplaySetCurrentSpace(SLSMainConnectionID(), display_uuid, dst_sid);

    bool has_thread = was_running;
    if (!was_running) {
        pthread_t thread;
        if (pthread_create(&thread, NULL, &space_animation_thread_proc, (void *) ++space_animation.generation) == 0) {
            pthread_detach(thread);
            has_thread = true;
        }
    }
    pthread_mutex_unlock(&space_animation_lock);

    if (!has_thread) space_animation_stop();
}

static void do_space_focus(char *message, char *end)
{
    if (dock_spaces == nil) return;
    if (!has_bytes(sizeof(uint64_t))) return;

    uint64_t dest_space_id;
    unpack(dest_space_id);
    float duration = 0.0f;
    if (has_bytes(sizeof(float))) unpack(duration);
    int type = SPACE_ANIMATION_SLIDE;
    if (has_bytes(sizeof(int))) unpack(type);

    if (dest_space_id) {
        CFStringRef dest_display = SLSCopyManagedDisplayForSpace(SLSMainConnectionID(), dest_space_id);
        if (!dest_display) return;

        id source_space = current_space_for_display(dest_display, dest_space_id);
        uint64_t source_space_id = get_space_id(source_space);
        if (source_space_id == 0) {
            source_space_id = SLSManagedDisplayGetCurrentSpace(SLSMainConnectionID(), dest_display);
        }

        if (source_space_id != dest_space_id) {
            id dest_space = space_for_display_with_id(dest_display, dest_space_id);
            if (dest_space != nil) {
                id display_space = display_space_for_space_with_id(source_space_id);
                if (display_space == nil) {
                    display_space = display_space_for_display_uuid(dest_display);
                }

                if (display_space != nil) {
                    if (duration > 0.0f) {
                        space_animation_to(dest_display, source_space_id, dest_space_id, duration, type);
                    } else {
                        space_animation_stop();
                        NSArray *ns_source_space = @[ @(source_space_id) ];
                        NSArray *ns_dest_space = @[ @(dest_space_id) ];
                        SLSShowSpaces(SLSMainConnectionID(), (__bridge CFArrayRef) ns_dest_space);
                        SLSHideSpaces(SLSMainConnectionID(), (__bridge CFArrayRef) ns_source_space);
                        SLSManagedDisplaySetCurrentSpace(SLSMainConnectionID(), dest_display, dest_space_id);
                    }
                    set_ivar_value(display_space, "_currentSpace", [dest_space retain]);
                }
            }
        }

        CFRelease(dest_display);
    }
}

static void do_window_scale(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + 4 * sizeof(float))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    CGRect frame = {};
    if (SLSGetWindowBounds(SLSMainConnectionID(), wid, &frame) != 0) return;
    CGAffineTransform original_transform = CGAffineTransformMakeTranslation(-frame.origin.x, -frame.origin.y);

    // Without the current transform we cannot tell whether to scale or restore.
    CGAffineTransform current_transform;
    if (SLSGetWindowTransform(SLSMainConnectionID(), wid, &current_transform) != 0) return;

    if (CGAffineTransformEqualToTransform(current_transform, original_transform)) {
        float dx, dy, dw, dh;
        unpack(dx);
        unpack(dy);
        unpack(dw);
        unpack(dh);

        if (!isfinite(dx) || !isfinite(dy) || !(dw >= 4.0f && dw <= 65536.0f)) return;
        if (!(frame.size.width > 0 && frame.size.height > 0)) return;
        if (!isfinite(frame.size.width) || !isfinite(frame.size.height)) return;

        // A window much wider than high would scale to no height, by an
        // infinite factor; one much higher than wide, past what an int holds.
        int target_width = dw / 4;
        double height = target_width / (frame.size.width/frame.size.height);
        if (!(height >= 1.0 && height <= 65536.0)) return;
        int target_height = height;

        float x_scale = frame.size.width/target_width;
        float y_scale = frame.size.height/target_height;

        CGFloat transformed_x = -(dx+dw) + (frame.size.width * (1/x_scale));
        CGFloat transformed_y = -dy;

        CGAffineTransform scale = CGAffineTransformConcat(CGAffineTransformIdentity, CGAffineTransformMakeScale(x_scale, y_scale));
        CGAffineTransform transform = CGAffineTransformTranslate(scale, transformed_x, transformed_y);
        SLSSetWindowTransform(SLSMainConnectionID(), wid, transform);
    } else {
        SLSSetWindowTransform(SLSMainConnectionID(), wid, original_transform);
    }
}

static void do_window_move(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + 2 * sizeof(int))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    int x, y;
    unpack(x);
    unpack(y);

    CGPoint point = CGPointMake(x, y);
    SLSMoveWindowWithGroup(SLSMainConnectionID(), wid, &point);

    NSArray *window_list = @[ @(wid) ];
    SLSReassociateWindowsSpacesByGeometry(SLSMainConnectionID(), (__bridge CFArrayRef) window_list);
}

static void transaction_move_window_list(CFTypeRef transaction, char *message, char *end)
{
    int count = 0;
    if (!has_bytes(sizeof(count))) return;
    unpack(count);

    for (int i = 0; i < count; ++i) {
        uint32_t wid;
        int x, y;
        if (!has_bytes(sizeof(wid) + sizeof(x) + sizeof(y))) break;
        unpack(wid);
        unpack(x);
        unpack(y);
        if (wid) SLSTransactionMoveWindowWithGroup(transaction, wid, CGPointMake(x, y));
    }
}

static void do_window_list_move(char *message, char *end)
{
    CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
    transaction_move_window_list(transaction, message, end);
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
}

//
// NOTE: SLSOrderWindow takes effect a few milliseconds later than a move that is sent after it, each call on its own. In a
// transaction all windows change their order at once, but that can still be later than the moves.
//
static void do_window_list_arrange(char *message, char *end)
{
    int count = 0;
    if (!has_bytes(sizeof(count))) return;
    unpack(count);

    CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
    for (int i = 0; i < count; ++i) {
        uint32_t a_wid, b_wid;
        int order;
        if (!has_bytes(sizeof(a_wid) + sizeof(order) + sizeof(b_wid))) break;
        unpack(a_wid);
        unpack(order);
        unpack(b_wid);
        if (a_wid) SLSTransactionOrderWindowGroup(transaction, a_wid, order, b_wid);
    }
    transaction_move_window_list(transaction, message, end);
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
}

static void do_window_opacity(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + sizeof(float))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    float alpha;
    unpack(alpha);

    pthread_mutex_lock(&window_fade_lock);
    struct window_fade_context *context = table_find(&window_fade_table, &wid);

    if (context) {
        context->alpha = alpha;
        context->duration = 0.0f;
        __asm__ __volatile__ ("" ::: "memory");

        context->skip = true;
        pthread_mutex_unlock(&window_fade_lock);
    } else {
        SLSSetWindowAlpha(SLSMainConnectionID(), wid, alpha);
        pthread_mutex_unlock(&window_fade_lock);
    }
}

static void *window_fade_thread_proc(void *data)
{
entry:;
    struct window_fade_context *context = (struct window_fade_context *) data;
    context->skip  = false;

    float start_alpha;
    float end_alpha = context->alpha;
    SLSGetWindowAlpha(SLSMainConnectionID(), context->wid, &start_alpha);

    int frame_duration = 8;
    int total_duration = (int)(context->duration * 1000.0f);
    int frame_count = (int)(((float) total_duration / (float) frame_duration) + 1.0f);

    for (int frame_index = 1; frame_index <= frame_count; ++frame_index) {
        if (context->skip) goto entry;

        float t = (float) frame_index / (float) frame_count;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;

        float alpha = lerp(start_alpha, t, end_alpha);
        SLSSetWindowAlpha(SLSMainConnectionID(), context->wid, alpha);

        usleep(frame_duration*1000);
    }

    pthread_mutex_lock(&window_fade_lock);
    if (!context->skip) {
        table_remove(&window_fade_table, &context->wid);
        pthread_mutex_unlock(&window_fade_lock);
        free(context);
        return NULL;
    }
    pthread_mutex_unlock(&window_fade_lock);

    goto entry;
}

static void do_window_opacity_fade(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + 2 * sizeof(float))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    float alpha, duration;
    unpack(alpha);
    unpack(duration);

    pthread_mutex_lock(&window_fade_lock);
    struct window_fade_context *context = table_find(&window_fade_table, &wid);

    if (context) {
        context->alpha = alpha;
        context->duration = duration;
        __asm__ __volatile__ ("" ::: "memory");

        context->skip = true;
        pthread_mutex_unlock(&window_fade_lock);
    } else {
        context = malloc(sizeof(struct window_fade_context));
        context->wid = wid;
        context->alpha = alpha;
        context->duration = duration;
        context->skip = false;
        __asm__ __volatile__ ("" ::: "memory");

        table_add(&window_fade_table, &wid, context);
        pthread_mutex_unlock(&window_fade_lock);
        pthread_create(&context->thread, NULL, &window_fade_thread_proc, context);
        pthread_detach(context->thread);
    }
}

static void do_window_layer(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + sizeof(int))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    int layer;
    unpack(layer);

    SLSSetWindowSubLevel(SLSMainConnectionID(), wid, CGWindowLevelForKey(layer));
}

static void do_window_sticky(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + sizeof(bool))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    bool value;
    unpack(value);

    uint64_t tags = (1 << 11);
    if (value == 1) {
        SLSSetWindowTags(SLSMainConnectionID(), wid, &tags, 64);
    } else {
        SLSClearWindowTags(SLSMainConnectionID(), wid, &tags, 64);
    }
}

typedef void (*focus_window_call)(ProcessSerialNumber psn, uint32_t wid);
static void do_window_focus(char *message, char *end)
{
    if (set_front_window_fp == 0) return;
    if (!has_bytes(sizeof(uint32_t))) return;

    int window_connection;
    ProcessSerialNumber window_psn;

    uint32_t wid;
    unpack(wid);

    SLSGetWindowOwner(SLSMainConnectionID(), wid, &window_connection);
    SLSGetConnectionPSN(SLSMainConnectionID(), &window_psn);

    ((focus_window_call) set_front_window_fp)(window_psn, wid);
}

static void do_window_shadow(char *message, char *end)
{
    if (!has_bytes(sizeof(uint32_t) + sizeof(bool))) return;

    uint32_t wid;
    unpack(wid);
    if (!wid) return;

    bool value;
    unpack(value);

    uint64_t tags = (1 << 3);
    if (value == 1) {
        SLSClearWindowTags(SLSMainConnectionID(), wid, &tags, 64);
    } else {
        SLSSetWindowTags(SLSMainConnectionID(), wid, &tags, 64);
    }
}

static void do_window_swap_proxy_in(char *message, char *end)
{
    int count = 0;
    if (!has_bytes(sizeof(count))) return;
    unpack(count);
    if (!count) return;

    CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
    for (int i = 0; i < count; ++i) {
        uint32_t wid;
        if (!has_bytes(sizeof(wid))) break;
        unpack(wid);
        if (!wid) continue;

        uint32_t proxy_wid;
        if (!has_bytes(sizeof(proxy_wid))) break;
        unpack(proxy_wid);

        SLSTransactionOrderWindowGroup(transaction, proxy_wid, 1, wid);
        SLSTransactionSetWindowSystemAlpha(transaction, wid, 0);
    }
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
}

static void do_window_swap_proxy_out(char *message, char *end)
{
    int count = 0;
    if (!has_bytes(sizeof(count))) return;
    unpack(count);
    if (!count) return;

    CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
    for (int i = 0; i < count; ++i) {
        uint32_t wid;
        if (!has_bytes(sizeof(wid))) break;
        unpack(wid);
        if (!wid) continue;

        uint32_t proxy_wid;
        if (!has_bytes(sizeof(proxy_wid))) break;
        unpack(proxy_wid);

        SLSTransactionSetWindowSystemAlpha(transaction, wid, 1.0f);
        SLSTransactionOrderWindowGroup(transaction, proxy_wid, 0, wid);
    }
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
}

static void do_window_order(char *message, char *end)
{
    if (!has_bytes(2 * sizeof(uint32_t) + sizeof(int))) return;

    uint32_t a_wid;
    unpack(a_wid);
    if (!a_wid) return;

    int order;
    unpack(order);

    uint32_t b_wid;
    unpack(b_wid);

    SLSOrderWindow(SLSMainConnectionID(), a_wid, order, b_wid);
}

static void do_window_order_in(char *message, char *end)
{
    int count = 0;
    if (!has_bytes(sizeof(count))) return;
    unpack(count);
    if (!count) return;

    CFTypeRef transaction = SLSTransactionCreate(SLSMainConnectionID());
    for (int i = 0; i < count; ++i) {
        uint32_t wid;
        if (!has_bytes(sizeof(wid))) break;
        unpack(wid);
        if (!wid) continue;

        SLSTransactionOrderWindowGroup(transaction, wid, 1, 0);
    }
    SLSTransactionCommit(transaction, 0);
    CFRelease(transaction);
}

static inline CFArrayRef cfarray_of_cfnumbers(void *values, size_t size, int count, CFNumberType type)
{
    CFNumberRef temp[count];

    for (int i = 0; i < count; ++i) {
        temp[i] = CFNumberCreate(NULL, type, ((char *)values) + (size * i));
    }

    CFArrayRef result = CFArrayCreate(NULL, (const void **)temp, count, &kCFTypeArrayCallBacks);

    for (int i = 0; i < count; ++i) {
        CFRelease(temp[i]);
    }

    return result;
}

static void do_window_list_move_to_space(char *message, char *end)
{
    uint64_t sid;
    int count = 0;
    if (!has_bytes(sizeof(sid) + sizeof(count))) return;

    unpack(sid);
    unpack(count);
    if (count <= 0 || !has_bytes((size_t) count * sizeof(uint32_t))) return;

    CFArrayRef window_list_ref = cfarray_of_cfnumbers((uint32_t*)message, sizeof(uint32_t), count, kCFNumberSInt32Type);
    SLSMoveWindowsToManagedSpace(SLSMainConnectionID(), window_list_ref, sid);
    CFRelease(window_list_ref);
}

static void do_window_move_to_space(char *message, char *end)
{
    if (!has_bytes(sizeof(uint64_t) + sizeof(uint32_t))) return;

    uint64_t sid;
    unpack(sid);

    uint32_t wid;
    unpack(wid);

    CFArrayRef window_list_ref = cfarray_of_cfnumbers(&wid, sizeof(uint32_t), 1, kCFNumberSInt32Type);
    SLSMoveWindowsToManagedSpace(SLSMainConnectionID(), window_list_ref, sid);
    CFRelease(window_list_ref);
}

static void do_handshake(int sockfd)
{
    uint32_t attrib = 0;

    if (dock_spaces != nil)                attrib |= OSAX_ATTRIB_DOCK_SPACES;
    if (dp_desktop_picture_manager != nil) attrib |= OSAX_ATTRIB_DPPM;
    if (add_space_fp)                      attrib |= OSAX_ATTRIB_ADD_SPACE;
    if (remove_space_fp)                   attrib |= OSAX_ATTRIB_REM_SPACE;
    if ((move_space_fp && dp_desktop_picture_manager != nil) || sls_space_move) attrib |= OSAX_ATTRIB_MOV_SPACE;
    if (set_front_window_fp)               attrib |= OSAX_ATTRIB_SET_WINDOW;
    if (animation_time_addr)               attrib |= OSAX_ATTRIB_ANIM_TIME;

    char bytes[BUFSIZ] = {};
    int version_length = strlen(OSAX_VERSION);
    int attrib_length = sizeof(uint32_t);
    int bytes_length = version_length + 1 + attrib_length;

    memcpy(bytes, OSAX_VERSION, version_length);
    memcpy(bytes + version_length + 1, &attrib, attrib_length);
    bytes[version_length] = '\0';
    bytes[bytes_length] = '\n';

    send(sockfd, bytes, bytes_length+1, 0);
}

static void handle_message(int sockfd, char *message, int length)
{
    char *end = message + length;
    enum sa_opcode op = *message++;
    switch (op) {
    case SA_OPCODE_HANDSHAKE: {
        do_handshake(sockfd);
    } break;
    case SA_OPCODE_SPACE_FOCUS: {
        do_space_focus(message, end);
    } break;
    case SA_OPCODE_SPACE_CREATE: {
        do_space_create(message, end);
    } break;
    case SA_OPCODE_SPACE_DESTROY: {
        space_animation_stop();
        do_space_destroy(message, end);
    } break;
    case SA_OPCODE_SPACE_MOVE: {
        space_animation_stop();
        do_space_move(message, end);
    } break;
    case SA_OPCODE_WINDOW_MOVE: {
        do_window_move(message, end);
    } break;
    case SA_OPCODE_WINDOW_OPACITY: {
        do_window_opacity(message, end);
    } break;
    case SA_OPCODE_WINDOW_OPACITY_FADE: {
        do_window_opacity_fade(message, end);
    } break;
    case SA_OPCODE_WINDOW_LAYER: {
        do_window_layer(message, end);
    } break;
    case SA_OPCODE_WINDOW_STICKY: {
        do_window_sticky(message, end);
    } break;
    case SA_OPCODE_WINDOW_SHADOW: {
        do_window_shadow(message, end);
    } break;
    case SA_OPCODE_WINDOW_FOCUS: {
        do_window_focus(message, end);
    } break;
    case SA_OPCODE_WINDOW_SCALE: {
        do_window_scale(message, end);
    } break;
    case SA_OPCODE_WINDOW_SWAP_PROXY_IN: {
        do_window_swap_proxy_in(message, end);
    } break;
    case SA_OPCODE_WINDOW_SWAP_PROXY_OUT: {
        do_window_swap_proxy_out(message, end);
    } break;
    case SA_OPCODE_WINDOW_LIST_MOVE: {
        do_window_list_move(message, end);
    } break;
    case SA_OPCODE_WINDOW_ORDER: {
        do_window_order(message, end);
    } break;
    case SA_OPCODE_WINDOW_ORDER_IN: {
        do_window_order_in(message, end);
    } break;
    case SA_OPCODE_WINDOW_LIST_ARRANGE: {
        do_window_list_arrange(message, end);
    } break;
    case SA_OPCODE_WINDOW_LIST_TO_SPACE: {
        do_window_list_move_to_space(message, end);
    } break;
    case SA_OPCODE_WINDOW_TO_SPACE: {
        do_window_move_to_space(message, end);
    } break;
    }
}

//
// NOTE: A daemon gives up on a request after a second, so a peer has as long
// to send all of it. Each read waits only for the time left: one that stops
// sending, stopped in a debugger for instance, or sends a byte at a time,
// cannot hold the only thread that serves the daemon.
//

#define PAYLOAD_READ_TIMEOUT_NS 1000000000ULL

// One read that waits until `deadline` at the latest; -1 once it has passed,
// or when the peer has gone and the wait cannot be set.
static ssize_t payload_read_until(int sockfd, void *bytes, size_t length, uint64_t deadline)
{
    uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (now >= deadline) return -1;

    // A zero timeout would wait forever.
    uint64_t left = deadline - now;
    struct timeval timeout = { .tv_sec = left / 1000000000ULL, .tv_usec = (left % 1000000000ULL) / 1000 };
    if (!timeout.tv_sec && !timeout.tv_usec) timeout.tv_usec = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0) return -1;

    return read(sockfd, bytes, length);
}

static inline int read_message(int sockfd, char *message)
{
    uint64_t deadline = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) + PAYLOAD_READ_TIMEOUT_NS;
    int bytes_read    = 0;
    int bytes_to_read = 0;

    if (payload_read_until(sockfd, &bytes_to_read, sizeof(int16_t), deadline) == sizeof(int16_t)) {
        if (bytes_to_read >= SA_SOCKET_BUFF_LEN) return false;
        if (bytes_to_read <= 0)                  return false;

        do {
            ssize_t cur_read = payload_read_until(sockfd, message+bytes_read, bytes_to_read-bytes_read, deadline);
            if (cur_read <= 0) break;

            bytes_read += (int) cur_read;
        } while (bytes_read < bytes_to_read);

        return bytes_read == bytes_to_read ? bytes_read : 0;
    }

    return 0;
}

static void *handle_connection(void *unused)
{
    for (;;) {
        int sockfd = accept(daemon_sockfd, NULL, 0);
        if (sockfd == -1) continue;

        // NOTE: a client that is gone must not end the Dock with a SIGPIPE when it is answered. The option can not be set
        // on the socket of one that is gone already.
        int is_on = 1;
        if (setsockopt(sockfd, SOL_SOCKET, SO_NOSIGPIPE, &is_on, sizeof(is_on)) == -1) {
            close(sockfd);
            continue;
        }

        char message[SA_SOCKET_BUFF_LEN];
        int length = read_message(sockfd, message);
        if (length > 0) {
            // NOTE: this thread has no other pool, so what is autoreleased here would stay forever.
            @autoreleasepool { handle_message(sockfd, message, length); }
        }

        shutdown(sockfd, SHUT_RDWR);
        close(sockfd);
    }

    return NULL;
}

static TABLE_HASH_FUNC(hash_wid)
{
    return *(uint32_t *) key;
}

static TABLE_COMPARE_FUNC(compare_wid)
{
    return *(uint32_t *) key_a == *(uint32_t *) key_b;
}

static bool start_daemon(char *socket_path)
{
    struct sockaddr_un socket_address;
    socket_address.sun_family = AF_UNIX;
    snprintf(socket_address.sun_path, sizeof(socket_address.sun_path), "%s", socket_path);
    unlink(socket_path);

    if ((daemon_sockfd = socket(AF_UNIX, SOCK_STREAM, 0)) == -1) {
        return false;
    }

    if (bind(daemon_sockfd, (struct sockaddr *) &socket_address, sizeof(socket_address)) == -1) {
        return false;
    }

    if (chmod(socket_path, 0600) != 0) {
        return false;
    }

    if (listen(daemon_sockfd, SOMAXCONN) == -1) {
        return false;
    }

    init_instances();
    pthread_mutex_init(&window_fade_lock, NULL);
    table_init(&window_fade_table, 150, hash_wid, compare_wid);
    pthread_create(&daemon_thread, NULL, &handle_connection, NULL);

    return true;
}

__attribute__((constructor))
void load_payload(void)
{
    NSLog(@"[yabai-sa] loaded payload..");

    const char *user = getenv("USER");
    if (!user) {
        NSLog(@"[yabai-sa] could not get 'env USER'! abort..");
        return;
    }

    char socket_file[255];
    snprintf(socket_file, sizeof(socket_file), SA_SOCKET_PATH_FMT, user);

    if (start_daemon(socket_file)) {
        NSLog(@"[yabai-sa] now listening..");
    } else {
        NSLog(@"[yabai-sa] failed to spawn thread..");
    }
}
