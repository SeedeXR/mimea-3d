// macOS integration for Mimea Studio: documents opened from Finder and the Dock icon of unbundled runs.
// GLFW owns the NSApplication delegate (GLFWApplicationDelegate) but does not implement
// application:openURLs:, so we add that method to its class before glfwInit creates the delegate.
#import <Cocoa/Cocoa.h>
#include <objc/runtime.h>

#include "log.h"
#include "platform.h"

namespace {
std::vector<std::string>* g_sink = nullptr;

void open_urls(id, SEL, NSApplication*, NSArray<NSURL*>* urls) {
    for (NSURL* u in urls)
        if (u.isFileURL && g_sink) g_sink->push_back(u.path.UTF8String);
}
}  // namespace

namespace studio {

void mac_install_open_handler(std::vector<std::string>* sink) {
    g_sink = sink;
    Class c = objc_getClass("GLFWApplicationDelegate");
    if (!c) return MIMEA_LOG_WARN("macOS: GLFW delegate not found, Finder 'Open with' will not reach the app");
    if (!class_addMethod(c, @selector(application:openURLs:), (IMP)open_urls, "v@:@@"))
        MIMEA_LOG_WARN("macOS: could not install the open-documents handler");
}

void mac_set_dock_icon(const std::string& png_path) {
    if ([[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleIconFile"]) return;  // bundled: Info.plist wins
    NSImage* img = [[NSImage alloc] initWithContentsOfFile:[NSString stringWithUTF8String:png_path.c_str()]];
    if (img) [NSApp setApplicationIconImage:img];
}

}  // namespace studio
