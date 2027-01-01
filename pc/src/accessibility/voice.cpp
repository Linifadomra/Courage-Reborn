#include "cr/accessibility/voice.hpp"

#ifdef CR_VOICE

#include "cr/utility/log.hpp"

#include <prism.h>

#include <atomic>
#include <chrono>
#include <semaphore>

CR_FILENAME_LOGGER();

namespace cr::accessibility::voice {
namespace {

PrismContext* s_context = nullptr;
PrismBackend* s_backend = nullptr;
std::atomic<bool> s_backendsChanged = true;
std::counting_semaphore<> s_firstScan{0};
bool s_hasOpened = false;

PrismContext* openContext() {
    PrismConfig config = prism_config_init();
    config.availability_callback = [](void*, PrismBackendId, const char*, bool) {
        s_backendsChanged = true;
    };
    config.availability_baseline_callback = [](void*) {
        s_backendsChanged = true;
        s_firstScan.release();
    };
    PrismContext* context = prism_init(&config);
    if (!context) {
        LOG_ERROR("narration could not start");
    } else if (!s_firstScan.try_acquire_for(std::chrono::seconds(1))) {
        LOG_WARN("the search for screen readers is slow");
    }
    return context;
}

void pickBackend() {
    prism_backend_free(s_backend);
    s_backend = prism_registry_create_best(s_context);
    if (!s_backend) {
        LOG_WARN("no screen reader or system voice was found");
        return;
    }
    LOG_INFO("narration speaks through {}", prism_backend_name(s_backend));
    if (prism_backend_get_features(s_backend) & PRISM_BACKEND_IS_SPEECH_ENGINE) {
        const PrismError error = prism_backend_set_volume(s_backend, 1.0f);
        if (error != PRISM_OK) {
            LOG_WARN("the voice could not be made louder: {}", prism_error_string(error));
        }
    }
}

void dropBackend(PrismError error) {
    LOG_WARN("narration failed: {}", prism_error_string(error));
    prism_backend_free(s_backend);
    s_backend = nullptr;
    s_backendsChanged = true;
}

}  // namespace

void open() {
    if (s_hasOpened) {
        return;
    }
    s_hasOpened = true;
    s_context = openContext();
    if (s_context && s_backendsChanged.exchange(false)) {
        pickBackend();
    }
}

void say(const std::string& text, Mode mode) {
    open();
    const bool canSwitch = mode == Mode::Interrupt || !s_backend;
    if (s_context && canSwitch && s_backendsChanged.exchange(false)) {
        pickBackend();
    }
    if (!s_backend || text.empty()) {
        return;
    }
    const PrismError error = prism_backend_output(s_backend, text.c_str(), mode == Mode::Interrupt);
    if (error != PRISM_OK) {
        dropBackend(error);
    }
}

void stop() {
    if (!s_backend) {
        return;
    }
    if (const PrismError error = prism_backend_stop(s_backend); error != PRISM_OK) {
        LOG_WARN("narration could not be stopped: {}", prism_error_string(error));
    }
}

bool isSpeaking() {
    if (!s_backend) {
        return false;
    }
    bool speaking = false;
    const PrismError error = prism_backend_is_speaking(s_backend, &speaking);
    if (error != PRISM_OK && error != PRISM_ERROR_NOT_IMPLEMENTED) {
        dropBackend(error);
    }
    return speaking;
}

bool hasScreenReader() {
    PrismContext* context = openContext();
    if (!context) {
        return false;
    }
    constexpr uint64_t kRunning =
        PRISM_BACKEND_IS_SCREEN_READER | PRISM_BACKEND_IS_SUPPORTED_AT_RUNTIME;
    bool found = false;
    for (size_t i = 0; i < prism_registry_count(context) && !found; i++) {
        PrismBackend* backend = prism_registry_create(context, prism_registry_id_at(context, i));
        if (backend) {
            found = (prism_backend_get_features(backend) & kRunning) == kRunning;
            prism_backend_free(backend);
        }
    }
    prism_shutdown(context);
    return found;
}

void shutdown() {
    if (!s_context) {
        return;
    }
    prism_backend_free(s_backend);
    prism_shutdown(s_context);
    s_backend = nullptr;
    s_context = nullptr;
}

}  // namespace cr::accessibility::voice

#else

namespace cr::accessibility::voice {
void open() {}
void say(const std::string&, Mode) {}
void stop() {}
bool isSpeaking() {
    return false;
}
bool hasScreenReader() {
    return false;
}
void shutdown() {}
}  // namespace cr::accessibility::voice

#endif
