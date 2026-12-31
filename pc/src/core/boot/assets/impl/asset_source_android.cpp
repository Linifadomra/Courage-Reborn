#include "cr/boot/assets/impl/asset_source_android.hpp"

#include "cr/boot/assets/setup.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/paths.hpp"
#include "cr/utility/log.hpp"

#include <atomic>
#include <cstdlib>
#include <string>
#include <utility>

#include <jni.h>
#include <unistd.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_system.h>

CR_FILENAME_LOGGER();

namespace {

std::function<void(const char*)> gOnPicked;

void finishPick(const char* path) {
    if (auto done = std::exchange(gOnPicked, nullptr)) {
        done(path);
    }
}

bool RequestIsoPicker() {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) {
        LOG_ERROR("No Android JNI environment available; cannot open the disc image picker.");
        return false;
    }

    bool dispatched = false;
    jclass activityClass = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(activityClass, "openIsoPicker", "()V");
    if (method) {
        env->CallVoidMethod(activity, method);
        dispatched = !env->ExceptionCheck();
        if (!dispatched) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
    } else {
        env->ExceptionClear();
        LOG_ERROR("MainActivity.openIsoPicker() is not present in this build; "
                  "no disc image can be selected on device.");
    }

    env->DeleteLocalRef(activityClass);
    env->DeleteLocalRef(activity);
    return dispatched;
}

}

extern "C" JNIEXPORT void JNICALL
Java_org_linifadomra_couragereborn_MainActivity_nativeNotifyIsoPicked(
    JNIEnv* env, jobject, jstring path) {
    const char* chars = path ? env->GetStringUTFChars(path, nullptr) : nullptr;
    finishPick(chars && chars[0] ? chars : nullptr);
    if (chars) {
        env->ReleaseStringUTFChars(path, chars);
    }
}

namespace cr::boot::assets::impl {

    bool pickDiscImage(std::function<void(const char *path)> done) {
        gOnPicked = std::move(done);
        if (RequestIsoPicker()) {
            return true;
        }
        finishPick(nullptr);
        return false;
    }

    void releaseDiscImage(const std::string &path) {
        if (path.starts_with("fd:")) {
            close(std::atoi(path.c_str() + 3));
        }
    }
}

namespace cr::boot::assets::impl {

    AssetSourceAndroid::AssetSourceAndroid(cr::platform::IPlatform& platform)
        : mPlatform(platform) {}

    bool AssetSourceAndroid::EnsureDataDirectory() {
        Config::paths.data_path.value = Paths::GetWriteDir();
        Paths::EnsureDirectory(Paths::GetUserDir());
        Config::WriteConfig();
        return true;
    }

    bool AssetSourceAndroid::AcquireDiscImage(std::string& outPath) {
        while (true) {
            std::string picked;
            std::atomic<bool> done = false;
            const bool opened = pickDiscImage([&](const char* path) {
                picked = path ? path : "";
                done.store(true, std::memory_order_release);
            });

            if (!opened) {
                mPlatform.ShowSimpleMessageBox(
                    cr::platform::IPlatform::MessageBoxFlags::MSG_ERROR,
                    GAME_TITLE,
                    "Game assets not found and this build cannot open a file picker.\n\n"
                    "Copy an extracted game folder into the app storage directory instead.",
                    nullptr);
                return false;
            }

            while (!done.load(std::memory_order_acquire)) {
                mPlatform.PumpEvents();
                mPlatform.Delay(10);
            }

            if (picked.empty()) {
                LOG_INFO("User cancelled file selection.");
                return false;
            }

            if (cr::boot::assets::IsValidDiscImage(picked.c_str())) {
                LOG_INFO("Selected ISO: {}", picked);
                outPath = picked;
                return true;
            }

            mPlatform.ShowSimpleMessageBox(
                cr::platform::IPlatform::MessageBoxFlags::MSG_ERROR,
                "Invalid ISO",
                "Not a recognized Twilight Princess disc image.\n"
                "Wii discs are not supported yet.\n"
                "Supported formats: ISO, GCM, CISO, GCZ, WIA, RVZ, WBFS\n\n"
                "Please select the correct file.",
                nullptr);
        }
    }
}
