// Runs a .NET program with a copy of the game's own Mono.
// usage: mono_host <folder of the runtime> <folder of the game's assemblies> <program> [arguments...]
#include <windows.h>

#include <cstdio>
#include <string>

namespace {

using MonoDomain = void;
using MonoAssembly = void;

template <typename Function>
Function* find(HMODULE library, const char* name) {
    return reinterpret_cast<Function*>(reinterpret_cast<void*>(GetProcAddress(library, name)));
}

int run(HMODULE mono, int argumentCount, char** arguments) {
    const auto setDirectories = find<void(const char*, const char*)>(mono, "mono_set_dirs");
    const auto setAssembliesPath = find<void(const char*)>(mono, "mono_set_assemblies_path");
    const auto start = find<MonoDomain*(const char*, const char*)>(mono, "mono_jit_init_version");
    const auto open = find<MonoAssembly*(MonoDomain*, const char*)>(mono, "mono_domain_assembly_open");
    const auto execute = find<int(MonoDomain*, MonoAssembly*, int, char**)>(mono, "mono_jit_exec");
    if (!setDirectories || !setAssembliesPath || !start || !open || !execute) {
        std::fputs("This is not a Mono runtime.\n", stderr);
        return 2;
    }
    const std::string configuration = std::string(arguments[1]) + "/etc";
    setDirectories(arguments[2], configuration.c_str());
    setAssembliesPath(arguments[2]);
    MonoDomain* domain = start("AutoChart", "v4.0.30319");
    MonoAssembly* program = open(domain, arguments[3]);
    if (program == nullptr) {
        std::fprintf(stderr, "%s could not be opened.\n", arguments[3]);
        return 2;
    }
    return execute(domain, program, argumentCount - 3, arguments + 3);
}

}

int main(int argumentCount, char** arguments) {
    if (argumentCount < 4) {
        std::fputs("usage: mono_host <runtime> <assemblies> <program> [arguments...]\n", stderr);
        return 2;
    }
    const std::string library = std::string(arguments[1]) + "/EmbedRuntime/mono-2.0-bdwgc.dll";
    HMODULE mono = LoadLibraryA(library.c_str());
    if (mono == nullptr) {
        std::fprintf(stderr, "%s could not be loaded.\n", library.c_str());
        return 2;
    }
    const int result = run(mono, argumentCount, arguments);
    std::fflush(stdout);
    // Mono's own threads would keep the process.
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(result));
}
