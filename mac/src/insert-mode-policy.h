#pragma once

#include <string_view>

#include "composition-session.h"

// Pure C++ (plan K13): which insertion mode the shim uses for a client app.
// Hard-coded on purpose — no config.json field, no Settings UI; the exception
// list changes only by editing insert-mode-policy.cpp.
namespace goxvi_mac {

enum class InsertMode {
  Direct,  // insertText:replacementRange:, no marked text (hidden composition)
  Marked,  // setMarkedText fallback (original D2 behaviour)
};

// bundleId = client bundle identifier (may be empty when unknown).
// selectionReadable = selectedRange.location != NSNotFound when the word starts;
// Direct needs the caret position, so an unreadable caret always means Marked.
InsertMode chooseInsertMode(std::string_view bundleId, bool selectionReadable);

// TB-009: a terminal drops the very key that ends its marked text, so Enter
// after a word never reaches the shell. True when the shim must send the
// Return itself with the committed word (and eat the key). `typed` = the key's
// character; Shift+Enter stays with the app (it may be mapped to a newline).
bool mustSendReturn(std::string_view bundleId, KeyKind kind, const KeyOutcome& outcome,
                    wchar_t typed, bool hasShift);

}  // namespace goxvi_mac
