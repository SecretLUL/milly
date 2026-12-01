// File helpers for the core module.
#pragma once

#include <string>
#include <system_error>

namespace milly {

// What went wrong during atomic write (None = succeeded).
enum class AtomicFileError { None, Create, Write, Replace };

// Writes `content` to `path + suffix` first and then replaces the target file.
// This ensures no half-written file is ever left behind. On Windows, an existing
// target is removed first if rename alone fails. Callers build their own error
// messages (e.g., without server paths for responses to external clients);
// `ec` provides the reason on AtomicFileError::Replace.
AtomicFileError writeFileAtomic(const std::string& path, const std::string& content, const char* suffix,
                                std::error_code* ec = nullptr);

} // namespace milly
