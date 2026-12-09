#include "Vulkan/RuntimePaths.h"

#include <filesystem>
#include <system_error>

#include "Luma/Core/Log.h"
#include "Luma/Platform/Process.h"

namespace Luma::RenderPaths {

namespace {

// Returns the directory containing the running executable, or empty on failure.
std::filesystem::path ExeDir() {
    std::filesystem::path exe = Luma::ExecutablePath();
    if (exe.empty()) return {};
    return exe.parent_path();
}

// Resolves a renderer root directory. Prefers "<exe>/<subdir>" when it exists
// (and, when `sentinel` is non-empty, contains that sentinel file), confirming
// it is a populated staged folder rather than an incidental empty directory;
// otherwise returns the compile-time default baked into the build.
std::string Resolve(const char* label, const char* subdir,
                     const char* sentinel, const std::string& compiledDefault) {
    std::error_code ec;
    const std::filesystem::path exeDir = ExeDir();
    if (!exeDir.empty()) {
        const std::filesystem::path candidate = exeDir / subdir;
        if (std::filesystem::is_directory(candidate, ec)) {
            const bool ok =
                (sentinel == nullptr || *sentinel == '\0') ||
                std::filesystem::is_regular_file(candidate / sentinel, ec);
            if (ok) {
                LUMA_LOG_INFO("Vulkan", "{} root resolved exe-relative: {}", label,
                              candidate.string());
                return candidate.string();
            }
        }
    }
    LUMA_LOG_INFO("Vulkan", "{} root using build default: {}", label,
                  compiledDefault);
    return compiledDefault;
}

}  // namespace

const std::string& ShaderRoot() {
    static const std::string kRoot = Resolve(
        "shader", "shaders", "ui.vert.spv",
#if defined(LUMA_SHADER_DIR)
        LUMA_SHADER_DIR
#else
        std::string{}
#endif
    );
    return kRoot;
}

const std::string& ContentRoot() {
    static const std::string kRoot = Resolve(
        "content", "Content", nullptr,
#if defined(LUMA_CONTENT_DIR)
        LUMA_CONTENT_DIR
#else
        std::string{}
#endif
    );
    return kRoot;
}

}  // namespace Luma::RenderPaths
