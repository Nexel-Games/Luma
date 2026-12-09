# Code Editor

The Code Editor is available from **Tools → Code Editor**. It is a dockable
window for editing project C++, Lua and Python files. It provides file tabs,
syntax colouring, project-file browsing, a symbol/comment inspector, output
panes and language-specific toolbar actions.

**Status: Partial.** Editing support covers three languages, but the current
execution backend is Python only. The Code Editor is not a general C++ build
environment, Lua runtime or debugger.

## Workspace

- **Project Explorer** lists code files under the open project's `Assets/`
  tree. Build output, dependency caches, hidden folders and common generated
  directories are skipped.
- **Editor tabs** hold opened or newly created documents. New documents start
  empty; they are not populated with executable templates.
- **Code Inspector** shows basic symbols and the comment block directly above
  the selected symbol. Symbol discovery is lightweight source scanning, not a
  language-server or full compiler index.
- **Output / Problems / Terminal / Log** expose editor messages and script
  execution information. The Terminal pane is not evidence that arbitrary
  engine commands or a shell are implemented.

## Open, create and save

1. Open a project, then choose **Tools → Code Editor**.
2. Open a source file from Project Explorer or use **File → New** to create a
   blank C++, Lua or Python document.
3. Edit and save the active tab. Use **Save As** for an untitled document.
   New C++ documents are saved under `Assets/Source`; Python scripts under
   `Assets/Scripts/Python`; Lua scripts under `Assets/Scripts`, when the target
   directory exists.
4. Use **Refresh Project Files** after changing the project tree outside the
   Code Editor. Existing files can be opened from their file path.

Save As validates the name and refuses to overwrite an existing destination.
New-file saving is scoped under the project `Assets/` content tree; create the
desired folder before saving if it does not exist.

## Language capabilities

| Language | Editing | Build / run / format |
| --- | --- | --- |
| C++ | File editing, token coloring, basic symbol discovery | No Code Editor backend registered |
| Lua | File editing, token coloring, basic symbol discovery | No Code Editor backend registered |
| Python | File editing, token coloring, basic symbol discovery | Build (`py_compile`), run and format are supported when a Python executable is found |

Python is located from the process `PATH` (`python`, `python3`, then `py`).
The script must be saved before Build, Run or Format. The Python code path can
bootstrap the native `luma.materials` API and write material-generation
commands for the editor host. This is a material-generation integration, not
proof that arbitrary Python scripts can call the entire native engine API.

The current Code Editor does not implement a debugger backend. Debug controls
or capability names should not be read as a working debugger.

## Troubleshooting

- **Python actions are disabled:** install Python and make its executable
  discoverable on `PATH`, then reopen the editor.
- **A new file cannot be saved:** open a project, choose a filename with the
  expected extension, and ensure the target folder already exists.
- **A file is absent from Project Explorer:** confirm it is under the open
  project's `Assets/` tree, has a recognized extension, and is not in an
  excluded/generated folder; refresh the tree.
- **Build/Run/Format fails:** inspect Problems and Output for the diagnostic,
  exit code and Python runtime information. Build validates Python syntax; it
  does not create a native engine binary.
- **C++ or Lua does not run from the toolbar:** these languages currently have
  editor support only; no execution/build backend is registered.

Focused source tests are in `Tests/CodeEditor/CodeEditorTests.cpp`. They cover
document editing, language detection, save-path safety and Python backend
behavior; they are not an end-to-end editor UI certification.

