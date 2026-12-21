/*
# ______       ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2026, tyra - https://github.com/h4570/tyrav2
# Licensed under Apache License 2.0
*/

// The file-open step under fopen / std::ifstream for the Xbox build.
//
// nxdk's C library hands the path straight to CreateFileA, and the Xbox
// kernel only understands backslashes. The engine (and tinyobjloader, which
// joins "D:" + "/" + "crate.mtl") builds paths with forward slashes, so every
// such open failed: a model's .mtl went missing and its load asserted. This
// replaces PDCLib's _PDCLIB_open (same body, from public-domain PDCLib) with
// one that turns '/' into '\' and folds doubled separators first. This object
// is linked before pdclib.lib, so the linker takes this one.

#include <windows.h>

#include <string>

// xbox_install.cpp: a read of a D:\ file goes to the hard-drive install.
bool tyraXboxInstallRedirect(const std::string& winPath, std::string& out);

extern "C" {

int* _PDCLIB_errno_func(void);
int _PDCLIB_w32errno(DWORD werror);

// From PDCLib's _PDCLIB_int.h.
constexpr unsigned kRead = 1U << 3;
constexpr unsigned kWrite = 1U << 4;
constexpr unsigned kAppend = 1U << 5;
constexpr unsigned kRw = 1U << 6;

void* _PDCLIB_open(const char* const filename, unsigned int mode) {
  DWORD access = 0;
  DWORD create = 0;
  switch (mode & (kRead | kWrite | kAppend | kRw)) {
    case kRead:
      access = GENERIC_READ;
      create = OPEN_EXISTING;
      break;
    case kWrite:
      access = GENERIC_WRITE;
      create = CREATE_ALWAYS;
      break;
    case kWrite | kAppend:
      access = GENERIC_WRITE;
      create = OPEN_ALWAYS;
      break;
    case kRead | kRw:
      access = GENERIC_READ | GENERIC_WRITE;
      create = OPEN_EXISTING;
      break;
    case kWrite | kRw:
      access = GENERIC_READ | GENERIC_WRITE;
      create = CREATE_ALWAYS | TRUNCATE_EXISTING;
      break;
    case kAppend | kRw:
      access = GENERIC_READ | GENERIC_WRITE;
      create = OPEN_ALWAYS;
      break;
    default:
      return INVALID_HANDLE_VALUE;
  }

  std::string path;
  for (const char* c = filename; *c; c++) {
    const char ch = *c == '/' ? '\\' : *c;
    if (ch == '\\' && !path.empty() && path.back() == '\\') continue;
    path += ch;
  }
  std::string installed;
  if (access == GENERIC_READ && tyraXboxInstallRedirect(path, installed))
    path = installed;

  HANDLE handle =
      CreateFileA(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_DELETE,
                  nullptr, create, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    *_PDCLIB_errno_func() = _PDCLIB_w32errno(GetLastError());
    return INVALID_HANDLE_VALUE;
  }
  if (mode & kAppend) {
    LARGE_INTEGER pos;
    pos.QuadPart = 0;
    if (!SetFilePointerEx(handle, pos, &pos, FILE_END)) {
      *_PDCLIB_errno_func() = _PDCLIB_w32errno(GetLastError());
      CloseHandle(handle);
      return INVALID_HANDLE_VALUE;
    }
  }
  return handle;
}

}  // extern "C"
