#include "FileHandle.hpp"

FileHandle::FileHandle(const wchar_t* path)
    : hFile(INVALID_HANDLE_VALUE) {

    this->hFile = CreateFileW(path,
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

}

FileHandle::~FileHandle() {
    if (this->hFile && this->hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(this->hFile);
        this->hFile = INVALID_HANDLE_VALUE;
    }
}
