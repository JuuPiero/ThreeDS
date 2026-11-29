// ThreeDS - time source for Clock.
#include "three/core/Clock.h"
#ifdef __3DS__
#include <3ds.h>
#else
#include <chrono>
#endif

namespace three {

double now() {
#ifdef __3DS__
    return (double)svcGetSystemTick() / (double)SYSCLOCK_ARM11;
#else
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
#endif
}

}  // namespace three
