#include "Luma/Slate/Context.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Luma/Slate/Icons.h"
#include "Luma/Slate/NumericText.h"
#include "Luma/Slate/Theme.h"

namespace Luma::Slate {
namespace {

// GLFW key codes we care about for text editing + menu navigation (avoids a
// GLFW dependency here).
constexpr int kKeyEnter = 257;
constexpr int kKeyBackspace = 259;
constexpr int kKeyDelete = 261;
constexpr int kKeyRight = 262;
constexpr int kKeyLeft = 263;
constexpr int kKeyUp = 265;
constexpr int kKeyDown = 264;
constexpr int kKeyEscape = 256;
constexpr int kKeyHome = 268;
constexpr int kKeyEnd = 269;

}  // namespace

bool Context::Init(Renderer& renderer, const std::string& fontPath,
                   const std::string& titleFontPath, f32 baseSize,
                   f32 titleSize, const std::string& uiFontPath, f32 uiSize,
                   const std::string& mediumFontPath, f32 mediumSize,
                   const std::string& monoFontPath, f32 monoSize,
                   f32 dpiScale) {
    m_dpiScale = dpiScale > 0.0f ? dpiScale : 1.0f;
    const std::string& titlePath =
        titleFontPath.empty() ? fontPath : titleFontPath;
    const std::string& uiPath = uiFontPath.empty() ? titlePath : uiFontPath;
    const std::string& mediumPath =
        mediumFontPath.empty() ? uiPath : mediumFontPath;
    const std::string& monoPath = monoFontPath.empty() ? fontPath : monoFontPath;
    // Sizes are LOGICAL points; `s` is the device pixel ratio used only as the
    // atlas density (Font keeps metrics logical). Widgets lay out in points.
    const f32 s = m_dpiScale;
    bool ok = m_font.LoadFromFile(renderer, fontPath, baseSize, s);
    ok = m_titleFont.LoadFromFile(renderer, titlePath, titleSize, s) && ok;
    ok = m_uiFont.LoadFromFile(renderer, uiPath, uiSize, s) && ok;
    ok = m_mediumFont.LoadFromFile(renderer, mediumPath, mediumSize, s) && ok;
    ok = m_monoFont.LoadFromFile(renderer, monoPath, monoSize, s) && ok;
    // Small muted label font (menu section headers) — 12px, regular weight.
    ok = m_smallFont.LoadFromFile(renderer, fontPath, 12.0f, s) && ok;
    const Typography scale{};
    ok = m_subtitleFont.LoadFromFile(renderer, uiPath, scale.subtitleSize, s) && ok;
    ok = m_headlineFont.LoadFromFile(renderer, titlePath, scale.headlineSize, s) && ok;
    return ok;
}

bool Context::Init(Renderer& renderer, const Typography& type, f32 dpiScale) {
    m_dpiScale = dpiScale > 0.0f ? dpiScale : 1.0f;
    // Persist the typography on the theme so widgets can read sizes/weights
    // from `theme().type` (design-token source of truth).
    m_theme.type = type;

    // Fallback chain: regular -> medium -> semiBold -> bold. Each weight uses
    // the previous non-empty weight's path if its own is missing.
    const std::string& reg = type.uiRegular;
    const std::string& med = type.uiMedium.empty() ? reg : type.uiMedium;
    const std::string& sb = type.uiSemiBold.empty() ? med : type.uiSemiBold;
    const std::string& bd = type.uiBold.empty() ? sb : type.uiBold;
    const std::string& mono = type.mono.empty() ? reg : type.mono;

    // Map design roles to Slate's internal font slots. Sizes come from the
    // typography scale (LOGICAL points) so the whole product stays consistent.
    // `s` is the device pixel ratio, passed as the atlas density only: glyphs
    // bake at pixelSize * dpr for crisp hi-DPI while Font reports logical
    // metrics, so layout is resolution-independent.
    const f32 s = m_dpiScale;
    bool ok = m_font.LoadFromFile(renderer, reg, type.bodySize, s);
    ok = m_mediumFont.LoadFromFile(renderer, med, type.captionSize, s) && ok;
    ok = m_uiFont.LoadFromFile(renderer, sb, type.headingSize, s) && ok;
    ok = m_titleFont.LoadFromFile(renderer, bd, type.titleSize, s) && ok;
    ok = m_subtitleFont.LoadFromFile(renderer, type.subtitleFont.empty() ? sb : type.subtitleFont,
                                     type.subtitleSize, s) && ok;
    ok = m_headlineFont.LoadFromFile(renderer, type.headlineFont.empty() ? bd : type.headlineFont,
                                     type.headlineSize, s) && ok;
    ok = m_monoFont.LoadFromFile(renderer, mono, type.captionSize, s) && ok;
    // Small muted label font (menu section headers) — 12px, regular weight.
    ok = m_smallFont.LoadFromFile(renderer, reg, 12.0f, s) && ok;
    return ok;
}

u64 Context::ID(std::string_view s) {
    u64 hash = 1469598103934665603ull;
    for (char c : s) {
        hash ^= static_cast<u8>(c);
        hash *= 1099511628211ull;
    }
    return hash ? hash : 1;
}

void Context::OnMouseMove(f32 x, f32 y) {
    // Events arrive in physical window pixels; the UI lives in logical points.
    const f32 inv = m_dpiScale > 0.0f ? 1.0f / m_dpiScale : 1.0f;
    m_mouse = {x * inv, y * inv};
}

void Context::OnMouseButton(int button, bool down) {
    if (button < 0 || button > 2) return;
    if (down && !m_mouseDown[button]) {
        m_mousePressed[button] = true;
        // Double-click: second press of the same button within the time
        // window and a few pixels of the previous press.
        const f32 dt = m_time - m_lastClickTime[button];
        const f32 dx = m_mouse.x - m_lastClickPos[button].x;
        const f32 dy = m_mouse.y - m_lastClickPos[button].y;
        if (dt > 0.0f && dt < kDoubleClickTime &&
            dx * dx + dy * dy < 36.0f) {
            m_mouseDoubleClicked[button] = true;
        }
        m_lastClickTime[button] = m_time;
        m_lastClickPos[button] = m_mouse;
    }
    if (!down && m_mouseDown[button]) m_mouseReleased[button] = true;
    m_mouseDown[button] = down;
}

void Context::OnScroll(f32 y) { m_scroll += y; }

void Context::SetClipboardHandlers(ClipboardGet get, ClipboardSet set) {
    m_clipboardGet = std::move(get);
    m_clipboardSet = std::move(set);
}

std::string Context::ClipboardText() const {
    return m_clipboardGet ? m_clipboardGet() : m_clipboard;
}

void Context::SetClipboardText(const std::string& text) {
    if (m_clipboardSet) {
        m_clipboardSet(text);
    } else {
        m_clipboard = text;
    }
}

void Context::OnText(u32 codepoint) {
    if (codepoint >= 32 && codepoint < 127) {
        m_textInput.push_back(static_cast<char>(codepoint));
    }
}

void Context::OnKey(int glfwKey, bool down) {
    if (glfwKey >= 0 && glfwKey < kMaxKeys) {
        m_keysHeld.set(static_cast<usize>(glfwKey), down);
    }
    if (!down) return;
    if (glfwKey >= 0 && glfwKey < kMaxKeys) m_keysPressed.set(static_cast<usize>(glfwKey));
    switch (glfwKey) {
        case kKeyBackspace: m_keyBackspace = true; break;
        case kKeyDelete:    m_keyDelete = true; break;
        case kKeyLeft:      m_keyLeft = true; break;
        case kKeyRight:     m_keyRight = true; break;
        case kKeyUp:        m_keyUp = true; break;
        case kKeyDown:      m_keyDown = true; break;
        case kKeyEscape:    m_keyEscape = true; break;
        case kKeyHome:      m_keyHome = true; break;
        case kKeyEnd:       m_keyEnd = true; break;
        case kKeyEnter:     m_keyEnter = true; break;
        default: break;
    }
}

void Context::BeginFrame(f32 displayWidth, f32 displayHeight, f32 dt) {
    m_displayW = displayWidth;
    m_displayH = displayHeight;
    m_time += dt;
    m_hot = 0;
    m_requestedCursor = CursorShape::Arrow;
    m_pointerLock = false;
    m_focusOrder.clear();
    // The focused widget wasn't drawn last frame (its row went away, e.g.
    // the selection changed): drop focus and abandon any typed text rather
    // than committing it somewhere else later.
    if (m_focus != 0 && !m_focusSeen) {
        m_spinEdits.erase(m_focus);
        if (m_editOwner == m_focus) m_editOwner = 0;
        if (m_focusLostId == m_focus) m_focusLostId = 0;
        m_focus = 0;
        m_focusIsText = false;
    }
    m_focusSeen = false;
    m_mouseDelta = {m_mouse.x - m_prevMouse.x, m_mouse.y - m_prevMouse.y};
    m_prevMouse = m_mouse;
    // Lay out in logical points; hand the device pixel ratio to the draw list so
    // the backend upscales the viewport/scissors to the physical framebuffer.
    m_draw.Begin(displayWidth, displayHeight, m_dpiScale);
    ++m_frame;
    // A spin box that stopped being drawn mid-press (panel closed) ends its
    // scrub: release the pointer lock and the mouse capture.
    if (m_spin.id != 0 && m_spin.lastFrame + 1 < m_frame) {
        if (m_spin.dragging) RequestPointerRestore(m_spin.pressPos);
        if (m_active == m_spin.id) m_active = 0;
        m_spin = {};
    }
    m_drag.BeginFrame(m_mouse, m_mousePressed[0], m_mouseDown[0], m_mouseReleased[0],
                      m_keyEscape);
    // An open menu owns input for the whole frame: panels draw normally but
    // see no pointer / keys, so clicks on (or outside) the menu never reach
    // the widgets underneath. EndFrame restores the real input for the menu.
    // An open modal dialog does the same for everything drawn before it;
    // BeginModal hands the real input back to the dialog's own widgets.
    // A dialog its owner stopped drawing is closed.
    if (m_openModal != 0 && m_modalFrame + 1 < m_frame) m_openModal = 0;
    m_modalDrawing = false;
    m_modalLift = false;
    m_modalDismissed = 0;
    // Clicks a dialog (or a busy lock) blocks: anywhere outside the dialog.
    // Each one flashes the dialog and is reported for the alert sound.
    if ((m_openModal != 0 && !m_menus.IsOpen()) || m_inputLocked) {
        const bool pressed = m_mousePressed[0] || m_mousePressed[1] || m_mousePressed[2];
        if (pressed && (m_inputLocked || !m_modalRect.Contains(m_mouse))) {
            ++m_blockedClicks;
            m_modalFlashTime = m_time;
        }
    }
    if (m_menus.IsOpen() || m_openModal != 0 || m_inputLocked) BlockInput();
}

void Context::BlockInput() {
    if (m_inputBlocked) return;  // the stash already holds the real input
    InputStash& s = m_stash;
    s.mouse = m_mouse;
    s.mouseDelta = m_mouseDelta;
    for (int i = 0; i < 3; ++i) {
        s.down[i] = m_mouseDown[i];
        s.pressed[i] = m_mousePressed[i];
        s.released[i] = m_mouseReleased[i];
        s.doubleClicked[i] = m_mouseDoubleClicked[i];
        m_mouseDown[i] = m_mousePressed[i] = false;
        m_mouseReleased[i] = m_mouseDoubleClicked[i] = false;
    }
    s.scroll = m_scroll;
    s.text = std::move(m_textInput);
    m_textInput.clear();
    s.backspace = m_keyBackspace; s.del = m_keyDelete;
    s.left = m_keyLeft; s.right = m_keyRight;
    s.home = m_keyHome; s.end = m_keyEnd; s.enter = m_keyEnter;
    s.up = m_keyUp; s.downKey = m_keyDown; s.escape = m_keyEscape;
    m_keyBackspace = m_keyDelete = m_keyLeft = m_keyRight = false;
    m_keyHome = m_keyEnd = m_keyEnter = false;
    m_keyUp = m_keyDown = m_keyEscape = false;
    s.keys = m_keysPressed;
    m_keysPressed.reset();
    // Park the pointer far outside every widget (no hover anywhere).
    m_mouse = {-1.0e6f, -1.0e6f};
    m_mouseDelta = {0.0f, 0.0f};
    m_scroll = 0.0f;
    m_inputBlocked = true;
}

void Context::RestoreInput() {
    if (!m_inputBlocked) return;
    const InputStash& s = m_stash;
    m_mouse = s.mouse;
    m_mouseDelta = s.mouseDelta;
    for (int i = 0; i < 3; ++i) {
        // Keep presses that arrived after BeginFrame (none in practice:
        // events are pumped between frames) by OR-ing.
        m_mouseDown[i] = s.down[i];
        m_mousePressed[i] = m_mousePressed[i] || s.pressed[i];
        m_mouseReleased[i] = m_mouseReleased[i] || s.released[i];
        m_mouseDoubleClicked[i] = m_mouseDoubleClicked[i] || s.doubleClicked[i];
    }
    m_scroll += s.scroll;
    m_textInput = s.text + m_textInput;
    m_keyBackspace |= s.backspace; m_keyDelete |= s.del;
    m_keyLeft |= s.left; m_keyRight |= s.right;
    m_keyHome |= s.home; m_keyEnd |= s.end; m_keyEnter |= s.enter;
    m_keyUp |= s.up; m_keyDown |= s.downKey; m_keyEscape |= s.escape;
    m_keysPressed |= s.keys;
    m_inputBlocked = false;
}

void Context::OpenMenu(u64 owner, Vec2 pos, std::vector<MenuEntry> entries,
                       const MenuOptions& options) {
    m_menus.Open(owner, Rect{pos.x, pos.y, 0.0f, 0.0f}, false,
                 std::move(entries), options);
}

int Context::Combo(u64 id, const Rect& rect,
                   const std::vector<std::string>& items, int current) {
    int result = current;
    if (auto it = m_comboPicks.find(id); it != m_comboPicks.end()) {
        result = it->second;
        m_comboPicks.erase(it);
    }
    const bool open = m_menus.IsOpen(id);
    const bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    if (hovered && m_mousePressed[0]) m_active = id;
    bool clicked = false;
    if (m_active == id && m_mouseReleased[0]) {
        clicked = hovered;
        m_active = 0;
    }
    const f32 hoverT = Animate(id ^ 0xC0B0B0ull, hovered || open, m_theme.motion.hover);
    Color fill = Mix(m_theme.fieldBg, m_theme.recessed, hoverT * 0.6f);
    m_draw.AddRectFilledRounded(rect, open ? m_theme.focusRing : m_theme.outline,
                                m_theme.radius.sm);
    m_draw.AddRectFilledRounded(rect.Inset(1.0f, 1.0f), fill,
                                std::max(0.0f, m_theme.radius.sm - 1.0f));
    const f32 chevron = 15.0f;
    const std::string_view label =
        (result >= 0 && result < static_cast<int>(items.size()))
            ? std::string_view(items[static_cast<usize>(result)])
            : std::string_view("-");
    m_draw.PushClip({rect.x + 6.0f, rect.y, rect.w - chevron - 14.0f, rect.h});
    m_draw.AddText(m_uiFont,
                   {rect.x + 8.0f, rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f},
                   label, m_theme.text);
    m_draw.PopClip();
    DrawIcon(*this,
             {rect.Right() - chevron - 6.0f, rect.y + (rect.h - chevron) * 0.5f,
              chevron, chevron},
             Icon::ChevronDown, m_theme.textDim);
    if (clicked) {
        MenuBuilder b;
        for (usize i = 0; i < items.size(); ++i) {
            MenuEntryOptions o;
            o.checked = static_cast<int>(i) == result;
            const int index = static_cast<int>(i);
            b.AddEntry(items[i], {}, [this, id, index] { m_comboPicks[id] = index; }, o);
        }
        MenuOptions mo;
        mo.minWidth = rect.w;
        OpenMenuBelow(id, rect, b.Build(), mo);
    }
    return result;
}

bool Context::IconTextButton(u64 id, const Rect& rect, Icon icon,
                             std::string_view label, Color iconColor,
                             bool active, f32 iconSize) {
    const bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    if (hovered && m_mousePressed[0]) m_active = id;
    bool clicked = false;
    if (m_active == id && m_mouseReleased[0]) {
        clicked = hovered;
        m_active = 0;
    }
    const f32 hoverT = Animate(id ^ 0x1C07E7ull, hovered, m_theme.motion.hover);
    Color fill = Mix(m_theme.button, m_theme.buttonHover, hoverT);
    if (active || m_active == id) fill = m_theme.buttonActive;
    m_draw.AddRectFilledRounded(rect, active ? m_theme.focusRing : m_theme.outline,
                                m_theme.radius.sm);
    m_draw.AddRectFilledRounded(rect.Inset(1.0f, 1.0f), fill,
                                std::max(0.0f, m_theme.radius.sm - 1.0f));
    const f32 is = iconSize;
    const Vec2 ts = m_uiFont.Measure(label);
    const f32 total = is + (label.empty() ? 0.0f : 6.0f + ts.x);
    f32 x = rect.x + (rect.w - total) * 0.5f;
    const Rect iconBox{x, rect.y + (rect.h - is) * 0.5f, is, is};
    if (icon == Icon::Plus) {
        DrawAddGlyph(*this, iconBox, iconColor);  // Add buttons: a bold, legible "+"
    } else {
        DrawIcon(*this, iconBox, icon, iconColor);
    }
    if (!label.empty()) {
        m_draw.AddText(m_uiFont,
                       {x + is + 6.0f, rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f},
                       label, m_theme.buttonText);
    }
    return clicked;
}

void Context::OpenMenuBelow(u64 owner, const Rect& anchor,
                            std::vector<MenuEntry> entries,
                            const MenuOptions& options) {
    m_menus.Open(owner, anchor, true, std::move(entries), options);
}

const UIDrawData& Context::EndFrame() {
    // A dialog whose caller never reached EndModal ends here.
    if (m_modalDrawing) EndModal();
    if (m_modalLift) {
        m_draw.MoveCommandsToBack(m_modalCmdBegin, m_modalCmdEnd);
        m_modalLift = false;
    }
    if (m_popupLift) {
        m_draw.MoveCommandsToBack(m_popupCmdBegin, m_popupCmdEnd);
        m_popupLift = false;
    }
    // Overlay pass: the open menu draws last (on top of every panel, with
    // the clip stack unwound) using the real input hidden from widgets.
    RestoreInput();
    if (m_menus.IsOpen()) {
        m_requestedCursor = CursorShape::Arrow;
        m_menus.Draw(*this);
    }
    if (!m_menus.IsOpen()) BlurField(MenuHost::kSearchFieldId);
    // Tab / Shift+Tab: move focus along this frame's focus chain.
    m_tabFocusId = 0;
    if (keyTab() && m_focus != 0) {
        const auto it = std::find_if(m_focusOrder.begin(), m_focusOrder.end(),
                                     [this](const Focusable& f) { return f.id == m_focus; });
        if (it != m_focusOrder.end() && m_focusOrder.size() > 1) {
            const auto n = static_cast<std::ptrdiff_t>(m_focusOrder.size());
            const std::ptrdiff_t i = it - m_focusOrder.begin();
            const Focusable& next = m_focusOrder[static_cast<usize>(
                (i + (shiftDown() ? n - 1 : 1)) % n)];
            SetFocus(next.id, next.textEntry);
            m_tabFocusId = next.id;
        }
    }
    // Tooltips draw last (above panels and menus). While a menu is open the
    // widgets are input-blocked, so no candidate exists and none shows.
    DrawTooltip();
    DrawDragGhost();
    m_drag.EndFrame();
    // Clear per-frame input accumulators.
    for (int i = 0; i < 3; ++i) {
        m_mousePressed[i] = false;
        m_mouseReleased[i] = false;
        m_mouseDoubleClicked[i] = false;
    }
    m_textInput.clear();
    m_keyBackspace = m_keyDelete = m_keyLeft = m_keyRight = false;
    m_keyHome = m_keyEnd = m_keyEnter = false;
    m_keyUp = m_keyDown = m_keyEscape = false;
    m_keysPressed.reset();
    m_scroll = 0.0f;
    // Evict stale animation entries so the map doesn't grow unbounded.
    for (auto it = m_anim.begin(); it != m_anim.end();) {
        if (m_frame - it->second.lastTouch > kAnimGcAge) {
            it = m_anim.erase(it);
        } else {
            ++it;
        }
    }
    return m_draw.Build();
}

bool Context::BeginDrag(u64 sourceId, const Rect& source, const DragPayload& payload) {
    if (m_menus.IsOpen()) return false;
    const bool dragging = m_drag.Offer(sourceId, source, payload, m_dragDropScope);
    if (dragging) m_requestedCursor = CursorShape::Arrow;
    return dragging;
}

const DragPayload* Context::AcceptDrop(const Rect& target, std::string_view type) {
    // A floating window, modal, or popup can hide pointer clicks from the UI
    // beneath it, but the drag state machine keeps its own real pointer. Do
    // not let a covered drop target accept that global drag while its UI pass
    // is input-blocked.
    if (m_inputBlocked) return nullptr;
    bool hovered = false;
    const DragPayload* payload = m_drag.Accept(target, type, hovered, m_dragDropScope);
    if (hovered) {
        // Unreal-style drop highlight: accent outline on the hovered target.
        m_draw.AddRectOutline(target, m_theme.accent, 2.0f);
    }
    return payload;
}

void Context::DrawDragGhost() {
    if (!m_drag.Active()) return;
    const DragPayload& p = m_drag.Payload();
    const Vec2 mouse = m_drag.Mouse();
    const f32 iconSize = p.icon ? 32.0f : 0.0f;
    const f32 pad = m_theme.space.sm;
    const f32 textW = m_uiFont.Measure(p.label).x;
    const f32 h = std::max(iconSize, m_uiFont.LineHeight()) + pad * 2.0f;
    const Rect ghost{mouse.x + 14.0f, mouse.y + 14.0f,
                     textW + iconSize + pad * (p.icon ? 3.0f : 2.0f), h};
    m_draw.AddRectShadow(ghost, m_theme.radius.md, 0.45f, 10.0f);
    m_draw.AddRectFilledRounded(ghost, m_theme.surface2, m_theme.radius.md);
    m_draw.AddRectOutline(ghost, m_theme.accent, m_theme.border.hairline);
    f32 x = ghost.x + pad;
    if (p.icon) {
        m_draw.AddImage(p.icon, {x, ghost.y + pad, iconSize, iconSize}, {0, 0, 1, 1},
                        Color::RGBA(255, 255, 255, 255));
        x += iconSize + pad;
    }
    m_draw.AddText(m_uiFont, {x, ghost.y + (h - m_uiFont.LineHeight()) * 0.5f}, p.label,
                   m_theme.text);
}

f32 Context::Animate(u64 id, bool active, f32 speed) {
    AnimState& s = m_anim[id];
    s.lastTouch = m_frame;
    f32 target = active ? 1.0f : 0.0f;
    // Exponential lerp: per-second rate, frame-rate independent.
    f32 k = 1.0f - std::exp(-speed * 0.0166f);  // assumes ~60 fps; close enough
    s.value += (target - s.value) * k;
    if (std::fabs(s.value - target) < 1e-4f) s.value = target;
    return s.value;
}

void Context::Panel(const Rect& rect, Color color) {
    m_draw.AddRectFilled(rect, color);
}

void Context::PanelBordered(const Rect& rect, Color fill, Color border,
                            f32 thickness) {
    m_draw.AddRectFilled(rect, fill);
    m_draw.AddRectOutline(rect, border, thickness);
}

void Context::PanelRounded(const Rect& rect, Color color, f32 radius) {
    m_draw.AddRectFilledRounded(rect, color, radius);
}

void Context::PanelRoundedBordered(const Rect& rect, Color fill, Color border,
                                   f32 radius, f32 thickness) {
    m_draw.AddRectFilledRounded(rect, border, radius);
    m_draw.AddRectFilledRounded(rect.Inset(thickness, thickness), fill,
                                radius - thickness);
}

void Context::GradientRect(const Rect& rect, Color top, Color bottom) {
    m_draw.AddRectFilledGradient(rect, top, bottom);
}

void Context::PropertyRowGrid(const Rect& band, f32 dividerX) {
    const Color line = theme().propertyDivider;
    Panel({band.x, band.Bottom() - 1.0f, band.w, 1.0f}, line);
    if (dividerX > band.x)
        Panel({dividerX, band.y, 1.0f, band.h - 1.0f}, line);
}

void Context::HeaderSeparator(const Rect& header) {
    Panel({header.x, header.Bottom() - 1.0f, header.w, 1.0f}, theme().separator);
}

void Context::Triangle(Vec2 a, Vec2 b, Vec2 c, Color color) {
    m_draw.AddTriangle(a, b, c, color);
}

void Context::LogoMark(Vec2 center, f32 radius) {
    if (!m_brandIcon.Valid() || radius <= 0) return;
    const f32 aspect = m_brandIcon.ContentAspect();
    const f32 w = 2 * radius * std::min(aspect, 1.0f);
    const f32 h = w / aspect;
    ImageUV(m_brandIcon.texture, {center.x - w / 2, center.y - h / 2, w, h},
            m_brandIcon.contentUV);
}

void Context::Image(TextureHandle texture, const Rect& rect, Color tint) {
    // Full-colour icon artwork keeps its colours; the tint only fades it.
    if (IsFullColorTexture(texture)) tint = Color::RGBA(255, 255, 255, tint.a);
    m_draw.AddImage(texture, rect, Rect{0.0f, 0.0f, 1.0f, 1.0f}, tint);
}

void Context::PushClip(const Rect& rect) { m_draw.PushClip(rect); }
void Context::PopClip() { m_draw.PopClip(); }

void Context::ImageUV(TextureHandle texture, const Rect& rect, const Rect& uv,
                      Color tint) {
    m_draw.AddImage(texture, rect, uv, tint);
}

void Context::Label(Vec2 pos, std::string_view text, Color color) {
    m_draw.AddText(m_font, pos, text, color);
}

void Context::LabelIn(const Rect& rect, std::string_view text, Color color,
                      Align align, bool title) {
    // Title = splash/big Luma wordmark, otherwise the regular body font.
    Font& f = title ? m_titleFont : m_font;
    Vec2 size = f.Measure(text);
    // Token-driven horizontal padding; left-align to the input token (12px).
    const f32 padX = m_theme.space.lg;
    f32 x = rect.x + padX;
    if (align == Align::Center) x = rect.x + (rect.w - size.x) * 0.5f;
    else if (align == Align::Right) x = rect.Right() - size.x - padX;
    f32 y = rect.y + (rect.h - f.LineHeight()) * 0.5f;
    m_draw.PushClip(rect);
    m_draw.AddText(f, {x, y}, text, color);
    m_draw.PopClip();
}

void Context::LabelInMono(const Rect& rect, std::string_view text, Color color,
                          Align align) {
    // Console / log surface; reads from m_monoFont (loaded by Init's mono path).
    Vec2 size = m_monoFont.Measure(text);
    const f32 padX = m_theme.space.lg;
    f32 x = rect.x + padX;
    if (align == Align::Center) x = rect.x + (rect.w - size.x) * 0.5f;
    else if (align == Align::Right) x = rect.Right() - size.x - padX;
    f32 y = rect.y + (rect.h - m_monoFont.LineHeight()) * 0.5f;
    m_draw.PushClip(rect);
    m_draw.AddText(m_monoFont, {x, y}, text, color);
    m_draw.PopClip();
}

void Context::Heading(const Rect& rect, std::string_view text, Color color,
                      Align align) {
    // Headings use the UI (SemiBold) font for visible weight contrast.
    Vec2 size = m_uiFont.Measure(text);
    const f32 padX = m_theme.space.lg;
    f32 x = rect.x + padX;
    if (align == Align::Center) x = rect.x + (rect.w - size.x) * 0.5f;
    else if (align == Align::Right) x = rect.Right() - size.x - padX;
    f32 y = rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f;
    m_draw.PushClip(rect);
    m_draw.AddText(m_uiFont, {x, y}, text, color);
    m_draw.PopClip();
}

bool Context::Button(u64 id, const Rect& rect, std::string_view label) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;
    bool clicked = false;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }

    // Subtle hover fade-in via Animate: lerp the button fill toward hover
    // colour while hovered, back to rest when not. Speed from the motion
    // token so hover fades are consistent across the product.
    f32 hoverT = Animate(id ^ 0xBEEFCAFEull, hovered, m_theme.motion.hover);
    Color rest = m_theme.button;
    Color bg = Mix(rest, m_theme.buttonHover, hoverT);
    if (m_active == id) bg = Darken(bg, 0.06f);
    m_draw.AddRectFilledRounded(rect, bg, m_theme.rounding);

    // Focus ring: an accent outline that appears whenever the button is
    // held down (mirrors the focus contract from the design spec).
    if (m_active == id) {
        m_draw.AddRectOutline(rect, m_theme.focusRing,
                              m_theme.border.thick);
    }

    Vec2 size = m_uiFont.Measure(label);
    Vec2 pos{rect.x + (rect.w - size.x) * 0.5f,
             rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f};
    m_draw.AddText(m_uiFont, pos, label, m_theme.buttonText);
    return clicked;
}

bool Context::MenuButton(u64 id, const Rect& rect, std::string_view label) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;
    bool clicked = false;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }
    // Menu-bar item: subtle pill on hover, slightly stronger on press. Use the
    // surface ramp so the bar reads as flush chrome, not a button. Hover fades
    // in via Animate (same motion token as Button) instead of popping.
    f32 hoverT = Animate(id ^ 0xBEEFCAFEull, hovered, m_theme.motion.hover);
    if (m_active == id) {
        m_draw.AddRectFilledRounded(rect, m_theme.buttonActive,
                                    m_theme.radius.sm);
    } else if (hoverT > 0.01f) {
        Color fill = m_theme.menu.hoverFill.WithAlpha(
            static_cast<u8>(255.0f * hoverT));
        m_draw.AddRectFilledRounded(rect, fill, m_theme.radius.sm);
    }
    Vec2 size = m_uiFont.Measure(label);
    Vec2 pos{rect.x + (rect.w - size.x) * 0.5f,
             rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f};
    m_draw.AddText(m_uiFont, pos, label, m_theme.text);
    return clicked;
}

void Context::MenuSectionHeader(const Rect& rect, std::string_view label) {
    // Unreal-style popup section header: a hairline divider across the top
    // with small, muted regular-weight text below. Not interactive — the
    // caller owns the vertical gap above the rect (Theme::menu.sectionGap).
    const f32 padX = m_theme.space.sm;  // 4px left/right inset for the divider
    m_draw.AddRectFilled({rect.x + padX, rect.y + 1.0f, rect.w - padX * 2.0f,
                          1.0f},
                         m_theme.separator);
    m_draw.AddText(m_smallFont, {rect.x + padX, rect.y + 5.0f}, label,
                   m_theme.text);
}

bool Context::Tab(u64 id, const Rect& rect, std::string_view label,
                  bool active) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    bool clicked = false;
    if (hovered && m_mousePressed[0]) m_active = id;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }

    // Tabs sit on the panel surface: active gets a raised pill, hover gets a
    // subtle hint. The accent underline below marks the active tab.
    if (active) {
        m_draw.AddRectFilledRounded(rect, m_theme.surface3, m_theme.radius.md);
    } else if (hovered) {
        m_draw.AddRectFilledRounded(rect, m_theme.surface2, m_theme.radius.md);
    }
    if (active) {
        // 2px accent underline (token border.thick), centered under the tab.
        m_draw.AddRectFilled(
            {rect.x + rect.w * 0.25f, rect.Bottom() - 2.0f, rect.w * 0.5f, 2.0f},
            m_theme.accent);
    }
    // Tabs use the UI weight for visible emphasis vs. body text.
    Vec2 size = m_uiFont.Measure(label);
    Vec2 pos{rect.x + (rect.w - size.x) * 0.5f,
             rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f};
    m_draw.AddText(m_uiFont, pos, label,
                   active ? m_theme.text : m_theme.textDim);
    return clicked;
}

bool Context::TextField(u64 id, const Rect& rect, std::string& text,
                        std::string_view placeholder) {
    TextFieldOptions options;
    options.placeholder = placeholder;
    return EditableText(id, rect, text, options).changed;
}

TextResult Context::EditableText(u64 id, const Rect& rect, std::string& text,
                                 const TextFieldOptions& options) {
    TextResult result = EditText(id, rect, rect, text, options);
    const bool focused = m_focus == id && m_editOwner == id;
    DrawFieldChrome(rect, focused);
    DrawFieldText(rect, text, options.placeholder, focused);
    return result;
}

void Context::RegisterFocusable(u64 id, bool textEntry) {
    if (id != 0 && id == m_focus) m_focusSeen = true;
    if (id == 0 || m_inputBlocked) return;
    if (!m_focusOrder.empty() && m_focusOrder.back().id == id) return;  // spin box + its text
    m_focusOrder.push_back({id, textEntry});
}

void Context::SetFocus(u64 id, bool textEntry) {
    if (m_focus == id) {
        m_focusIsText = id != 0 && textEntry;
        return;
    }
    if (m_editOwner != 0 && m_editOwner != id) {
        m_focusLostId = m_editOwner;
        m_editOwner = 0;
    }
    m_focus = id;
    m_focusIsText = id != 0 && textEntry;
    m_focusSeen = true;  // one frame of grace to be drawn
    m_pendingCaret.reset();
}

void Context::BeginEdit(u64 id, const std::string& text, const TextFieldOptions& options) {
    if (m_editOwner == id) return;
    m_edit.maxLength = options.maxLength;
    m_edit.Begin(text, options.selectAllOnFocus || FocusedByTab(id));
    if (m_pendingCaret) {
        m_edit.SetCaret(*m_pendingCaret, false);
        m_pendingCaret.reset();
    }
    m_editOwner = id;
}

TextResult Context::EditText(u64 id, const Rect& hitRect, const Rect& textRect,
                             std::string& text, const TextFieldOptions& options) {
    TextResult result;
    RegisterFocusable(id, true);
    const bool hovered = hitRect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::IBeam;
    }
    // Caret index under a pointer x, in the same layout DrawFieldText uses.
    const f32 originX = textRect.x + m_theme.fieldPadX;
    auto caretAt = [&](f32 x) {
        return CaretFromX(m_edit.Text(), x - originX + m_edit.scroll,
                          [this](std::string_view s) { return m_font.Measure(s).x; });
    };

    // --- Pointer: focus, caret placement, selection ----------------------
    if (m_mousePressed[0]) {
        if (hovered) {
            const bool wasEditing = (m_focus == id && m_editOwner == id);
            SetFocus(id, true);
            BeginEdit(id, text, options);
            if (m_mouseDoubleClicked[0]) {
                m_edit.SelectWordAt(caretAt(m_mouse.x));
            } else if (wasEditing || !options.selectAllOnFocus) {
                m_edit.SetCaret(caretAt(m_mouse.x), wasEditing && shiftDown());
            }
            m_active = id;
        } else if (m_focus == id) {
            SetFocus(0, false);
        }
    }
    if (m_active == id) {
        if (!m_mouseDown[0]) {
            m_active = 0;
        } else if (m_focus == id && m_editOwner == id && !m_mouseDoubleClicked[0] &&
                   (m_mouseDelta.x != 0.0f || m_mouseDelta.y != 0.0f)) {
            m_edit.SetCaret(caretAt(m_mouse.x), true);  // drag-select
        }
    }

    if (m_focusLostId == id) {
        result.commit = TextCommit::OnFocusLost;
        m_focusLostId = 0;
    }
    if (m_focus != id) return result;

    BeginEdit(id, text, options);
    // The caller replaced the text (e.g. a search box's clear button).
    if (text != m_edit.Text()) m_edit.Begin(text, false);

    // --- Keyboard ----------------------------------------------------------
    const bool ctrl = ctrlDown();
    const bool shift = shiftDown();
    if (!options.readOnly) {
        if (!m_textInput.empty()) m_edit.Insert(m_textInput);
        if (m_keyBackspace) m_edit.Backspace(ctrl);
        if (m_keyDelete) m_edit.Delete(ctrl);
    }
    if (m_keyLeft) m_edit.MoveLeft(ctrl, shift);
    if (m_keyRight) m_edit.MoveRight(ctrl, shift);
    if (m_keyHome) m_edit.Home(shift);
    if (m_keyEnd) m_edit.End(shift);
    if (ctrl) {
        constexpr int kA = 65, kC = 67, kV = 86, kX = 88, kY = 89, kZ = 90;
        if (keyPressed(kA)) m_edit.SelectAll();
        if (keyPressed(kC) && m_edit.HasSelection()) SetClipboardText(m_edit.SelectedText());
        if (keyPressed(kX) && m_edit.HasSelection()) {
            SetClipboardText(options.readOnly ? m_edit.SelectedText() : m_edit.Cut());
        }
        if (keyPressed(kV) && !options.readOnly) {
            // Single-line field: line breaks become spaces.
            std::string paste = ClipboardText();
            paste.erase(std::remove(paste.begin(), paste.end(), '\r'), paste.end());
            std::replace(paste.begin(), paste.end(), '\n', ' ');
            std::replace(paste.begin(), paste.end(), '\t', ' ');
            m_edit.Insert(paste);
        }
        if (!options.readOnly && keyPressed(kZ)) {
            if (shift) {
                m_edit.Redo();
            } else {
                m_edit.Undo();
            }
        }
        if (!options.readOnly && keyPressed(kY)) m_edit.Redo();
    }
    if (m_keyEscape && options.revertOnEscape) {
        m_edit.Revert();
        result.commit = TextCommit::OnCleared;
    }
    if (text != m_edit.Text()) {
        text = m_edit.Text();
        result.changed = true;
    }
    if (m_keyEnter && result.commit == TextCommit::None) result.commit = TextCommit::OnEnter;
    if (result.commit == TextCommit::OnEnter || result.commit == TextCommit::OnCleared) {
        SetFocus(0, false);
        m_focusLostId = 0;  // already reported
    }
    return result;
}

void Context::DrawFieldChrome(const Rect& rect, bool focused) {
    // Hairline border, field bg inside, token radius. Focus gets a 2px
    // accent outline (never a fill) per the focus-ring convention. The
    // outline uses the rounded path so it hugs the field's corners.
    const f32 ringT = m_theme.border.hairline;
    const f32 focusT = m_theme.border.thick;
    m_draw.AddRectFilledRounded(rect, m_theme.fieldBorder, m_theme.radius.md);
    m_draw.AddRectFilledRounded(rect.Inset(ringT, ringT), m_theme.fieldBg,
                                std::max(0.0f, m_theme.radius.md - ringT));
    if (focused) {
        Rect fr = rect.Inset(focusT * 0.5f, focusT * 0.5f);
        m_draw.AddRectOutlineRounded(fr, m_theme.focusRing, focusT,
                                     std::max(0.0f, m_theme.radius.md -
                                                     focusT * 0.5f));
    }
}

void Context::DrawFieldText(const Rect& rect, std::string_view text,
                            std::string_view placeholder, bool focused) {
    const f32 padX = m_theme.fieldPadX;
    const f32 originX = rect.x + padX;
    const f32 textY = rect.y + (rect.h - m_font.LineHeight()) * 0.5f;
    const f32 caretH = rect.h - 12.0f;
    const bool blinkOn = std::fmod(m_time, 1.0f) < 0.5f;
    m_draw.PushClip({rect.x + padX * 0.5f, rect.y, rect.w - padX, rect.h});
    if (text.empty()) {
        // Hint stays visible until the first keystroke (caret over it).
        m_draw.AddText(m_font, {originX, textY}, placeholder,
                       focused ? m_theme.textDisabled : m_theme.textDim);
        if (focused && blinkOn) {
            m_draw.AddRectFilled({originX, rect.y + 6.0f, m_theme.caretWidth, caretH},
                                 m_theme.caret);
        }
        m_draw.PopClip();
        return;
    }
    if (!focused) {
        m_draw.AddText(m_font, {originX, textY}, text, m_theme.text);
        m_draw.PopClip();
        return;
    }
    // Focused: draw from the edit state; scroll so the caret stays visible.
    auto width = [this, text](usize n) { return m_font.Measure(text.substr(0, n)).x; };
    const usize caret = std::min(m_edit.Caret(), text.size());
    const f32 caretX = width(caret);
    const f32 visibleW = std::max(rect.w - padX * 2.0f, 1.0f);
    f32& scroll = m_edit.scroll;
    if (caretX - scroll > visibleW) scroll = caretX - visibleW;
    if (caretX - scroll < 0.0f) scroll = caretX;
    scroll = std::clamp(scroll, 0.0f, std::max(0.0f, width(text.size()) - visibleW + 2.0f));
    if (m_edit.HasSelection()) {
        const auto [b, e] = m_edit.Selection();
        const f32 x0 = originX - scroll + width(std::min(b, text.size()));
        const f32 x1 = originX - scroll + width(std::min(e, text.size()));
        m_draw.AddRectFilled({x0, rect.y + 4.0f, x1 - x0, rect.h - 8.0f}, m_theme.textSelection);
    }
    m_draw.AddText(m_font, {originX - scroll, textY}, text, m_theme.text);
    if (blinkOn) {
        m_draw.AddRectFilled({originX - scroll + caretX, rect.y + 6.0f, m_theme.caretWidth, caretH},
                             m_theme.caret);
    }
    m_draw.PopClip();
}

bool Context::Card(u64 id, const Rect& rect, std::string_view title,
                   std::string_view desc, bool selected) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    bool clicked = false;
    if (hovered && m_mousePressed[0]) m_active = id;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }

    // Three-state fill: selected (accentMuted) > hover (surface3) > rest
    // (surface2). Border is hairline by default and a 2px accent when selected.
    // A subtle E1 shadow grounds the card against the panel.
    Color bg = selected
                   ? m_theme.cardSelected
                   : (hovered ? m_theme.cardHover : m_theme.cardBg);
    const f32 borderT = selected ? m_theme.border.thick
                                 : m_theme.border.hairline;
    Color border = selected ? m_theme.accent : m_theme.outline;
    m_draw.AddRectShadow(rect, m_theme.radius.md, 0.20f, 5.0f);
    m_draw.AddRectFilledRounded(rect, border, m_theme.radius.md);
    m_draw.AddRectFilledRounded(rect.Inset(borderT, borderT), bg,
                                std::max(0.0f, m_theme.radius.md - borderT));

    m_draw.PushClip(rect.Inset(m_theme.space.md, m_theme.space.sm));
    Color titleColor = selected ? m_theme.accentText : m_theme.text;
    m_draw.AddText(
        m_uiFont,
        {rect.x + m_theme.space.lg, rect.Bottom() - 46.0f},
        title, titleColor);
    m_draw.AddText(m_font,
                   {rect.x + m_theme.space.lg, rect.Bottom() - 24.0f},
                   desc, m_theme.textDim);
    m_draw.PopClip();
    return clicked;
}

bool Context::ImageCard(u64 id, const Rect& rect, TextureHandle image,
                        bool selected) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    bool clicked = false;
    if (hovered && m_mousePressed[0]) m_active = id;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }

    // Selected = 2px accent border; hovered = outline color border; rest =
    // hairline outline against the panel.
    const f32 borderT = selected ? m_theme.border.thick
                                 : m_theme.border.hairline;
    Color border = selected ? m_theme.accent : m_theme.outline;
    m_draw.AddRectFilledRounded(rect, border, m_theme.radius.md);
    if (image) {
        m_draw.AddImage(image, rect.Inset(borderT, borderT),
                        Rect{0.0f, 0.0f, 1.0f, 1.0f}, Color::RGB(255, 255, 255));
    } else {
        m_draw.AddRectFilledRounded(
            rect.Inset(borderT, borderT), m_theme.cardBg,
            std::max(0.0f, m_theme.radius.md - borderT));
    }
    return clicked;
}

bool Context::IconButton(u64 id, const Rect& rect, TextureHandle icon) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;
    bool clicked = false;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }
    // Same ramp as text buttons for visual consistency across the toolbar.
    Color bg = m_theme.button;
    if (m_active == id) bg = Darken(m_theme.button, 0.06f);
    else if (hovered) bg = m_theme.buttonHover;
    m_draw.AddRectFilledRounded(rect, bg, m_theme.rounding);
    if (icon) {
        // Icon padding from the sizing token (icon 14/16/20, here 14).
        const f32 iconSide = m_theme.size.iconMd;
        f32 s = std::min(rect.w, rect.h) - iconSide;
        s = std::max(s, 1.0f);
        Rect ir{rect.x + (rect.w - s) * 0.5f, rect.y + (rect.h - s) * 0.5f, s,
                s};
        m_draw.AddImage(icon, ir, Rect{0.0f, 0.0f, 1.0f, 1.0f},
                        m_theme.text);
    }
    return clicked;
}

bool Context::Selectable(u64 id, const Rect& rect, std::string_view label,
                         bool selected) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    bool clicked = false;
    if (hovered && m_mousePressed[0]) m_active = id;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }
    // Outliner rows: selected gets accentMuted (low-chroma), hover gets a
    // subtle surface2 lift so the row reads as interactive.
    if (selected) {
        m_draw.AddRectFilledRounded(rect, m_theme.selectionBg, m_theme.radius.sm);
    } else if (hovered) {
        m_draw.AddRectFilledRounded(rect, m_theme.surface2, m_theme.radius.sm);
    }
    m_draw.AddText(
        m_font,
        {rect.x + m_theme.space.md + m_theme.space.xs,
         rect.y + (rect.h - m_font.LineHeight()) * 0.5f},
        label, selected ? m_theme.selectionText : m_theme.text);
    return clicked;
}

bool Context::Selectable(u64 id, const Rect& rect, std::string_view label,
                         bool selected, Icon icon) {
    // Same behavior as the plain overload, but draws an icon glyph at the
    // left and indents the label. Used by the Content Browser's tree pane.
    bool clicked = Selectable(id, rect, label, selected);
    f32 iconSize = rect.h - m_theme.space.xs * 2.0f;
    Rect iconR{rect.x + m_theme.space.xs, rect.y + m_theme.space.xs,
               iconSize, iconSize};
    DrawIcon(*this, iconR, icon,
             selected ? m_theme.selectionText : m_theme.text);
    return clicked;
}

bool Context::Checkbox(u64 id, const Rect& box, std::string_view label,
                       bool& value) {
    CheckState state = value ? CheckState::Checked : CheckState::Unchecked;
    const bool changed = Checkbox(id, box, label, state);
    if (changed) value = (state == CheckState::Checked);
    return changed;
}

bool Context::Checkbox(u64 id, const Rect& box, std::string_view label,
                       CheckState& state) {
    RegisterFocusable(id, false);
    // Clickable region spans the box plus the label, with token padding.
    const f32 labelW = label.empty() ? 0.0f : m_font.Measure(label).x;
    const f32 padX = m_theme.space.md;
    const Rect hitRect{box.x, box.y, box.w + (label.empty() ? 0.0f : padX + labelW), box.h};
    const bool hovered = hitRect.Contains(m_mouse);
    if (hovered) m_hot = id;
    bool toggle = false;
    if (hovered && m_mousePressed[0]) m_active = id;
    if (m_active == id && m_mouseReleased[0]) {
        toggle = hovered;
        m_active = 0;
    }
    if (m_mousePressed[0] && !hovered && m_focus == id) SetFocus(0, false);  // clicked elsewhere
    const bool focused = (m_focus == id);
    if (focused && keySpace()) toggle = true;
    if (toggle) {
        state = (state == CheckState::Checked) ? CheckState::Unchecked : CheckState::Checked;
    }

    // Box: field well with a hairline (accent when hovered / focused);
    // checked and undetermined fill with the accent and carry a glyph.
    const bool pressed = (m_active == id && m_mouseDown[0]);
    const f32 r = m_theme.radius.sm;
    const bool filled = state != CheckState::Unchecked;
    Color fill = filled ? (pressed ? m_theme.accentActive : hovered ? m_theme.accentHover
                                                                   : m_theme.accent)
                        : (pressed ? m_theme.surface3 : m_theme.fieldBg);
    m_draw.AddRectFilledRounded(box, (hovered || focused) && !filled ? m_theme.focusRing
                                                                      : (filled ? fill
                                                                                : m_theme.fieldBorder),
                                r);
    m_draw.AddRectFilledRounded(box.Inset(m_theme.border.hairline, m_theme.border.hairline), fill,
                                std::max(0.0f, r - m_theme.border.hairline));
    if (filled) {
        DrawIcon(*this, box.Inset(1, 1), state == CheckState::Checked ? Icon::Check : Icon::Minus,
                 m_theme.checkGlyph);
    }
    if (focused) {
        const f32 t = m_theme.border.thick;
        m_draw.AddRectOutlineRounded(box.Inset(-t, -t), m_theme.focusRing, t, r + t);
    }
    if (!label.empty()) {
        m_draw.AddText(m_font, {box.Right() + padX, box.y + (box.h - m_font.LineHeight()) * 0.5f},
                       label, m_theme.text);
    }
    return toggle;
}

bool Context::DragFloat(u64 id, const Rect& rect, f32& value, f32 speed,
                        const Color* accent) {
    SpinBoxOptions options;
    options.speed = speed;
    options.accent = accent;
    return SpinBox(id, rect, value, options).changed;
}

NumericResult Context::SpinBox(u64 id, const Rect& rect, f32& value,
                               const SpinBoxOptions& options) {
    f64 v = value;
    const NumericResult r = SpinBoxImpl(id, rect, v, options, false);
    if (r.changed) value = static_cast<f32>(v);
    return r;
}

NumericResult Context::SpinBoxInt(u64 id, const Rect& rect, i32& value,
                                  const SpinBoxOptions& options) {
    SpinBoxOptions o = options;
    o.minFractionalDigits = 0;
    o.maxFractionalDigits = 0;
    f64 v = value;
    const NumericResult r = SpinBoxImpl(id, rect, v, o, true);
    if (r.changed) value = static_cast<i32>(std::llround(v));
    return r;
}

NumericResult Context::SpinBoxImpl(u64 id, const Rect& rect, f64& value,
                                   const SpinBoxOptions& o, bool integer) {
    NumericResult result;
    auto constrain = [&](f64 v) {
        if (integer) {
            v = std::round(v);
        } else if (o.delta > 0.0) {
            v = std::round(v / o.delta) * o.delta;
        }
        if (o.min) v = std::max(v, *o.min);
        if (o.max) v = std::min(v, *o.max);
        return v;
    };
    auto setValue = [&](f64 v) {
        v = constrain(v);
        if (v != value) {
            value = v;
            result.changed = true;
        }
    };
    const bool hasSlider = o.sliderMin && o.sliderMax && *o.sliderMax > *o.sliderMin;
    const f64 exponent = o.sliderExponent > 0.0f ? o.sliderExponent : 1.0;
    // Text shown when typing starts: full precision, no unit.
    auto editText = [&] { return FormatNumber(value, 0, integer ? 0 : 6); };

    RegisterFocusable(id, true);

    // --- Text mode ---------------------------------------------------------
    auto edit = m_spinEdits.find(id);
    if (m_focus == id && edit == m_spinEdits.end()) {
        // Focus arrived without a click (Tab / FocusField): start typing.
        const std::string t = editText();
        edit = m_spinEdits.emplace(id, SpinEdit{t, t}).first;
    }
    if (edit != m_spinEdits.end()) {
        TextFieldOptions to;
        to.selectAllOnFocus = true;
        const TextResult tr = EditableText(id, rect, edit->second.text, to);
        if (tr.commit == TextCommit::OnEnter || tr.commit == TextCommit::OnFocusLost) {
            result.committed = true;
            if (edit->second.text != edit->second.original) {
                if (auto parsed = EvaluateNumericExpression(edit->second.text)) setValue(*parsed);
            }
            m_spinEdits.erase(edit);
        } else if (tr.commit == TextCommit::OnCleared) {
            m_spinEdits.erase(edit);
        } else if (m_focus != id && m_editOwner != id) {
            m_spinEdits.erase(edit);  // focus gone without a commit report
        }
        return result;
    }

    // --- Scrub / click -------------------------------------------------------
    const bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::ResizeEW;
    }
    if (hovered && m_mousePressed[0]) {
        m_active = id;
        m_spin = {};
        m_spin.id = id;
        m_spin.pressPos = m_mouse;
        m_spin.startValue = value;
        m_spin.accum = value;
    }
    if (m_active == id && m_spin.id == id) {
        m_spin.lastFrame = m_frame;
        m_requestedCursor = CursorShape::ResizeEW;
        if (!m_mouseDown[0]) {
            if (m_spin.dragging) {
                result.dragEnded = true;
                RequestPointerRestore(m_spin.pressPos);
            } else {
                // A click (press and release may land in the same frame):
                // start typing with everything selected.
                SetFocus(id, true);
                const std::string t = editText();
                m_spinEdits[id] = SpinEdit{t, t};
            }
            m_active = 0;
            m_spin = {};
        } else if (m_keyEscape && m_spin.dragging) {
            setValue(m_spin.startValue);  // cancel the scrub
            result.dragEnded = true;
            RequestPointerRestore(m_spin.pressPos);
            m_active = 0;
            m_spin = {};
        } else if (!m_mousePressed[0]) {
            const f32 dx = m_mouseDelta.x;
            if (!m_spin.dragging) {
                m_spin.moved += std::abs(dx) + std::abs(m_mouseDelta.y);
                if (m_spin.moved > m_theme.dragThreshold) {
                    m_spin.dragging = true;
                    result.dragStarted = true;
                }
            }
            if (m_spin.dragging) {
                RequestPointerLock(true);
                if (dx != 0.0f) {
                    f64 mult = 1.0;
                    if (shiftDown()) mult *= o.shiftMultiplier;
                    if (ctrlDown()) mult *= o.ctrlMultiplier;
                    if (hasSlider) {
                        const f64 lo = *o.sliderMin, range = *o.sliderMax - lo;
                        const f64 t = std::clamp((m_spin.accum - lo) / range, 0.0, 1.0);
                        f64 frac = std::pow(t, 1.0 / exponent);
                        frac = std::clamp(frac + dx / std::max(rect.w, 1.0f) * mult, 0.0, 1.0);
                        m_spin.accum = lo + std::pow(frac, exponent) * range;
                    } else {
                        m_spin.accum += dx * o.speed * mult;
                    }
                    setValue(m_spin.accum);
                }
            }
        }
    }
    if (o.enableWheel && hovered && m_scroll != 0.0f && m_active == 0) {
        const f64 step = o.delta > 0.0 ? o.delta : (integer ? 1.0 : o.speed * 10.0);
        setValue(value + step * m_scroll);
    }

    // --- Draw ----------------------------------------------------------------
    const bool active = (m_active == id);
    const Color border = (hovered || active) ? m_theme.focusRing : m_theme.fieldBorder;
    const f32 hair = m_theme.border.hairline;
    m_draw.AddRectFilledRounded(rect, border, m_theme.radius.md);
    const Rect inner = rect.Inset(hair, hair);
    const f32 innerR = std::max(0.0f, m_theme.radius.md - hair);
    m_draw.AddRectFilledRounded(inner, m_theme.fieldBg, innerR);
    if (hasSlider) {
        const f64 lo = *o.sliderMin, range = *o.sliderMax - lo;
        const f64 t = std::clamp((value - lo) / range, 0.0, 1.0);
        const f32 frac = static_cast<f32>(std::pow(t, 1.0 / exponent));
        if (frac > 0.0f) {
            m_draw.PushClip({inner.x, inner.y, inner.w * frac, inner.h});
            m_draw.AddRectFilledRounded(inner, (hovered || active) ? m_theme.spinFillHover
                                                                  : m_theme.spinFill, innerR);
            m_draw.PopClip();
        }
    }
    std::string text = FormatNumber(value, o.minFractionalDigits, o.maxFractionalDigits);
    text += o.suffix;
    const f32 textY = rect.y + (rect.h - m_font.LineHeight()) * 0.5f;
    m_draw.PushClip(rect);
    if (o.accent) {
        // Unreal-style channel marker: a thin colored stripe along the
        // field's left edge; the value reads after it.
        const Rect stripe{rect.x + 1.0f, rect.y + 1.0f, 3.0f, rect.h - 2.0f};
        m_draw.AddRectFilledRounded(stripe, *o.accent, 1.5f);
        m_draw.AddText(m_font, {stripe.Right() + 6.0f, textY}, text, m_theme.text);
    } else {
        const Vec2 ts = m_font.Measure(text);
        m_draw.AddText(m_font, {rect.x + (rect.w - ts.x) * 0.5f, textY}, text, m_theme.text);
    }
    m_draw.PopClip();
    return result;
}

bool Context::Vector3Field(u64 id, const Rect& rect, f32* xyz) {
    return VectorField(id, rect, xyz, 3).changed;
}

NumericResult Context::VectorField(u64 id, const Rect& rect, f32* values, int count,
                                   const SpinBoxOptions& options) {
    // Unreal-style channel cells: each value field carries a thin colored
    // stripe at its left edge (red X / green Y / blue Z, the gizmo's axis
    // colors; W neutral) with no letter label - the color is the identifier.
    const Color stripes[4] = {Color::RGB(201, 38, 0), Color::RGB(102, 168, 0),
                              Color::RGB(43, 125, 237), m_theme.textDim};
    count = std::clamp(count, 1, 4);
    const f32 gap = m_theme.space.sm + 2.0f;
    const f32 cellW = (rect.w - gap * static_cast<f32>(count - 1)) / static_cast<f32>(count);
    NumericResult all;
    for (int i = 0; i < count; ++i) {
        const Rect cell{rect.x + static_cast<f32>(i) * (cellW + gap), rect.y, cellW, rect.h};
        SpinBoxOptions o = options;
        o.accent = &stripes[i];
        const NumericResult r = SpinBox(id * 8 + static_cast<u64>(i) + 1, cell, values[i], o);
        all.changed |= r.changed;
        all.committed |= r.committed;
        all.dragStarted |= r.dragStarted;
        all.dragEnded |= r.dragEnded;
    }
    return all;
}

bool Context::CollapsingHeader(u64 id, const Rect& rect, std::string_view label,
                               bool& open) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) m_hot = id;
    bool clicked = false;
    if (hovered && m_mousePressed[0]) m_active = id;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) {
            open = !open;
            clicked = true;
        }
        m_active = 0;
    }

    // Subtle surface lift on hover; no fill when idle. Hairline border only
    // on hover so the rest state reads as a flat section header.
    if (hovered) {
        m_draw.AddRectFilledRounded(rect, m_theme.surface3,
                                    m_theme.radius.md);
    }
    DrawIcon(*this, {rect.x + m_theme.space.lg - 5, rect.y + (rect.h - 15) * 0.5f, 15, 15},
             open ? Icon::ChevronDown : Icon::ChevronRight, open ? m_theme.text : m_theme.textDim);
    m_draw.AddText(
        m_uiFont,
        {rect.x + m_theme.space.lg + 14.0f,
         rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f},
        label, m_theme.text);
    return clicked;
}

bool Context::SplitterV(u64 id, const Rect& region, f32& ratio, Rect& left,
                        Rect& right, f32 thickness) {
    f32 splitX = region.x + region.w * ratio;
    f32 half = thickness * 0.5f;
    f32 hitHalf = std::max(half, 4.0f);  // wider invisible grab zone
    Rect hit{splitX - hitHalf, region.y, hitHalf * 2.0f, region.h};
    bool hovered = hit.Contains(m_mouse);
    if (hovered) m_hot = id;
    if (hovered || m_active == id) m_requestedCursor = CursorShape::ResizeEW;
    if (hovered && m_mousePressed[0]) m_active = id;

    bool dragging = (m_active == id);
    if (dragging) {
        if (!m_mouseDown[0]) {
            m_active = 0;
        } else if (region.w > 1.0f) {
            ratio = std::clamp((m_mouse.x - region.x) / region.w, 0.12f, 0.88f);
            splitX = region.x + region.w * ratio;
        }
    }

    // Panels butt together (shared edge); rest = hairline separator, drag/hover
    // = accent (visible affordance that the divider is grabbable).
    left = {region.x, region.y, splitX - region.x, region.h};
    right = {splitX, region.y, region.Right() - splitX, region.h};
    m_draw.AddRectFilled({splitX - half, region.y, thickness, region.h},
                         (dragging || hovered) ? m_theme.accent
                                               : m_theme.separator);
    return dragging;
}

bool Context::SplitterH(u64 id, const Rect& region, f32& ratio, Rect& top,
                        Rect& bottom, f32 thickness) {
    f32 splitY = region.y + region.h * ratio;
    f32 half = thickness * 0.5f;
    f32 hitHalf = std::max(half, 4.0f);
    Rect hit{region.x, splitY - hitHalf, region.w, hitHalf * 2.0f};
    bool hovered = hit.Contains(m_mouse);
    if (hovered) m_hot = id;
    if (hovered || m_active == id) m_requestedCursor = CursorShape::ResizeNS;
    if (hovered && m_mousePressed[0]) m_active = id;

    bool dragging = (m_active == id);
    if (dragging) {
        if (!m_mouseDown[0]) {
            m_active = 0;
        } else if (region.h > 1.0f) {
            ratio = std::clamp((m_mouse.y - region.y) / region.h, 0.12f, 0.88f);
            splitY = region.y + region.h * ratio;
        }
    }

    top = {region.x, region.y, region.w, splitY - region.y};
    bottom = {region.x, splitY, region.w, region.Bottom() - splitY};
    m_draw.AddRectFilled({region.x, splitY - half, region.w, thickness},
                         (dragging || hovered) ? m_theme.accent
                                               : m_theme.separator);
    return dragging;
}

Rect Context::PanelWithTitle(const Rect& rect, std::string_view title) {
    // Flush docked panel with an active tab (Unity/Unreal style): a surface2
    // header strip with a tab chip that matches the body, an accent underline
    // on the title, and a hairline separator between header and body. A
    // subtle E1 shadow lifts the panel off the window surface.
    const f32 headerH = 28.0f;
    m_draw.AddRectShadow(rect, m_theme.radius.md, 0.18f, 4.0f);
    m_draw.AddRectFilled(rect, m_theme.panelBg);
    m_draw.AddRectFilled({rect.x, rect.y, rect.w, headerH}, m_theme.header);

    // Tab chip merges into the body and carries the accent underline.
    f32 tabW = m_uiFont.Measure(title).x + m_theme.space.xl;
    Rect tab{rect.x, rect.y, tabW, headerH};
    m_draw.AddRectFilled(tab, m_theme.panelBg);
    m_draw.AddRectFilled({tab.x + m_theme.space.md, tab.Bottom() - 2.0f,
                          tab.w - m_theme.space.lg, 2.0f},
                         m_theme.accent);
    m_draw.AddText(
        m_uiFont,
        {rect.x + m_theme.space.lg,
         rect.y + (headerH - m_uiFont.LineHeight()) * 0.5f},
        title, m_theme.text);

    m_draw.AddRectFilled({rect.x, rect.y + headerH, rect.w, 1.0f},
                         m_theme.separator);
    return Rect{rect.x, rect.y + headerH + 1.0f, rect.w,
                rect.h - headerH - 1.0f};
}

// =============================================================================
// New widget catalog (Slice 3 of the design-system spec).
// =============================================================================

bool Context::Toggle(u64 id, const Rect& rect, bool& value) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;
    bool changed = false;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) {
            value = !value;
            changed = true;
        }
        m_active = 0;
    }

    // Pill-shaped track: surface3 resting, accent when on.
    f32 trackH = rect.h;
    f32 rad = trackH * 0.5f;
    Color trackBg = value ? m_theme.accent : m_theme.fieldBorder;
    if (hovered) trackBg = Mix(trackBg, m_theme.surface3, 0.25f);
    m_draw.AddRectFilledRounded(rect, trackBg, rad);

    // Animated thumb: lerps between left (off) and right (on).
    f32 t = Animate(id ^ 0xA5A5A5A5ull, value, m_theme.motion.hover);
    f32 thumbR = trackH * 0.42f;
    f32 cxOff = rect.x + trackH * 0.5f;
    f32 cxOn = rect.Right() - trackH * 0.5f;
    f32 cx = cxOff + (cxOn - cxOff) * t;
    Vec2 thumbCenter{cx, rect.y + trackH * 0.5f};
    m_draw.AddCircleFilled(thumbCenter, thumbR, Color::RGB(255, 255, 255));
    return changed;
}

bool Context::Slider(u64 id, const Rect& rect, f32& value, f32 min, f32 max) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::ResizeEW;
    }
    if (hovered && m_mousePressed[0]) m_active = id;

    bool changed = false;
    if (m_active == id) {
        m_requestedCursor = CursorShape::ResizeEW;
        // Update value as long as the button is held — even if the mouse
        // position hasn't changed since the press (jump-to-cursor on click).
        if (rect.w > 1.0f && max > min && m_mouseDown[0]) {
            f32 t = std::clamp((m_mouse.x - rect.x) / rect.w, 0.0f, 1.0f);
            f32 newValue = min + (max - min) * t;
            if (std::fabs(newValue - value) > 1e-6f) {
                value = newValue;
                changed = true;
            }
        }
        if (!m_mouseDown[0]) m_active = 0;
    }

    // Track + fill.
    f32 mid = rect.y + rect.h * 0.5f;
    f32 trackH = std::max(2.0f, rect.h * 0.12f);
    Rect trackBg{rect.x, mid - trackH * 0.5f, rect.w, trackH};
    m_draw.AddRectFilledRounded(trackBg, m_theme.fieldBorder, trackH * 0.5f);
    f32 frac = (max > min) ? std::clamp((value - min) / (max - min), 0.0f, 1.0f)
                           : 0.0f;
    Rect fill{rect.x, mid - trackH * 0.5f, rect.w * frac, trackH};
    if (fill.w > 0.5f)
        m_draw.AddRectFilledRounded(fill, m_theme.accent, trackH * 0.5f);

    // Thumb (animated focus ring on hover).
    f32 thumbR = std::max(6.0f, rect.h * 0.32f);
    f32 tx = rect.x + rect.w * frac;
    if (hovered) {
        m_draw.AddCircleFilled({tx, mid}, thumbR + 2.0f, m_theme.accentMuted);
    }
    m_draw.AddCircleFilled({tx, mid}, thumbR, m_theme.text);
    return changed;
}

int Context::Dropdown(u64 id, const Rect& rect,
                     const std::vector<std::string>& items, int current) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;

    // Compute the popup rect up front so the outside-click check uses it,
    // not just the field rect.
    f32 itemH = rect.h;
    f32 totalH = items.empty() ? 0.0f
                                : itemH * static_cast<f32>(items.size());
    Rect popupRect{rect.x, rect.Bottom() + 1.0f, rect.w, totalH};
    // Flip above the field if the list would run off the bottom of the display.
    if (popupRect.Bottom() > m_displayH)
        popupRect.y = std::max(0.0f, rect.y - totalH - 1.0f);

    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) {
            m_openPopup = (m_openPopup == id) ? 0 : id;
        }
        m_active = 0;
    }
    // Outside-click dismisses (only if the click is outside both the field
    // and the open popup — clicking an item should not dismiss).
    if (m_openPopup == id && m_mousePressed[0] && !hovered &&
        !popupRect.Contains(m_mouse)) {
        m_openPopup = 0;
    }

    // Closed: field with current selection + chevron.
    Color bg = m_theme.fieldBg;
    m_draw.AddRectFilledRounded(rect, m_theme.fieldBorder,
                                m_theme.radius.md);
    m_draw.AddRectFilledRounded(rect.Inset(m_theme.border.hairline,
                                            m_theme.border.hairline),
                                bg, m_theme.radius.md - m_theme.border.hairline);
    std::string_view sel =
        (current >= 0 && static_cast<usize>(current) < items.size())
            ? std::string_view(items[current])
            : std::string_view{};
    Vec2 ts = m_uiFont.Measure(sel);
    m_draw.AddText(m_uiFont,
                   {rect.x + m_theme.space.md, rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f},
                   sel, m_theme.text);
    DrawIcon(*this,
             {rect.Right() - rect.h, rect.y, rect.h, rect.h},
             m_openPopup == id ? Icon::ChevronUp : Icon::ChevronDown,
             m_theme.textDim);

    // Open: list overlay below the field.
    int clicked = -1;
    if (m_openPopup == id && !items.empty()) {
        // Draw above enclosing panel clips (e.g. a scrolling rack) and above
        // any widgets recorded later: absolute clip while recording, then lift
        // the command range to the front at EndFrame. Mirrors MenuPopup.
        m_draw.BreakBatch();
        m_popupCmdBegin = m_draw.CommandCount();
        m_draw.PushClipAbsolute({0.0f, 0.0f, m_displayW, m_displayH});
        Rect list = popupRect;
        m_draw.AddRectShadow(list, m_theme.radius.md, 0.35f, 8.0f);
        m_draw.AddRectFilledRounded(list, m_theme.surface4,
                                    m_theme.radius.md);
        m_draw.AddRectOutline(list, m_theme.outline, m_theme.border.hairline);
        for (usize i = 0; i < items.size(); ++i) {
            Rect item{list.x, list.y + itemH * static_cast<f32>(i), list.w,
                      itemH};
            bool itemHovered = item.Contains(m_mouse);
            if (itemHovered) {
                m_draw.AddRectFilledRounded(item, m_theme.selectionBg,
                                            m_theme.radius.sm);
                if (m_mousePressed[0]) m_active = id ^ 0xFEEDBEEFull + i;
                if (m_active == (id ^ 0xFEEDBEEFull + i) && m_mouseReleased[0]) {
                    clicked = static_cast<int>(i);
                    m_openPopup = 0;
                    m_active = 0;
                }
            }
            Color itemColor =
                (static_cast<int>(i) == current) ? m_theme.selectionText
                                                 : m_theme.text;
            m_draw.AddText(m_uiFont,
                           {item.x + m_theme.space.md,
                            item.y + (item.h - m_uiFont.LineHeight()) * 0.5f},
                           items[i], itemColor);
        }
        if (clicked >= 0) current = clicked;
        m_draw.PopClip();
        m_popupCmdEnd = m_draw.CommandCount();
        m_draw.BreakBatch();
        m_popupLift = true;
    }
    return current;
}

bool Context::TreeNode(u64 id, const Rect& rect, std::string_view label,
                       Icon icon, bool& open, int depth, bool selected) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;
    bool toggled = false;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) {
            open = !open;
            toggled = true;
        }
        m_active = 0;
    }

    // Background: selected > hover > rest.
    Rect bg = rect.Inset(m_theme.space.xs, 0.0f);
    if (selected) {
        m_draw.AddRectFilledRounded(bg, m_theme.selectionBg, m_theme.radius.sm);
    } else if (hovered) {
        m_draw.AddRectFilledRounded(bg, m_theme.surface2, m_theme.radius.sm);
    }
    // Indent per depth.
    f32 indent = m_theme.space.md * static_cast<f32>(depth + 1);
    // Chevron for the disclosure (chevron is the click target; if you want
    // the whole row to be the target, the caller wraps it as such).
    DrawIcon(*this, {rect.x + indent - m_theme.size.iconMd, rect.y,
                     m_theme.size.iconMd, rect.h},
             open ? Icon::ChevronDown : Icon::ChevronRight, m_theme.textDim);
    // Optional leading icon.
    f32 textX = indent + m_theme.size.iconMd + m_theme.space.sm;
    if (icon != Icon::None) {
        DrawIcon(*this,
                 {rect.x + indent + m_theme.space.sm,
                  rect.y + (rect.h - m_theme.size.iconMd) * 0.5f,
                  m_theme.size.iconMd, m_theme.size.iconMd},
                 icon, m_theme.text);
        textX += m_theme.size.iconMd + m_theme.space.sm;
    }
    m_draw.AddText(m_font,
                   {rect.x + textX, rect.y + (rect.h - m_font.LineHeight()) * 0.5f},
                   label, selected ? m_theme.selectionText : m_theme.text);
    return toggled;
}

Rect Context::PropertyRow(const Rect& rect, std::string_view label,
                          f32 labelWidth, f32 controlHeight) {
    // Subtle hairline divider between rows; the caller paints the field
    // control in the returned rect. Label sits left, vertically centered.
    m_draw.AddRectFilled({rect.x, rect.Bottom() - 1.0f, rect.w, 1.0f},
                         m_theme.separator);
    // The label never runs into the field: clip it to its column.
    m_draw.PushClip({rect.x, rect.y, labelWidth + m_theme.space.md - m_theme.space.xs, rect.h});
    m_draw.AddText(m_font,
                   {rect.x + m_theme.space.md,
                    rect.y + (rect.h - m_font.LineHeight()) * 0.5f},
                   label, m_theme.textDim);
    m_draw.PopClip();
    f32 fieldX = rect.x + labelWidth + m_theme.space.md;
    const f32 fieldHeight = std::clamp(controlHeight, 0.0f, rect.h);
    return Rect{fieldX, rect.y + (rect.h - fieldHeight) * 0.5f,
                std::max(0.0f, rect.Right() - fieldX - m_theme.space.md), fieldHeight};
}

bool Context::SearchBox(u64 id, const Rect& rect, std::string& text,
                        std::string_view placeholder) {
    return SearchBox(id, rect, text, TextureHandle{0}, placeholder);
}

bool Context::SearchBox(u64 id, const Rect& rect, std::string& text,
                        TextureHandle leadingIcon,
                        std::string_view placeholder) {
    // The whole bar is one field: the chrome spans the full rect so the
    // leading icon sits INSIDE the field background; the text zone starts
    // after the icon. The clear-X lives at the bar's right edge.
    f32 iconSide = rect.h;
    Rect textR{rect.x + iconSide, rect.y, rect.w - iconSide, rect.h};

    // Interaction covers the whole bar (clicking the icon zone focuses too).
    TextFieldOptions searchOptions;
    searchOptions.revertOnEscape = false;
    bool changed = EditText(id, rect, textR, text, searchOptions).changed;
    bool focused = (m_focus == id && m_editOwner == id);
    DrawFieldChrome(rect, focused);

    // Leading icon drawn on the field background at the bar's left edge: the
    // supplied texture (e.g. a PNG search-glass) or the pack glyph.
    if (leadingIcon) {
        Rect padR{rect.x + (iconSide - 16.0f) * 0.5f,
                  rect.y + (rect.h - 16.0f) * 0.5f, 16.0f, 16.0f};
        m_draw.AddImage(leadingIcon, padR, {0.0f, 0.0f, 1.0f, 1.0f},
                        m_theme.textDim);
    } else {
        DrawIcon(*this, {rect.x, rect.y, iconSide, rect.h}, Icon::Search,
                 m_theme.textDim);
    }
    if (!text.empty()) {
        if (IconButton(id ^ 0xC1EA12ull,
                      {rect.Right() - iconSide, rect.y, iconSide, rect.h},
                      0)) {
            text.clear();
            changed = true;
        } else {
            DrawIcon(*this,
                     {rect.Right() - iconSide, rect.y, iconSide, rect.h},
                     Icon::Close, m_theme.textDim);
        }
        if (focused) {
            // The clear button paints over the ring's right edge; restore it.
            const f32 focusT = m_theme.border.thick;
            m_draw.AddRectOutlineRounded(rect.Inset(focusT * 0.5f, focusT * 0.5f),
                                         m_theme.focusRing, focusT,
                                         std::max(0.0f, m_theme.radius.md - focusT * 0.5f));
        }
    }

    DrawFieldText(textR, text, placeholder, focused);
    return changed;
}

f32 Context::VerticalScroll(u64 id, const Rect& viewport,
                           f32 contentHeight, f32 scroll) {
    const f32 maxScroll = std::max(0.0f, contentHeight - viewport.h);
    if (maxScroll <= 0.0f) return 0.0f;  // content fits — no bar, no offset
    scroll = std::clamp(scroll, 0.0f, maxScroll);

    const bool hovered = viewport.Contains(m_mouse);

    // Wheel over the region: positive delta (scroll up) moves toward the top.
    if (hovered && m_scroll != 0.0f) {
        scroll = std::clamp(scroll - m_scroll * 40.0f, 0.0f, maxScroll);
        m_scroll = 0.0f;  // consume so nested regions don't double-scroll
    }

    // Scrollbar geometry: a thin bar at the right edge spanning the full
    // viewport height (starts exactly at the top, under the panel header),
    // thumb sized by the visible fraction (min 24px so it stays grabbable).
    const f32 kBarW = 6.0f;
    const f32 kInset = 2.0f;
    Rect track{viewport.Right() - kBarW - kInset, viewport.y, kBarW,
               std::max(0.0f, viewport.h)};
    const f32 thumbH = std::max(24.0f, track.h * (viewport.h / contentHeight));
    const f32 thumbMaxY = std::max(0.0f, track.h - thumbH);
    const f32 thumbY = track.y + thumbMaxY * (scroll / maxScroll);
    Rect thumb{track.x, thumbY, kBarW, thumbH};

    // Thumb drag (active state keyed by id, like buttons).
    if (thumb.Contains(m_mouse) && m_mousePressed[0]) {
        m_active = id;
        m_dragGrab = m_mouse.y - thumb.y;
    }
    bool dragging = (m_active == id);
    if (dragging) {
        if (m_mouseReleased[0]) {
            m_active = 0;
            dragging = false;
        } else if (thumbMaxY > 0.0f) {
            f32 ty = m_mouse.y - m_dragGrab;
            scroll = std::clamp((ty - track.y) / thumbMaxY * maxScroll,
                                0.0f, maxScroll);
        }
    } else if (hovered && m_mousePressed[0] && !thumb.Contains(m_mouse) &&
               track.Contains(m_mouse)) {
        // Track click: jump so the thumb centers on the pointer.
        f32 ty = m_mouse.y - thumbH * 0.5f;
        scroll = std::clamp((ty - track.y) / thumbMaxY * maxScroll,
                            0.0f, maxScroll);
    }

    // Fade the bar in while the pointer is near the region / dragging.
    const f32 alpha = Animate(id ^ 0x5C0u, hovered || dragging,
                              m_theme.motion.hover);
    if (alpha > 0.01f && track.h > 0.0f) {
        u8 trackA = static_cast<u8>(90.0f * alpha);
        u8 thumbA = static_cast<u8>((dragging ? 230.0f : 165.0f) * alpha);
        m_draw.AddRectFilledRounded(track, m_theme.surface3.WithAlpha(trackA),
                                    m_theme.radius.sm);
        m_draw.AddRectFilledRounded(thumb, m_theme.textDim.WithAlpha(thumbA),
                                    m_theme.radius.sm);
    }
    return scroll;
}

int Context::MenuPopup(u64 id, const Rect& anchor,
                       const std::vector<MenuItem>& items) {
    bool open = (m_openPopup == id);
    // Open if requested via outside call (we let the caller pass `anchor` as
    // the click target; here we only render the open popup).
    if (!open) {
        // Detect an "open request" — caller toggled m_openPopup to id externally
        // (the File menu / Inspector's +Component pattern). We still render it.
        if (m_openPopup == id) open = true;
    }
    // Outside-click dismisses.
    if (open && m_mousePressed[0]) {
        // Will be handled per-item; if click misses all, close at end of frame.
        bool inAny = anchor.Contains(m_mouse);
        for (const auto& it : items) {
            (void)it;
        }
        if (!inAny && m_openPopup == id) {
            // Defer the close until we see what's inside the menu rect; the
            // actual close happens after we lay out the menu.
        }
    }

    int clicked = -1;
    if (open) {
        // Draw above enclosing panel clips / later list rows: absolute clip
        // while recording, then lift the command range at EndFrame.
        m_draw.BreakBatch();
        m_popupCmdBegin = m_draw.CommandCount();
        m_draw.PushClipAbsolute({0.0f, 0.0f, m_displayW, m_displayH});
        // Compute menu rect: stack items below the anchor.
        f32 itemH = std::max(22.0f, anchor.h);
        f32 totalH = itemH * static_cast<f32>(items.size());
        f32 menuW = 120.0f;
        for (const MenuItem& mi : items) {
            const f32 labelW = m_uiFont.Measure(mi.label).x +
                m_theme.space.lg + m_theme.size.iconMd + m_theme.space.lg;
            menuW = std::max(menuW, labelW);
        }
        // Match narrow anchors (buttons / fields); ignore full-row anchors so
        // right-click menus stay compact instead of spanning the list.
        if (anchor.w > menuW && anchor.w < 220.0f) menuW = anchor.w;
        Rect menu{anchor.x, anchor.Bottom() + 2.0f, menuW, totalH};
        if (menu.Right() > m_displayW) menu.x = std::max(0.0f, m_displayW - menu.w);
        if (menu.Bottom() > m_displayH) menu.y = std::max(0.0f, anchor.y - totalH - 2.0f);
        m_draw.AddRectShadow(menu, m_theme.radius.md, 0.4f, 10.0f);
        m_draw.AddRectFilledRounded(menu, m_theme.surface4, m_theme.radius.md);
        m_draw.AddRectOutline(menu, m_theme.outline, m_theme.border.hairline);
        f32 y = menu.y;
        for (usize i = 0; i < items.size(); ++i) {
            const MenuItem& mi = items[i];
            Rect row{menu.x, y, menu.w, itemH};
            bool itemHovered = row.Contains(m_mouse);
            if (mi.enabled && itemHovered) {
                m_draw.AddRectFilledRounded(row, m_theme.selectionBg,
                                            m_theme.radius.sm);
                if (m_mousePressed[0]) m_active = id ^ 0xDEADBEEFull + i;
                if (m_active == (id ^ 0xDEADBEEFull + i) && m_mouseReleased[0]) {
                    clicked = static_cast<int>(i);
                    m_active = 0;
                }
            }
            Color tc = mi.enabled ? m_theme.text : m_theme.textDisabled;
            if (mi.icon != Icon::None) {
                DrawIcon(*this,
                         {row.x + m_theme.space.md,
                          row.y + (row.h - m_theme.size.iconMd) * 0.5f,
                          m_theme.size.iconMd, m_theme.size.iconMd},
                         mi.icon, tc);
            }
            m_draw.AddText(m_uiFont,
                           {row.x + m_theme.space.lg + m_theme.size.iconMd,
                            row.y + (row.h - m_uiFont.LineHeight()) * 0.5f},
                           mi.label, tc);
            if (mi.separatorAfter && i + 1 < items.size()) {
                m_draw.AddRectFilled(
                    {row.x + m_theme.space.md, row.Bottom() - 1.0f,
                     row.w - m_theme.space.md * 2.0f, 1.0f},
                    m_theme.separator);
            }
            y += itemH;
        }
        // Outside-click closes the popup if no item was clicked.
        if (clicked < 0 && m_mousePressed[0] && !menu.Contains(m_mouse)) {
            m_openPopup = 0;
        } else if (clicked >= 0) {
            m_openPopup = 0;
        }
        m_draw.PopClip();
        m_popupCmdEnd = m_draw.CommandCount();
        m_draw.BreakBatch();
        m_popupLift = true;
    }
    return clicked;
}

void Context::Tooltip(const Rect& anchor, std::string_view text) {
    Tooltip(ID(text), anchor, text);
}

void Context::Tooltip(u64 id, const Rect& anchor, std::string_view text) {
    if (text.empty() || !anchor.Contains(m_mouse)) return;
    m_tipCandidate = id ? id : 1;
    m_tipCandidateText.assign(text);
}

void Context::DrawTooltip() {
    // Restart the delay whenever the hovered control changes; any click
    // hides the tip until the pointer moves to another control.
    if (m_tipCandidate != m_tipId) {
        m_tipId = m_tipCandidate;
        m_tipStart = m_time;
        m_tipSuppressed = false;
    }
    const bool anyDown = m_mouseDown[0] || m_mouseDown[1] || m_mouseDown[2];
    if (anyDown && m_tipId) m_tipSuppressed = true;
    const u64 shown = m_tipId;
    const std::string text = m_tipCandidateText;
    m_tipCandidate = 0;
    m_tipCandidateText.clear();
    if (!shown || m_tipSuppressed || m_time - m_tipStart < kTooltipDelaySec) return;

    // Lines: title, then a word-wrapped dimmer description.
    const f32 maxW = m_theme.menu.tooltipMaxW;
    std::vector<std::pair<std::string, bool>> lines;  // (text, isTitle)
    usize nl = text.find('\n');
    lines.emplace_back(text.substr(0, nl), true);
    if (nl != std::string::npos) {
        std::string word, line;
        auto flush = [&]() {
            if (word.empty()) return;
            const std::string cand = line.empty() ? word : line + " " + word;
            if (!line.empty() && m_uiFont.Measure(cand).x > maxW) {
                lines.emplace_back(line, false);
                line = word;
            } else {
                line = cand;
            }
            word.clear();
        };
        for (usize i = nl + 1; i < text.size(); ++i) {
            const char c = text[i];
            if (c == ' ' || c == '\n') {
                flush();
                if (c == '\n' && !line.empty()) {
                    lines.emplace_back(line, false);
                    line.clear();
                }
            } else {
                word.push_back(c);
            }
        }
        flush();
        if (!line.empty()) lines.emplace_back(line, false);
    }

    const f32 pad = 8.0f;
    const f32 lh = m_uiFont.LineHeight();
    f32 w = 0.0f;
    for (const auto& l : lines) w = std::max(w, m_uiFont.Measure(l.first).x);
    const f32 gap = lines.size() > 1 ? 4.0f : 0.0f;
    Rect box{m_mouse.x + 14.0f, m_mouse.y + 22.0f, w + pad * 2.0f,
             lh * static_cast<f32>(lines.size()) + gap + pad * 1.5f};
    if (box.Right() > m_displayW - 4.0f) box.x = m_displayW - 4.0f - box.w;
    if (box.Bottom() > m_displayH - 4.0f) box.y = m_mouse.y - box.h - 8.0f;
    box.x = std::max(4.0f, box.x);
    box.y = std::max(4.0f, box.y);

    m_draw.AddRectFilledRounded(box, m_theme.menu.outline, m_theme.radius.sm);
    m_draw.AddRectFilledRounded(box.Inset(1.0f, 1.0f), m_theme.surface0, m_theme.radius.sm);
    f32 y = box.y + pad * 0.75f;
    for (usize i = 0; i < lines.size(); ++i) {
        if (i == 1) y += gap;
        m_draw.AddText(m_uiFont, {box.x + pad, y}, lines[i].first,
                       lines[i].second ? m_theme.text : m_theme.textDim);
        y += lh;
    }
}

Rect Context::BeginModal(u64 id, std::string_view title, const Vec2& size, TextureHandle icon,
                         bool closable, bool accentRule) {
    if (m_openModal != id) {
        m_openModal = id;
        m_modalOk[id] = false;
        m_modalCancel[id] = false;
        m_modalFlashTime = -100.0f;
    }
    m_modalFrame = m_frame;
    m_modalClosable = closable;
    // Everything this dialog draws until EndModal is one layer, lifted above
    // the panels drawn after it at EndFrame.
    m_draw.BreakBatch();
    m_modalCmdBegin = m_draw.CommandCount();
    m_modalDrawing = true;
    // Panels drawn before the dialog were input-blocked (see BeginFrame);
    // the dialog's widgets get the real input. A menu opened from the
    // dialog keeps owning it.
    if (!m_menus.IsOpen() && !m_inputLocked) RestoreInput();
    // The clip stack belongs to whoever called us; the dialog is screen-wide.
    m_draw.PushClipAbsolute({0, 0, m_displayW, m_displayH});
    const Color white = Color::RGBA(255, 255, 255, 255);
    m_draw.AddRectFilled({0, 0, m_displayW, m_displayH}, Color::RGBA(4, 5, 8, 185));
    constexpr f32 kHeaderH = kModalHeaderH;
    constexpr f32 kFooterH = kModalFooterH;
    // Callers sized for the old chrome (32 + 36); grow by the difference so
    // their content rect is unchanged.
    const Vec2 sz{size.x, size.y + (kHeaderH - 32.0f) + (kFooterH - 36.0f)};
    const f32 x = std::floor((m_displayW - sz.x) * 0.5f);
    const f32 y = std::floor((m_displayH - sz.y) * 0.5f);
    const Rect panel{x, y, sz.x, sz.y};
    m_modalRect = panel;
    const f32 r = m_theme.radius.lg;
    // Blocked click: the frame pulses (Windows flashes a modal's caption).
    const f32 since = m_time - m_modalFlashTime;
    const f32 flash = since >= 0.0f && since < 0.6f
                          ? 0.5f + 0.5f * std::cos(since * 6.2831853f * 2.5f)
                          : 0.0f;
    if (flash > 0.0f) {
        m_draw.AddRectOutlineRounded(panel.Inset(-3.0f, -3.0f),
                                     m_theme.accent.WithAlpha(static_cast<u8>(220 * flash)), 2.0f, r + 3.0f);
    }
    m_draw.AddRectFilledRounded(panel, m_theme.surface1, r);
    // Header: brand-tinted wash fading right, accent rule on top.
    const Rect header{panel.x, panel.y, panel.w, kHeaderH};
    m_draw.AddRectFilledGradient({header.x + 1, header.y + 3, header.w - 2, header.h - 3},
                                 Mix(m_theme.surface1, m_theme.accent, 0.10f + 0.12f * flash), m_theme.surface1);
    m_draw.AddRectFilledGradientH({header.x + 1, header.y + 3, header.w * 0.6f, header.h - 3},
                                  m_theme.accent.WithAlpha(40), m_theme.accent.WithAlpha(0));
    if (accentRule) {
        m_draw.AddRectFilledRounded({panel.x, panel.y, panel.w, 4.0f},
                                    Mix(m_theme.accent, white, 0.35f * flash), 2.0f);
    }
    m_draw.AddRectFilledGradientH({panel.x, header.Bottom() - 1.0f, panel.w, 1.0f},
                                  m_theme.accent.WithAlpha(150), m_theme.separator);
    // Icon tile + title.
    const f32 tile = 30.0f;
    const Rect iconTile{panel.x + 12.0f, header.y + 3.0f + (kHeaderH - 3.0f - tile) * 0.5f, tile, tile};
    m_draw.AddRectFilledRounded(iconTile, Color::RGBA(0, 0, 0, 70), m_theme.radius.md);
    m_draw.AddRectOutlineRounded(iconTile, m_theme.accent.WithAlpha(90), 1.0f, m_theme.radius.md);
    if (icon) {
        Image(icon, iconTile.Inset(4.0f, 4.0f));
    } else {
        LogoMark({iconTile.x + tile * 0.5f, iconTile.y + tile * 0.5f}, tile * 0.5f - 6.0f);
    }
    Font& tf = m_subtitleFont.LineHeight() > 0 ? m_subtitleFont : m_uiFont;
    m_draw.AddText(tf, {iconTile.Right() + 10.0f, iconTile.y + (tile - tf.LineHeight()) * 0.5f}, title, white);
    // Close (X) on the right, brand tag beside it.
    f32 tagRight = header.Right() - 18.0f;
    if (closable) {
        const Rect xr{header.Right() - 38.0f, iconTile.y + (tile - 26.0f) * 0.5f, 26.0f, 26.0f};
        const u64 xid = id ^ 0x0C105Eull;
        const bool hover = xr.Contains(m_mouse);
        if (hover) {
            m_hot = xid;
            m_requestedCursor = CursorShape::Hand;
        }
        if (hover && m_mousePressed[0]) m_active = xid;
        bool clicked = false;
        if (m_active == xid && m_mouseReleased[0]) {
            clicked = hover;
            m_active = 0;
        }
        const f32 ht = Animate(xid, hover, m_theme.motion.hover);
        if (ht > 0.01f) {
            m_draw.AddRectFilledRounded(xr, Color::RGBA(232, 17, 35, static_cast<u8>(210 * ht)),
                                        m_theme.radius.md);
        }
        const Vec2 c{xr.x + xr.w * 0.5f, xr.y + xr.h * 0.5f};
        const f32 k = 5.0f;
        const Color xc = Mix(m_theme.textDim, white, std::max(ht, 0.55f));
        m_draw.AddLine({c.x - k, c.y - k}, {c.x + k, c.y + k}, xc, 2.0f);
        m_draw.AddLine({c.x - k, c.y + k}, {c.x + k, c.y - k}, xc, 2.0f);
        if (clicked || (m_keyEscape && !m_menus.IsOpen())) {
            m_modalDismissed = id;
            m_keyEscape = false;
        }
        tagRight = xr.x - 12.0f;
    }
    const std::string_view tag = "LUMA ENGINE";
    const Vec2 tagSz = m_uiFont.Measure(tag);
    m_draw.AddText(m_uiFont, {tagRight - tagSz.x, iconTile.y + (tile - m_uiFont.LineHeight()) * 0.5f}, tag,
                   m_theme.accent.WithAlpha(150));
    // Footer band for the buttons.
    const Rect footer{panel.x, panel.Bottom() - kFooterH, panel.w, kFooterH};
    const Color footerBg = Darken(m_theme.surface1, 0.22f);
    m_draw.AddRectFilledRounded(footer, footerBg, r);
    m_draw.AddRectFilled({footer.x, footer.y, footer.w, r}, footerBg);
    m_draw.AddRectFilled({footer.x, footer.y, footer.w, 1.0f}, m_theme.separator);
    // Frame on top of everything.
    m_draw.AddRectOutlineRounded(panel, Mix(m_theme.outline, m_theme.accent, 0.25f + 0.6f * flash),
                                 m_theme.border.hairline, r);
    const f32 pad = m_theme.space.lg + 4.0f;
    return Rect{panel.x + pad, header.Bottom() + m_theme.space.lg + 2.0f, panel.w - pad * 2.0f,
                footer.y - header.Bottom() - m_theme.space.lg * 2.0f - 2.0f};
}

void Context::EndModal() {
    if (!m_modalDrawing) return;
    m_draw.PopClip();
    m_modalCmdEnd = m_draw.CommandCount();
    m_draw.BreakBatch();
    m_modalDrawing = false;
    m_modalLift = true;
    // Widgets drawn after the dialog this frame sit behind it: no input.
    BlockInput();
}

bool Context::ModalDismissed(u64 id) {
    if (m_modalDismissed != id || m_openModal != id) return false;
    m_modalDismissed = 0;
    m_openModal = 0;
    return true;
}

void Context::BusyModal(u64 id, std::string_view title, std::string_view status, f32 progress,
                        TextureHandle icon) {
    const Rect content = BeginModal(id, title, {460.0f, 120.0f}, icon, false);
    m_draw.AddText(m_font, {content.x, content.y + 4.0f}, status, Color::RGBA(255, 255, 255, 255));
    const Rect bar{content.x, content.y + 44.0f, content.w, 10.0f};
    m_draw.AddRectFilledRounded(bar, Color::RGBA(0, 0, 0, 90), 5.0f);
    if (progress >= 0.0f) {
        const f32 p = std::clamp(progress, 0.0f, 1.0f);
        if (p > 0.0f) m_draw.AddRectFilledRounded({bar.x, bar.y, bar.w * p, bar.h}, m_theme.accent, 5.0f);
    } else {
        // Indeterminate: a segment sweeping across.
        const f32 seg = bar.w * 0.28f;
        const f32 t = std::fmod(m_time * 0.8f, 1.0f);
        const f32 sx = bar.x - seg + (bar.w + seg) * t;
        const f32 x0 = std::max(sx, bar.x);
        const f32 x1 = std::min(sx + seg, bar.Right());
        if (x1 > x0) m_draw.AddRectFilledRounded({x0, bar.y, x1 - x0, bar.h}, m_theme.accent, 5.0f);
    }
    m_draw.AddText(m_uiFont, {content.x, content.Bottom() + m_theme.space.lg + 18.0f},
                   "Please wait...", m_theme.textDim);
    EndModal();
}

Context::ModalResult Context::ModalButtonRow(u64 id, const Rect& content,
                                            std::string_view okLabel,
                                            std::string_view cancelLabel) {
    ModalResult r;
    if (ModalDismissed(id)) {  // X / Escape = Cancel
        r.cancel = true;
        return r;
    }
    r.open = (m_openModal == id);
    // Buttons centred in the footer band just below `content`.
    const f32 bh = kModalButtonH;
    const f32 gap = m_theme.space.md;
    auto widthFor = [&](std::string_view label) {
        return std::max(92.0f, m_uiFont.Measure(label).x + 32.0f);
    };
    const f32 by = content.Bottom() + m_theme.space.lg + (kModalFooterH - bh) * 0.5f;
    const f32 okW = widthFor(okLabel);
    const Rect okRect{content.Right() - okW, by, okW, bh};
    const f32 cw = widthFor(cancelLabel);
    const Rect cancelRect{okRect.x - cw - gap, by, cw, bh};
    if (r.open) {
        if (PrimaryButton(id ^ 0xCAFEF00Dull, okRect, okLabel)) {
            r.ok = true;
            m_openModal = 0;
        }
        if (!cancelLabel.empty() && Button(id ^ 0xBADF00Dull, cancelRect, cancelLabel)) {
            r.cancel = true;
            m_openModal = 0;
        }
    }
    return r;
}

bool Context::PrimaryButton(u64 id, const Rect& rect, std::string_view label) {
    bool hovered = rect.Contains(m_mouse);
    if (hovered) {
        m_hot = id;
        m_requestedCursor = CursorShape::Hand;
    }
    if (hovered && m_mousePressed[0]) m_active = id;
    bool clicked = false;
    if (m_active == id && m_mouseReleased[0]) {
        if (hovered) clicked = true;
        m_active = 0;
    }
    const f32 hoverT = Animate(id ^ 0xBEEFCAFEull, hovered, m_theme.motion.hover);
    Color bg = Mix(m_theme.accent, m_theme.accentHover, hoverT);
    if (m_active == id) bg = m_theme.accentActive;
    if (hoverT > 0.01f) m_draw.AddRectShadow(rect, m_theme.rounding, 0.35f * hoverT, 10.0f);
    m_draw.AddRectFilledRounded(rect, bg, m_theme.rounding);
    m_draw.AddRectFilledGradient({rect.x + 1, rect.y + 1, rect.w - 2, rect.h * 0.5f},
                                 Color::RGBA(255, 255, 255, 28), Color::RGBA(255, 255, 255, 0));
    Font& f = m_subtitleFont.LineHeight() > 0 ? m_subtitleFont : m_uiFont;
    const Vec2 size = f.Measure(label);
    m_draw.AddText(f, {rect.x + (rect.w - size.x) * 0.5f, rect.y + (rect.h - f.LineHeight()) * 0.5f}, label,
                   Color::RGBA(255, 255, 255, 255));
    return clicked;
}

void Context::ProgressBar(const Rect& rect, f32 fraction, std::string_view text) {
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    // Track + fill.
    m_draw.AddRectFilledRounded(rect, m_theme.fieldBorder, m_theme.radius.md);
    Rect inner = rect.Inset(m_theme.border.hairline, m_theme.border.hairline);
    m_draw.AddRectFilledRounded(inner, m_theme.fieldBg, m_theme.radius.md);
    Rect fill{inner.x, inner.y, inner.w * fraction, inner.h};
    if (fill.w > 0.5f) {
        m_draw.AddRectFilledRounded(fill, m_theme.accent, m_theme.radius.md);
    }
    if (!text.empty()) {
        m_draw.AddText(m_uiFont,
                       {rect.x + (rect.w - m_uiFont.Measure(text).x) * 0.5f,
                        rect.y + (rect.h - m_uiFont.LineHeight()) * 0.5f},
                       text, m_theme.text);
    }
}

}  // namespace Luma::Slate
