/* date = December 19th 2026 */

/* The headers of macOS that the engine's macOS layer uses (platform_macos.mm, window_macos.mm, input_macos.mm,
 * renderer_macos.mm). Included FIRST by the translation units that build for macOS (macos_main.mm, engine_tests.cpp):
 * mayorana.h defines words like `local` and `global` that these headers use as names. Windows.h has the same problem, and
 * the same answer (mayorana.h includes it before its own definitions). */

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <CoreText/CoreText.h>

#include <mach/mach_time.h>
#include <mach-o/dyld.h>   // _NSGetExecutablePath
#include <pthread.h>
#include <dlfcn.h>
#include <spawn.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <dirent.h>
#include <copyfile.h>
#include <sys/stat.h>
#include <sys/file.h>      // flock
#include <sys/wait.h>
#include <time.h>          // clock_gettime

// sys/queue.h (under Cocoa) has a LIST_FOREACH of its own: mayorana.h defines the engine's one after this.
#undef LIST_FOREACH
