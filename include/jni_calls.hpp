#pragma once

#include <jni.h>

#include <stdexcept>
#include <string>

// Short forms of common JNI calls. They throw JavaFailure where Java throws or returns nothing.
namespace autochart::jni {

struct JavaFailure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Frees the local references that are created while it lives.
class LocalFrame {
public:
    explicit LocalFrame(JNIEnv* environment);
    LocalFrame(const LocalFrame&) = delete;
    ~LocalFrame();

private:
    JNIEnv* environment;
};

// The action is named in the failure.
void throwPendingException(JNIEnv* environment, const char* action);
jobject checkedResult(JNIEnv* environment, jobject result, const char* action);

jmethodID methodOf(JNIEnv* environment, jobject target, const char* name, const char* signature);
// Only for text without special characters.
jstring javaString(JNIEnv* environment, const std::string& text);

jobject createObject(JNIEnv* environment, const char* className, const char* signature = "()V", ...);
jobject callStatic(JNIEnv* environment, const char* className, const char* name, const char* signature, ...);
jobject callObject(JNIEnv* environment, jobject target, const char* name, const char* signature);
// A value of a Java enum, whose class is named with slashes.
jobject enumValue(JNIEnv* environment, const std::string& className, const char* name);
jint callInt(JNIEnv* environment, jobject target, const char* name);
jlong callLong(JNIEnv* environment, jobject target, const char* name);
void callVoid(JNIEnv* environment, jobject target, const char* name, const char* signature, ...);

}
