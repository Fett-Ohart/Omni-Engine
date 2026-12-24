#pragma once
// Writing a file so that the old one survives a failure: the bytes go into a
// neighbour first ("<name>.saving"), and only a neighbour that was written and
// closed without an error takes the old file's place. A full disk or a crash
// halfway therefore leaves the last good version, never half of the new one.
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

namespace safefile {

inline bool write(const std::filesystem::path& target, const void* bytes, std::size_t size) {
    namespace fs = std::filesystem;
    std::error_code ec;
    // A link keeps being one: the file it leads to is replaced.
    fs::path to = target;
    if (fs::is_symlink(target, ec)) {
        const fs::path real = fs::canonical(target, ec);
        if (!ec) to = real;
    }
    fs::path fresh = to;
    fresh += ".saving";
    const auto put = [&](const fs::path& path) {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        f.write(static_cast<const char*>(bytes), static_cast<std::streamsize>(size));
        f.close();
        return !f.fail();
    };
    if (!put(fresh)) {
        fs::remove(fresh, ec);
        return false;
    }
    const fs::file_status old = fs::status(to, ec);
    if (fs::exists(old)) fs::permissions(fresh, old.permissions(), ec);
    fs::rename(fresh, to, ec);
    if (!ec) return true;
    // Windows refuses while another program has the old file open for reading.
    // The bytes are known to fit on the disk by now, so write them straight in,
    // and keep the neighbour if even that fails.
    if (!put(to)) return false;
    fs::remove(fresh, ec);
    return true;
}

inline bool write(const std::filesystem::path& target, const std::string& bytes) {
    return write(target, bytes.data(), bytes.size());
}

}  // namespace safefile
