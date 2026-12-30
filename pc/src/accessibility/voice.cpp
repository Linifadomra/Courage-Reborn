#include "voice.hpp"

#ifdef CR_VOICE

#include "cr/utility/log.hpp"

#include <prism.h>

#include <atomic>

CR_FILENAME_LOGGER();

namespace cr::accessibility::voice {
namespace {

PrismContext* s_context = nullptr;
PrismBackend* s_backend = nullptr;
std::atomic<bool> s_backendsChanged = true;

PrismContext* openContext() {
    PrismConfig config = prism_config_init();
    config.availability_callback = [](void*, PrismBackendId, const char*, bool) {
        s_backendsChanged = true;
    };
    config.availability_baseline_callback = [](void*) { s_backendsChanged = true; };
    PrismContext* context = prism_init(&config);
    if (!context) {
        LOG_ERROR("narration could not start");
    }
    return context;
}

void pickBackend() {
    prism_backend_free(s_backend);
    s_backend = prism_registry_create_best(s_context);
    if (s_backend) {
        LOG_INFO("narration speaks through {}", prism_backend_name(s_backend));
    } else {
        LOG_WARN("no screen reader or system voice was found");
    }
}

}  // namespace

void say(const std::string& text, Mode mode) {
    if (!s_context) {
        s_context = openContext();
    }
    const bool canSwitch = mode == Mode::Interrupt || !s_backend;
    if (s_context && canSwitch && s_backendsChanged.exchange(false)) {
        pickBackend();
    }
    if (!s_backend || text.empty()) {
        return;
    }
    const PrismError error = prism_backend_output(s_backend, text.c_str(), mode == Mode::Interrupt);
    if (error != PRISM_OK) {
        LOG_WARN("narration failed: {}", prism_error_string(error));
        s_backendsChanged = true;
    }
}

void shutdown() {
    if (!s_context) {
        return;
    }
    prism_backend_free(s_backend);
    prism_shutdown(s_context);
    s_backend = nullptr;
    s_context = nullptr;
    s_backendsChanged = true;
}

}  // namespace cr::accessibility::voice

#else

namespace cr::accessibility::voice {
void say(const std::string&, Mode) {}
void shutdown() {}
}  // namespace cr::accessibility::voice

#endif
