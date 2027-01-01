/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include <utility>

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
import object;

#define VISIT accept(*this)

export class CodeGenerator : public StmtVisitorVoid, public ExprVisitorVoid {
  const std::string name_ {};
  bool is_repl_ {};

  /* From the VM, allocated objects. */
  std::vector<Obj>& heap_;
  std::stack<Chunk> chunks_ {};
  std::vector<Diagnostic> diagnostics_ {};

  // Shortcut functions

  void write_byte(std::uint8_t b) { chunks_.top().write(b); }

  void write_pop() { write_byte(OP_POP); }

  void write_variable_bytes(int arg) {
    if (arg < 0x80) {
      write_byte(arg);
    } else {
      write_byte(((arg >> 8) & 0xff) | 0x80);
      write_byte(arg & 0xff);
    }
  }

  int make_constant(Value value) {
    try {
      return chunks_.top().add_constant(value);
    } catch (TooManyConstantsError& _) {
      diagnostics_.emplace_back(std::format("Function cannot have more than {} constants", MAX_CONSTANTS), Diagnostic::ERROR); // TODO: Where?
      return 0;
    }
  }

  void write_constant(Value value) {
    write_byte(OP_CONSTANT);
    write_variable_bytes(make_constant(value));
  }

  std::size_t write_jump(std::uint8_t b) {
    write_byte(b);
    write_byte(0x0);
    write_byte(0x0);
    // The subtract two is because we want to return the offset of the first 0x0 byte.
    return chunks_.top().code.size() - 2;
  }

  void write_loop(std::size_t loop_start) {
    write_byte(OP_LOOP);

    const std::size_t offset {chunks_.top().code.size() - loop_start + 2};
    if (offset > std::numeric_limits<std::uint16_t>::max())
      diagnostics_.emplace_back("Jump is too large", Diagnostic::ERROR); // TODO: Same as in patch_jump.

    write_byte((offset >> 8) & 0xff);
    write_byte(offset & 0xff);
  }

  void patch_jump(std::size_t offset) {
    const std::size_t jump {chunks_.top().code.size() - offset - 2};

    if (jump > std::numeric_limits<std::uint16_t>::max())
      diagnostics_.emplace_back("Jump is too large", Diagnostic::ERROR); // TODO: Where. TODO: Add context suggesting function.

    chunks_.top().code[offset]     = 0xff & (jump >> 8);
    chunks_.top().code[offset + 1] = 0xff & jump;
  }

  [[nodiscard]] Object* heap_add(Obj obj) const {
    heap_.emplace_back(std::move(obj));
    return heap_.back().get();
  }

  // STATEMENTS

  void visit_program_stmt(const Statements::Program& stmt) override {
    chunks_ = {};
    chunks_.emplace(name_);
    for (const auto& item : stmt.items) item->VISIT;
    if (is_repl_ && !stmt.items.empty() && std::dynamic_pointer_cast<Statements::Expression>(stmt.items.back()))
      chunks_.top().pop_last_instruction();

    // What it'll be eventually:
    // const Object* program {heap_add(new_function(chunks_.top()))};
    // chunks_.pop();
    // write_constant(obj_val(program));
    // write_byte(something to call);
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

  void visit_if_stmt(const Statements::If& stmt) override {
    stmt.condition->VISIT;

    const std::size_t then_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    stmt.then_body->VISIT;

    const std::size_t else_jump {write_jump(OP_JUMP)};
    patch_jump(then_jump);

    write_pop();
    stmt.else_body->VISIT;

    patch_jump(else_jump);
  }

  void visit_while_stmt(const Statements::While& stmt) override {
    // It would be simple if it was a while statement. But no, this is a while-else-around statement.

    // (condition)
    // JUMP_FALSY ═════════════╗
    // POP                     ║
    // JUMP ═══════════════╗   ║
    // (around body)    <══╬═╗ ║
    // (loop body)      <══╝ ║ ║
    // (condition again)     ║ ║
    // JUMP_FALSY ═══╗       ║ ║
    // POP           ║       ║ ║
    // LOOP ═════════╬═══════╝ ║
    // POP           ║      <══╝
    // (else body)   ║
    // JUMP ═════════╬══════════╗
    // POP        <══╝          ║
    // (whatever's after it) <══╝

    // Store start offset and length so we can recreate the condition as a workaround to make while-else viable.
    // It's done as a 'do-while' to avoid evaluating the condition twice, so the condition needs to be duplicated.
    const auto condition_start {chunks_.top().code.size()};
    stmt.condition->VISIT;
    const auto condition_end {chunks_.top().code.size()};

    const std::size_t loop_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    const std::size_t around_jump {write_jump(OP_JUMP)};
    const std::size_t loop_start {chunks_.top().code.size()};

    stmt.around_body->VISIT;
    patch_jump(around_jump);

    stmt.loop_body->VISIT;

    // Copy condition over.
    for (auto b {condition_start}; b < condition_end; ++b)
      write_byte(chunks_.top().code[b]);

    const std::size_t finish_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    write_loop(loop_start);

    patch_jump(loop_jump);
    write_pop();
    stmt.else_body->VISIT;

    // To avoid double pop.
    const std::size_t pop_jump {write_jump(OP_JUMP)};

    patch_jump(finish_jump);
    write_pop();
    patch_jump(pop_jump);
  }

  void visit_each_stmt(const Statements::Each& stmt) override {} // TODO: Not implemented.

  void visit_for_stmt(const Statements::For& stmt) override {
    // This is really just a while loop (ahem, sorry, while-else-around) with an extra begin and end expression.
    // I guess you could call it a while-else-around-begin-end statement. Or, you know, a "for loop."

    // (beginning expr/stmt)
    // (condition)
    // JUMP_FALSY ═════════════╗
    // POP                     ║
    // JUMP ═══════════════╗   ║
    // (around body)    <══╬═╗ ║
    // (loop body)      <══╝ ║ ║
    // (end expr)            ║ ║
    // (condition again)     ║ ║
    // JUMP_FALSY ═══╗       ║ ║
    // POP           ║       ║ ║
    // LOOP ═════════╬═══════╝ ║
    // POP           ║      <══╝
    // (else body)   ║
    // JUMP ═════════╬══════════╗
    // POP        <══╝          ║
    // (whatever's after it) <══╝

    // TODO: If begin is a declaration, make sure the value ends up on the stack (in a scope).
    stmt.begin->VISIT;

    const auto condition_start {chunks_.top().code.size()};
    stmt.condition->VISIT;
    const auto condition_end {chunks_.top().code.size()};

    const std::size_t loop_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    const std::size_t around_jump {write_jump(OP_JUMP)};
    const std::size_t loop_start {chunks_.top().code.size()};

    stmt.around_body->VISIT;
    patch_jump(around_jump);

    stmt.loop_body->VISIT;
    stmt.end->VISIT;
    write_pop(); // Because the end clause is an expression.

    // Copy condition over.
    for (auto b {condition_start}; b < condition_end; ++b)
      write_byte(chunks_.top().code[b]);

    const std::size_t finish_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    write_loop(loop_start);

    patch_jump(loop_jump);
    write_pop();
    stmt.else_body->VISIT;

    // To avoid double pop.
    const std::size_t pop_jump {write_jump(OP_JUMP)};

    patch_jump(finish_jump);
    write_pop();
    patch_jump(pop_jump);
  }

  void visit_break_stmt(const Statements::Break& stmt) override {}       // TODO: Not implemented.
  void visit_continue_stmt(const Statements::Continue& stmt) override {} // TODO: Not implemented.
  void visit_return_stmt(const Statements::Return& stmt) override {}     // TODO: Not implemented.

  void visit_pass_stmt(const Statements::Pass& stmt) override {}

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
  void visit_char_expr(const Expressions::Char& expr) override { write_constant(char_val(expr.value)); }

  void visit_string_expr(const Expressions::String& expr) override {
    Object* obj {heap_add(new_string(expr.value))};
    write_constant(obj_val(obj));
  }

  void visit_variable_expr(const Expressions::Variable& expr) override {} // TODO: Not implemented.
  void visit_this_expr(const Expressions::This& expr) override {}         // TODO: Not implemented.
  void visit_super_expr(const Expressions::Super& expr) override {}       // TODO: Not implemented.

  void visit_print_expr(const Expressions::Print& expr) override {
    expr.expr->VISIT;
    write_byte(OP_PRINT);
  }

  public:
  explicit CodeGenerator(std::string module_name, std::vector<Obj>& heap, bool is_repl) : name_ {std::move(module_name)}, is_repl_ {is_repl}, heap_ {heap} {}

  // TODO: Both of these functions will need to change.
  Chunk move_main_chunk() { return std::move(chunks_.top()); }
  void print_bytecode() const { disassemble_and_print(chunks_.top()); }

  [[nodiscard]] const std::vector<Diagnostic>& get_diagnostics() const { return diagnostics_; }

  [[nodiscard]] bool encountered_halt() const {
    return std::ranges::any_of(diagnostics_, [](const Diagnostic& d) { return d.is_halting(); });
  }
};
