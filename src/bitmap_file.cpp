#include "bitmap_file.hpp"

#include "jni_calls.hpp"

#include <fstream>
#include <vector>

namespace autochart {
namespace {

using namespace jni;

// PNG ignores it.
constexpr jint jpegQuality = 90;

const char* formatName(ImageFormat format) {
    if (format == ImageFormat::Png) {
        return "PNG";
    }
    return "JPEG";
}

}

void writeBitmap(JNIEnv* environment, jobject bitmap, ImageFormat format, const std::filesystem::path& destination) {
    const jobject wanted = enumValue(environment, "android/graphics/Bitmap$CompressFormat", formatName(format));
    const jobject stream = createObject(environment, "java/io/ByteArrayOutputStream");
    const jmethodID compress =
        methodOf(environment, bitmap, "compress", "(Landroid/graphics/Bitmap$CompressFormat;ILjava/io/OutputStream;)Z");
    const jboolean isCompressed = environment->CallBooleanMethod(bitmap, compress, wanted, jpegQuality, stream);
    throwPendingException(environment, "compress");
    if (!isCompressed) {
        throw JavaFailure("compress");
    }
    const jbyteArray bytes = static_cast<jbyteArray>(callObject(environment, stream, "toByteArray", "()[B"));

    std::vector<char> content(environment->GetArrayLength(bytes));
    environment->GetByteArrayRegion(bytes, 0, static_cast<jsize>(content.size()), reinterpret_cast<jbyte*>(content.data()));
    std::ofstream(destination, std::ios::binary).write(content.data(), static_cast<std::streamsize>(content.size()));
}

}
