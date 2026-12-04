#include "Luma/Slate/DockSpace.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "Luma/Slate/Icons.h"

namespace Luma::Slate {
namespace {
constexpr f32 kTabBarH = 26.0f;

Rect ZoneRect(const Rect& r, DockDir dir) {
    switch (dir) {
        case DockDir::Left:  return {r.x, r.y, r.w * 0.5f, r.h};
        case DockDir::Right: return {r.x + r.w * 0.5f, r.y, r.w * 0.5f, r.h};
        case DockDir::Up:    return {r.x, r.y, r.w, r.h * 0.5f};
        case DockDir::Down:  return {r.x, r.y + r.h * 0.5f, r.w, r.h * 0.5f};
        default:             return r;
    }
}

// One pod of the Luma dock compass: a rounded chip holding a mini-layout glyph
// that previews where the panel lands (shaded half, or a tab strip for Center).
// Token-driven: surface4 chip, outline border, accent on hover.
void DrawDockPod(Context& ctx, const Rect& btn, DockDir dir, const Theme& t,
                 bool hovered) {
    Color base = t.surface4;
    Color border = hovered ? t.accent : t.outline;
    ctx.PanelRoundedBordered(btn, base, border, t.radius.md,
                             hovered ? t.border.thick : t.border.hairline);

    Rect g{btn.x + 9.0f, btn.y + 9.0f, btn.w - 18.0f, btn.h - 18.0f};
    Color innerTint = hovered ? Color::RGBA(255, 255, 255, 26)
                              : Color::RGBA(255, 255, 255, 16);
    ctx.PanelRounded(g, innerTint, t.radius.sm);

    Color shade = hovered ? t.accent : t.accentMuted;
    Rect s = g;
    switch (dir) {
        case DockDir::Left:  s.w = g.w * 0.5f; break;
        case DockDir::Right: s.x = g.x + g.w * 0.5f; s.w = g.w * 0.5f; break;
        case DockDir::Up:    s.h = g.h * 0.5f; break;
        case DockDir::Down:  s.y = g.y + g.h * 0.5f; s.h = g.h * 0.5f; break;
        case DockDir::Center: s.h = 4.0f; break;  // tab strip = tabify
    }
    ctx.Panel(s, shade);
    ctx.PanelRoundedBordered(g, Color{}, t.outline, t.radius.sm, 1.0f);
}
}  // namespace

void DockSpace::AddPanel(const std::string& id, const std::string& title,
                         PanelDrawer drawer, TextureHandle icon) {
    m_panels[id] = PanelInfo{title, std::move(drawer), icon};
}

void DockSpace::SetTitle(const std::string& id, const std::string& title) {
    if (auto it = m_panels.find(id); it != m_panels.end()) it->second.title = title;
}

void DockSpace::FocusPanel(const std::string& id) {
    Node* leaf = FindLeafWithPanel(m_root.get(), id);
    if (!leaf) return;
    for (usize i = 0; i < leaf->tabs.size(); ++i) {
        if (leaf->tabs[i] == id) leaf->active = static_cast<int>(i);
    }
}

Rect DockSpace::PanelRect(const std::string& id) const {
    const Node* leaf = FindLeafWithPanel(m_root.get(), id);
    return leaf ? leaf->rect : Rect{};
}

void DockSpace::SetCloseHandler(const std::string& id, std::function<bool()> onClose) {
    if (auto it = m_panels.find(id); it != m_panels.end()) it->second.onClose = std::move(onClose);
}

void DockSpace::ClosePanel(const std::string& id) {
    m_pendingClose.push_back(id);
}

void DockSpace::DockRoot(const std::string& id) {
    m_root = std::make_unique<Node>();
    m_root->isLeaf = true;
    m_root->tabs = {id};
}

DockSpace::Node* DockSpace::FindLeafWithPanel(Node* n,
                                              const std::string& id) const {
    if (!n) return nullptr;
    if (n->isLeaf) {
        for (const auto& t : n->tabs)
            if (t == id) return n;
        return nullptr;
    }
    if (Node* r = FindLeafWithPanel(n->a.get(), id)) return r;
    return FindLeafWithPanel(n->b.get(), id);
}

DockSpace::Node* DockSpace::LeafUnderPoint(Node* n, Vec2 p) const {
    if (!n) return nullptr;
    if (n->isLeaf) return n->rect.Contains(p) ? n : nullptr;
    if (Node* r = LeafUnderPoint(n->a.get(), p)) return r;
    return LeafUnderPoint(n->b.get(), p);
}

std::unique_ptr<DockSpace::Node>* DockSpace::FindSlot(
    std::unique_ptr<Node>& slot, Node* target) {
    if (!slot) return nullptr;
    if (slot.get() == target) return &slot;
    if (slot->isLeaf) return nullptr;
    if (auto* r = FindSlot(slot->a, target)) return r;
    return FindSlot(slot->b, target);
}

void DockSpace::DockWith(const std::string& id, const std::string& targetId,
                         DockDir dir, f32 ratio) {
    Node* target = FindLeafWithPanel(m_root.get(), targetId);
    if (!target) {
        if (!m_root)
            DockRoot(id);
        else
            m_root->tabs.push_back(id);
        return;
    }
    if (dir == DockDir::Center) {
        target->tabs.push_back(id);
        target->active = static_cast<int>(target->tabs.size()) - 1;
        return;
    }
    std::unique_ptr<Node>* slot = FindSlot(m_root, target);
    if (slot) SplitSlot(*slot, dir, id, ratio);
}

void DockSpace::SplitSlot(std::unique_ptr<Node>& slot, DockDir dir,
                          const std::string& panelId, f32 ratio) {
    auto leaf = std::make_unique<Node>();
    leaf->isLeaf = true;
    leaf->tabs = {panelId};

    auto split = std::make_unique<Node>();
    split->isLeaf = false;
    split->horizontal = (dir == DockDir::Left || dir == DockDir::Right);
    bool newFirst = (dir == DockDir::Left || dir == DockDir::Up);
    split->ratio = newFirst ? ratio : (1.0f - ratio);
    if (newFirst) {
        split->a = std::move(leaf);
        split->b = std::move(slot);
    } else {
        split->a = std::move(slot);
        split->b = std::move(leaf);
    }
    slot = std::move(split);
}

bool DockSpace::Cleanup(std::unique_ptr<Node>& slot) {
    if (!slot) return true;
    if (slot->isLeaf) return slot->tabs.empty();
    bool aEmpty = Cleanup(slot->a);
    bool bEmpty = Cleanup(slot->b);
    if (aEmpty && bEmpty) {
        slot.reset();
        return true;
    }
    if (aEmpty) {
        slot = std::move(slot->b);
        return false;
    }
    if (bEmpty) {
        slot = std::move(slot->a);
        return false;
    }
    return false;
}

void DockSpace::RemovePanel(const std::string& id) {
    Node* leaf = FindLeafWithPanel(m_root.get(), id);
    if (!leaf) return;
    for (usize i = 0; i < leaf->tabs.size(); ++i) {
        if (leaf->tabs[i] == id) {
            leaf->tabs.erase(leaf->tabs.begin() + static_cast<isize>(i));
            break;
        }
    }
    if (leaf->active >= static_cast<int>(leaf->tabs.size())) {
        leaf->active = static_cast<int>(leaf->tabs.size()) - 1;
    }
    Cleanup(m_root);
}

void DockSpace::ApplyPending() {
    if (!m_pending.active) return;
    m_pending.active = false;
    DockDir dir = m_pending.dir;
    bool edge = m_pending.edge;

    // Re-find the target leaf by one of its panels (pointer may be stale after
    // tree edits) - capture a stable target panel id now.
    Node* target = m_pending.target;
    std::string targetPanel;
    if (target && !target->tabs.empty()) targetPanel = target->tabs[0];

    // No-op: dropping a single-tab leaf onto itself (leaf docks only).
    if (!edge && target && target->tabs.size() == 1 &&
        target->tabs[0] == m_dragPanel) {
        return;
    }

    RemovePanel(m_dragPanel);
    m_layoutDirty = true;  // the tree changed; onLayoutChanged fires this frame
    if (!m_root) {
        DockRoot(m_dragPanel);
        return;
    }

    // Workspace-edge dock: split the whole root against the chosen edge.
    if (edge) {
        SplitSlot(m_root, dir, m_dragPanel, 0.28f);
        return;
    }

    Node* tgt = targetPanel.empty()
                    ? nullptr
                    : FindLeafWithPanel(m_root.get(), targetPanel);
    if (!tgt) return;
    if (dir == DockDir::Center) {
        tgt->tabs.push_back(m_dragPanel);
        tgt->active = static_cast<int>(tgt->tabs.size()) - 1;
    } else {
        std::unique_ptr<Node>* slot = FindSlot(m_root, tgt);
        if (slot) SplitSlot(*slot, dir, m_dragPanel, 0.5f);
    }
}

SerialValue DockSpace::SaveNode(const Node* n) {
    SerialValue o = SerialValue::MakeObject();
    if (!n) return o;
    o["leaf"] = n->isLeaf;
    if (n->isLeaf) {
        SerialValue tabs = SerialValue::MakeArray();
        for (const std::string& tab : n->tabs) tabs.PushBack(SerialValue{tab});
        o["tabs"] = std::move(tabs);
        o["active"] = n->active;
    } else {
        o["horizontal"] = n->horizontal;
        o["ratio"] = n->ratio;
        o["a"] = SaveNode(n->a.get());
        o["b"] = SaveNode(n->b.get());
    }
    return o;
}

SerialValue DockSpace::SaveLayout() const {
    return m_root ? SaveNode(m_root.get()) : SerialValue::MakeObject();
}

std::unique_ptr<DockSpace::Node> DockSpace::LoadNode(
    const SerialValue& v, const std::unordered_set<std::string>& allowed) {
    if (!v.IsObject()) return nullptr;
    const SerialValue* leafV = v.Find("leaf");
    const bool isLeaf = leafV ? leafV->AsBool(true) : true;
    if (isLeaf) {
        auto n = std::make_unique<Node>();
        n->isLeaf = true;
        if (const SerialValue* tabs = v.Find("tabs"); tabs && tabs->IsArray()) {
            for (const SerialValue& t : tabs->Elements()) {
                const std::string id = t.AsString();
                if (!id.empty() && allowed.count(id)) n->tabs.push_back(id);
            }
        }
        if (n->tabs.empty()) return nullptr;  // drop leaves with no live panels
        const SerialValue* act = v.Find("active");
        const int active = act ? static_cast<int>(act->AsInt(0)) : 0;
        n->active = std::clamp(active, 0, static_cast<int>(n->tabs.size()) - 1);
        return n;
    }
    std::unique_ptr<Node> a, b;
    if (const SerialValue* av = v.Find("a")) a = LoadNode(*av, allowed);
    if (const SerialValue* bv = v.Find("b")) b = LoadNode(*bv, allowed);
    if (!a && !b) return nullptr;
    if (!a) return b;  // collapse a split with one empty side
    if (!b) return a;
    auto n = std::make_unique<Node>();
    n->isLeaf = false;
    if (const SerialValue* h = v.Find("horizontal")) n->horizontal = h->AsBool(true);
    if (const SerialValue* r = v.Find("ratio")) n->ratio = static_cast<f32>(r->AsFloat(0.5));
    n->a = std::move(a);
    n->b = std::move(b);
    return n;
}

void DockSpace::ApplyLayout(const SerialValue& layout, const std::vector<std::string>& allowed) {
    std::unordered_set<std::string> allow(allowed.begin(), allowed.end());
    std::unique_ptr<Node> root = LoadNode(layout, allow);

    // Any open panel the saved layout didn't place is appended so it never
    // vanishes (e.g. a panel added since the layout was saved).
    std::unordered_set<std::string> placed;
    std::function<void(const Node*)> collect = [&](const Node* n) {
        if (!n) return;
        if (n->isLeaf) {
            for (const std::string& t : n->tabs) placed.insert(t);
        } else {
            collect(n->a.get());
            collect(n->b.get());
        }
    };
    collect(root.get());
    for (const std::string& id : allowed) {
        if (placed.count(id)) continue;
        if (!root) {
            root = std::make_unique<Node>();
            root->isLeaf = true;
        }
        Node* leaf = root.get();
        while (leaf && !leaf->isLeaf) leaf = leaf->a.get();
        if (leaf) leaf->tabs.push_back(id);
    }
    if (root) m_root = std::move(root);
}

void DockSpace::DrawLeaf(Context& ctx, Node* n) {
    Theme& t = ctx.theme();
    Rect rect = n->rect;
    ctx.Panel(rect, t.panelBg);
    // Starship tab well: a deep strip the tabs sit in; the active tab takes
    // the panel color (so it reads as part of the panel below it) with an
    // accent line along its top edge.
    ctx.Panel({rect.x, rect.y, rect.w, kTabBarH}, t.tabWell);
    ctx.Panel({rect.x, rect.y + kTabBarH, rect.w, 1.0f}, t.panelBorder);

    // Tabs.
    f32 tx = rect.x + 2.0f;
    for (int i = 0; i < static_cast<int>(n->tabs.size()); ++i) {
        const std::string& id = n->tabs[static_cast<usize>(i)];
        auto it = m_panels.find(id);
        std::string title = it != m_panels.end() ? it->second.title : id;
        const TextureHandle tabIcon = it != m_panels.end() ? it->second.icon : 0;
        const bool closable = it != m_panels.end() && it->second.onClose;
        constexpr f32 kTabIcon = 18.0f;
        constexpr f32 kTabPadL = 10.0f;   // tab edge -> icon
        constexpr f32 kIconGap = 6.0f;    // icon -> title
        constexpr f32 kTabPadR = 14.0f;   // title -> tab edge
        const f32 iconSpace = tabIcon ? kTabIcon + kIconGap : 0.0f;
        const f32 titleW = ctx.uiFont().Measure(title).x;
        f32 tabW = kTabPadL + iconSpace + titleW + kTabPadR;
        Rect tab{tx, rect.y + 3.0f, tabW, kTabBarH - 3.0f};
        bool active = (i == n->active);
        bool hovered = tab.Contains(ctx.mouse());
        if (active) {
            // Extend 1px down over the strip's bottom hairline so the tab
            // and the panel body join seamlessly.
            ctx.PanelRounded({tab.x, tab.y, tab.w, tab.h + 4.0f}, t.panelBg,
                             t.radius.sm);
            ctx.Panel({tab.x, tab.Bottom() - 1.0f, tab.w, 3.0f}, t.panelBg);
            ctx.Panel({tab.x + 1.0f, tab.y, tab.w - 2.0f, 2.0f}, t.accent);
        } else if (hovered) {
            ctx.PanelRounded({tab.x, tab.y, tab.w, tab.h - 1.0f}, t.surface2,
                             t.radius.sm);
        }
        // Center the title across the full tab width so long panel names like
        // "World Outliner" don't visually drift to the right edge.
        // Icon then title, left to right with a small gap.
        if (tabIcon) {
            ctx.Image(tabIcon,
                      {tab.x + kTabPadL, tab.y + (tab.h - kTabIcon) * 0.5f + 1.0f, kTabIcon,
                       kTabIcon},
                      active ? t.text : t.textDim);
        }
        {
            const Slate::Font& font = ctx.uiFont();
            const f32 textX = tab.x + kTabPadL + iconSpace;
            ctx.drawList().PushClip(tab);
            ctx.drawList().AddText(font, {textX, tab.y + 1.0f + (tab.h - font.LineHeight()) * 0.5f}, title,
                                   active ? t.text : t.textDim);
            ctx.drawList().PopClip();
        }
        // Tabs carry no close button: a middle click closes a closable tab
        // (panels reopen from the Window menu).
        bool closeClicked = false;
        if (closable && hovered && ctx.mousePressed(2)) {
            closeClicked = true;
            if (it->second.onClose()) ClosePanel(id);
        }
        if (hovered && !closeClicked) {
            if (ctx.mousePressed(0)) {
                n->active = i;
                m_dragPanel = id;
                m_dragging = false;
                m_dragStart = ctx.mouse();
            }
            ctx.RequestCursor(CursorShape::Hand);
        }
        tx += tabW + 1.0f;
    }

    // Content.
    Rect content{rect.x, rect.y + kTabBarH + 1.0f, rect.w,
                 rect.h - kTabBarH - 1.0f};
    if (n->active >= 0 && n->active < static_cast<int>(n->tabs.size())) {
        auto it = m_panels.find(n->tabs[static_cast<usize>(n->active)]);
        if (it != m_panels.end() && it->second.drawer) {
            ctx.PushClip(content);
            it->second.drawer(ctx, content);
            ctx.PopClip();
        }
    }
}

void DockSpace::DrawNode(Context& ctx, Node* n) {
    if (!n) return;
    if (n->isLeaf) {
        DrawLeaf(ctx, n);
        return;
    }
    Rect aRect, bRect;
    u64 sid = static_cast<u64>(reinterpret_cast<uptr>(n));
    bool dragging;
    if (n->horizontal) {
        dragging = ctx.SplitterV(sid, n->rect, n->ratio, aRect, bRect);
    } else {
        dragging = ctx.SplitterH(sid, n->rect, n->ratio, aRect, bRect);
    }
    if (dragging) m_splitterDragging = true;  // ratio being changed this frame
    n->a->rect = aRect;
    n->b->rect = bRect;
    // Splitter hit regions overlap the adjoining leaves so they are easy to
    // grab. Once a splitter owns the press, keep that press (and the drag)
    // from reaching a child canvas or list: graph canvases would otherwise
    // start a marquee selection while their panel is being resized.
    const bool suspendChildren = dragging && ctx.SuspendInput();
    DrawNode(ctx, n->a.get());
    DrawNode(ctx, n->b.get());
    ctx.ResumeInput(suspendChildren);

    // Separator drawn on top of the panels (they fill their rects and would
    // otherwise cover the splitter's own line). Accent while hovered/dragging.
    Theme& t = ctx.theme();
    Vec2 m = ctx.mouse();
    if (n->horizontal) {
        f32 sx = bRect.x;
        bool hovered = m.x >= sx - 4.0f && m.x <= sx + 4.0f &&
                       m.y >= n->rect.y && m.y <= n->rect.Bottom();
        ctx.Panel({sx - 0.5f, n->rect.y, 1.0f, n->rect.h},
                  (hovered || dragging) ? t.accent : t.panelBorder);
    } else {
        f32 sy = bRect.y;
        bool hovered = m.y >= sy - 4.0f && m.y <= sy + 4.0f &&
                       m.x >= n->rect.x && m.x <= n->rect.Right();
        ctx.Panel({n->rect.x, sy - 0.5f, n->rect.w, 1.0f},
                  (hovered || dragging) ? t.accent : t.panelBorder);
    }
}

void DockSpace::Draw(Context& ctx, const Rect& area) {
    m_splitterDragging = false;  // set by DrawNode if a splitter is being dragged
    for (const std::string& id : m_pendingClose) {
        RemovePanel(id);
        m_panels.erase(id);
        if (m_dragPanel == id) {
            m_dragPanel.clear();
            m_dragging = false;
        }
    }
    m_pendingClose.clear();
    if (!m_root) return;
    m_root->rect = area;
    DrawNode(ctx, m_root.get());

    // Tab drag: promote to dragging after a small threshold.
    if (!m_dragPanel.empty() && ctx.isMouseDown(0)) {
        Vec2 m = ctx.mouse();
        if (!m_dragging) {
            f32 dx = m.x - m_dragStart.x, dy = m.y - m_dragStart.y;
            if (dx * dx + dy * dy > 36.0f) m_dragging = true;
        }
        if (m_dragging) {
            ctx.RequestCursor(CursorShape::Hand);
            Theme& t = ctx.theme();
            m_pending.active = false;
            const f32 bs = 42.0f, gap = 8.0f, off = bs + gap;

            auto edgeZone = [](const Rect& a, DockDir d, f32 r) -> Rect {
                switch (d) {
                    case DockDir::Left:  return {a.x, a.y, a.w * r, a.h};
                    case DockDir::Right: return {a.x + a.w * (1 - r), a.y,
                                                 a.w * r, a.h};
                    case DockDir::Up:    return {a.x, a.y, a.w, a.h * r};
                    case DockDir::Down:  return {a.x, a.y + a.h * (1 - r), a.w,
                                                 a.h * r};
                    default:             return a;
                }
            };

            // (1) Workspace-edge pods, pinned to the four edges of the dock area.
            struct Slot { DockDir dir; Rect btn; };
            f32 acx = area.x + area.w * 0.5f, acy = area.y + area.h * 0.5f;
            const f32 pad = 22.0f;
            Slot edges[4] = {
                {DockDir::Left, {area.x + pad, acy - bs / 2, bs, bs}},
                {DockDir::Right, {area.Right() - pad - bs, acy - bs / 2, bs, bs}},
                {DockDir::Up, {acx - bs / 2, area.y + pad, bs, bs}},
                {DockDir::Down, {acx - bs / 2, area.Bottom() - pad - bs, bs, bs}},
            };
            DockDir edgeDir = DockDir::Center;
            bool edgeHover = false;
            for (const Slot& e : edges) {
                if (e.btn.Contains(m)) { edgeDir = e.dir; edgeHover = true; }
            }

            // (2) Center compass over the panel under the cursor.
            Node* target = LeafUnderPoint(m_root.get(), m);
            DockDir hoverDir = DockDir::Center;
            bool leafHover = false;
            Slot slots[5];
            if (target) {
                f32 cx = target->rect.x + target->rect.w * 0.5f;
                f32 cy = target->rect.y + target->rect.h * 0.5f;
                slots[0] = {DockDir::Center, {cx - bs / 2, cy - bs / 2, bs, bs}};
                slots[1] = {DockDir::Left, {cx - bs / 2 - off, cy - bs / 2, bs, bs}};
                slots[2] = {DockDir::Right, {cx - bs / 2 + off, cy - bs / 2, bs, bs}};
                slots[3] = {DockDir::Up, {cx - bs / 2, cy - bs / 2 - off, bs, bs}};
                slots[4] = {DockDir::Down, {cx - bs / 2, cy - bs / 2 + off, bs, bs}};
                if (!edgeHover) {
                    for (const Slot& s : slots) {
                        if (s.btn.Contains(m)) { hoverDir = s.dir; leafHover = true; }
                    }
                }
            }

            // Preview highlight + pending dock. Edge pods win when hovered.
            if (edgeHover) {
                Rect zr = edgeZone(area, edgeDir, 0.28f);
                ctx.Panel(zr, t.accent.WithAlpha(64));
                ctx.PanelBordered(zr, Color::RGBA(0, 0, 0, 0), t.accent, 2.0f);
                m_pending = PendingDock{true, m_dragPanel, nullptr, edgeDir, true};
            } else if (leafHover) {
                Rect zr = ZoneRect(target->rect, hoverDir);
                ctx.Panel(zr, t.accent.WithAlpha(52));
                ctx.PanelBordered(zr, Color::RGBA(0, 0, 0, 0), t.accent, 2.0f);
                m_pending =
                    PendingDock{true, m_dragPanel, target, hoverDir, false};
            }

            // Draw edge pods (subtle backdrop each) then the center compass.
            for (const Slot& e : edges) {
                DrawDockPod(ctx, e.btn, e.dir, t,
                            edgeHover && e.dir == edgeDir);
            }
            if (target) {
                f32 span = off + bs / 2;
                f32 cx = target->rect.x + target->rect.w * 0.5f;
                f32 cy = target->rect.y + target->rect.h * 0.5f;
                Rect glow{cx - span - 10.0f, cy - span - 10.0f,
                          2 * span + 20.0f, 2 * span + 20.0f};
                ctx.PanelRounded(glow, t.accent.WithAlpha(36), 18.0f);
                Rect plate{cx - span - 4.0f, cy - span - 4.0f, 2 * span + 8.0f,
                           2 * span + 8.0f};
                ctx.PanelRoundedBordered(plate, t.surface0.WithAlpha(240),
                                         t.menu.outline, 14.0f, 1.0f);
                for (const Slot& s : slots) {
                    DrawDockPod(ctx, s.btn, s.dir, t,
                                leafHover && s.dir == hoverDir);
                }
            }

            // A floating "ghost" label following the cursor.
            auto it = m_panels.find(m_dragPanel);
            std::string title = it != m_panels.end() ? it->second.title
                                                     : m_dragPanel;
            f32 gw = ctx.uiFont().Measure(title).x + 26.0f;
            Rect ghost{m.x + 12.0f, m.y + 8.0f, gw, 26.0f};
            ctx.PanelRoundedBordered(ghost, ctx.theme().accent,
                                     ctx.theme().accent, 5.0f, 1.0f);
            ctx.Heading(ghost, title, ctx.theme().accentText, Align::Center);
        }
    } else {
        // Mouse released.
        if (m_dragging) ApplyPending();
        m_dragPanel.clear();
        m_dragging = false;
        m_pending.active = false;
    }

    // A splitter drag that just ended changed a ratio: persist it once.
    if (m_splitterWasDragging && !m_splitterDragging) m_layoutDirty = true;
    m_splitterWasDragging = m_splitterDragging;
    if (m_layoutDirty) {
        m_layoutDirty = false;
        if (onLayoutChanged) onLayoutChanged();
    }
}

}  // namespace Luma::Slate
