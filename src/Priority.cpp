#include "Priority.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif

namespace cw {

void lowerThreadPriority() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
    // On Linux, PRIO_PROCESS with who=0 adjusts the calling thread's nice value without affecting other threads.
    (void)::setpriority(PRIO_PROCESS, 0, 10);
#endif
}

} // namespace cw
