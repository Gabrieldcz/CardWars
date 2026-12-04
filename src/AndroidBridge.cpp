#include "AndroidBridge.hpp"

#ifdef __ANDROID__

#include <android/asset_manager.h>
#include <android_native_app_glue.h>
#include <jni.h>

#include <cstring>
#include <deque>
#include <mutex>

extern "C" struct android_app* GetAndroidApp(void);

namespace {

std::mutex g_inputMutex;
std::deque<cw::android::TextInputResult> g_inputQueue;

class ScopedJni {
public:
    ScopedJni() {
        struct android_app* app = GetAndroidApp();
        if (!app || !app->activity || !app->activity->vm) return;
        vm_ = app->activity->vm;
        clazz_ = app->activity->clazz;
        const jint r = vm_->GetEnv(reinterpret_cast<void**>(&env_), JNI_VERSION_1_6);
        if (r == JNI_EDETACHED) {
            if (vm_->AttachCurrentThread(&env_, nullptr) == JNI_OK) attached_ = true;
            else env_ = nullptr;
        } else if (r != JNI_OK) {
            env_ = nullptr;
        }
    }
    ~ScopedJni() {
        if (env_ && env_->ExceptionCheck()) env_->ExceptionClear();
        if (attached_ && vm_) vm_->DetachCurrentThread();
    }
    ScopedJni(const ScopedJni&) = delete;
    ScopedJni& operator=(const ScopedJni&) = delete;

    JNIEnv* env() const { return env_; }
    jobject activity() const { return clazz_; }
    explicit operator bool() const { return env_ != nullptr && clazz_ != nullptr; }

private:
    JavaVM* vm_ = nullptr;
    JNIEnv* env_ = nullptr;
    jobject clazz_ = nullptr;
    bool attached_ = false;
};

void clearException(JNIEnv* env) {
    if (env && env->ExceptionCheck()) env->ExceptionClear();
}

} // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_cardwars_game_CardWarsActivity_nativeOnTextInput(JNIEnv* env, jclass, jint fieldId, jstring jtext, jboolean accepted) {
    std::string text;
    if (jtext) {
        const char* chars = env->GetStringUTFChars(jtext, nullptr);
        if (chars) {
            text = chars;
            env->ReleaseStringUTFChars(jtext, chars);
        }
    }
    std::lock_guard<std::mutex> lock(g_inputMutex);
    g_inputQueue.push_back(cw::android::TextInputResult{static_cast<int>(fieldId), std::move(text), accepted != JNI_FALSE});
}

namespace cw::android {

std::string internalDataPath() {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->internalDataPath) return ".";
    return std::string(app->activity->internalDataPath);
}

void* assetManager() {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity) return nullptr;
    return app->activity->assetManager;
}

bool readAsset(const char* assetPath, std::vector<unsigned char>& out) {
    out.clear();
    if (!assetPath || !*assetPath) return false;
    auto* mgr = static_cast<AAssetManager*>(assetManager());
    if (!mgr) return false;
    AAsset* asset = AAssetManager_open(mgr, assetPath, AASSET_MODE_BUFFER);
    if (!asset) return false;
    const off64_t len = AAsset_getLength64(asset);
    if (len <= 0 || len > 64LL * 1024 * 1024) {
        AAsset_close(asset);
        return false;
    }
    out.resize(static_cast<std::size_t>(len));
    std::size_t total = 0;
    while (total < out.size()) {
        const int n = AAsset_read(asset, out.data() + total, out.size() - total);
        if (n <= 0) break;
        total += static_cast<std::size_t>(n);
    }
    AAsset_close(asset);
    if (total != out.size()) {
        out.clear();
        return false;
    }
    return true;
}

void promptTextInput(int fieldId, const std::string& title, const std::string& current, bool ipOnly, int maxLen) {
    ScopedJni jni;
    if (!jni) return;
    JNIEnv* env = jni.env();
    jclass cls = env->GetObjectClass(jni.activity());
    if (!cls) { clearException(env); return; }
    jmethodID mid = env->GetMethodID(cls, "showTextInputDialog", "(ILjava/lang/String;Ljava/lang/String;ZI)V");
    if (!mid) {
        clearException(env);
        env->DeleteLocalRef(cls);
        return;
    }
    jstring jTitle = env->NewStringUTF(title.c_str());
    jstring jCur = env->NewStringUTF(current.c_str());
    env->CallVoidMethod(jni.activity(), mid, static_cast<jint>(fieldId), jTitle, jCur, ipOnly ? JNI_TRUE : JNI_FALSE, static_cast<jint>(maxLen));
    clearException(env);
    if (jTitle) env->DeleteLocalRef(jTitle);
    if (jCur) env->DeleteLocalRef(jCur);
    env->DeleteLocalRef(cls);
}

bool pollTextInput(TextInputResult& out) {
    std::lock_guard<std::mutex> lock(g_inputMutex);
    if (g_inputQueue.empty()) return false;
    out = std::move(g_inputQueue.front());
    g_inputQueue.pop_front();
    return true;
}

void setClipboardText(const std::string& text) {
    ScopedJni jni;
    if (!jni) return;
    JNIEnv* env = jni.env();
    jclass cls = env->GetObjectClass(jni.activity());
    if (!cls) { clearException(env); return; }
    jmethodID mid = env->GetMethodID(cls, "setClipboardText", "(Ljava/lang/String;)V");
    if (mid) {
        jstring jText = env->NewStringUTF(text.c_str());
        env->CallVoidMethod(jni.activity(), mid, jText);
        clearException(env);
        if (jText) env->DeleteLocalRef(jText);
    } else {
        clearException(env);
    }
    env->DeleteLocalRef(cls);
}

std::string getClipboardText() {
    ScopedJni jni;
    if (!jni) return {};
    JNIEnv* env = jni.env();
    jclass cls = env->GetObjectClass(jni.activity());
    if (!cls) { clearException(env); return {}; }
    jmethodID mid = env->GetMethodID(cls, "getClipboardText", "()Ljava/lang/String;");
    std::string out;
    if (mid) {
        auto jRes = static_cast<jstring>(env->CallObjectMethod(jni.activity(), mid));
        if (!env->ExceptionCheck() && jRes) {
            const char* chars = env->GetStringUTFChars(jRes, nullptr);
            if (chars) {
                out = chars;
                env->ReleaseStringUTFChars(jRes, chars);
            }
            env->DeleteLocalRef(jRes);
        } else {
            clearException(env);
        }
    } else {
        clearException(env);
    }
    env->DeleteLocalRef(cls);
    return out;
}

std::optional<std::string> httpGet(const std::string& url, const std::string& userAgent, std::size_t maxBytes, std::string& error) {
    ScopedJni jni;
    if (!jni) { error = "JNI indisponível"; return std::nullopt; }
    JNIEnv* env = jni.env();
    jclass cls = env->GetObjectClass(jni.activity());
    if (!cls) { clearException(env); error = "classe Android indisponível"; return std::nullopt; }
    jmethodID mid = env->GetMethodID(cls, "httpGetBytes", "(Ljava/lang/String;Ljava/lang/String;I)[B");
    if (!mid) {
        clearException(env);
        env->DeleteLocalRef(cls);
        error = "httpGetBytes não encontrado";
        return std::nullopt;
    }
    jstring jUrl = env->NewStringUTF(url.c_str());
    jstring jUa = env->NewStringUTF(userAgent.c_str());
    auto jArr = static_cast<jbyteArray>(env->CallObjectMethod(jni.activity(), mid, jUrl, jUa, static_cast<jint>(maxBytes)));
    const bool hadEx = env->ExceptionCheck();
    clearException(env);
    if (jUrl) env->DeleteLocalRef(jUrl);
    if (jUa) env->DeleteLocalRef(jUa);
    env->DeleteLocalRef(cls);
    if (hadEx || !jArr) {
        error = "falha na requisição HTTP Android";
        return std::nullopt;
    }
    const jsize len = env->GetArrayLength(jArr);
    std::string body(static_cast<std::size_t>(len), '\0');
    if (len > 0) {
        env->GetByteArrayRegion(jArr, 0, len, reinterpret_cast<jbyte*>(body.data()));
    }
    env->DeleteLocalRef(jArr);
    return body;
}

} // namespace cw::android

#endif
