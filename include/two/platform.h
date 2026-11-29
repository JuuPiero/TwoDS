// TwoDS - small platform helpers (logging, files, time).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace two {

// printf-style; on the 3DS goes to svcOutputDebugString (Citra log "Debug.Emulated").
void log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool readTextFile(const std::string& path, std::string& out);
std::string dirName(const std::string& path);      // "romfs:/a/b.png" -> "romfs:/a/"
std::string baseName(const std::string& path);     // "romfs:/a/b.png" -> "b"
std::string extension(const std::string& path);    // ".png" (lower case)
std::string joinPath(const std::string& dir, const std::string& file);
double nowMs();

}  // namespace two
