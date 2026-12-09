#pragma once

#include <functional>
#include <limits>
#include <string>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::UI {

// Persistent 128-bit identity stored in Canvas Assets. Runtime handles are
// deliberately separate: an element ID survives rename/reparent while a handle
// is valid only for one live Canvas Instance.
struct ElementId {
    u64 high = 0;
    u64 low = 0;

    bool IsValid() const { return high != 0 || low != 0; }
    bool operator==(const ElementId&) const = default;
};

using ElementTypeId = std::string;

struct RectTransform {
    Math::Vec2 anchorMin{0.0f, 0.0f};
    Math::Vec2 anchorMax{0.0f, 0.0f};
    Math::Vec2 pivot{0.5f, 0.5f};
    Math::Vec2 offsetMin{};
    Math::Vec2 offsetMax{};
    Math::Vec2 scale{1.0f, 1.0f};
    f32 rotationDegrees = 0.0f;
};

struct Rect {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 width = 0.0f;
    f32 height = 0.0f;

    f32 Right() const { return x + width; }
    f32 Bottom() const { return y + height; }
    bool operator==(const Rect&) const = default;
};

struct Insets {
    f32 left = 0.0f;
    f32 top = 0.0f;
    f32 right = 0.0f;
    f32 bottom = 0.0f;
};

enum class LayoutType : u8 { None, Overlay, Horizontal, Vertical, Grid, Wrap };

struct LayoutComponent {
    LayoutType type = LayoutType::None;
    Insets padding{};
    f32 spacing = 0.0f;
    Math::Vec2 preferredSize{100.0f, 30.0f};
    Math::Vec2 minimumSize{};
    Math::Vec2 maximumSize{};  // zero on an axis means unbounded
    f32 flex = 0.0f;
    u32 gridColumns = 1;
    f32 aspectRatio = 0.0f;    // <= 0 disables the aspect constraint
};

struct Color {
    u8 r = 255;
    u8 g = 255;
    u8 b = 255;
    u8 a = 255;

    u32 Packed(f32 opacity = 1.0f) const;
    bool operator==(const Color&) const = default;
};

enum class VisualType : u8 { None, Rectangle, Image, ProgressBar, Shape };
enum class FillDirection : u8 { LeftToRight, RightToLeft, TopToBottom, BottomToTop };
enum class ShapeType : u8 { Rectangle, Ellipse };

struct VisualComponent {
    VisualType type = VisualType::None;
    Color color{};
    Color secondaryColor{32, 32, 32, 255};
    f32 opacity = 1.0f;
    std::string textureAsset;
    Rect uv{0.0f, 0.0f, 1.0f, 1.0f};
    bool clipChildren = false;
    f32 progress = 1.0f;
    FillDirection fillDirection = FillDirection::LeftToRight;
    ShapeType shape = ShapeType::Rectangle;
};

enum class HorizontalTextAlignment : u8 { Left, Center, Right };
enum class VerticalTextAlignment : u8 { Top, Center, Bottom };
enum class TextWrapMode : u8 { NoWrap, Character, Word };

struct TextComponent {
    std::string content;
    std::string fontAsset;
    f32 fontSize = 16.0f;
    Color color{};
    f32 lineSpacing = 1.0f;
    HorizontalTextAlignment horizontalAlignment = HorizontalTextAlignment::Left;
    VerticalTextAlignment verticalAlignment = VerticalTextAlignment::Top;
    TextWrapMode wrap = TextWrapMode::Word;

    // Outline: a colored stroke around glyphs. Width is clamped by the renderer.
    bool outlineEnabled = false;
    Color outlineColor{0, 0, 0, 255};
    f32 outlineWidth = 0.0f;

    // Shadow: an offset, optionally softened, drop shadow behind glyphs.
    bool shadowEnabled = false;
    Color shadowColor{0, 0, 0, 160};
    Math::Vec2 shadowOffset{1.0f, 1.0f};  // pixels, +x right / +y down
    f32 shadowSoftness = 0.0f;            // 0 = hard; >0 approximated with extra copies

    // Background: a filled chip behind the measured text block.
    bool backgroundEnabled = false;
    Color backgroundColor{0, 0, 0, 128};
    Insets backgroundPadding{};
};

enum class RegistryError : u8 {
    None,
    InvalidHandle,
    InvalidParent,
    RootOperation,
    HierarchyCycle,
    DuplicateId,
    AmbiguousPath,
    NotFound,
};

const char* RegistryErrorName(RegistryError error) noexcept;

}  // namespace Luma::UI

namespace std {
template <>
struct hash<Luma::UI::ElementId> {
    size_t operator()(const Luma::UI::ElementId& id) const noexcept {
        return static_cast<size_t>(id.high ^ (id.low + 0x9e3779b97f4a7c15ULL +
                                               (id.high << 6) + (id.high >> 2)));
    }
};
}  // namespace std
