/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

export module bytecodegen;

import ast;
import diagnostic;
import lexer;
import opcode;
import type;

import std;

#define VISIT accept(*this)

export class CodeGenerator : public StmtVisitorVoid, public ExprVisitorVoid {
  std::vector<std::uint8_t> result_ {};
  std::vector<std::any> constants_ {}; // TODO: std::any is not good here.
  std::vector<Diagnostic> diagnostics_ {};

  // Shortcut functions

  void pop() { result_.emplace_back(OP_POP); }

  // STATEMENTS

  void visit_program_stmt(const Statements::Program& stmt) override {
    // TODO: Create call frame (later)?
    for (const auto& item : stmt.items) item->VISIT;
  }

  void visit_block_stmt(const Statements::Block& stmt) override {
    for (const auto& item : stmt.statements) item->VISIT;
  }

  void visit_expression_stmt(const Statements::Expression& stmt) override {
    stmt.expression->VISIT;
    pop();
  }

  void visit_variable_stmt(const Statements::Variable& stmt) override {} // TODO: Not implemented.
  void visit_function_stmt(const Statements::Function& stmt) override {} // TODO: Not implemented.
  void visit_method_stmt(const Statements::Method& stmt) override {} // TODO: Not implemented.
  void visit_class_stmt(const Statements::Class& stmt) override {} // TODO: Not implemented.
  void visit_namespace_stmt(const Statements::Namespace& stmt) override {} // TODO: Not implemented.
  void visit_import_stmt(const Statements::Import& stmt) override {} // TODO: Not implemented.
  void visit_type_alias_stmt(const Statements::TypeAlias& stmt) override {} // TODO: Not implemented.
  void visit_if_stmt(const Statements::If& stmt) override {} // TODO: Not implemented.
  void visit_while_stmt(const Statements::While& stmt) override {} // TODO: Not implemented.
  void visit_each_stmt(const Statements::Each& stmt) override {} // TODO: Not implemented.
  void visit_for_stmt(const Statements::For& stmt) override {} // TODO: Not implemented.
  void visit_break_stmt(const Statements::Break& stmt) override {} // TODO: Not implemented.
  void visit_continue_stmt(const Statements::Continue& stmt) override {} // TODO: Not implemented.
  void visit_return_stmt(const Statements::Return& stmt) override {} // TODO: Not implemented.
  void visit_pass_stmt(const Statements::Pass& stmt) override {} // TODO: Not implemented.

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

  void visit_number_expr(const Expressions::Number& expr) override {} // TODO: Not implemented.
  void visit_boolean_expr(const Expressions::Boolean& expr) override { result_.emplace_back(expr.value ? OP_TRUE : OP_FALSE); }
  void visit_nil_expr(const Expressions::Nil& expr) override { result_.emplace_back(OP_NIL); }
  void visit_char_expr(const Expressions::Char& expr) override {} // TODO: Not implemented.
  void visit_string_expr(const Expressions::String& expr) override {} // TODO: Not implemented.

  void visit_variable_expr(const Expressions::Variable& expr) override {} // TODO: Not implemented.
  void visit_this_expr(const Expressions::This& expr) override {} // TODO: Not implemented.
  void visit_super_expr(const Expressions::Super& expr) override {} // TODO: Not implemented.

  void visit_print_expr(const Expressions::Print& expr) override {
    expr.expr->VISIT;
    result_.emplace_back(OP_PRINT);
  }

  public:
  const std::vector<std::uint8_t>& get_bytecode() { return result_; }

  void print_bytecode() const {
    for (const auto instruction : result_) {
      // TODO: This is a very temporary thing, if you get what I mean.
      std::cout << std::to_string(instruction) << '\n';
    }
  }

  void reset() { result_.clear(); }

  [[nodiscard]] const std::vector<Diagnostic>& get_diagnostics() const { return diagnostics_; }

  [[nodiscard]] bool encountered_halt() const {
    return std::ranges::any_of(diagnostics_, [](const Diagnostic& d) { return d.is_halting(); });
  }
};
