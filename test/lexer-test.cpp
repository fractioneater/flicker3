#include <gtest/gtest.h>

#include "common.h"

import lexer;
import parser;

import std;

static bool has_error(const std::string& src) {
  Lexer lexer {src};
  lexer.scan_all();
  return !lexer.get_diagnostics().empty();
}

// Each section here will start with a "file test." These are in test/lexer/...
// The file tests should (in theory) cover everything CORRECT about the item being tested.
// The rest of the section ensures INCORRECT code is handled properly (errors, warnings).

// Comment
TEST(Comment, FileTest) {
  std::ifstream file("../test/lexer/comment.fl");
  if (!file.is_open()) {
    FAIL() << "Could not open test/lexer/comment.fl";
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string source {buffer.str()};
  Lexer lexer {source};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};

  EXPECT_TRUE(lexer.get_diagnostics().empty());
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(Comment, BlockCommentMaxNest) {
  std::string src {"#-"};
  for (int i {0}; i < MAX_COMMENT_NEST; ++i) src += " #-";
  for (int i {0}; i <= MAX_COMMENT_NEST; ++i) src += " -#";
  EXPECT_TRUE(has_error(src));
}

TEST(Comment, BlockCommentUnclosed) {
  EXPECT_TRUE(has_error("#- unclosed"));
}

// Identifier
TEST(Identifier, FileTest) {
  std::ifstream file("../test/lexer/identifier.fl");
  if (!file.is_open()) {
    FAIL() << "Could not open test/lexer/identifier.fl";
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string source {buffer.str()};
  Lexer lexer {source};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};

  EXPECT_TRUE(lexer.get_diagnostics().empty());
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(Identifier, BacktickIdentifierUnclosed) {
  EXPECT_TRUE(has_error("`unclosed"));
}

TEST(Identifier, BacktickIdentifierEmpty) {
  EXPECT_TRUE(has_error("``"));
}

TEST(Identifier, BacktickIdentifierLength) {
  Lexer lexer {"`four`"};
  lexer.scan_all();
  const Token& token {lexer.get_tokens().front()};
  EXPECT_EQ(token.length, 4);
  EXPECT_EQ(token.src_string, "four");
}

// Number
TEST(Number, FileTest) {
  std::ifstream file("../test/lexer/number.fl");
  if (!file.is_open()) {
    FAIL() << "Could not open test/lexer/number.fl";
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string source {buffer.str()};
  Lexer lexer {source};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};

  EXPECT_TRUE(lexer.get_diagnostics().empty());
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(Number, UnderscoreInvalid) {
  EXPECT_TRUE(has_error("32_"));
  EXPECT_TRUE(has_error("32_x"));
  EXPECT_FALSE(has_error("0x32_f"));
}

TEST(Number, UnderscoreBeforeExponent) {
  EXPECT_TRUE(has_error("32_E+20"));
}

TEST(Number, EmptyExponent) {
  EXPECT_TRUE(has_error("2.1E"));
}

TEST(Number, LonelyBasePrefix) {
  EXPECT_TRUE(has_error("0x"));
  EXPECT_TRUE(has_error("0b"));
}

TEST(Number, LowercaseE) {
  EXPECT_TRUE(has_error("1.6e2"));
}

TEST(Number, SuspiciousChar) {
  EXPECT_TRUE(has_error("0xabcdefg"));
  EXPECT_TRUE(has_error("0b102"));
  EXPECT_TRUE(has_error("882i"));
}

// Strings + Chars
TEST(String, FileTest) {
  std::ifstream file("../test/lexer/string.fl");
  if (!file.is_open()) {
    FAIL() << "Could not open test/lexer/string.fl";
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string source {buffer.str()};
  Lexer lexer {source};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};

  EXPECT_TRUE(lexer.get_diagnostics().empty());
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(String, Unterminated) {
  EXPECT_TRUE(has_error("\"no closing quote"));
  EXPECT_TRUE(has_error("'e"));
  EXPECT_TRUE(has_error("'"));
}

TEST(String, EmptyChar) {
  EXPECT_TRUE(has_error("''"));
}

TEST(String, InvalidEscape) {
  EXPECT_TRUE(has_error("\"\\6\""));
  EXPECT_TRUE(has_error("'\\6'"));
}

// Indentation + Lambdas
TEST(Indentation, FileTest) {
  std::ifstream file("../test/lexer/indent.fl");
  if (!file.is_open()) {
    FAIL() << "Could not open test/lexer/indent.fl";
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string source {buffer.str()};
  Lexer lexer {source};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};

  EXPECT_TRUE(lexer.get_diagnostics().empty());
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(Indentation, NoPrevMatchingIndent) {
  EXPECT_TRUE(has_error("if true\n  foo\n bar"));
}

TEST(Indentation, Tabs) {
  EXPECT_TRUE(has_error("\t"));
}

// It may feel like there are things missing here (for lambdas especially), but they're tests for the parser, not the lexer.

// Other little things
TEST(Misc, UnexpectedCharacter) {
  EXPECT_TRUE(has_error("@$"));
}

TEST(Misc, EmptyAndWhitespaceInput) {
  for (const std::string src : {"", "   ", "# comment"}) {
    Lexer lexer {src};
    lexer.scan_all();
    ASSERT_FALSE(lexer.get_tokens().empty());
    EXPECT_EQ(lexer.get_tokens().back().type, TOKEN_EOF);
    EXPECT_TRUE(lexer.get_diagnostics().empty());
    const auto count {lexer.get_tokens().size()};
    lexer.scan_all();
    EXPECT_EQ(lexer.get_tokens().size(), count);
  }
}

TEST(Misc, TokenValues) {
  Lexer lexer {"name 0 42 0x2a 0b101 \"ok\""};
  lexer.scan_all();
  ASSERT_TRUE(lexer.get_diagnostics().empty());
  const auto& tokens {lexer.get_tokens()};
  ASSERT_EQ(tokens.size(), 7);
  EXPECT_EQ(tokens[0].type, TOKEN_IDENTIFIER);
  EXPECT_EQ(tokens[0].src_string, "name");
  for (std::size_t i {1}; i <= 4; ++i)
    EXPECT_EQ(tokens[i].type, TOKEN_NUMBER);
  EXPECT_DOUBLE_EQ(std::any_cast<double>(tokens[1].value), 0);
  EXPECT_DOUBLE_EQ(std::any_cast<double>(tokens[2].value), 42);
  EXPECT_DOUBLE_EQ(std::any_cast<double>(tokens[3].value), 42);
  EXPECT_DOUBLE_EQ(std::any_cast<double>(tokens[4].value), 5);
  EXPECT_EQ(tokens[5].type, TOKEN_STRING);
  EXPECT_EQ(std::any_cast<std::string>(tokens[5].value), "ok");
  EXPECT_EQ(tokens.back().type, TOKEN_EOF);
}

TEST(String, TrailingEscapeAtEof) {
  EXPECT_TRUE(has_error("\"abc\\"));
  EXPECT_TRUE(has_error("'\\"));
}
