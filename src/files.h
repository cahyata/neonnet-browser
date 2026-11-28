// The files NeonNet keeps its lists in (bookmarks, passwords, search engines, ...): every one
// of them is written here.
#pragma once
#include <string>

namespace files {

// Writes `data` as the whole file. It goes into <path>.tmp, is forced onto the disk and then
// takes the place of the old file, so a crash or a power cut leaves the old file or the new one.
// False: it could not be written, and the old file is as it was.
bool Write(const std::wstring& path, const std::string& data);

}  // namespace files
