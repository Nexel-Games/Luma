// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include <optional>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Gizmo/TransformGizmo.h"
#include "Luma/RHI/Renderer.h"  // TextureHandle
#include "Luma/Rig/BoneMapping.h"
#include "Luma/Rig/Migration.h"
#include "Luma/Slate/Context.h"
#include "Luma/Slate/DockSpace.h"
#include "Luma/Slate/Menu.h"

namespace Luma {

// One joint of the edited character's skeleton (parent-before-child order).
struct RigBuilderJoint {
    std::string name;
    int parentIndex = -1;
    f32 localPosition[3] = {0.0f, 0.0f, 0.0f};  // bind pose, relative to the parent
    Math::Mat4 localBind = Math::Mat4::Identity();  // full bind transform, relative to the parent
};

// Everything the editor supplies about the character open in the Rig Builder.
struct RigBuilderCharacter {
    bool valid = false;
    std::string name;      // the actor's name
    std::string meshPath;  // primary skeletal mesh asset
    int partCount = 0;
    int materialCount = 0;
    std::vector<RigBuilderJoint> joints;  // the resolved skeleton
};

// An animation clip the Rig Builder can play on the current character.
struct RigClip {
    std::string path;  // virtual asset path
    std::string name;
};

// One Rig Builder viewport frame request.
struct RigViewportRequest {
    f32 yaw = 0.0f;
    f32 pitch = 0.0f;
    f32 zoom = 1.0f;  // distance multiplier (1 = framed)
    u32 width = 0;
    u32 height = 0;
    bool showMesh = true;
    bool showSkeleton = true;
    bool showGrid = true;
    bool showControls = false;
    std::span<const Rig::RigControl> controls;  // the built rig's controls (empty = none)
    std::span<const Math::Mat4> pose;           // posed local transforms (empty = bind pose)
};

// The Rig Builder asset-editor window: a full editor window laid out like the
// level editor — a menu bar, a toolbar, and dockable panels in a Slate::DockSpace
// (drag tabs to re-dock, drag splitters to resize): Viewport, Skeleton, Bone
// Mapping, Skin Weights, Details, Console and Animation.
class RigBuilderWindow {
public:
    RigBuilderWindow();

    // Renders the selected character. Returns 0 when there is no character or
    // no renderer.
    std::function<TextureHandle(const RigViewportRequest&)> renderViewport;
    // Live info about the character being edited (invalid when none selected).
    std::function<RigBuilderCharacter()> characterInfo;
    // The persisted rig for the current character (its `.lrig` written at import),
    // or nullopt when none exists. Loaded when a character opens.
    std::function<std::optional<Rig::RigMigration>()> loadRig;
    // Writes the current mapping + rig back to the character skeleton's `.lrig`
    // sidecar so manual remapping takes effect for retargeting everywhere.
    // Returns false on an I/O error or when no skeleton resolves.
    std::function<bool(const Rig::RigMigration&)> saveRig;
    // The project's animation clips (any character's), for the Animation panel.
    std::function<std::vector<RigClip>()> listClips;
    // Thumbnail texture for an asset path (0 = none), for asset-picker slots.
    std::function<TextureHandle(const std::string& path)> assetThumbnail;
    // The shared "LUMA ___" brand face, drawn faint bottom-right of the viewport
    // ("LUMA RIG") to match the other editor windows; null = no watermark.
    const Slate::Font* watermarkFont = nullptr;
    // Evaluates `clipPath` at `time` retargeted onto the current character through
    // the Luma rig, into `outPose` (per-joint local transforms); `outDuration` is
    // the clip length. Returns false when it cannot be posed.
    std::function<bool(const std::string& clipPath, f64 time, bool looping,
                       std::vector<Math::Mat4>& outPose, f64& outDuration)>
        evalClip;
    // The camera of the last viewport render (view, projection, and a world
    // length that keeps the transform gizmo a constant on-screen size). Lets the
    // window project control positions into the viewport and drive the gizmo so
    // it lines up with the rendered image. Returns false until a frame exists.
    std::function<bool(Math::Mat4& view, Math::Mat4& proj, f32& gizmoScale)> viewportCamera;
    // Writes an authored animation clip to the project as a `.lanim` asset (the
    // editor fills in the character's skeleton reference and rescans). Returns
    // the saved virtual path on success, empty on failure.
    std::function<std::string(const LumaAnimationClipData& clip)> saveAnimation;

    void Draw(Slate::Context& ui, const Slate::Rect& area);

private:
    struct Message {
        int severity = 0;  // 0 info · 1 success · 2 warning · 3 error
        std::string text;
    };

    void BuildLayout();
    void DrawMenuBar(Slate::Context& ui, const Slate::Rect& bar);
    void DrawToolbar(Slate::Context& ui, const Slate::Rect& bar);
    std::vector<Slate::MenuEntry> BuildMenu(int index);

    // Dock panels.
    void DrawViewportPanel(Slate::Context& ui, const Slate::Rect& body);
    void DrawSkeletonPanel(Slate::Context& ui, const Slate::Rect& body);
    void DrawDetailsPanel(Slate::Context& ui, const Slate::Rect& body);
    void DrawConsolePanel(Slate::Context& ui, const Slate::Rect& body);
    void DrawBoneMappingPanel(Slate::Context& ui, const Slate::Rect& body);
    void DrawRigPanel(Slate::Context& ui, const Slate::Rect& body);
    void DrawAnimationPanel(Slate::Context& ui, const Slate::Rect& body);
    // Advances playback and evaluates the current clip into m_animPose (once per
    // frame, before the panels draw).
    void UpdateAnimation();
    void DrawPendingPanel(Slate::Context& ui, const Slate::Rect& body, std::string_view title,
                          std::string_view description);

    void ResetCamera();
    void FrameCharacter();
    void SetAllExpanded(bool expanded);
    void ValidateSkeleton();
    // Bone mapping onto the Luma rig template.
    void SetMappingTemplate(Rig::RigTemplate type);
    void AutoMap(bool overwrite);
    void ValidateMapping();
    void AssignSlot(int slot, int joint);
    // Persists the current mapping (and its rig when valid) to the `.lrig`.
    void SaveMapping();
    int SlotOfJoint(int joint) const;  // -1 = the joint is not mapped
    std::vector<Rig::RigJointInput> MappingJoints() const;
    // Builds the Luma control rig from the current mapping (reports to Console).
    void BuildRig();
    void Log(int severity, std::string text);

    // --- Posing (move/rotate controls) -------------------------------------
    // The local pose the viewport shows and the controls ride: the bind pose,
    // an animation frame, or the user's edits. Empty = bind pose.
    const std::vector<Math::Mat4>& EffectivePose() const;
    // Ensures m_poseEdit is sized to the skeleton and seeded from the bind pose
    // (called before an edit). Resets when the character changes.
    void EnsurePoseEdit();
    // Per-joint world transforms composed from `localPose` (bind when empty).
    void ComposeJointWorld(const std::vector<Math::Mat4>& localPose,
                           std::vector<Math::Mat4>& outWorld) const;
    // The rig's controls moved onto `world` (each control rides the bone it
    // drives); empty when there is no built rig.
    std::vector<Rig::RigControl> ControlsOnPose(const std::vector<Math::Mat4>& world) const;
    // The control nearest the mouse in the viewport (projected through the
    // camera), or -1 when none is within the pick radius.
    int PickControl(Slate::Context& ui, const Slate::Rect& body,
                    const std::vector<Math::Mat4>& world) const;
    // Runs the transform gizmo on the selected control's driven joint, writing
    // the result back into m_poseEdit. Returns true while the gizmo is busy
    // (hovered or dragging) so the viewport suppresses camera orbit.
    bool UpdateGizmo(Slate::Context& ui, const Slate::Rect& body,
                     std::vector<Math::Mat4>& world);
    // Soft FK: distributes the driven joint's rotation (from `desiredWorld`)
    // down the parent chain with a decaying share, so one control bends the
    // whole region naturally. Writes m_poseEdit for the chain and updates
    // `world`. Falls back to a rigid single-bone set when m_softFK is 0.
    void ApplySoftFKRotation(int drivenJoint, const Math::Mat4& desiredWorld,
                             std::vector<Math::Mat4>& world);
    // Draws the gizmo for the selected control as a 2D overlay projected through
    // the camera (lines up with the rendered image).
    void DrawGizmoOverlay(Slate::Context& ui, const Slate::Rect& body,
                          const std::vector<Math::Mat4>& world) const;
    void ResetPose();

    // --- Animation authoring (keyframe timeline) ---------------------------
    // Advances authoring playback and keeps the edited pose in step with the
    // playhead (once per frame, before the panels draw).
    void UpdateAuthoring();
    // The authored clip sampled at `time` into per-joint local transforms
    // (bind pose for joints with no keys), honouring looping.
    void EvaluateAuthorPose(f64 time, std::vector<Math::Mat4>& outLocal) const;
    // Seeds the edit pose from the authored clip at the playhead (so scrubbing
    // and playback show the animation, and edits start from the current frame).
    void SeedPoseFromAuthor();
    // Writes the current edited pose as keys at the playhead. `selectedOnly`
    // keys just the selected control's bone; otherwise every posed bone.
    void SetKeyAtPlayhead(bool selectedOnly);
    // Removes keys at the playhead (selected bone, or all bones).
    void DeleteKeyAtPlayhead(bool selectedOnly);
    // Jumps the playhead to the previous/next keyframe across all tracks.
    void StepToKey(bool forward);
    bool JointHasKeyAt(int joint, f64 time) const;
    bool AnyKeyAt(f64 time) const;
    // Saves the authored clip as a project asset (reports to the Console).
    void SaveAnimation();
    void DrawTimelinePanel(Slate::Context& ui, const Slate::Rect& body);

    std::unique_ptr<Slate::DockSpace> m_dock;
    bool m_resetLayout = false;  // applied at the start of the next Draw
    RigBuilderCharacter m_character;  // refreshed once per Draw

    // Viewport camera.
    f32 m_yaw = 0.6f;
    f32 m_pitch = 0.2f;
    f32 m_zoom = 1.0f;
    bool m_orbiting = false;
    Slate::Rect m_viewportRect{};

    // Viewport display (Show menu).
    bool m_showMesh = true;
    bool m_showSkeleton = true;
    bool m_showGrid = true;
    bool m_showControls = true;  // draw the built rig's controls over the character

    // Skeleton panel.
    std::string m_boneFilter;
    std::vector<unsigned char> m_jointExpanded;  // by joint index (1 = expanded)
    std::string m_expandedFor;                   // character the expand state belongs to
    int m_selectedJoint = -1;
    u64 m_pressedRow = 0;
    f32 m_skeletonScroll = 0.0f;

    // Bone Mapping panel (per character; auto-mapped when a character opens).
    Rig::RigTemplate m_mapTemplate = Rig::RigTemplate::Humanoid;
    std::vector<Rig::BoneMappingSlot> m_mapSlots;
    std::string m_mappedFor;  // character the slots belong to
    int m_selectedSlot = -1;
    f32 m_mappingScroll = 0.0f;

    // Rig panel (the generated control rig).
    Rig::RigBuild m_rig;
    std::string m_rigFor;  // character the rig was built for ("" = not built)
    bool m_loadedFromImport = false;  // the mapping/rig came from the persisted .lrig
    int m_selectedControl = -1;
    f32 m_rigScroll = 0.0f;

    // Posing: the transform gizmo and the user-edited local pose (per joint),
    // empty until the first edit. Camera of the last render (for projecting the
    // gizmo and picking controls); valid once m_haveCamera is set.
    TransformGizmo m_gizmo;
    std::vector<Math::Mat4> m_poseEdit;  // empty = no edits (bind/anim pose)
    std::string m_poseFor;               // character the edited pose belongs to
    f32 m_softFK = 0.5f;                 // 0 = rigid single-bone, >0 bleeds rotation up the chain
    Math::Mat4 m_camView = Math::Mat4::Identity();
    Math::Mat4 m_camProj = Math::Mat4::Identity();
    f32 m_camGizmoScale = 0.2f;
    bool m_haveCamera = false;
    bool m_pickedThisPress = false;  // the last LMB press selected a control (no orbit)

    // Animation authoring: the clip being keyframed on this character (its own
    // joint space), the playhead, transport and frame rate. Separate from the
    // reference-clip playback below.
    LumaAnimationClipData m_authorClip;
    std::string m_authorFor;        // character the authored clip belongs to
    f64 m_playhead = 0.0;           // seconds
    f64 m_authorDuration = 2.0;     // clip length (seconds)
    int m_authorFps = 30;           // frames per second (keys snap to frames)
    bool m_authorPlaying = false;
    bool m_authorLoop = true;
    f32 m_timelineZoom = 1.0f;      // horizontal scale of the track area
    f32 m_timelineScroll = 0.0f;    // vertical scroll of the track rows
    f64 m_lastAuthorTick = -1.0;    // seconds; -1 until first frame

    // Animation panel (play a clip on the character via the rig).
    std::vector<RigClip> m_clips;
    bool m_clipsLoaded = false;
    int m_selectedClip = -1;
    bool m_animPlaying = false;
    bool m_animLooping = true;
    f64 m_animTime = 0.0;
    f64 m_animDuration = 0.0;
    f64 m_lastTick = -1.0;               // seconds; -1 until the first frame
    std::vector<Math::Mat4> m_animPose;  // current frame's local pose (empty = bind)
    // The control rig posed to m_animPose (controls ride the animated bones);
    // empty when not animating, so the viewport uses the bind-pose controls.
    std::vector<Rig::RigControl> m_posedControls;
    f32 m_clipScroll = 0.0f;

    // Details / Console.
    f32 m_detailsScroll = 0.0f;
    f32 m_consoleScroll = 0.0f;
    std::vector<Message> m_messages;
};

}  // namespace Luma
