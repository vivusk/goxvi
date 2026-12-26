#import "goxvi-input-controller-private.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "composition-session.h"
#include "config-store.h"
#include "debug-log.h"
#include "client-text-editor.h"
#include "direct-insert-tracker.h"
#include "input-mode-state.h"
#include "insert-mode-policy.h"
#include "key-classifier.h"
#include "ns-event-keys.h"
#include "wide-nsstring.h"

using goxvi_mac::CompositionSession;
using goxvi_mac::InsertMode;
using goxvi_mac::isUnchangedFirstLetter;
using goxvi_mac::KeyOutcome;

// One CompositionSession per controller, i.e. per IMK client (plan phase 3).
// Việt/Anh state + toggle hotkey are process-wide (InputModeState, phase 4).
// Insert mode (plan 261115-1819 K10-K13): Direct = text goes straight into the
// document via insertText:replacementRange: (hidden composition, Enter after a
// word is never swallowed — K11); Marked = original setMarkedText path, kept
// for clients that ignore replacementRange (terminals). Chosen per word.
// Every callback runs on the main thread. Never logs typed text.
@implementation GoxviInputController {
  std::unique_ptr<CompositionSession> _session;
  std::uint64_t _configRevision;  // ConfigStore revision the session runs on
  goxvi_mac::DirectInsertTracker _tracker;  // Direct mode only
  // Marked until the first key so a finishComposition: before it takes the
  // original path (plan phase 3 Design).
  InsertMode _mode;
  bool _wordStartUnreadable;  // caret unknown at word start (Marked fallback)
  bool _noKeySinceActivate;   // next key is the first one this client gets (TB-007)
}

- (instancetype)initWithServer:(IMKServer*)server delegate:(id)delegate client:(id)inputClient {
  self = [super initWithServer:server delegate:delegate client:inputClient];
  if (self) {
    _session = std::make_unique<CompositionSession>(ConfigStore::instance().current());
    _configRevision = ConfigStore::instance().revision();
    _mode = InsertMode::Marked;
    _wordStartUnreadable = false;
    _noKeySinceActivate = true;
  }
  return self;
}

// FlagsChanged feeds the modifier-only toggle hotkey (PDR D6).
- (NSUInteger)recognizedEvents:(id)sender {
  (void)sender;
  return NSEventMaskKeyDown | NSEventMaskFlagsChanged;
}

// The app may end the composition on its own (click, ⌘-shortcut it handled,
// field change) without telling us; resync so the next key starts clean.
- (void)dropStaleComposition:(id)client {
  if (_session->composing() && !clientHasMarkedText(client)) _session->abandon();
}

// Menu / settings changed the config: adopt it at a word boundary only (K5).
- (void)syncConfigIfIdle {
  ConfigStore& store = ConfigStore::instance();
  if (_configRevision == store.revision() || _session->composing()) return;
  _session->setConfig(store.current());
  _configRevision = store.revision();
}

// Mid-word toggle commits exactly what is shown first (flush, K8).
- (void)toggleVietnamese:(id)client {
  [self finishComposition:client];
  InputModeState& mode = InputModeState::instance();
  mode.vietnameseOn = !mode.vietnameseOn;
}

- (void)onFlagsChanged:(NSEvent*)event client:(id)sender {
  goxvi_mac::ToggleHotkeyDetector& hotkey = InputModeState::instance().hotkey;
  hotkey.setTarget(goxvi_mac::parseToggleHotkey(ConfigStore::instance().current().toggleHotkey));
  if (hotkey.onFlagsChanged(modifierMask(event.modifierFlags))) [self toggleVietnamese:sender];
}

- (BOOL)handleEvent:(NSEvent*)event client:(id)sender {
  try {
    if (event.type == NSEventTypeFlagsChanged) {
      [self onFlagsChanged:event client:sender];
      return NO;  // modifiers always reach the app
    }
    if (event.type != NSEventTypeKeyDown) return NO;
    InputModeState::instance().hotkey.onKeyDown();
    if (!InputModeState::instance().vietnameseOn) {
      GOXVI_DLOG("key (english) ctl=%p", (__bridge void*)self);
      // English: every key goes straight through, no composition.
      if (_session->composing()) [self finishComposition:sender];
      return NO;
    }
    return [self handleVietnameseKey:event client:sender] ? YES : NO;
  } catch (...) {
    // Never break typing in the host app: drop the word, pass the key.
    [self forgetWord];
    return NO;
  }
}

- (void)forgetWord {
  _session->abandon();
  _tracker.reset();
}

// Word start: pick the insert mode for this client, kept to the word's end.
- (void)beginWord:(id)client selection:(const ClientSelection&)selection {
  _tracker.reset();
  _mode = goxvi_mac::chooseInsertMode(clientBundleId(client), selection.readable);
  _wordStartUnreadable = !selection.readable;
  [self syncConfigIfIdle];
}

// Numbers / Keynote: a key on a selected cell (no caret yet -> Marked) makes
// the app open a cell editor that drops the marked text, then the caret
// becomes readable. Put the word into that editor and go on in Direct mode,
// else the first letter is lost.
- (bool)recoverDroppedWord:(id)client selection:(ClientSelection*)sel {
  if (!_wordStartUnreadable || !sel->readable || clientHasMarkedText(client)) return false;
  const std::wstring word = _session->display();
  const NSUInteger caret = reinsertWord(client, toNSString(word), *sel);
  _mode = InsertMode::Direct;
  _wordStartUnreadable = false;
  _tracker.adopt(word, caret);
  sel->location = caret;
  sel->length = 0;
  return true;
}

// TB-007: the previous (transient) client handed a first letter back to the
// app, which typed it here without IMK. Resume the word with that letter so
// "dd" still gives "đ"; only if it really is right before the caret.
- (void)resumeHandedOffLetter:(wchar_t)letter client:(id)client selection:(const ClientSelection&)sel {
  if (_mode != InsertMode::Direct || _session->composing() || sel.length > 0) return;
  if (!clientTextBeforeCaretIs(client, toNSString(std::wstring(1, letter)), sel)) return;
  _session->onKey(goxvi_mac::KeyKind::Letter, letter);
  _tracker.adopt(_session->display(), sel.location);
  GOXVI_DLOG("  resumed handed-off letter at loc=%lu", (unsigned long)sel.location);
}

// TB-008: the app can type the first letter into a cleared editor while IMK
// still reports the old caret. Keep the word only if the letter is present.
- (bool)reanchorFirstLetter:(id)client selection:(const ClientSelection&)sel {
  if (!sel.readable || sel.length != 0 || !_tracker.canReanchorFirstLetter(sel.location)) return false;
  const std::wstring word = _session->display();
  if (!clientTextBeforeCaretIs(client, toNSString(word), sel)) return false;
  _tracker.adopt(word, sel.location);
  GOXVI_DLOG("  reanchored first letter at loc=%lu", (unsigned long)sel.location);
  return true;
}

- (bool)handleVietnameseKey:(NSEvent*)event client:(id)sender {
  const bool firstKeyOfClient = _noKeySinceActivate;
  _noKeySinceActivate = false;
  const std::optional<wchar_t> handedOff =
      InputModeState::instance().handoff.take(event.timestamp);
  ClientSelection sel = readSelection(sender);
  GOXVI_DLOG("key ctl=%p client=%p readable=%d loc=%lu len=%lu marked=%d composing=%d mode=%d",
             (__bridge void*)self, (__bridge void*)sender, sel.readable,
             (unsigned long)sel.location, (unsigned long)sel.length, clientHasMarkedText(sender),
             _session->composing(), static_cast<int>(_mode));
  if (_session->composing()) {
    if (_mode == InsertMode::Marked) {
      if (![self recoverDroppedWord:sender selection:&sel]) [self dropStaleComposition:sender];
    } else if (!sel.readable || _tracker.isStale(sel.location)) {
      // Click / caret moved / app cleared the field (K12): the word is
      // already in the document, keep it and start a new one.
      if (![self reanchorFirstLetter:sender selection:sel]) [self forgetWord];
    }
  }
  if (!_session->composing()) {
    [self beginWord:sender selection:sel];
    if (handedOff && firstKeyOfClient) {
      [self resumeHandedOffLetter:*handedOff client:sender selection:sel];
    }
  }
  wchar_t ch = 0;
  const goxvi_mac::KeyKind kind = keyKindOf(event, _session->inputMethod(), &ch);
  // ⌫ over an inline suggestion (Chrome omnibox) only removes the suggestion:
  // the app does it, the word stays as typed (caret does not move).
  if (_mode == InsertMode::Direct && kind == goxvi_mac::KeyKind::Backspace &&
      _tracker.tracking() && sel.length > 0) {
    return false;
  }
  KeyOutcome outcome = _session->onKey(kind, ch);
  GOXVI_DLOG("  kind=%d mode=%d eaten=%d commit=%d markedLen=%lu", static_cast<int>(kind),
             static_cast<int>(_mode), outcome.eaten, outcome.commitText.has_value(),
             (unsigned long)outcome.markedText.size());
  if (_mode == InsertMode::Marked) {
    // TB-007 (measured 2026-11-28, Telegram after sending a pasted image): the
    // first key lands on a transient client with no caret; the app forwards
    // an unhandled key to the real chat field, but drops our marked text ->
    // first letter lost. Hand an unchanged first letter back to the app (as
    // ABC does). Same client gets a caret at the next key -> recoverDroppedWord
    // adopts the letter the app typed (Numbers cell editor, TB-005); another
    // client gets it (Telegram) -> it resumes the word via the handoff. Only for the first key of a client: in a field
    // that never has a caret, later words keep marked text (dd -> đ ...).
    if (firstKeyOfClient && _wordStartUnreadable && isUnchangedFirstLetter(kind, outcome, ch)) {
      InputModeState::instance().handoff.put(ch, event.timestamp);
      return false;
    }
    // TB-009: the terminal would swallow this Enter, so the Return goes along
    // with the word (terminals write inserted text to the shell as is). Must be
    // ONE insertText: AppKit drops an inserted lone control character.
    const bool shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    if (goxvi_mac::mustSendReturn(clientBundleId(sender), kind, outcome, ch, shift) &&
        !clientIsCocoaTextView(sender)) {
      outcome.commitText->push_back(L'\r');
      outcome.eaten = true;
      GOXVI_DLOG("  return sent with the word");
    }
    applyMarkedOutcome(sender, outcome);
    return outcome.eaten;
  }
  // step.eaten, not outcome.eaten: a ⌫ dropping the last character must
  // reach the app (clients ignore delete-only inserts — measured 2026-11).
  const goxvi_mac::DirectStep step = _tracker.onOutcome(kind, outcome, sel.location, ch);
  if (step.edit) applyTextEdit(sender, *step.edit, sel);
  GOXVI_DLOG("  direct edit=%d del=%lu ins=%lu stepEaten=%d desynced=%d", step.edit.has_value(),
             step.edit ? (unsigned long)step.edit->deleteCount : 0UL,
             step.edit ? (unsigned long)step.edit->insert.size() : 0UL, step.eaten,
             _tracker.desynced());
  if (_tracker.desynced()) [self forgetWord];
  return step.eaten;
}

// Focus change / app request / toggle / menu (K8). Direct: the word is
// already in the document, nothing to commit — never touches the client.
// Marked: commit exactly what is shown; if the app already ended the marked
// text itself it kept the characters — inserting again would duplicate the
// word, so only resync then.
- (void)finishComposition:(id)client {
  GOXVI_DLOG("finish ctl=%p client=%p mode=%d composing=%d", (__bridge void*)self,
             (__bridge void*)client, static_cast<int>(_mode), _session->composing());
  try {
    if (_mode == InsertMode::Direct) {
      [self forgetWord];
      return;
    }
    if (!clientHasMarkedText(client)) {
      _session->abandon();
      return;
    }
    if (auto text = _session->flush()) {
      [client insertText:toNSString(*text) replacementRange:NSMakeRange(NSNotFound, 0)];
    }
  } catch (...) {
    [self forgetWord];
  }
}

- (void)commitComposition:(id)sender {
  [self finishComposition:sender];
}

// Focus came back: modifier releases may have happened outside Goxvi, so the
// process-wide detector starts clean (code-findings F1).
- (void)activateServer:(id)sender {
  [super activateServer:sender];
  _noKeySinceActivate = true;
  GOXVI_DLOG("activate ctl=%p client=%p", (__bridge void*)self, (__bridge void*)sender);
  InputModeState::instance().hotkey.reset();
}

- (void)deactivateServer:(id)sender {
  GOXVI_DLOG("deactivate ctl=%p client=%p", (__bridge void*)self, (__bridge void*)sender);
  [self finishComposition:sender];
  [super deactivateServer:sender];
}

@end
