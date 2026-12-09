#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <chrono>

#include "Luma/CanvasEditor/CanvasDocument.h"
#include "Luma/Slate/Context.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/Slate/ColorPicker.h"
#include "Luma/UI/CanvasRenderer.h"
#include "Luma/UI/LayoutEngine.h"

namespace Luma::CanvasEditor {

struct CanvasEditorServices {
    struct Camera { u32 id; std::string name; };
    struct Resource { std::string path; std::string name; };
    std::function<std::optional<std::filesystem::path>()> requestSavePath;
    std::function<void(const std::filesystem::path&)> assetAssigned;
    std::function<std::vector<Camera>()> cameras;
    UI::CanvasRenderer::TextureResolver texture;
    std::function<const UI::FontProvider*()> fonts;
    std::function<std::vector<Resource>(bool font)> resources;
    UI::CanvasRenderer::TextureResolver thumbnail;
    // The shared "LUMA ___" brand face, drawn faint bottom-right of the design
    // surface ("LUMA CANVAS") to match the other editor windows; null = none.
    const Slate::Font* watermarkFont = nullptr;
};

class CanvasEditor {
public:
    static std::unique_ptr<CanvasEditor> Open(const std::filesystem::path& path,
                                              CanvasEditorServices services = {},
                                              std::string* error = nullptr);
    static std::unique_ptr<CanvasEditor> Create(std::string name,
                                                CanvasEditorServices services = {});

    const std::filesystem::path& AssetPath() const { return m_document.Path(); }
    bool IsDirty() const;
    std::string Title() const;
    CanvasDocument& Document() { return m_document; }
    const CanvasDocument& Document() const { return m_document; }
    bool Save(std::string* error = nullptr);
    void Draw(Slate::Context& ui, const Slate::Rect& area);
    void DrawFloating(Slate::Context&) {}
    bool Hovered(Slate::Vec2 point) const { return m_area.Contains(point); }
    bool WantsCamera() const {
        return m_stageVisible && (m_previewMode == 1 || (m_previewMode == 2 && m_camera.has_value()));
    }
    std::optional<u32> ChosenCamera() const { return m_previewMode == 2 ? m_camera : std::nullopt; }
    void SetCameraPreview(TextureHandle texture, std::string name, f32 aspect) {
        m_cameraTexture = texture;
        m_cameraName = std::move(name);
        m_cameraAspect = aspect;
    }

private:
    CanvasEditor(CanvasDocument document, CanvasEditorServices services);
    void DrawHierarchy(Slate::Context& ui, const Slate::Rect& area);
    void DrawLibrary(Slate::Context& ui, const Slate::Rect& area);
    void DrawDesignSurface(Slate::Context& ui, const Slate::Rect& area);
    void DrawInspector(Slate::Context& ui, const Slate::Rect& area);
    void DrawTimeline(Slate::Context& ui, const Slate::Rect& area);
    void DrawAnchorPicker(Slate::Context& ui);
    void DrawColorDialog(Slate::Context& ui);
    void FinishTextEdit(bool apply);
    void ResourceSlot(Slate::Context& ui, u64 id, Slate::Rect rect, bool font,
                      UI::ElementId element, const std::string& value);
    enum class ColorTarget { Tint, Track, Text, Outline, Shadow, Background, Canvas, Preview };
    void ColorSwatch(Slate::Context& ui, u64 id, Slate::Rect rect, ColorTarget target,
                     UI::ElementId element, UI::Color current);

    CanvasDocument m_document;
    CanvasEditorServices m_services;
    Slate::DockSpace m_dock;
    std::string m_status;
    std::string m_librarySearch;
    f32 m_libraryScroll = 0, m_treeScroll = 0, m_detailsScroll = 0;
    int m_previewMode = 0;
    int m_fitRequest = 0;
    std::optional<u32> m_camera;
    TextureHandle m_cameraTexture = 0;
    std::string m_cameraName;
    f32 m_cameraAspect = 1.0f;
    UI::CanvasRenderer m_previewRenderer;
    UI::LayoutEngine m_layout;
    std::unique_ptr<UI::CanvasInstance> m_preview;
    u64 m_previewRevision = 0;
    f32 m_zoom = 1.0f;
    Slate::Vec2 m_pan{};
    bool m_panning = false;
    bool m_snap = false;
    bool m_guides = true;
    bool m_advancedDetails = false;
    bool m_customResolution = false;
    enum class TextTarget { Name, Content, AssetName };
    struct TextDraft {
        u64 widget;
        UI::ElementId element;
        TextTarget target;
        std::string value;
    };
    std::optional<TextDraft> m_textDraft;
    UI::ElementId m_anchorPicker{};
    std::optional<ColorTarget> m_colorTarget;
    UI::ElementId m_colorElement{};
    Slate::ColorPicker m_colorPicker;
    Slate::Color m_previewBackground{38, 38, 38, 255};
    bool m_customBackground = false;
    bool m_stageVisible = false;
    bool m_animationPlaying = false;
    bool m_animationPreview = false;
    f32 m_playhead = 0;
    std::optional<f32> m_sampledTime;
    std::chrono::steady_clock::time_point m_animationClock{};
    int m_background = 0;
    UI::ElementId m_pressedButton{};
    int m_detailsPage = 0;
    u64 m_numericId = 0;
    f32 m_numericValue = 0;
    std::vector<UI::ElementId> m_selection;
    enum class Gesture { None, Move, Resize, Rotate, Marquee };
    Gesture m_gesture = Gesture::None;
    Slate::Vec2 m_start{};
    UI::Rect m_dragRect{};
    UI::ElementId m_dragId{};
    f32 m_dragScale = 1.0f;
    Slate::Rect m_area{};
};

}  // namespace Luma::CanvasEditor
