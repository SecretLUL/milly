#include "core/file.h"

#include <filesystem>
#include <fstream>

namespace milly {

AtomicFileError writeFileAtomic(const std::string& path, const std::string& content, const char* suffix,
                                std::error_code* ecOut) {
    namespace fs = std::filesystem;
    const std::string tmp = path + suffix;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return AtomicFileError::Create;
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out) return AtomicFileError::Write;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) {
#ifdef _WIN32
        fs::remove(path, ec);
        ec.clear();
        fs::rename(tmp, path, ec);
#endif
    }
    if (ec) {
        std::error_code removeEc;
        fs::remove(tmp, removeEc);
        if (ecOut) *ecOut = ec;
        return AtomicFileError::Replace;
    }
    return AtomicFileError::None;
}

} // namespace milly
