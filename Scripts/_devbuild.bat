@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set TMP=D:\tmp
set TEMP=D:\tmp
cd /d "D:\Luma Engine"
cmake --build build --config %1 --target %2
