#include "android_http_client.hpp"

#include "attached_thread.hpp"
#include "autochart/errors.hpp"
#include "autochart/plain_http.hpp"
#include "jni_calls.hpp"
#include "main.hpp"

#include <algorithm>
#include <vector>

namespace autochart {
namespace {

using namespace jni;

constexpr jint timeoutMilliseconds = 15'000;
constexpr jsize partBytes = 64 * 1024;

// Closes the connection when reading was given up. Android keeps those that were read to the end for later
// requests.
class Connection {
public:
    Connection(JNIEnv* environment, const std::string& url)
        : environment(environment),
          object(callObject(environment, createObject(environment, "java/net/URL", "(Ljava/lang/String;)V", javaString(environment, url)),
                            "openConnection", "()Ljava/net/URLConnection;")),
          disconnect(methodOf(environment, object, "disconnect", "()V")) {}

    Connection(const Connection&) = delete;

    ~Connection() {
        if (!isReadToEnd) {
            environment->CallVoidMethod(object, disconnect);
            environment->ExceptionClear();
        }
    }

    JNIEnv* const environment;
    const jobject object;
    bool isReadToEnd = false;

private:
    const jmethodID disconnect;
};

void setHeader(const Connection& connection, const std::string& name, const std::string& value) {
    const LocalFrame frame(connection.environment);
    callVoid(connection.environment, connection.object, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V",
             javaString(connection.environment, name), javaString(connection.environment, value));
}

void sendBody(const Connection& connection, const std::string& body, const CancellationToken& cancellation) {
    JNIEnv* environment = connection.environment;
    const jsize size = static_cast<jsize>(body.size());
    callVoid(environment, connection.object, "setDoOutput", "(Z)V", JNI_TRUE);
    callVoid(environment, connection.object, "setFixedLengthStreamingMode", "(I)V", size);
    const jobject stream = callObject(environment, connection.object, "getOutputStream", "()Ljava/io/OutputStream;");
    const jmethodID write = methodOf(environment, stream, "write", "([BII)V");
    const jbyteArray buffer = environment->NewByteArray(partBytes);
    checkedResult(environment, buffer, "NewByteArray");
    for (jsize start = 0; start < size; start += partBytes) {
        cancellation.throwIfCancelled();
        const jsize count = std::min(partBytes, size - start);
        environment->SetByteArrayRegion(buffer, 0, count, reinterpret_cast<const jbyte*>(body.data() + start));
        environment->CallVoidMethod(stream, write, buffer, 0, count);
        throwPendingException(environment, "write");
    }
    callVoid(environment, stream, "close", "()V");
}

// streamGetter is getInputStream, or getErrorStream for the body of a refusal.
void receiveBody(Connection& connection, const char* streamGetter, const BodyReceiver& receive, const CancellationToken& cancellation) {
    JNIEnv* environment = connection.environment;
    const std::int64_t totalBytes = std::max<std::int64_t>(callLong(environment, connection.object, "getContentLengthLong"), 0);
    const jobject stream =
        environment->CallObjectMethod(connection.object, methodOf(environment, connection.object, streamGetter, "()Ljava/io/InputStream;"));
    throwPendingException(environment, streamGetter);
    // A refusal may come without a body.
    if (!stream) {
        return;
    }
    const jmethodID read = methodOf(environment, stream, "read", "([B)I");
    const jbyteArray buffer = environment->NewByteArray(partBytes);
    checkedResult(environment, buffer, "NewByteArray");
    std::vector<std::byte> part(partBytes);
    while (true) {
        cancellation.throwIfCancelled();
        const jint size = environment->CallIntMethod(stream, read, buffer);
        throwPendingException(environment, "read");
        if (size < 0) {
            callVoid(environment, stream, "close", "()V");
            connection.isReadToEnd = true;
            return;
        }
        environment->GetByteArrayRegion(buffer, 0, size, reinterpret_cast<jbyte*>(part.data()));
        receive(std::span(part).first(size), totalBytes);
    }
}

int exchange(JNIEnv* environment, const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) {
    const LocalFrame frame(environment);
    Connection connection(environment, request.url);
    callVoid(environment, connection.object, "setConnectTimeout", "(I)V", timeoutMilliseconds);
    callVoid(environment, connection.object, "setReadTimeout", "(I)V", timeoutMilliseconds);
    for (const auto& [name, value] : request.headers) {
        setHeader(connection, name, value);
    }
    if (!request.body.empty()) {
        sendBody(connection, request.body, cancellation);
    }
    cancellation.throwIfCancelled();
    const int status = callInt(environment, connection.object, "getResponseCode");
    if (status < 300) {
        receiveBody(connection, "getInputStream", receive, cancellation);
    }
    if (request.keepsRefusalBody && status >= 400 && status < 500) {
        receiveBody(connection, "getErrorStream", receive, cancellation);
    }
    return status;
}

}

int AndroidHttpClient::send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) {
    cancellation.throwIfCancelled();
#ifdef AUTOCHART_LOCAL_SITE
    // Android refuses unencrypted traffic for the game.
    if (request.url.starts_with("http://")) {
        return PlainHttpClient().send(request, receive, cancellation);
    }
#endif
    const AttachedThread thread;
    try {
        return exchange(thread.environment, request, receive, cancellation);
    } catch (const JavaFailure& failure) {
        cancellation.throwIfCancelled();
        logger.error("Request failed: {}", failure.what());
        throw UserError("No connection. Check the headset's Wi-Fi");
    }
}

}
