// Central UI texts for menus and messages.
//
// All visible menu texts live in a language file (default: assets/lang/en.toml) rather than scattered
// in code. A translation only needs a new file (e.g. de.toml) without changing code.
//
// Usage:
//   T("main_menu.play", "PLAY")                -> const char* (valid until the next loadTexts())
//   Tf("results.of_shots_hit", "{0} of {1} shots hit", {a,b}) -> std::string (placeholders {0}, {1}, ... reorderable)
#pragma once

#include <initializer_list>
#include <string>
#include <vector>

namespace milly {

// Loads a language file in TOML format ([section] + key = "Text").
// Returns true if the file was read; on error, the reason is stored in *error.
bool loadTexts(const std::string& file, std::string* error = nullptr);

// Number of loaded entries and path of the most recently loaded file.
int textCount();
const std::string& loadedLanguageFile();

// Returns the text for the key (e.g. "main_menu.play"). If the key is missing from the active
// language file, it is recorded in missingTexts() and looked up in the sibling/default en.toml
// fallback before falling back to `fallback` (or the key itself if `fallback` is null).
const char* T(const char* key, const char* fallback = nullptr);

// Like T(), also replaces placeholders {0}, {1}, {2}, ... with the given values.
std::string Tf(const char* key, const char* fallback, std::initializer_list<std::string> values);

// Translates a display text that does NOT come from the language file (names and descriptions from
// config/*.toml, core texts, hardcoded strings). The source text itself is the key; translations live
// in assets/lang/<lang>_terms.toml ("Source" = "Target"). For the default language (no term file) and
// unknown strings, the input is returned unchanged. The std::string overload also matches numeric
// patterns ("Kill 5 Rushers" -> "Kill {0} Rushers").
const char* Tw(const char* text);
std::string Tw(const std::string& text);

// Language file path for the code from settings ("en" or "de").
std::string languageFileFor(const std::string& code);

// Terms requested via Tw() that were missing from the term file (for log & checks).
std::vector<std::string> missingTerms();

// Keys requested since the last load that were missing from the language file (for log & checks).
std::vector<std::string> missingTexts();
void clearMissingTexts();

} // namespace milly
