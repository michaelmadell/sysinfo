#pragma once

#include <type_traits>

#ifdef _MSC_VER
#include <windows.h>
#endif

namespace sysinfo {

#ifdef _MSC_VER
inline bool seh_invoke(void (*fn)(void*), void* ctx) noexcept {
    __try {
        fn(ctx);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename F>
bool guarded_call(F&& fn) {
    auto* ptr = &fn;
    return seh_invoke(
        [](void* p) { (*static_cast<std::remove_reference_t<F>*>(p))(); },
        const_cast<void*>(static_cast<const void*>(ptr)));
}
#else
template <typename F>
bool guarded_call(F&& fn) {
    fn();
    return true;
}
#endif

}  // namespace sysinfo
