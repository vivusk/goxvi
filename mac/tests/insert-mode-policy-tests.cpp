#include <gtest/gtest.h>

#include "insert-mode-policy.h"

namespace goxvi_mac {
namespace {

TEST(InsertModePolicyTest, DirectByDefault) {
  EXPECT_EQ(chooseInsertMode("ru.keepcoder.Telegram", true), InsertMode::Direct);
  EXPECT_EQ(chooseInsertMode("com.microsoft.VSCode", true), InsertMode::Direct);
  EXPECT_EQ(chooseInsertMode("com.google.Chrome", true), InsertMode::Direct);
}

TEST(InsertModePolicyTest, TerminalsUseMarked) {
  EXPECT_EQ(chooseInsertMode("com.googlecode.iterm2", true), InsertMode::Marked);
  EXPECT_EQ(chooseInsertMode("com.apple.Terminal", true), InsertMode::Marked);
}

TEST(InsertModePolicyTest, UnreadableSelectionAlwaysMarked) {
  EXPECT_EQ(chooseInsertMode("ru.keepcoder.Telegram", false), InsertMode::Marked);
  EXPECT_EQ(chooseInsertMode("", false), InsertMode::Marked);
}

TEST(InsertModePolicyTest, EmptyOrUnknownBundleIsDirect) {
  EXPECT_EQ(chooseInsertMode("", true), InsertMode::Direct);
  EXPECT_EQ(chooseInsertMode("com.example.Unknown", true), InsertMode::Direct);
}

TEST(InsertModePolicyTest, MatchIsExact) {
  EXPECT_EQ(chooseInsertMode("com.googlecode.iterm2.beta", true), InsertMode::Direct);
  EXPECT_EQ(chooseInsertMode("COM.APPLE.TERMINAL", true), InsertMode::Direct);
  EXPECT_EQ(chooseInsertMode("com.apple.Termina", true), InsertMode::Direct);
}

// TB-009: Enter that ends a word in a terminal must also run the command.
bool sendsReturn(std::string_view bundle, wchar_t typed, KeyKind kind = KeyKind::Terminator,
                 bool shift = false) {
  CompositionSession session({});
  session.onKey(KeyKind::Letter, L'l');
  session.onKey(KeyKind::Letter, L's');
  return mustSendReturn(bundle, kind, session.onKey(kind, typed), typed, shift);
}

TEST(MustSendReturnTest, EnterAfterWordInTerminals) {
  EXPECT_TRUE(sendsReturn("com.apple.Terminal", L'\r'));
  EXPECT_TRUE(sendsReturn("com.apple.Terminal", L'\x03'));  // keypad Enter
  EXPECT_TRUE(sendsReturn("com.googlecode.iterm2", L'\r'));
}

TEST(MustSendReturnTest, OtherAppsKeepTheirOwnEnter) {
  EXPECT_FALSE(sendsReturn("ru.keepcoder.Telegram", L'\r'));
  EXPECT_FALSE(sendsReturn("", L'\r'));
}

TEST(MustSendReturnTest, OtherKeysAndModifiedEnterGoToTheApp) {
  EXPECT_FALSE(sendsReturn("com.apple.Terminal", L' '));
  EXPECT_FALSE(sendsReturn("com.apple.Terminal", L'\t'));
  EXPECT_FALSE(sendsReturn("com.apple.Terminal", L'\r', KeyKind::Chord));
  EXPECT_FALSE(sendsReturn("com.apple.Terminal", L'\r', KeyKind::Terminator, /*shift=*/true));
}

// No word being typed: the terminal handles Enter itself, never sent twice.
TEST(MustSendReturnTest, IdleEnterIsNotSent) {
  CompositionSession session({});
  const KeyOutcome idle = session.onKey(KeyKind::Terminator, L'\r');
  EXPECT_FALSE(mustSendReturn("com.apple.Terminal", KeyKind::Terminator, idle, L'\r', false));
}

}  // namespace
}  // namespace goxvi_mac
