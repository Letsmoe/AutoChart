#pragma once

#include <jni.h>

#include <filesystem>

namespace autochart {

enum class ImageFormat { Jpeg, Png };

// Writes an android.graphics.Bitmap. Throws JavaFailure.
void writeBitmap(JNIEnv* environment, jobject bitmap, ImageFormat format, const std::filesystem::path& destination);

}
