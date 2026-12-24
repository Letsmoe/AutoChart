#include "cover_art.hpp"

#include "attached_thread.hpp"
#include "autochart/song_library.hpp"
#include "jni_calls.hpp"
#include "main.hpp"
#include "paths.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <vector>

namespace autochart {
namespace {

using namespace jni;

// Every cover in the song list stays in memory, so they are kept small.
constexpr jint coverSize = 256;
constexpr jint jpegQuality = 90;
// Enough to find a cover's colours.
constexpr jint sampleSize = 48;

jbyteArray readImageFile(JNIEnv* environment, const std::filesystem::path& image) {
    std::ifstream file(image, std::ios::binary);
    const std::vector<char> content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const jbyteArray bytes = environment->NewByteArray(static_cast<jsize>(content.size()));
    checkedResult(environment, bytes, "NewByteArray");
    environment->SetByteArrayRegion(bytes, 0, static_cast<jsize>(content.size()), reinterpret_cast<const jbyte*>(content.data()));
    return bytes;
}

// The file is passed as a descriptor because Java strings cannot be made from every file name.
jbyteArray readEmbeddedPicture(JNIEnv* environment, const std::filesystem::path& song) {
    const int descriptor = open(song.c_str(), O_RDONLY | O_CLOEXEC);
    if (descriptor < 0) {
        throw JavaFailure("open");
    }
    // Takes over the descriptor.
    const jobject file =
        callStatic(environment, "android/os/ParcelFileDescriptor", "adoptFd", "(I)Landroid/os/ParcelFileDescriptor;", descriptor);
    const jobject retriever = createObject(environment, "android/media/MediaMetadataRetriever");
    const jobject fileDescriptor = callObject(environment, file, "getFileDescriptor", "()Ljava/io/FileDescriptor;");
    callVoid(environment, retriever, "setDataSource", "(Ljava/io/FileDescriptor;)V", fileDescriptor);
    const jmethodID getPicture = methodOf(environment, retriever, "getEmbeddedPicture", "()[B");
    const jobject picture = environment->CallObjectMethod(retriever, getPicture);
    throwPendingException(environment, "getEmbeddedPicture");
    callVoid(environment, retriever, "release", "()V");
    callVoid(environment, file, "close", "()V");
    return static_cast<jbyteArray>(checkedResult(environment, picture, "no embedded picture"));
}

jobject scaledBitmap(JNIEnv* environment, jobject bitmap, jint size) {
    return callStatic(environment, "android/graphics/Bitmap", "createScaledBitmap",
                      "(Landroid/graphics/Bitmap;IIZ)Landroid/graphics/Bitmap;", bitmap, size, size, JNI_TRUE);
}

jobject squareBitmap(JNIEnv* environment, jbyteArray image, jint size) {
    const jobject bitmap = callStatic(environment, "android/graphics/BitmapFactory", "decodeByteArray", "([BII)Landroid/graphics/Bitmap;",
                                      image, 0, environment->GetArrayLength(image));
    const jint width = callInt(environment, bitmap, "getWidth");
    const jint height = callInt(environment, bitmap, "getHeight");
    const jint side = std::min(width, height);
    const jobject cropped =
        callStatic(environment, "android/graphics/Bitmap", "createBitmap", "(Landroid/graphics/Bitmap;IIII)Landroid/graphics/Bitmap;",
                   bitmap, (width - side) / 2, (height - side) / 2, side, side);
    return scaledBitmap(environment, cropped, size);
}

Color colorOf(jint pixel) {
    const auto part = [pixel](int shift) { return ((pixel >> shift) & 0xFF) / 255.0; };
    return Color{.red = part(16), .green = part(8), .blue = part(0)};
}

std::vector<Color> pixelsOf(JNIEnv* environment, jobject bitmap, jint size) {
    const jintArray array = environment->NewIntArray(size * size);
    checkedResult(environment, array, "NewIntArray");
    callVoid(environment, bitmap, "getPixels", "([IIIIIII)V", array, 0, size, 0, 0, size, size);
    std::vector<jint> pixels(static_cast<std::size_t>(size) * size);
    environment->GetIntArrayRegion(array, 0, size * size, pixels.data());

    std::vector<Color> colors;
    std::transform(pixels.begin(), pixels.end(), std::back_inserter(colors), colorOf);
    return colors;
}

void writeJpeg(JNIEnv* environment, jobject bitmap, const std::filesystem::path& destination) {
    const jclass formatClass = environment->FindClass("android/graphics/Bitmap$CompressFormat");
    throwPendingException(environment, "CompressFormat");
    const jfieldID jpegField = environment->GetStaticFieldID(formatClass, "JPEG", "Landroid/graphics/Bitmap$CompressFormat;");
    const jobject jpeg = checkedResult(environment, environment->GetStaticObjectField(formatClass, jpegField), "JPEG");

    const jobject stream = createObject(environment, "java/io/ByteArrayOutputStream");
    const jmethodID compress =
        methodOf(environment, bitmap, "compress", "(Landroid/graphics/Bitmap$CompressFormat;ILjava/io/OutputStream;)Z");
    const jboolean isCompressed = environment->CallBooleanMethod(bitmap, compress, jpeg, jpegQuality, stream);
    throwPendingException(environment, "compress");
    if (!isCompressed) {
        throw JavaFailure("compress");
    }
    const jbyteArray bytes = static_cast<jbyteArray>(callObject(environment, stream, "toByteArray", "()[B"));

    std::vector<char> content(environment->GetArrayLength(bytes));
    environment->GetByteArrayRegion(bytes, 0, static_cast<jsize>(content.size()), reinterpret_cast<jbyte*>(content.data()));
    std::ofstream(destination, std::ios::binary).write(content.data(), static_cast<std::streamsize>(content.size()));
}

jbyteArray readCover(JNIEnv* environment, const std::filesystem::path& song) {
    if (const auto sidecar = findSidecarCover(song)) {
        return readImageFile(environment, *sidecar);
    }
    return readEmbeddedPicture(environment, song);
}

}

std::filesystem::path prepareCover(const std::filesystem::path& song, const std::filesystem::path& folder) {
    const AttachedThread thread;
    const std::filesystem::path cover = folder / "cover.jpg";
    try {
        const LocalFrame frame(thread.environment);
        writeJpeg(thread.environment, squareBitmap(thread.environment, readCover(thread.environment, song), coverSize), cover);
    } catch (const JavaFailure& failure) {
        logger.info("Using the default cover for {}: {}", song.string(), failure.what());
        return paths::defaultCover;
    }
    return cover;
}

std::vector<Color> coverPixels(const std::filesystem::path& cover) {
    if (cover == paths::defaultCover) {
        return {};
    }
    const AttachedThread thread;
    try {
        const LocalFrame frame(thread.environment);
        const jobject bitmap = squareBitmap(thread.environment, readImageFile(thread.environment, cover), sampleSize);
        return pixelsOf(thread.environment, bitmap, sampleSize);
    } catch (const JavaFailure& failure) {
        logger.info("No colours from {}: {}", cover.string(), failure.what());
        return {};
    }
}

void makeCoverSquare(const std::filesystem::path& image) {
    const AttachedThread thread;
    try {
        const LocalFrame frame(thread.environment);
        writeJpeg(thread.environment, squareBitmap(thread.environment, readImageFile(thread.environment, image), coverSize), image);
    } catch (const JavaFailure& failure) {
        logger.info("Not a cover: {}", failure.what());
    }
}

}
