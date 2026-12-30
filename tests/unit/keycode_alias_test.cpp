
#include "runtime/key_name.hpp"

#include <gtest/gtest.h>

#include <clocale>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using game_develop_autopilot::runtime::resolve_key_name_code;

namespace {

constexpr int64_t kKeyCodeSpace = 32;
constexpr int64_t kKeyCode0 = 48;
constexpr int64_t kKeyCode9 = 57;
constexpr int64_t kKeyCodeP = 80;
constexpr int64_t kKeyCodeEscape = 4194305;
constexpr int64_t kKeyCodeEnter = 4194309;
constexpr int64_t kKeyCodeCtrl = 4194326;
constexpr int64_t kKeyCodeLeft = 4194319;
constexpr int64_t kKeyCodeNone = 0;

} // namespace

TEST(KeycodeAliasTest, BareLetterEqualsKeyPrefixedLetter) {
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("P"));
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("p"));
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("KEY_P"));
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("key_p"));
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("KeY_p"));
}

TEST(KeycodeAliasTest, BareDigitEqualsKeyPrefixedDigit) {
  EXPECT_EQ(kKeyCode0, resolve_key_name_code("0"));
  EXPECT_EQ(kKeyCode0, resolve_key_name_code("KEY_0"));
  EXPECT_EQ(kKeyCode9, resolve_key_name_code("9"));
  EXPECT_EQ(kKeyCode9, resolve_key_name_code("key_9"));
}

TEST(KeycodeAliasTest, SpecialKeysAcceptBothSpellings) {
  EXPECT_EQ(kKeyCodeSpace, resolve_key_name_code("SPACE"));
  EXPECT_EQ(kKeyCodeSpace, resolve_key_name_code("KEY_SPACE"));
  EXPECT_EQ(kKeyCodeSpace, resolve_key_name_code("space"));
  EXPECT_EQ(kKeyCodeLeft, resolve_key_name_code("LEFT"));
  EXPECT_EQ(kKeyCodeLeft, resolve_key_name_code("KEY_LEFT"));
  EXPECT_EQ(kKeyCodeEscape, resolve_key_name_code("ESCAPE"));
  EXPECT_EQ(kKeyCodeEscape, resolve_key_name_code("KEY_ESCAPE"));
  EXPECT_EQ(kKeyCodeEnter, resolve_key_name_code("KEY_ENTER"));
  EXPECT_EQ(kKeyCodeEnter, resolve_key_name_code("key_enter"));
  EXPECT_EQ(kKeyCodeEnter, resolve_key_name_code("RETURN"));
  EXPECT_EQ(kKeyCodeCtrl, resolve_key_name_code("KEY_CTRL"));
  EXPECT_EQ(kKeyCodeCtrl, resolve_key_name_code("CONTROL"));
}

TEST(KeycodeAliasTest, NumericStringsKeepWorking) {
  EXPECT_EQ(kKeyCodeEnter, resolve_key_name_code("4194309"));
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("80"));
  EXPECT_EQ(kKeyCodeP, resolve_key_name_code("KEY_80"));
  EXPECT_EQ(kKeyCodeSpace, resolve_key_name_code("32"));
}

TEST(KeycodeAliasTest, UnknownNamesResolveToNone) {
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code(""));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("KEY_"));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("NOPE"));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("KEY_NOPE"));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("-"));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("0x50"));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("99999999"));
  EXPECT_EQ(kKeyCodeNone, resolve_key_name_code("123456789"));
}

TEST(KeycodeAliasTest, EveryLetterAndDigitResolvesToItsAsciiValue) {
  for (char c = 'A'; c <= 'Z'; ++c) {
    const std::string bare(1, c);
    const std::string lowered(1, static_cast<char>(c - 'A' + 'a'));
    const int64_t expected = static_cast<int64_t>(static_cast<unsigned char>(c));
    EXPECT_EQ(expected, resolve_key_name_code(bare)) << "bare " << c;
    EXPECT_EQ(expected, resolve_key_name_code(lowered))
        << "lowercase " << lowered;
    EXPECT_EQ(expected, resolve_key_name_code("KEY_" + bare))
        << "KEY_ prefix " << bare;
    EXPECT_EQ(expected, resolve_key_name_code("key_" + lowered))
        << "lowercase KEY_ prefix " << lowered;
  }
  for (char c = '0'; c <= '9'; ++c) {
    const std::string bare(1, c);
    const int64_t expected = static_cast<int64_t>(static_cast<unsigned char>(c));
    EXPECT_EQ(expected, resolve_key_name_code(bare)) << "bare " << c;
    EXPECT_EQ(expected, resolve_key_name_code("KEY_" + bare))
        << "KEY_ prefix " << bare;
    EXPECT_EQ(expected, resolve_key_name_code("key_" + bare))
        << "lowercase KEY_ prefix " << bare;
  }
}

TEST(KeycodeAliasTest, FunctionKeysAndNamedPunctuationUseRuntimeTable) {
  for (int i = 1; i <= 35; ++i) {
    EXPECT_EQ(resolve_key_name_code("KEY_F" + std::to_string(i)), 4194331 + i);
  }
  EXPECT_EQ(resolve_key_name_code("F36"), 0);
  EXPECT_EQ(resolve_key_name_code("F0"), 0);
  EXPECT_EQ(resolve_key_name_code("KEY_MINUS"), 45);
  EXPECT_EQ(resolve_key_name_code("BRACKETLEFT"), 91);
  EXPECT_EQ(resolve_key_name_code("ASCIITILDE"), 126);
}

TEST(KeycodeAliasTest, TurkishLocaleKeepsAsciiUppercase) {
  const char *previous = std::setlocale(LC_ALL, nullptr);
  const std::string original = previous ? previous : "C";
  const char *turkish = std::setlocale(LC_ALL, "tr_TR.UTF-8");
  if (!turkish) turkish = std::setlocale(LC_ALL, "tr-TR");
  if (turkish == nullptr) GTEST_SKIP() << "Turkish locale is not installed";
  EXPECT_EQ('I', game_develop_autopilot::runtime::ascii_upper('i'));
  EXPECT_EQ('A', game_develop_autopilot::runtime::ascii_upper('a'));
  EXPECT_EQ('Z', game_develop_autopilot::runtime::ascii_upper('z'));
  EXPECT_EQ('I', game_develop_autopilot::runtime::ascii_upper('I'));
  EXPECT_EQ('1', game_develop_autopilot::runtime::ascii_upper('1'));
  EXPECT_EQ(73, resolve_key_name_code("i"));
  EXPECT_EQ(73, resolve_key_name_code("key_i"));
  EXPECT_EQ(resolve_key_name_code("KEY_INSERT"), resolve_key_name_code("key_insert"));
  EXPECT_EQ(0, resolve_key_name_code(""));
  std::setlocale(LC_ALL, original.c_str());
}

TEST(KeycodeAliasTest, RuntimeInputAvoidsLocaleSensitiveToupper) {
  const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
  std::ifstream in(root / "src" / "runtime" / "game_bridge_input.cpp");
  ASSERT_TRUE(in.is_open());
  std::ostringstream ss;
  ss << in.rdbuf();
  const std::string source = ss.str();
  EXPECT_EQ(source.find("std::toupper"), std::string::npos);
  EXPECT_NE(source.find("ascii_upper(c)"), std::string::npos);
}
