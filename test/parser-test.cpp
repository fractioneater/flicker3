#include <gtest/gtest.h>

import ast;
import lexer;
import parser;
import type;
import vm;

import std;

TEST(GeneralParsing, BasicVariableDeclaration) {
  const std::string src {"var x = 42\n"};
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(GeneralParsing, MultipleStatements) {
  const std::string src {"var x = 42\nprint x\n"};
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(GeneralParsing, BlockWithIndentation) {
  const std::string src {"if x\n  pass\n"};
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(GeneralParsing, ComplexFunction) {
  const std::string src {
    "fun add(a: Number, b: Number) -> Number\n"
    "  return a + b\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_TRUE(parser.get_diagnostics().empty());
}

TEST(GeneralParsing, ClassUsingPreamble) {
  const std::string src {
    "class Child of A\n"
    "  using First = List of A\n"
    "  using Second = First\n"
    "  is Parent of Second\n"
    "  is Other\n"
    "  using BodyAlias = A\n"
    "  var value: BodyAlias?\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  const auto program {std::dynamic_pointer_cast<Statements::Program>(parser.parse())};
  ASSERT_TRUE(parser.get_diagnostics().empty());
  ASSERT_TRUE(program);
  ASSERT_EQ(program->items.size(), 1);
  const auto cls {std::dynamic_pointer_cast<Statements::Class>(program->items[0])};
  ASSERT_TRUE(cls);
  ASSERT_EQ(cls->preamble.size(), 2);
  const auto first {std::dynamic_pointer_cast<Statements::TypeAlias>(cls->preamble[0])};
  const auto second {std::dynamic_pointer_cast<Statements::TypeAlias>(cls->preamble[1])};
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  EXPECT_EQ(first->identifier->src_string, "First");
  EXPECT_EQ(second->identifier->src_string, "Second");
  EXPECT_EQ(cls->supertypes.size(), 2);
  ASSERT_EQ(cls->declarations.size(), 2);
  EXPECT_TRUE(std::dynamic_pointer_cast<Statements::TypeAlias>(cls->declarations[0]));
}

TEST(GeneralParsing, ClassPreambleWithoutSupertypes) {
  const std::string src {"class Example\n  using \"module\"\n  using Alias = Number\n  var value: Alias?\n"};
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  const auto program {std::dynamic_pointer_cast<Statements::Program>(parser.parse())};
  ASSERT_TRUE(parser.get_diagnostics().empty());
  const auto cls {std::dynamic_pointer_cast<Statements::Class>(program->items[0])};
  ASSERT_TRUE(cls);
  ASSERT_EQ(cls->preamble.size(), 2);
  EXPECT_TRUE(std::dynamic_pointer_cast<Statements::Import>(cls->preamble[0]));
  EXPECT_EQ(cls->declarations.size(), 1);
}

TEST(ParseErrors, UsingBetweenSupertypes) {
  const std::string src {"class Example\n  is First\n  using Alias = Number\n  is Second\n"};
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_TRUE(parser.encountered_halt());
}

TEST(GeneralParsing, Variance) {
  const std::string src {"class Example of -A +B C -D\n  init do pass\n"};
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  const auto program {std::dynamic_pointer_cast<Statements::Program>(parser.parse())};
  ASSERT_TRUE(parser.get_diagnostics().empty());
  const auto cls {std::dynamic_pointer_cast<Statements::Class>(program->items[0])};
  ASSERT_TRUE(cls);
  ASSERT_EQ(cls->type_params.size(), 4);
  EXPECT_EQ(cls->type_params[0].first, Variance::CONTRAVARIANT);
  EXPECT_EQ(cls->type_params[1].first, Variance::COVARIANT);
  EXPECT_EQ(cls->type_params[2].first, Variance::INVARIANT);
  EXPECT_EQ(cls->type_params[3].first, Variance::CONTRAVARIANT);
}

// Error recovery!

TEST(ErrorRecovery, SyncEndAtDedent) {
  const std::string src {
    "if true 3\n"
    "  print \"a\"\n"
    "else\n"
    "  print \"b\"\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 1);
}

TEST(ErrorRecovery, RandomIndent) {
  const std::string src {
    "if true do 3\n"
    "  print \"a\"\n"
    "else\n"
    "  print \"b\"\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 1);
}

TEST(ErrorRecovery, MissingIndent) {
  const std::string src {
    "if true or false\n"
    "print \"a\"\n"
    "  print \"b\"\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 1);
}

TEST(ErrorRecovery, Weird) {
  const std::string src {
    "if true or false\n"
    "  print \"a\" \"b\"\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 1);
}

TEST(ErrorRecovery, RandomBlock) {
  const std::string src {
    "var a = 3\n"
    "  print a\n"
    "  print \"a\"\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 1);
}

TEST(ErrorRecovery, ErrorInsideRandomBlock) {
  const std::string src {
    "var a = 3\n"
    "  var b = 3\n"
    "  if true\n"
    "    print \"exactly\"\n"
    "    print 3::3\n"
    "  var c = 3\n"
    "var d = 32\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 2);
}

TEST(ErrorRecovery, RandomBlockInNamespaceBeforeEOF) {
  const std::string src {
    "namespace Hmmm\n"
    "  var a = 1\n"
    "  val b = 1\n"
    "    var x = 3\n"
  };
  Lexer lexer {src};
  lexer.scan_all();
  Parser parser {lexer.move_tokens()};
  parser.parse();
  EXPECT_EQ(parser.get_diagnostics().size(), 1);
}
