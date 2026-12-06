// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Math/MathTypes.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lrb::assets
{
struct CharacterDocument;
struct Vertex;
}

namespace lrb::skeleton
{
class WorkingSkeleton;
}

namespace lrb::rig
{
class ControlRig;
}

namespace lrb::core
{

/// Host filesystem abstraction so Core never assumes a specific engine VFS.
class IFileSystemHost
{
public:
    virtual ~IFileSystemHost() = default;

    [[nodiscard]] virtual bool Exists(const std::filesystem::path& path) const = 0;
    [[nodiscard]] virtual std::optional<std::string> ReadTextFile(const std::filesystem::path& path) const = 0;
    virtual bool WriteTextFile(const std::filesystem::path& path, std::string_view content) = 0;
};

/// Default standard-library filesystem host for standalone & headless testing.
class StdFileSystemHost final : public IFileSystemHost
{
public:
    [[nodiscard]] bool Exists(const std::filesystem::path& path) const override;
    [[nodiscard]] std::optional<std::string> ReadTextFile(const std::filesystem::path& path) const override;
    bool WriteTextFile(const std::filesystem::path& path, std::string_view content) override;
};

/// Viewport rendering options passed from the host/editor to the rendering adapter.
struct ViewportRenderOptions
{
    bool showGrid = true;
    bool showAxes = true;
    bool wireframe = false;
    bool showTestGeometry = true;
    bool showMesh = true;
    bool showSkeleton = true;
    bool showRigControls = true;
    bool showSkinWeights = false;
};

/// Engine-independent camera state snapshot.
struct CameraState
{
    math::Vec3 target{0.0f, 0.85f, 0.0f};
    float distance = 3.8f;
    float yawDegrees = 35.0f;
    float pitchDegrees = 20.0f;
    float fovDegrees = 45.0f;
    float nearClip = 0.05f;
    float farClip = 250.0f;
};

/// Host rendering interface for the 3D viewport.
/// Standalone uses OpenGLViewportRenderer; Luma Engine will provide its own adapter in Phase 15.
class IRenderViewportHost
{
public:
    virtual ~IRenderViewportHost() = default;

    virtual bool Initialize() = 0;
    virtual void Shutdown() = 0;
    virtual void Resize(std::uint32_t width, std::uint32_t height) = 0;
    virtual void Render(const CameraState& camera, const ViewportRenderOptions& options) = 0;
    virtual void SetCharacterDocument(const assets::CharacterDocument* document, std::uint32_t selectedBoneIndex = 0xFFFFFFFFu) = 0;
    virtual void SetWorkingSkeleton(const skeleton::WorkingSkeleton* skeleton, std::uint64_t selectedBoneId = 0) = 0;
    virtual void SetControlRig(const rig::ControlRig* rig, std::uint64_t selectedControlId = 0) = 0;
    virtual void SetDeformedCharacterMeshes(
        const std::vector<std::vector<assets::Vertex>>* deformedMeshes,
        const std::vector<std::vector<float>>* selectedBoneWeights = nullptr) = 0;

    /// Returns an opaque texture handle suitable for the UI host (e.g., ImTextureID).
    [[nodiscard]] virtual std::uint64_t GetColorTextureHandle() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t GetWidth() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t GetHeight() const noexcept = 0;
    [[nodiscard]] virtual bool IsInitialized() const noexcept = 0;
};

} // namespace lrb::core
