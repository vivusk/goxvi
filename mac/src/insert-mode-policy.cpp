#include "insert-mode-policy.h"

#include <algorithm>
#include <array>

namespace goxvi_mac {
namespace {

// Terminals: apps that ignore replacementRange; exact bundle ID match. Default for every
// other app is Direct (compatibility measurements 2026-11: Telegram native,
// VSCode incl. the Claude extension webview, Chrome all type correctly).
constexpr std::array<std::string_view, 2> kMarkedBundles = {
    // Measured 2026-11: replacementRange ignored, caret never moves -> every
    // replace garbles the word (S1-S3 all wrong).
    "com.googlecode.iterm2",
    // Same terminal text model as iTerm2 (inferred; confirm by hand in phase 3).
    "com.apple.Terminal",
};

bool isTerminal(std::string_view bundleId) {
  return std::find(kMarkedBundles.begin(), kMarkedBundles.end(), bundleId) != kMarkedBundles.end();
}

// Return and keypad Enter as NSEvent.characters reports them.
bool isReturnCharacter(wchar_t ch) { return ch == L'\r' || ch == L'\x03'; }

}  // namespace

InsertMode chooseInsertMode(std::string_view bundleId, bool selectionReadable) {
  return !selectionReadable || isTerminal(bundleId) ? InsertMode::Marked : InsertMode::Direct;
}

bool mustSendReturn(std::string_view bundleId, KeyKind kind, const KeyOutcome& outcome,
                    wchar_t typed, bool hasShift) {
  return kind == KeyKind::Terminator && outcome.commitText.has_value() && !hasShift &&
         isReturnCharacter(typed) && isTerminal(bundleId);
}

}  // namespace goxvi_mac
