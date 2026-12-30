#pragma once

#include <objbase.h>
#include <windows.h>
#include <wrl/client.h>

#include <cstdio>
#include <stdexcept>
#include <string>

namespace autochart::pc {

using Microsoft::WRL::ComPtr;

class WindowsFailure : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline void check(HRESULT result, const char* step) {
    if (SUCCEEDED(result)) {
        return;
    }
    char text[96];
    std::snprintf(text, sizeof(text), "%s failed with 0x%08lx", step, static_cast<unsigned long>(result));
    throw WindowsFailure(text);
}

// Lets the calling thread use COM for as long as it lives.
class ComThread {
public:
    ComThread() : result(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ComThread(const ComThread&) = delete;
    ~ComThread() {
        if (SUCCEEDED(result)) {
            CoUninitialize();
        }
    }

private:
    HRESULT result;
};

}
