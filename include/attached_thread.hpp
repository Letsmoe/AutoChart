#pragma once

#include "scotland2/shared/modloader.h"

#include <jni.h>

namespace autochart {

// Attaches the calling thread to the Java VM for as long as this object lives.
class AttachedThread {
public:
    AttachedThread() {
        if (modloader_jvm->GetEnv(reinterpret_cast<void**>(&environment), JNI_VERSION_1_6) == JNI_OK) {
            return;
        }
        attached = modloader_jvm->AttachCurrentThread(&environment, nullptr) == JNI_OK;
    }

    AttachedThread(const AttachedThread&) = delete;

    ~AttachedThread() {
        if (attached) {
            modloader_jvm->DetachCurrentThread();
        }
    }

    JNIEnv* environment = nullptr;

private:
    bool attached = false;
};

}
