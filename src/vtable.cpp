#include "vtable.h"
#include "ludex_dx12/log.h"

#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace ldx {
namespace {

std::mutex g_mutex;
std::unordered_map<void*, std::unique_ptr<ObjectState>> g_objects;

// One-entry cache per thread: Present runs on the same thread and the same
// swapchain every frame, so the mutex and the hash map are touched only once.
thread_local void* tls_object = nullptr;
thread_local ObjectState* tls_state = nullptr;

} // namespace

ObjectState* FindObject(void* obj) {
    if (obj == tls_object) return tls_state;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_objects.find(obj);
    if (it == g_objects.end()) return nullptr;
    tls_object = obj;
    tls_state = it->second.get();
    return tls_state;
}

void* RealMethod(const ObjectState* state, int slot) {
    if (!state || slot < 0 || static_cast<size_t>(slot) >= state->slot_count) return nullptr;
    return state->real_vtable[slot];
}

ObjectState* RegisterHookedObject(void* obj, std::initializer_list<std::pair<int, void*>> hooks,
                                  int slots_to_copy) {
    std::lock_guard<std::mutex> lock(g_mutex);

    if (auto it = g_objects.find(obj); it != g_objects.end()) return it->second.get();
    if (!obj) return nullptr;

    void** real = *reinterpret_cast<void***>(obj);
    if (!real) return nullptr;

    // Never read past the readable memory region that holds the real vtable.
    int slots = slots_to_copy;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(real, &mbi, sizeof(mbi)) != 0 && mbi.State == MEM_COMMIT) {
        const uintptr_t addr = reinterpret_cast<uintptr_t>(real);
        const uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (end > addr) {
            const size_t available = (end - addr) / sizeof(void*);
            if (available < static_cast<size_t>(slots)) slots = static_cast<int>(available);
        }
    }
    for (const auto& h : hooks) {
        if (h.first < 0 || h.first >= slots) {
            Log("hook skipped for %p: slot %d is outside the copied range (%d slots)", obj, h.first, slots);
            return nullptr;
        }
    }

    auto state = std::make_unique<ObjectState>();
    state->real_vtable = real;
    state->slot_count = static_cast<size_t>(slots);
    state->hooked_vtable = new void*[static_cast<size_t>(slots)];
    std::memcpy(state->hooked_vtable, real, static_cast<size_t>(slots) * sizeof(void*));
    for (const auto& h : hooks) state->hooked_vtable[h.first] = h.second;

    DWORD old_protect = 0;
    if (!VirtualProtect(obj, sizeof(void*), PAGE_READWRITE, &old_protect)) {
        delete[] state->hooked_vtable;
        Log("hook failed for %p: VirtualProtect error %lu", obj, GetLastError());
        return nullptr;
    }
    *reinterpret_cast<void***>(obj) = state->hooked_vtable;
    DWORD ignored = 0;
    VirtualProtect(obj, sizeof(void*), old_protect, &ignored);

    ObjectState* raw = state.get();
    g_objects.emplace(obj, std::move(state));
    return raw;
}

} // namespace ldx
