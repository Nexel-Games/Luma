# Known and Resolved Implementation Issues

## Duplicate NOMINMAX definition failed the Canvas serializer build

### Engine Version
Luma Engine 0.1.0, active development checkout on 2026-11-28.

### Environment
Windows, MSVC 19.51, Development configuration.

### Error Message
`warning C4005: 'NOMINMAX': macro redefinition` promoted by `/WX` to `error C2220`.

### Affected Files
`Engine/UI/Runtime/src/CanvasSerializer.cpp`.

### Reproduction Steps
Compile `LumaUIRuntime` while the target already supplies `NOMINMAX` and the source defines it again.

### Root Cause
The build configuration already declares the Windows macro globally.

### Resolution
Removed the redundant source-local definition before including `Windows.h`.

### Verification
`LumaUIRuntime.dll` and `LumaTests.exe` subsequently compiled and linked.

### Status
Resolved.

## LumaTests executable remained locked during relink

### Engine Version
Luma Engine 0.1.0, active development checkout on 2026-11-28.

### Environment
Windows, MSVC 19.51, Ninja Multi-Config Development configuration.

### Error Message
`LINK : fatal error LNK1104: cannot open file 'bin\Development\LumaTests.exe'`.

### Affected Files
Build output only; no source file caused the failure.

### Reproduction Steps
Run `LumaTests.exe` and immediately relink while a stale test process still owns the executable.

### Root Cause
A prior test process retained the Windows executable lock.

### Resolution
Stopped only the stale `LumaTests` process and rebuilt serially.

### Verification
The executable linked, `[ui][layout]` passed 80 assertions, and `[ui]` passed 642 assertions.

### Status
Resolved; serialize build/test when the lock recurs.
