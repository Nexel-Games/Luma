#pragma once

#include <functional>
#include <string_view>
#include <vector>

#include "Luma/RHI/Renderer.h"
#include "Luma/Slate/Font.h"
#include "Luma/Slate/Types.h"

namespace Luma::Slate {

// Accumulates 2D geometry into an RHI UIDrawData. Draws are batched by
// (texture, clip rect); a new command starts when either changes.
class DrawList {
public:
    void Begin(f32 displayWidth, f32 displayHeight, f32 pixelScale = 1.0f);

    // Anti-aliased edges (ImGui-style 1px alpha fringe) for polygons, rounded
    // rects, circles, rounded outlines and diagonal lines; curves also get
    // radius-adaptive segment counts. Off by default (exact geometry); the
    // editor turns it on once. Persists across Begin().
    void SetAntiAliased(bool on) { m_antiAliased = on; }
    bool AntiAliased() const { return m_antiAliased; }

    // Live counts (pre-Build) for tests + advanced widgets.
    usize vertexCount() const { return m_vertices.size(); }
    usize indexCount() const { return m_indices.size(); }

    void PushClip(Rect clip);
    void PopClip();

    void AddRectFilled(const Rect& rect, Color color);
    void AddRectFilledRounded(const Rect& rect, Color color, f32 radius);
    void AddRectFilledGradient(const Rect& rect, Color top, Color bottom);
    // Horizontal variant of the above: interpolates left -> right. Used by
    // the ColorPicker's saturation/value square (white -> hue), which then
    // gets a transparent -> black vertical fade layered on top (the UI pass
    // alpha-blends, so the two gradients compose into the S/V field).
    void AddRectFilledGradientH(const Rect& rect, Color left, Color right);
    void AddRectOutline(const Rect& rect, Color color, f32 thickness = 1.0f);
    // Outline of a rounded rect (stroke centered on the perimeter). Used for
    // focus rings so they match the rounded field shape instead of cutting
    // sharp corners across it.
    void AddRectOutlineRounded(const Rect& rect, Color color, f32 thickness,
                               f32 radius);
    void AddConvexPolyFilled(const Vec2* points, int count, Color color);
    void AddTriangle(Vec2 a, Vec2 b, Vec2 c, Color color);
    void AddLine(Vec2 a, Vec2 b, Color color, f32 thickness = 1.0f);
    // Approximated with a regular polygon (default 24 segments).
    void AddCircleFilled(Vec2 center, f32 radius, Color color,
                         int segments = 24);
    // Soft shadow: N stacked, progressively larger, translucent rounded rects.
    // `intensity` 0..1 modulates alpha; `radius` matches the receiver's corner
    // radius; `spread` is the outer reach in px (e.g. 6 = subtle lift).
    void AddRectShadow(const Rect& rect, f32 radius, f32 intensity = 0.5f,
                       f32 spread = 6.0f);
    void AddImage(TextureHandle texture, const Rect& dst, const Rect& uv,
                  Color tint);
    // Draws `texture` as a square of side 2*half centered at `center`,
    // rotated counter-clockwise by `rotationRad` (radians) around its
    // center, tinted with `color`. UVs cover the full texture (0,0)..(1,1)
    // mapped to the four rotated corners so the image reads as rotated.
    void AddImageRotated(TextureHandle texture, Vec2 center, f32 half,
                        f32 rotationRad, Color color,
                        const Rect& uv = Rect{0.0f, 0.0f, 1.0f, 1.0f});
    void AddText(const Font& font, Vec2 pos, std::string_view text, Color color);
    // Composites another UI surface into this list, preserving its batches and clips.
    void AppendSurface(const UIDrawData& surface, Vec2 origin, f32 scale);
    // Composites a surface through an arbitrary point transform while
    // retaining the source texture batches.
    void AppendSurfaceTransformed(const UIDrawData& surface,
                                  const std::function<Vec2(Vec2)>& transform,
                                  Rect clip);

    // Layering: commands are independent ranges, so a block of them can be
    // lifted above everything recorded later (modal dialogs draw on top of
    // panels drawn after them). BreakBatch makes the next draw start a new
    // command so ranges never share one.
    usize CommandCount() const { return m_commands.size(); }
    void BreakBatch() { m_breakBatch = true; }
    // A clip that ignores the enclosing one (screen-wide overlays drawn from
    // inside a panel). Pop with PopClip.
    void PushClipAbsolute(Rect clip) { m_clipStack.push_back(clip); }
    void MoveCommandsToBack(usize begin, usize end);

    // Finalizes and returns draw data valid until the next Begin().
    const UIDrawData& Build();

private:
    void EnsureCommand(TextureHandle texture);
    void AddQuad(TextureHandle texture, const Rect& dst, const Rect& uv,
                 Color color);
    Rect CurrentClip() const;
    // Anti-aliased convex fill: core inset 0.5px + 1px fringe fading out.
    void FillConvexAA(const Vec2* points, int count, Color color);
    // Anti-aliased stroke along a polyline (closed = loop), `thickness` wide.
    void StrokeAA(const Vec2* points, int count, bool closed, Color color, f32 thickness);
    // Points of a rounded-rect path (clockwise from the top-left arc).
    static void RoundedRectPath(const Rect& rect, f32 radius, std::vector<Vec2>& out);

    std::vector<UIVertex> m_vertices;
    std::vector<u32> m_indices;
    std::vector<UIDrawCommand> m_commands;
    std::vector<Rect> m_clipStack;
    bool m_breakBatch = false;

    bool m_antiAliased = false;
    f32 m_displayWidth = 0.0f;
    f32 m_displayHeight = 0.0f;
    f32 m_pixelScale = 1.0f;
    UIDrawData m_data;
};

}  // namespace Luma::Slate
