#include "jni_calls.hpp"

#include <cstdarg>

namespace autochart::jni {
namespace {

constexpr jint localReferenceCount = 32;

std::string describe(JNIEnv* environment, jthrowable exception) {
    const jmethodID toString = environment->GetMethodID(environment->GetObjectClass(exception), "toString", "()Ljava/lang/String;");
    const auto text = static_cast<jstring>(environment->CallObjectMethod(exception, toString));
    if (environment->ExceptionCheck() || !text) {
        environment->ExceptionClear();
        return "unknown exception";
    }
    const char* characters = environment->GetStringUTFChars(text, nullptr);
    const std::string description = characters;
    environment->ReleaseStringUTFChars(text, characters);
    return description;
}

}

LocalFrame::LocalFrame(JNIEnv* environment) : environment(environment) {
    if (!environment || environment->PushLocalFrame(localReferenceCount) != JNI_OK) {
        throw JavaFailure("no Java environment");
    }
}

LocalFrame::~LocalFrame() {
    environment->PopLocalFrame(nullptr);
}

void throwPendingException(JNIEnv* environment, const char* action) {
    const jthrowable exception = environment->ExceptionOccurred();
    if (!exception) {
        return;
    }
    environment->ExceptionClear();
    throw JavaFailure(std::string(action) + ": " + describe(environment, exception));
}

jobject checkedResult(JNIEnv* environment, jobject result, const char* action) {
    throwPendingException(environment, action);
    if (!result) {
        throw JavaFailure(action);
    }
    return result;
}

jmethodID methodOf(JNIEnv* environment, jobject target, const char* name, const char* signature) {
    const jmethodID method = environment->GetMethodID(environment->GetObjectClass(target), name, signature);
    throwPendingException(environment, name);
    return method;
}

jstring javaString(JNIEnv* environment, const std::string& text) {
    return static_cast<jstring>(checkedResult(environment, environment->NewStringUTF(text.c_str()), "NewStringUTF"));
}

jobject createObject(JNIEnv* environment, const char* className, const char* signature, ...) {
    const jclass type = environment->FindClass(className);
    throwPendingException(environment, className);
    const jmethodID constructor = environment->GetMethodID(type, "<init>", signature);
    throwPendingException(environment, className);
    std::va_list arguments;
    va_start(arguments, signature);
    const jobject object = environment->NewObjectV(type, constructor, arguments);
    va_end(arguments);
    return checkedResult(environment, object, className);
}

jobject callStatic(JNIEnv* environment, const char* className, const char* name, const char* signature, ...) {
    const jclass type = environment->FindClass(className);
    throwPendingException(environment, className);
    const jmethodID method = environment->GetStaticMethodID(type, name, signature);
    throwPendingException(environment, name);
    std::va_list arguments;
    va_start(arguments, signature);
    const jobject result = environment->CallStaticObjectMethodV(type, method, arguments);
    va_end(arguments);
    return checkedResult(environment, result, name);
}

jobject callObject(JNIEnv* environment, jobject target, const char* name, const char* signature) {
    return checkedResult(environment, environment->CallObjectMethod(target, methodOf(environment, target, name, signature)), name);
}

jobject enumValue(JNIEnv* environment, const std::string& className, const char* name) {
    const jclass type = environment->FindClass(className.c_str());
    throwPendingException(environment, className.c_str());
    const jfieldID field = environment->GetStaticFieldID(type, name, ("L" + className + ";").c_str());
    throwPendingException(environment, name);
    return checkedResult(environment, environment->GetStaticObjectField(type, field), name);
}

jint callInt(JNIEnv* environment, jobject target, const char* name) {
    const jint result = environment->CallIntMethod(target, methodOf(environment, target, name, "()I"));
    throwPendingException(environment, name);
    return result;
}

jlong callLong(JNIEnv* environment, jobject target, const char* name) {
    const jlong result = environment->CallLongMethod(target, methodOf(environment, target, name, "()J"));
    throwPendingException(environment, name);
    return result;
}

void callVoid(JNIEnv* environment, jobject target, const char* name, const char* signature, ...) {
    const jmethodID method = methodOf(environment, target, name, signature);
    std::va_list arguments;
    va_start(arguments, signature);
    environment->CallVoidMethodV(target, method, arguments);
    va_end(arguments);
    throwPendingException(environment, name);
}

}
