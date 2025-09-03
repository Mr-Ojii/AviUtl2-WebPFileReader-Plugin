#pragma once
#include <windows.h>

class FileHandle {
private:
    HANDLE hFile;
public:
    FileHandle(const wchar_t* path);
    ~FileHandle();
    HANDLE getHandle() { return hFile; };
};
