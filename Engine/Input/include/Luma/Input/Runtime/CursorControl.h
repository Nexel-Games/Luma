#pragma once

// Process-wide "desired cursor" for play mode. Gameplay (e.g. the XGraph
// Set Cursor Visible / Set Input Mode nodes) writes what it wants the mouse
// cursor to do; the host (editor Play-in-Editor loop, standalone runtime loop)
// reads it each frame and applies it to its real window. Keeping it here, as a
// small platform-agnostic request, lets scripting ask for mouse capture without
// the Input or XGraph modules depending on the platform window. The host also
// decides policy the graph should not — e.g. releasing capture on Esc so a
// Play-in-Editor session never traps the mouse. Main-thread only.

namespace Luma::Input {

struct CursorControl {
    bool pointerLocked = false;  // capture the cursor (hidden + relative motion)
    bool cursorVisible = true;   // show the OS cursor when not captured
};

// The process-wide desired-cursor request. Gameplay writes it; the host reads
// and applies it. Reset to defaults on play start/stop so stale state from a
// previous run never leaks in.
CursorControl& DesiredCursor();

}  // namespace Luma::Input
