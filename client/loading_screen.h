// Startup loading screen: shown in the window while graphics, sounds, and map load.
// Also displays self-updater progress (status text, progress bar).
#pragma once

#include <raylib.h>

namespace milly {

// Loading screen with customizable text. Loads the font once and can then draw any number of frames.
class LoadingScreen {
public:
    LoadingScreen(int fontCandidate, int accent);
    ~LoadingScreen();
    LoadingScreen(const LoadingScreen&) = delete;
    LoadingScreen& operator=(const LoadingScreen&) = delete;

    // Draws a full frame: "MILLY", with `text` below. `ratio` 0..1 draws a progress bar (negative: none),
    // `subtext` is a second smaller line (nullptr: none). `imageFile`: additionally save frame as PNG
    // (nullptr = don't); returns false if saving failed.
    bool draw(const char* text, float ratio = -1.0f, const char* subtext = nullptr, const char* imageFile = nullptr);

private:
    Font font_{};
    Font fontSmall_{};
    bool owned_ = false;
    bool ownedSmall_ = false;
    Color accent_{};
    int large_ = 0;
};

// Draws the loading screen once into the window (call between InitWindow and the first real frame).
// imageFile: for tests, additionally saves the loading screen as PNG (nullptr = do not save).
// Returns false if saving failed.
bool showLoadingScreen(int fontCandidate, int accent, const char* imageFile = nullptr);

} // namespace milly
