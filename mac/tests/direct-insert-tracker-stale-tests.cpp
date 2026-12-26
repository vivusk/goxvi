#include <gtest/gtest.h>

#include <string>

#include "fake-screen.h"
#include "utf8-utf16-conversion.h"

namespace goxvi_mac {
namespace {

using testing::FakeScreen;

KeyOutcome marked(const wchar_t* text) {
  KeyOutcome out;
  out.eaten = true;
  out.markedText = text;
  return out;
}

TEST(DirectInsertTrackerTest, StaleWhenCaretMoved) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"v"), 10);
  EXPECT_FALSE(t.isStale(11));
  EXPECT_TRUE(t.isStale(4));  // click elsewhere / field cleared
}

// TB-008: the first letter reaches an empty editor while the app still
// reports the old editor's caret. The next key sees the real caret at 1.
TEST(DirectInsertTrackerTest, FirstLetterCanRecoverFromStaleInitialCaret) {
  CompositionSession session({});
  DirectInsertTracker tracker;
  const auto first = tracker.onOutcome(KeyKind::Letter, session.onKey(KeyKind::Letter, L'e'),
                                       16, L'e');
  ASSERT_FALSE(first.eaten);
  ASSERT_TRUE(tracker.isStale(1));
  EXPECT_FALSE(tracker.canReanchorFirstLetter(0));
  EXPECT_FALSE(tracker.canReanchorFirstLetter(2));
  ASSERT_TRUE(tracker.canReanchorFirstLetter(1));

  // The client confirms that the letter it typed is already at offset 0.
  tracker.adopt(session.display(), 1);
  const auto second = tracker.onOutcome(KeyKind::Letter, session.onKey(KeyKind::Letter, L'e'),
                                        1, L'e');
  ASSERT_TRUE(second.edit.has_value());
  EXPECT_EQ(second.edit->deleteCount, 1u);
  EXPECT_EQ(second.edit->insert, L"ê");
  EXPECT_TRUE(second.eaten);
}

TEST(DirectInsertTrackerTest, FirstLetterRecoveryExpiresOnceTypingContinues) {
  DirectInsertTracker tracker;
  tracker.onOutcome(KeyKind::Letter, marked(L"e"), 16, L'e');
  ASSERT_TRUE(tracker.canReanchorFirstLetter(1));
  tracker.onOutcome(KeyKind::Letter, marked(L"ê"), 17, L'e');
  EXPECT_TRUE(tracker.isStale(1));
  EXPECT_FALSE(tracker.canReanchorFirstLetter(1));
}

// Chrome omnibox: "d" -> inline suggestion selected right after the caret.
// The word is intact, so "dd" must still become "đ" (replace d + suggestion).
TEST(DirectInsertTrackerTest, InlineSuggestionAfterCaretKeepsWord) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"d"), 0);
  EXPECT_FALSE(t.isStale(1));  // selectedRange {1, 11}: location still at the caret
  const DirectStep step = t.onOutcome(KeyKind::Letter, marked(L"\u0111"), 1);
  ASSERT_TRUE(step.edit.has_value());
  EXPECT_EQ(step.edit->deleteCount, 1u);
  EXPECT_EQ(step.edit->insert, L"\u0111");
  EXPECT_TRUE(step.eaten);
}

// Numbers cell editor: "t" was marked text, re-inserted at caret 1 -> the
// next key continues the same word as Direct replace commands.
TEST(DirectInsertTrackerTest, AdoptedWordContinuesInDirectMode) {
  DirectInsertTracker t;
  t.adopt(L"t", 1);
  EXPECT_TRUE(t.tracking());
  EXPECT_FALSE(t.isStale(1));
  const DirectStep step = t.onOutcome(KeyKind::Letter, marked(L"tr"), 1);
  ASSERT_TRUE(step.edit.has_value());
  EXPECT_EQ(step.edit->deleteCount, 0u);
  EXPECT_EQ(step.edit->insert, L"r");
  EXPECT_FALSE(t.isStale(2));
}

// Behaviour table row "Terminator/Chord, no rewrite" with a Chord (Cmd+...).
TEST(DirectInsertTrackerTest, ChordAfterPlainWordSendsNoCommandAndPassesThrough) {
  FakeScreen s;
  s.type(L"vieetj");
  const std::size_t before = s.edits.size();
  s.press(KeyKind::Chord, 0);
  EXPECT_EQ(s.edits.size(), before);
  EXPECT_FALSE(s.lastEaten);
  EXPECT_FALSE(s.tracker.tracking());
  EXPECT_EQ(s.text, L"vi\u1EC7t");
}

TEST(DirectInsertTrackerTest, NeverStaleWhenNotTracking) {
  DirectInsertTracker t;
  EXPECT_FALSE(t.isStale(0));
  EXPECT_FALSE(t.isStale(42));
}

TEST(DirectInsertTrackerTest, ResetForgetsWord) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"vi"), 0);
  ASSERT_TRUE(t.tracking());
  t.reset();
  EXPECT_FALSE(t.tracking());
  EXPECT_FALSE(t.isStale(99));
  // Next word starts from scratch: pure append, nothing deleted.
  const DirectStep step = t.onOutcome(KeyKind::Letter, marked(L"a"), 99);
  ASSERT_TRUE(step.edit.has_value());
  EXPECT_EQ(step.edit->deleteCount, 0u);
  EXPECT_EQ(step.edit->insert, L"a");
}

TEST(DirectInsertTrackerTest, DeleteBeyondCaretDesyncsWithoutCommand) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"vie"), 0);    // caret now 3
  const DirectStep step = t.onOutcome(KeyKind::Letter, marked(L"viê"), 0);  // app says 0
  EXPECT_FALSE(step.edit.has_value());
  EXPECT_FALSE(step.eaten);  // word abandoned: the key acts as without Goxvi
  EXPECT_TRUE(t.desynced());
  EXPECT_FALSE(t.tracking());
  t.reset();
  EXPECT_FALSE(t.desynced());
}

TEST(DirectInsertTrackerTest, ClickMidWordAbandonsWordWithoutTouchingText) {
  FakeScreen s;
  s.type(L"thuowngf");
  ASSERT_EQ(s.text, L"thường");
  const std::wstring before = s.text;
  s.moveCaret(3);  // click between "thư" and "ờng"
  const std::size_t edits = s.edits.size();
  s.type(L"a");
  EXPECT_EQ(s.edits.size(), edits);  // new word's first letter typed by the app (TB-007)
  EXPECT_FALSE(s.lastEaten);
  EXPECT_EQ(s.text, L"thưaờng");  // old word untouched, "a" typed at the click
  EXPECT_NE(s.text, before);
}

TEST(DirectInsertTrackerTest, FieldClearedAfterSendStartsFresh) {
  FakeScreen s;
  s.type(L"chafo");
  s.text.clear();  // the chat cleared its field (seen as caret jump to 0)
  s.moveCaret(0);
  s.type(L"ok");
  EXPECT_EQ(s.text, L"ok");
}

TEST(DirectInsertTrackerTest, BackspaceAtDocumentStartDesyncs) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"a"), 0);  // expects caret 1
  KeyOutcome gone = marked(L"");
  const DirectStep step = t.onOutcome(KeyKind::Backspace, gone, 0);
  EXPECT_TRUE(t.desynced());
  EXPECT_FALSE(step.edit.has_value());
}

TEST(DirectInsertTrackerTest, PureDeleteFromNonBackspaceIsWidenedToReplace) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"abc"), 0);
  const DirectStep step = t.onOutcome(KeyKind::Letter, marked(L"a"), 3);
  ASSERT_TRUE(step.edit.has_value());
  EXPECT_EQ(step.edit->deleteCount, 3u);  // "abc" -> "a" sent as replace, never ins=0
  EXPECT_EQ(step.edit->insert, L"a");
  EXPECT_TRUE(step.eaten);
  EXPECT_FALSE(t.isStale(1));
}

TEST(DirectInsertTrackerTest, WholeWordGoneWithoutTextStopsTrackingAndPassesBackspace) {
  DirectInsertTracker t;
  t.onOutcome(KeyKind::Letter, marked(L"ab"), 0);
  const DirectStep step = t.onOutcome(KeyKind::Backspace, marked(L""), 2);
  EXPECT_FALSE(step.edit.has_value());  // no delete-only command exists for this
  EXPECT_FALSE(step.eaten);
  EXPECT_FALSE(t.tracking());
  EXPECT_FALSE(t.desynced());
}

TEST(DirectInsertTrackerTest, WideningKeepsSurrogatePairWhole) {
  DirectInsertTracker t;
  const std::wstring smile = goxvi::detail::utf8ToWide("\xF0\x9F\x98\x80");
  t.onOutcome(KeyKind::Letter, marked((smile + L"ab").c_str()), 0);
  const DirectStep step = t.onOutcome(KeyKind::Letter, marked(smile.c_str()), 4);
  ASSERT_TRUE(step.edit.has_value());
  EXPECT_EQ(step.edit->deleteCount, 4u);
  EXPECT_EQ(step.edit->insert, smile);
}

}  // namespace
}  // namespace goxvi_mac
