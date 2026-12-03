#include "EditorScreen.h"
#include "RecastVariant.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <system_error>
#include <utility>

#include "Luma/Core/Log.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Serialization/Json.h"

namespace Luma {
namespace {

constexpr std::uintmax_t kMaxVariantBytes = 1024 * 1024;

bool ReadVariantFile(const std::filesystem::path& path, std::string& text) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec)) || ec)
        return false;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kMaxVariantBytes) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    text.resize(static_cast<usize>(size));
    return static_cast<bool>(in.read(text.data(), static_cast<std::streamsize>(size))) &&
        in.peek() == std::ifstream::traits_type::eof() && !in.bad();
}

bool CanSaveEdit(const Editor::RecastInspectorEdit& edit) {
    return !edit.persistentActorId.empty() &&
        (edit.component == "Transform" || edit.component == "Light" || edit.component == "Camera");
}

std::string ShortValue(const SerialValue& value) {
    auto text = WriteJson(value, false);
    if (text.size() > 28) text = text.substr(0, 25) + "...";
    return text;
}

}  // namespace

std::string EditorScreen::RecastSceneKey() const {
    if (!m_project) return {};
    const auto path = m_scenePath.empty() ? m_project->StartupScenePath() : m_scenePath;
    const auto relative = path.lexically_normal().lexically_relative(
        m_project->RootDir().lexically_normal());
    if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") return {};
    return relative.generic_string();
}

std::filesystem::path EditorScreen::RecastDirectory() const {
    const auto key = RecastSceneKey();
    if (key.empty()) return {};
    return m_project->RootDir() / "Saved" / "Recast" / ToString(MakeAssetIdFromKey(key));
}

void EditorScreen::CaptureRecastActorAddition(Entity actor) {
    if (!m_captureRecastInspector || m_playingRecastVariant || !m_runner.PlayScene()) return;
    auto edit = Editor::CaptureRecastRootActor(ActiveScene(), actor, Editor::RecastActorEditKind::Add);
    if (edit) m_recastActorEdits.push_back(std::move(*edit));
    else LUMA_USER_WARN("Recast", "This placement is outside the current root-actor capture scope.");
}

void EditorScreen::CaptureRecastActorRemoval(Entity actor) {
    if (!m_captureRecastInspector || m_playingRecastVariant || !m_runner.PlayScene()) return;
    const auto id = ActiveScene().PersistentId(actor);
    if (!id.IsValid() || ParentOf(ActiveScene(), actor) != kNullEntity ||
        !ChildrenOf(ActiveScene(), actor).empty()) {
        LUMA_USER_WARN("Recast", "Only unparented actors with no children and a saved ID can be captured for removal.");
        return;
    }
    const auto key = ToString(id);
    const auto previous = std::find_if(m_recastActorEdits.begin(), m_recastActorEdits.end(),
        [&](const auto& edit) { return edit.actorId == key && edit.kind == Editor::RecastActorEditKind::Add; });
    if (previous != m_recastActorEdits.end()) {
        m_recastActorEdits.erase(previous);  // Place followed by Remove cancels.
        return;
    }
    const Entity original = m_authoringScene.FindByPersistentId(id);
    auto edit = Editor::CaptureRecastRootActor(m_authoringScene, original, Editor::RecastActorEditKind::Remove);
    if (edit) {
        m_recastInspectorJournal.ForgetActor(key);
        m_recastActorEdits.push_back(std::move(*edit));
    } else {
        LUMA_USER_WARN("Recast", "This actor isn't a supported removal from the authored scene.");
    }
}

void EditorScreen::ClearRecastReview() {
    m_recastReviewOpen = false;
    m_recastSelected.clear();
    m_recastInspectorJournal.Clear();
    m_recastActorEdits.clear();
    m_recastCaptureScene.clear();
}

bool EditorScreen::SaveRecastSelection() {
    if (m_runner.PlayScene() || RecastSceneKey() != m_recastCaptureScene) {
        LUMA_USER_WARN("Recast", "Open the capture's original scene before saving this variant.");
        return false;
    }
    const auto dir = RecastDirectory();
    if (dir.empty()) return false;
    Editor::RecastVariant variant{m_recastCaptureScene, {}};
    const auto& edits = m_recastInspectorJournal.Edits();
    for (usize i = 0; i < edits.size() && i < m_recastSelected.size(); ++i)
        if (m_recastSelected[i]) variant.edits.push_back(edits[i]);
    for (usize i = 0; i < m_recastActorEdits.size() && edits.size() + i < m_recastSelected.size(); ++i)
        if (m_recastSelected[edits.size() + i]) variant.actors.push_back(m_recastActorEdits[i]);

    std::string error;
    const auto bytes = Editor::EncodeRecastVariant(variant, error);
    Scene validation;
    if (!bytes || !Editor::BuildRecastPreview(m_authoringScene, RecastSceneKey(),
                                              variant, validation, error)) {
        LUMA_USER_ERROR("Recast", "Variant not saved: {}", error);
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        LUMA_USER_ERROR("Recast", "Cannot create the variant folder: {}", ec.message());
        return false;
    }

    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    // Reserve a unique staging directory before opening a file, avoiding both
    // temp-file collisions and accidental overwrite of an existing variant.
    for (int suffix = 0; suffix < 32; ++suffix) {
        const auto name = "Variant-" + std::to_string(now) + "-" + std::to_string(suffix);
        const auto stagingDir = dir / (name + ".staging");
        ec.clear();
        if (!std::filesystem::create_directory(stagingDir, ec)) {
            if (ec) break;
            continue;
        }
        const auto destination = dir / (name + ".lvariant");
        const auto pending = stagingDir / "variant.tmp";
        if (std::filesystem::exists(destination, ec) || ec) {
            std::error_code ignored;
            std::filesystem::remove(stagingDir, ignored);
            if (ec) break;
            continue;
        }
        std::ofstream out(pending, std::ios::binary);
        out.write(bytes->data(), static_cast<std::streamsize>(bytes->size()));
        out.close();
        const bool written = static_cast<bool>(out);
        if (written) std::filesystem::rename(pending, destination, ec);
        std::error_code ignored;
        std::filesystem::remove(pending, ignored);
        std::filesystem::remove(stagingDir, ignored);
        if (!written || ec) {
            LUMA_USER_ERROR("Recast", "Could not write the variant file. The capture is still open.");
            return false;
        }
        LUMA_USER_INFO("Recast", "Saved '{}' in the Recast library.", name);
        RefreshRecastLibrary();
        return true;
    }
    LUMA_USER_ERROR("Recast", "Could not reserve a file for the new variant.");
    return false;
}

void EditorScreen::RefreshRecastLibrary() {
    m_recastLibrary.clear();
    m_recastLibraryPage = 0;
    m_recastLibraryLoaded = true;
    m_recastLibraryScene = RecastSceneKey();
    const auto dir = RecastDirectory();
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return;
    const std::filesystem::directory_iterator end;
    for (std::filesystem::directory_iterator it(dir, ec); !ec && it != end; it.increment(ec)) {
        std::error_code statError;
        if (it->path().extension() == ".lvariant" &&
            std::filesystem::is_regular_file(it->symlink_status(statError)) && !statError)
            m_recastLibrary.push_back(it->path());
    }
    std::sort(m_recastLibrary.rbegin(), m_recastLibrary.rend());
}

void EditorScreen::PlayRecastVariant(const std::filesystem::path& path) {
    if (m_runner.PlayScene() || m_recastReviewOpen) return;
    std::string bytes, error;
    if (!ReadVariantFile(path, bytes)) {
        LUMA_USER_ERROR("Recast", "Cannot read the selected variant file.");
        return;
    }
    const auto variant = Editor::DecodeRecastVariant(bytes, error);
    Scene preview;
    if (!variant || !Editor::BuildRecastPreview(m_authoringScene, RecastSceneKey(),
                                               *variant, preview, error)) {
        LUMA_USER_ERROR("Recast", "Preview not started: {}", error);
        return;
    }
    BeginPlayFrom(preview, true);
}

void EditorScreen::DrawRecastReview(Slate::Context& ui) {
    if (!m_recastReviewOpen) return;
    const auto& edits = m_recastInspectorJournal.Edits();
    constexpr usize pageSize = 8;
    const usize first = m_recastReviewPage * pageSize;
    const usize total = edits.size() + m_recastActorEdits.size();
    const usize last = std::min(first + pageSize, total);
    const u64 id = Slate::Context::ID("recast.review");
    auto& theme = ui.theme();
    const auto rect = ui.BeginModal(id, "Review Playtest Edits", {655.0f, 300.0f});
    ui.LabelIn({rect.x, rect.y, rect.w, 22}, "Select which property and root-actor changes to save.", theme.text);
    ui.LabelIn({rect.x, rect.y + 25, rect.w, 20},
               "Legacy actors need a scene save with capture enabled; unsupported edits stay excluded.",
               theme.textDim);
    for (usize i = first; i < last; ++i) {
        const f32 y = rect.y + 49.0f + static_cast<f32>(i - first) * 25.0f;
        bool eligible = true;
        std::string label;
        if (i < edits.size()) {
            const auto& e = edits[i];
            eligible = CanSaveEdit(e);
            label = "Actor " + std::to_string(e.actor) + "   " + e.component + "." +
                e.property + "   " + ShortValue(e.before) + " > " + ShortValue(e.after);
        } else {
            const auto& e = m_recastActorEdits[i - edits.size()];
            const auto* name = e.components.Find("Name");
            const auto* text = name ? name->Find("name") : nullptr;
            label = e.kind == Editor::RecastActorEditKind::Add ? "Place   " : "Remove   ";
            label += text ? text->AsString() : e.actorId;
        }
        if (eligible) {
            bool selected = m_recastSelected[i] != 0;
            if (ui.Checkbox(id + 100 + i, {rect.x, y, 18, 18}, "", selected))
                m_recastSelected[i] = selected ? 1 : 0;
        }
        ui.LabelIn({rect.x + 25, y, rect.w - 25, 19}, label,
                   eligible ? theme.text : theme.textDim);
    }
    const f32 nav = rect.Bottom() - 31.0f;
    if (m_recastReviewPage > 0 && ui.Button(id ^ 11, {rect.x, nav, 90, 25}, "Previous"))
        --m_recastReviewPage;
    if (last < total && ui.Button(id ^ 12, {rect.x + 98, nav, 90, 25}, "Next"))
        ++m_recastReviewPage;
    const auto count = std::count(m_recastSelected.begin(), m_recastSelected.end(), u8{1});
    ui.LabelIn({rect.x + 210, nav, 200, 25}, std::to_string(count) + " selected", theme.textDim);
    const f32 bottom = rect.Bottom() + theme.space.lg;
    if (ui.Button(id ^ 13, {rect.Right() - 246, bottom, 104, 28}, "Discard") ||
        ui.ModalDismissed(id)) {
        ClearRecastReview();
        ui.CloseModal();
    } else if (ui.PrimaryButton(id ^ 14, {rect.Right() - 134, bottom, 134, 28}, "Save Variant")) {
        if (count > 0 && SaveRecastSelection()) {
            ClearRecastReview();
            ui.CloseModal();
        }
    }
    ui.EndModal();
}

void EditorScreen::DrawRecastPanel(Slate::Context& ui, const Slate::Rect& body) {
    if (!m_recastLibraryLoaded || m_recastLibraryScene != RecastSceneKey()) RefreshRecastLibrary();
    const u64 id = Slate::Context::ID("recast.library");
    auto& theme = ui.theme();
    const f32 x = body.x + 10, y = body.y + 10, w = std::max(0.0f, body.w - 20);
    if (w < 155 || body.h < 120) return;
    ui.LabelIn({x, y, w, 20}, "Variant Library", theme.text);
    if (ui.Button(id ^ 1, {x, y + 27, 100, 25}, "Refresh")) RefreshRecastLibrary();
    if (!m_runner.PlayScene() && !m_recastReviewOpen &&
        ui.Button(id ^ 2, {x, y + 57, 115, 25}, "Play Original")) BeginPlay();
    if (m_runner.PlayScene()) {
        ui.LabelIn({x, y + 87, w, 22},
                   m_playingRecastVariant ? "Playing variant in the shared viewport" : "Playing original",
                   theme.textDim);
        return;
    }
    if (m_recastLibrary.empty()) {
        ui.LabelIn({x, y + 87, w, 22}, "No saved variants for this scene.", theme.textDim);
        return;
    }
    const usize pageSize = std::max<usize>(1, static_cast<usize>(std::max(0.0f, body.h - 135) / 28));
    const usize pages = (m_recastLibrary.size() + pageSize - 1) / pageSize;
    m_recastLibraryPage = std::min(m_recastLibraryPage, pages - 1);
    const usize first = m_recastLibraryPage * pageSize;
    const usize last = std::min(first + pageSize, m_recastLibrary.size());
    for (usize i = first; i < last; ++i) {
        const f32 row = y + 89 + static_cast<f32>(i - first) * 28;
        const auto& path = m_recastLibrary[i];
        ui.LabelIn({x, row, w - 68, 23}, path.stem().string(), theme.text);
        if (!m_recastReviewOpen && ui.Button(id + 100 + i, {x + w - 65, row, 65, 23}, "Play")) {
            PlayRecastVariant(path);
            break;
        }
    }
    const f32 nav = body.Bottom() - 27;
    if (m_recastLibraryPage > 0 && ui.Button(id ^ 3, {x, nav, 75, 23}, "Previous")) --m_recastLibraryPage;
    if (last < m_recastLibrary.size() && ui.Button(id ^ 4, {x + 80, nav, 66, 23}, "Next")) ++m_recastLibraryPage;
}

}  // namespace Luma
