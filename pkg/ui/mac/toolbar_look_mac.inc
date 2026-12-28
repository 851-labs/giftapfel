// The look that NSToolbar gives to its controls, for ours that stand on a toolbar. Included by controls_mac.inc.
//
// THE ONE PRIVATE THING HERE. AppKit's controls ask the views around them, and at last the window, for
// `_semanticContext`: a number that says what kind of place they are in. For 4, a toolbar, they leave out their own
// gray, choose a part with plain light instead of the accent color, make symbols larger and put thin lines between
// the parts. NSToolbar is what answers 4 otherwise, and no public API does it for a view outside of one.
//
// Only the glass that `glass_around` makes answers, so nothing else in the app changes, and no class of AppKit is
// touched. If AppKit doesn't have the method any more, or it gives something else than a number, we don't answer.
// Segments then have the look of tabs, which is close to it: a stronger fill, smaller symbols and fewer lines.
//
// With -DGIFTAPFEL_PUBLIC_API_ONLY in the `c_flags` of pkg/ui/package.blood none of this is compiled, and the name isn't
// in the app. Use that for the App Store.
API_AVAILABLE(macos(26.0))
@interface UiBarGlass : NSGlassEffectView
@end
@implementation UiBarGlass
@end

#ifndef GIFTAPFEL_PUBLIC_API_ONLY
#include <objc/runtime.h>
static NSInteger on_a_toolbar(id self, SEL name) { (void)self; (void)name; return 4; }

// Whether AppKit's class `asked` has `name` as we know it: no arguments, and a number comes back.
static bool gives_number(Class asked, SEL name) {
    Method m = class_getInstanceMethod(asked, name);
    if (!m || method_getNumberOfArguments(m) != 2u) return false;
    char type[8] = { 0 };
    method_getReturnType(m, type, sizeof type);
    return strcmp(type, @encode(NSInteger)) == 0;
}
#endif

// Whether UiBarGlass gives what is in it the look of a toolbar. The first call sets it up.
static bool has_toolbar_look(void) {
#ifdef GIFTAPFEL_PUBLIC_API_ONLY
    return false;
#else
    static dispatch_once_t once;
    static bool has = false;
    dispatch_once(&once, ^{
        if (@available(macOS 26.0, *)) {
            SEL name = NSSelectorFromString(@"_semanticContext");
            has = gives_number(NSWindow.class, name) && class_addMethod(UiBarGlass.class, name, (IMP)on_a_toolbar, "q@:");
#ifdef DEBUG
            if (!has) NSLog(@"giftapfel: this macOS has no _semanticContext, so toolbar segments have the look of tabs");
#endif
        }
    });
    return has;
#endif
}
