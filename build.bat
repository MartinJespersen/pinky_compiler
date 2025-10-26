@echo off
set "cwd=%cd%"
set "exe_dir=%cwd%\target"
set "src_dir=%cwd%\src"
set "flags=/wd4201 /wd4505 /wd4005 /wd4838 /wd4244 /wd4996 /wd4310 /wd4245 /wd4100"
set "exe=%exe_dir%\pinky.exe"
del /Q "%exe_dir%"
mkdir "%exe_dir%"
cl %* /W4 /std:c++20 %flags% /EHsc /Z7 /I%cd% /Fe%exe% /Fo%exe_dir%\main.obj %src_dir%\main.cpp /DBUILD_CONSOLE_INTERFACE /nologo
