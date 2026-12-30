#include "player_picture_file.hpp"

#include "attached_thread.hpp"
#include "autochart/player_picture.hpp"
#include "bitmap_file.hpp"
#include "jni_calls.hpp"
#include "main.hpp"
#include "paths.hpp"

#include <set>

namespace autochart {
namespace {

using namespace jni;

constexpr jint pictureSize = 192;
constexpr float center = pictureSize / 2.0f;
constexpr float letterSize = pictureSize * 0.6f;
// Puts the middle of a capital letter on the centre.
constexpr float baseline = center + letterSize * 0.36f;
constexpr jint letterColor = -1;

jobject emptyBitmap(JNIEnv* environment) {
    const jobject config = enumValue(environment, "android/graphics/Bitmap$Config", "ARGB_8888");
    return callStatic(environment, "android/graphics/Bitmap", "createBitmap",
                      "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;", pictureSize, pictureSize, config);
}

// Unlike javaString this takes every letter.
jobject letterString(JNIEnv* environment, char32_t letter) {
    const jintArray codePoints = environment->NewIntArray(1);
    checkedResult(environment, codePoints, "NewIntArray");
    const jint codePoint = static_cast<jint>(letter);
    environment->SetIntArrayRegion(codePoints, 0, 1, &codePoint);
    return createObject(environment, "java/lang/String", "([III)V", codePoints, 0, 1);
}

jobject drawnPicture(JNIEnv* environment, const PlayerPicture& picture) {
    const jobject bitmap = emptyBitmap(environment);
    const jobject canvas = createObject(environment, "android/graphics/Canvas", "(Landroid/graphics/Bitmap;)V", bitmap);
    const jobject paint = createObject(environment, "android/graphics/Paint");
    callVoid(environment, paint, "setAntiAlias", "(Z)V", JNI_TRUE);
    callVoid(environment, paint, "setColor", "(I)V", static_cast<jint>(picture.color));
    callVoid(environment, canvas, "drawCircle", "(FFFLandroid/graphics/Paint;)V", center, center, center, paint);

    callVoid(environment, paint, "setColor", "(I)V", letterColor);
    callVoid(environment, paint, "setFakeBoldText", "(Z)V", JNI_TRUE);
    callVoid(environment, paint, "setTextSize", "(F)V", letterSize);
    callVoid(environment, paint, "setTextAlign", "(Landroid/graphics/Paint$Align;)V",
             enumValue(environment, "android/graphics/Paint$Align", "CENTER"));
    callVoid(environment, canvas, "drawText", "(Ljava/lang/String;FFLandroid/graphics/Paint;)V", letterString(environment, picture.letter),
             center, baseline, paint);
    return bitmap;
}

bool drawPicture(const PlayerPicture& picture, const std::filesystem::path& destination) {
    std::error_code failure;
    std::filesystem::create_directories(destination.parent_path(), failure);
    const AttachedThread thread;
    try {
        const LocalFrame frame(thread.environment);
        writeBitmap(thread.environment, drawnPicture(thread.environment, picture), ImageFormat::Png, destination);
    } catch (const JavaFailure& problem) {
        logger.error("No picture for a player: {}", problem.what());
        return false;
    }
    return std::filesystem::exists(destination, failure);
}

}

std::filesystem::path playerPictureFile(const std::string& name, const std::string& playerId) {
    // Lists are rebuilt often; each picture is only tried once.
    static std::set<std::filesystem::path> drawn;
    static std::set<std::filesystem::path> failed;
    const PlayerPicture picture = playerPicture(name, playerId);
    const std::string fileName = std::to_string(static_cast<std::uint32_t>(picture.letter)) + "-" + std::to_string(picture.color) + ".png";
    const std::filesystem::path file = paths::playerPictureDirectory / fileName;
    if (drawn.contains(file)) {
        return file;
    }
    if (failed.contains(file) || !drawPicture(picture, file)) {
        failed.insert(file);
        return paths::defaultCover;
    }
    drawn.insert(file);
    return file;
}

}
