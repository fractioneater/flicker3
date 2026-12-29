/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "common.h"

export module bytecodegen;

import ast;
import bytecodeprinter;
import chunk;
import diagnostic;
import lexer;
import opcode;
import type;
import value;

import std;

#define VISIT accept(*this)

export class CodeGenerator : public StmtVisitorVoid, public ExprVisitorVoid {
  std::vector<Diagnostic> diagnostics_ {};
  Chunk main_chunk_ {"main"}; // TODO: Use module name.
  Chunk* current_chunk_ {&main_chunk_};

  bool is_repl_ {};

  // Shortcut functions

  void write_byte(std::uint8_t b) const { current_chunk_->write(b); }

  void write_pop() const { write_byte(OP_POP); }

  void write_variable_bytes(int arg) const {
    if (arg < 0x80) {
      write_byte(arg);
    } else {
      write_byte(((arg >> 8) & 0xff) | 0x80);
      write_byte(arg & 0xff);
    }
  }

  int make_constant(Value value) {
    try {
      return current_chunk_->add_constant(value);
    } catch (TooManyConstantsError& _) {
      diagnostics_.emplace_back(std::format("Function cannot have more than {} constants", MAX_CONSTANTS), Diagnostic::ERROR); // TODO: Where?
      return 0;
    }
  }

  void write_constant(Value value) {
    write_byte(OP_CONSTANT);
    write_variable_bytes(make_constant(value));
  }

  // STATEMENTS

  void visit_program_stmt(const Statements::Program& stmt) override {
    for (const auto& item : stmt.items) item->VISIT;
    if (is_repl_ && !stmt.items.empty() && std::dynamic_pointer_cast<Statements::Expression>(stmt.items.back()))
      main_chunk_.pop_last_instruction();
  }

  void visit_block_stmt(const Statements::Block& stmt) override {
    for (const auto& item : stmt.statements) item->VISIT;
  }

  void visit_expression_stmt(const Statements::Expression& stmt) override {
    stmt.expression->VISIT;
    write_pop();
  }

  void visit_variable_stmt(const Statements::Variable& stmt) override {}    // TODO: Not implemented.
  void visit_function_stmt(const Statements::Function& stmt) override {}    // TODO: Not implemented.
  void visit_method_stmt(const Statements::Method& stmt) override {}        // TODO: Not implemented.
  void visit_class_stmt(const Statements::Class& stmt) override {}          // TODO: Not implemented.
  void visit_namespace_stmt(const Statements::Namespace& stmt) override {}  // TODO: Not implemented.
  void visit_import_stmt(const Statements::Import& stmt) override {}        // TODO: Not implemented.
  void visit_type_alias_stmt(const Statements::TypeAlias& stmt) override {} // TODO: Not implemented.
  void visit_if_stmt(const Statements::If& stmt) override {}                // TODO: Not implemented.
  void visit_while_stmt(const Statements::While& stmt) override {}          // TODO: Not implemented.
  void visit_each_stmt(const Statements::Each& stmt) override {}            // TODO: Not implemented.
  void visit_for_stmt(const Statements::For& stmt) override {}              // TODO: Not implemented.
  void visit_break_stmt(const Statements::Break& stmt) override {}          // TODO: Not implemented.
  void visit_continue_stmt(const Statements::Continue& stmt) override {}    // TODO: Not implemented.
  void visit_return_stmt(const Statements::Return& stmt) override {}        // TODO: Not implemented.
  void visit_pass_stmt(const Statements::Pass& stmt) override {}            // TODO: Not implemented.

  // EXPRESSIONS

  void visit_binary_expr(const Expressions::Binary& expr) override {} // TODO: Not implemented. Check if types are doubles, use OP_DOUBLE_ADD/SUB/MUL/DIV.
  void visit_logical_expr(const Expressions::Logical& expr) override {} // TODO: Not implemented.
  void visit_comparison_expr(const Expressions::Comparison& expr) override {} // TODO: Not implemented.
  void visit_if_expr(const Expressions::If& expr) override {} // TODO: Not implemented.
  void visit_is_expr(const Expressions::Is& expr) override {} // TODO: Not implemented.
  void visit_assignment_expr(const Expressions::Assignment& expr) override {} // TODO: Not implemented.
  void visit_call_expr(const Expressions::Call& expr) override {} // TODO: Not implemented.
  void visit_subscript_expr(const Expressions::Subscript& expr) override {} // TODO: Not implemented.
  void visit_member_expr(const Expressions::Member& expr) override {} // TODO: Not implemented.
  void visit_namespace_member_expr(const Expressions::NamespaceMember& expr) override {} // TODO: Not implemented.
  void visit_unary_expr(const Expressions::Unary& expr) override {} // TODO: Not implemented.
  void visit_interpolation_expr(const Expressions::Interpolation& expr) override {} // TODO: Not implemented.
  void visit_lambda_expr(const Expressions::Lambda& expr) override {} // TODO: Not implemented.
  void visit_grouping_expr(const Expressions::Grouping& expr) override {} // TODO: Not implemented.
  void visit_list_expr(const Expressions::List& expr) override {} // TODO: Not implemented.
  void visit_map_expr(const Expressions::Map& expr) override {} // TODO: Not implemented.

  void visit_number_expr(const Expressions::Number& expr) override { write_constant(number_val(expr.value)); }
  void visit_boolean_expr(const Expressions::Boolean& expr) override { write_byte(expr.value ? OP_TRUE : OP_FALSE); }
  void visit_nil_expr(const Expressions::Nil& expr) override { write_byte(OP_NIL); }
  void visit_char_expr(const Expressions::Char& expr) override {}     // TODO: Not implemented.
  void visit_string_expr(const Expressions::String& expr) override {} // TODO: Not implemented.

  void visit_variable_expr(const Expressions::Variable& expr) override {} // TODO: Not implemented.
  void visit_this_expr(const Expressions::This& expr) override {}         // TODO: Not implemented.
  void visit_super_expr(const Expressions::Super& expr) override {}       // TODO: Not implemented.

  void visit_print_expr(const Expressions::Print& expr) override {
    expr.expr->VISIT;
    write_byte(OP_PRINT);
  }

  public:
  explicit CodeGenerator(bool is_repl) : is_repl_ {is_repl} {}

  Chunk&& move_main_chunk() { return std::move(main_chunk_); }

  void print_bytecode() const { disassemble_and_print(main_chunk_); }

  void reset() {
    main_chunk_ = Chunk {"main"}; // TODO: Name, same as above.
    current_chunk_ = &main_chunk_;
  }

  [[nodiscard]] const std::vector<Diagnostic>& get_diagnostics() const { return diagnostics_; }

  [[nodiscard]] bool encountered_halt() const {
    return std::ranges::any_of(diagnostics_, [](const Diagnostic& d) { return d.is_halting(); });
  }
};
