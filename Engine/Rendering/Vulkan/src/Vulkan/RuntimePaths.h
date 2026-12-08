#pragma once

#include <string>

// Runtime resolution of the engine's shader and content roots for the Vulkan
// renderer.
//
// The build bakes LUMA_SHADER_DIR / LUMA_CONTENT_DIR as absolute paths into the
// source tree (e.g. <repo>/build/shaders, <repo>/Content). Those are correct in
// the editor and when running from the build tree, but a packaged game staged on
// another machine has no such paths — the packager copies the compiled SPIR-V to
// "<exe>/shaders" and the engine content to "<exe>/Content" (see
// Engine/Packaging). These helpers prefer the exe-relative locations when they
// exist and otherwise fall back to the compile-time roots, so the same renderer
// code renders in the editor, the dev-tree standalone runtime, and a packaged
// game without a source tree. Results are resolved once and cached.

namespace Luma::RenderPaths {

// Directory holding compiled SPIR-V shaders (*.spv).
const std::string& ShaderRoot();

// Engine Content directory (sky HDRIs, default textures, ...).
const std::string& ContentRoot();

}  // namespace Luma::RenderPaths
