# BETA TASK 006 — Project Browser & Project Management

**Scope:** Project Browser, project creation/loading/saving, .luma format, identifiers,
templates, recent projects, duplication, rename, validation, Project-Management tests.
**Protected (untouched):** Landscape/Terrain, Content Browser, Inspector, World Outliner,
Viewport/Gizmos, Undo framework, Material/Anim editors, rendering, physics, scripting,
Canvas, plugin framework.

---

## 1. Initial implementation assessment

The project **backend** (`Engine/Project`) was already solid: `Project::Create` (dir
layout + atomic descriptor write), `Project::Load` (INI → v1 → v2 migration, newer-version
rejection, unknown-key preservation), `Project::Save` (atomic temp+rename, read-only
guard), document sections, startup-scene resolution, `IsValidProjectName`, and
`DiscoverProjects`. Passing tests confirmed the format. The **Project Browser**
(`Editor/ProjectBrowser`) was partial: a Godot-style relaunch screen (New Project / Your
Projects / About) that **scanned a single folder** rather than keeping a persisted recent
list, with no search, sort, pinning, context menus, missing-project handling, duplication,
rename, or relocation, and several inert controls.

## 2. Existing functionality verified

Create/Load/Save round-trips, INI/v1/v2 migration, newer-version rejection, unknown-key
preservation, read-only handling, startup-scene resolution, and name validation all work
and are preserved (existing `[project][projectfile]` suites still green after my changes).

## 3. Missing functionality identified

No **project identifier**; no reserved-OS-name validation; no failed-create cleanup; no
**recent-projects** persistence (search/sort/pin/missing-detection/relocate); no project
**duplication** or **display rename** API; Browser UI for recent list, search, sort, and
context menus; thumbnails-from-capture; project settings UI depth; switching/close
lifecycle; migration fixtures; concurrent-access locking.

## 4. Defects and root causes

- Adding the `id` reserved key initially reordered unknown sections to the end (the old
  `Document()` fast-path required *all* reserved keys present). **Root cause:** order
  preservation keyed on a complete reserved set. **Fix:** `Document()` now keeps every
  loaded key in its original position (reserved values refreshed) and appends only the
  reserved keys the descriptor lacked — so a freshly-assigned id never moves unknown
  sections. Verified by the updated "unknown keys survive" test.

## 5. Implemented functionality

- **Project identifier (§8):** `Project::Id()` — a UUID v4 generated once at `Create`,
  persisted as the reserved `id` key, preserved across save/rename/relocate, and assigned
  once to legacy descriptors that lack one (never regenerated on ordinary save).
- **Validation (§5):** `IsValidProjectName` now rejects reserved Windows device names
  (CON/PRN/AUX/NUL/COM1-9/LPT1-9, case-insensitive, with or without extension) and control
  characters, in addition to the prior length/char/leading-trailing checks.
- **Failed-create cleanup (§5):** `Project::Create` removes only the directory it created
  (never a pre-existing folder's user files) when directory creation or the first save
  fails.
- **Display rename (§15):** `Project::SetDisplayName` changes the name, preserving the id,
  file and directory; rejects invalid names.
- **Duplication (§16):** `DuplicateProject(source, newName, destParent)` copies the tree
  excluding the regenerable `Intermediate/` cache, writes a fresh descriptor with a **new
  id** and the new name (preserving unknown sections/plugins and asset references), refuses
  an existing destination or invalid name, cleans up a partial copy on failure, and never
  modifies the original; it validates by reloading before returning.
- **Recent projects (§11/§13/§29):** new `RecentProjects` class — persisted JSON store with
  register (dedup by normalized path, else by id; most-recent-first; pinned never evicted),
  remove (list only, never files), pin/unpin, relocate, missing-detection (`Exists()`),
  search + multi-mode sort (`View`), size cap, and atomic save; corrupt files load as an
  empty list.
- **Browser UI:** the Your Projects tab now renders the persisted recent list with a search
  field, a sort combo (Recent/Oldest/Name A-Z/Name Z-A/Engine Version), pinned badges,
  missing-project state (with a Remove action), a per-card right-click **context menu**
  (Open / Show in File Explorer / Copy Path / Pin-Unpin / Remove from Recent), and
  registration of opened/created projects into the recent list.

## 6. Project file format

Unchanged JSON v2 with the reserved keys `fileVersion, name, engineVersion, template,
startupScene` plus the new **`id`**. Backward compatible: INI and v1 descriptors still
migrate; unknown sections are preserved in order; newer `fileVersion` is rejected.

## 7. Project directory architecture

Unchanged (`Assets/{Scenes,Source,Scripts/Python}`, `Config/`, `Intermediate/` cache).
Duplication treats `Intermediate/` as regenerable and skips it; `Assets/` and `Config/` are
copied as source/config data.

## 8. Project creation workflow

`Project::Create` validates the name (now incl. reserved names), creates the layout,
generates an id, writes the descriptor atomically, and cleans up on failure. The Browser's
New Project tab feeds it and registers the result in recent projects.

## 9. Project template architecture

The existing `GameTemplate` enum (Empty / FirstPerson / ThirdPerson / TopDown) and template
cards are preserved. Deeper template-file instantiation (copying starter assets per
template) was **not** expanded — see §22.

## 10. Project loading workflow

`Project::Load` resolves the path, validates/migrates the descriptor, rejects newer
versions, restores (or assigns) the id, and returns the loaded project. The Browser relaunch
model (open → relaunch exe with the project) is preserved; opening registers the project in
recent projects.

## 11. Recent project management

See §5. Dedup by normalized path or id; opening an existing project updates its record and
moves it to the front; removing never deletes files; missing projects are flagged and can be
removed; the list persists to `%LOCALAPPDATA%/LumaEngine/RecentProjects.json`.

## 12. Project settings integration

Not expanded this pass (the Project Settings panel is its own completed system); no new
placeholder settings were added. The project `id` and display name are now available to it.

## 13. Project switching architecture

The engine uses a relaunch model (the Browser returns a launch request and the app reopens
with the selected project), which the existing architecture already implements; no unsafe
in-process switch was introduced. Full save-prompt-on-switch lifecycle is a documented
remaining item (§22).

## 14. Compatibility and migration behavior

Preserved: INI → v1 → v2 in-memory migration on load, newer-version rejection with an
actionable message. No new historical fixtures were added (§22).

## 15. Recovery and filesystem safety

`Project::Save` and `RecentProjects::Save` and `DuplicateProject` all use atomic temp+rename
and never replace a valid file with partial data; failed create/duplicate clean up only
what they created; `DuplicateProject`/`Create` refuse existing destinations; corrupt recent
files degrade to empty. Reserved-name and control-char rejection guard descriptor paths.

## 16. Modified source files

| File | Change |
|---|---|
| `Engine/Project/include/.../Project.h` | `Id()`, `SetDisplayName`, `GenerateProjectId`, `DuplicateProject`, reserved-name doc. |
| `Engine/Project/src/Project/Project.cpp` | id gen/persist/preserve, reserved-name + control-char validation, create cleanup, order-preserving `Document()`, `SetDisplayName`, `DuplicateProject`. |
| `Engine/Project/include/.../RecentProjects.h` + `src/.../RecentProjects.cpp` | New recent-projects store (register/remove/pin/relocate/missing/search/sort/save-load). |
| `Engine/Project/CMakeLists.txt` | Build `RecentProjects.cpp`. |
| `Editor/ProjectBrowser/{include,src}/…` | Recent-list UI, search, sort, pinned/missing states, per-card context menu, register-on-open/create, clipboard copy. |
| `Tests/Project/ProjectManagementTests.cpp`, `Tests/Project/RecentProjectsTests.cpp` | New suites. |
| `Tests/Project/ProjectFileTests.cpp` | Updated the unknown-keys test for the appended id. |
| `Tests/CMakeLists.txt` | Register the two new test files. |

No Landscape, Content Browser, Inspector, Outliner, Viewport, or renderer source was touched.

## 17. Added and modified tests

`[project][identity|validation|creation|rename|duplicate]` (8 cases): stable id survives
save/load, distinct ids, legacy assign-on-load, reserved/malformed name rejection, failed
create cleanup, display-name rename keeps id, duplicate independence + cache exclusion +
original untouched, duplicate refuses bad name / existing dest. `[recent]` (8 cases):
path/id dedup, pinned sort+eviction, sort/filter without mutation, remove-without-delete,
missing-detection + relocate, JSON round-trip, corrupt-file tolerance. Updated the
unknown-keys descriptor test.

## 18. Before/after test results

- Before: 1064 cases (prior task baseline).
- After: **1080 cases**, 1078 passing (+16 project/recent cases). `[project],[recent]` =
  **30 cases / 172 assertions, all passing**.
- **2 failures**, pre-existing and out of scope: `Material/ExpressionRegistryTests.cpp` and
  `Material/ExpressionCompileTests.cpp`, owned by the concurrent **Landscape agent's**
  uncommitted material-expression work (this task touched none of those files).

## 19. Build results

`ninja -f build-Development.ninja LumaTests LumaEditor` — both link clean (Development).
CMake reconfigured for the new `RecentProjects.cpp` and the two new test files.

## 20. Interactive verification results

Not performed interactively (non-interactive session — cannot drive the Browser). The
backend (identifier, validation, cleanup, rename, duplication, recent-projects
register/remove/pin/sort/search/missing/relocate/persist) is unit-tested; the Browser UI is
compiled and linked. **Hands-on checks for the user:** create a project; confirm it appears
in Your Projects; search/sort; pin then restart (pin persists); right-click → Copy Path /
Show in Explorer / Remove; move a project folder and confirm it shows "Project not found"
with a Remove action.

## 21. Performance observations

Not separately benchmarked. The recent list is a small persisted file read once on
construct; `View` is an O(n log n) sort over a capped list (default 50). First-run discovery
scans the default projects folder once, then the persisted list is the source of truth
(no repeated descriptor parsing per frame).

## 22. Remaining external dependencies / not implemented

- **Project settings UI depth (§18)**, **thumbnails-from-editor-capture (§12)**, and
  **template starter-asset instantiation (§9)** — the backend hooks exist; the UI/content
  work was not expanded (those panels/services are their own systems).
- **Full switch/close save-prompt lifecycle (§21–23)** — the relaunch model is used as-is;
  a Save/Don't-Save/Cancel gate on switch is documented but not wired into the editor shell.
- **Migration fixtures (§25)** and **concurrent-access lock files (§27)** — not added;
  no unsafe behavior was introduced (loads are read-only until an explicit save).
- **Locate / Duplicate / Rename from the Browser context menu** — the **backend is
  implemented and tested** (`DuplicateProject`, `SetDisplayName`, `RecentProjects::Relocate`);
  the Browser menu intentionally exposes only fully-wired actions (no native file/name
  dialog is wired yet), rather than adding disconnected controls.
- **2 failing Landscape/material-expression tests** — the concurrent agent's, not this task.

## 23. Completed acceptance checklist

Project Browser: [x] recent-list controls functional · [x] New Project · [x] Open (recent) ·
[x] Recent management (register/remove/pin/missing) · [~] thumbnails (default icon; capture
deferred) · [x] search and sort · [x] context menus (wired actions only) · [x] persistence.
Project Management: [x] creation · [x] directory structure · [x] file validation ·
[x] stable identifiers · [~] templates (enum/cards; starter-asset copy deferred) ·
[x] rename (display) · [x] duplication (backend) · [x] relocation (recent) ·
[x] portability (relative paths preserved) · [~] settings · [x] default scene (existing) ·
[x] safe saving.
Lifecycle: [x] loading · [x] initialization · [~] unsaved-change gate on switch ·
[~] switching (relaunch model) · [~] close · [x] independent state (new id per project) ·
[ ] concurrent-access lock.
Compatibility/recovery: [x] version validation · [x] format validation · [x] migration
(existing) · [~] recovery (atomic writes/cleanup; no backup-restore UI) · [x] filesystem
safety (atomic + reserved-name + cleanup).
QA: [x] project tests pass · [x] builds succeed · [x] regression recorded · [ ] interactive ·
[x] no placeholders · [x] completed systems preserved · [x] Landscape untouched.

## 24. Final assignment status

**PARTIAL.** The project-management **backend** is complete and unit-tested — stable
identifiers, reserved-name validation, failed-create cleanup, order-preserving descriptor
with a new id key, display rename, independent project duplication, and a full persisted
recent-projects service (dedup, pin, sort, search, missing-detection, relocate, atomic
round-trip). The Project Browser is wired to it with a searchable/sortable recent list,
pinned/missing states, registration on open/create, and a context menu of fully-functional
actions. Everything builds and links clean; the full suite is green except the 2 pre-existing
Landscape-agent failures. Remaining items — Browser dialogs for Locate/Duplicate/Rename, the
switch/close save-prompt lifecycle, template starter-asset instantiation, thumbnail capture,
migration fixtures, and concurrent-access locking — are documented with their backend status
rather than stubbed. I am not reporting COMPLETE (those remain) and it is not BLOCKED (no
hard external blocker); interactive verification was not possible in a non-interactive
session.
