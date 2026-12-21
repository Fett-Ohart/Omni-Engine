#include "boot_logo.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>

// .incbin like src/chargen_kit.cpp: the paths come from CMakeLists.txt, which
// also rebuilds this file when either resource changes.
#if !defined(BOOT_LOGO_ANIM_PATH) || !defined(BOOT_LOGO_SOUND_PATH)
#error "BOOT_LOGO_ANIM_PATH / BOOT_LOGO_SOUND_PATH must point at resources/boot-logo/"
#endif

#ifdef _WIN32
#define BOOT_LOGO_SECTION ".section .rdata,\"dr\"\n"
#elif defined(__APPLE__)
#define BOOT_LOGO_SECTION ".section __TEXT,__const\n"
#else
#define BOOT_LOGO_SECTION ".section .rodata\n"
#endif
#define BL_SYMBOL_IMPL(prefix, name) prefix##name
#define BL_SYMBOL_JOIN(prefix, name) BL_SYMBOL_IMPL(prefix, name)
#define BL_STRING_IMPL(name) #name
#define BL_STRING(name) BL_STRING_IMPL(name)
#define BL_SYMBOL(name) BL_STRING(BL_SYMBOL_JOIN(__USER_LABEL_PREFIX__, name))

__asm__(
    BOOT_LOGO_SECTION
    ".balign 16\n"
    ".global " BL_SYMBOL(tyrax_boot_logo_anim_begin) "\n"
    BL_SYMBOL(tyrax_boot_logo_anim_begin) ":\n"
    ".incbin \"" BOOT_LOGO_ANIM_PATH "\"\n"
    ".global " BL_SYMBOL(tyrax_boot_logo_anim_end) "\n"
    BL_SYMBOL(tyrax_boot_logo_anim_end) ":\n"
    ".byte 0\n"
    ".balign 16\n"
    ".global " BL_SYMBOL(tyrax_boot_logo_sound_begin) "\n"
    BL_SYMBOL(tyrax_boot_logo_sound_begin) ":\n"
    ".incbin \"" BOOT_LOGO_SOUND_PATH "\"\n"
    ".global " BL_SYMBOL(tyrax_boot_logo_sound_end) "\n"
    BL_SYMBOL(tyrax_boot_logo_sound_end) ":\n"
    ".byte 0\n"
    ".text\n");

extern "C" const uint8_t tyrax_boot_logo_anim_begin[];
extern "C" const uint8_t tyrax_boot_logo_anim_end[];
extern "C" const uint8_t tyrax_boot_logo_sound_begin[];
extern "C" const uint8_t tyrax_boot_logo_sound_end[];

namespace bootlogo {
namespace {

namespace fs = std::filesystem;

std::string anim() {
    return std::string(reinterpret_cast<const char*>(tyrax_boot_logo_anim_begin),
                       (size_t)(tyrax_boot_logo_anim_end - tyrax_boot_logo_anim_begin));
}
std::string sound() {
    return std::string(reinterpret_cast<const char*>(tyrax_boot_logo_sound_begin),
                       (size_t)(tyrax_boot_logo_sound_end - tyrax_boot_logo_sound_begin));
}

bool sameBytes(const fs::path& path, const std::string& bytes) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || fs::file_size(path, ec) != bytes.size()) return false;
    std::ifstream in(path, std::ios::binary);
    const std::string have((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return have == bytes;
}

bool put(const fs::path& path, const std::string& bytes, std::string* err) {
    if (sameBytes(path, bytes)) return true;
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), (std::streamsize)bytes.size());
    if (!out) {
        if (err) *err = "cannot write " + path.string();
        return false;
    }
    return true;
}

}  // namespace

bool writeInto(const std::string& projectDir, std::string* err) {
    const fs::path dir(projectDir);
    return put(dir / kAnimPath, anim(), err) && put(dir / kSoundPath, sound(), err);
}

void removeFrom(const std::string& projectDir) {
    const fs::path dir(projectDir);
    std::error_code ec;
    if (sameBytes(dir / kAnimPath, anim())) fs::remove(dir / kAnimPath, ec);
    if (sameBytes(dir / kSoundPath, sound())) fs::remove(dir / kSoundPath, ec);
}

}  // namespace bootlogo
