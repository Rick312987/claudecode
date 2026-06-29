@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" x64
echo === COMPILING ===
cl /std:c++17 /EHsc /utf-8 snake.cpp
echo === DONE ===
if exist snake.exe (echo SUCCESS) else (echo FAILED)
