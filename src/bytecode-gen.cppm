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

/**
 * A local variable. Locals live on the stack because Flicker uses lexical scoping (a sort of standard way, used in many languages) and
 * the end of their lifetime corresponds with the end of their scope. They're all popped from the stack when the scope ends.
 */
struct Local {
  const Token* where;
  int depth;
};

struct CompilerState {
  std::unique_ptr<CompilerState> enclosing {};

  Chunk chunk;
  int scope_depth {};
  std::array<Local, std::numeric_limits<std::uint8_t>::max()> locals {};
  int local_count {};

  explicit CompilerState(std::string name) : chunk {std::move(name)} {}
};

export class CodeGenerator : public StmtVisitorVoid, public ExprVisitorVoid {
  const std::string module_name_ {};
  bool is_repl_ {};

  /* From the VM, allocated objects. */
  std::vector<Obj>& heap_;

  std::vector<Diagnostic> diagnostics_ {};
  std::shared_ptr<ObjFunction> program_ {};
  bool has_repl_result_ {};

  std::unique_ptr<CompilerState> s_ {};

  void reset() {
    diagnostics_.clear();
    has_repl_result_ = false;
    s_               = std::make_unique<CompilerState>(module_name_);
  }

  // Shortcut functions

  void write_byte(std::uint8_t b) const { s_->chunk.write(b); }

  template <typename... Bytes>
  void write_bytes(Bytes... bytes) { (write_byte(bytes), ...); }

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
      return s_->chunk.add_constant(value);
    } catch (TooManyConstantsError& _) {
      diagnostics_.emplace_back(std::format("Function cannot have more than {} constants", MAX_CONSTANTS), Diagnostic::ERROR); // TODO: Where?
      return 0;
    }
  }

  void write_constant(Value value) {
    write_byte(OP_CONSTANT);
    write_variable_bytes(make_constant(value));
  }

  void write_string_constant(std::uint8_t instruction, std::string value) {
    write_byte(instruction);
    write_variable_bytes(make_constant(obj_val(heap_add(new_string(std::move(value)))))); // Yikes.
  }

  std::size_t write_jump(std::uint8_t b) {
    write_bytes(b, 0x0, 0x0);
    // The subtract two is because we want to return the offset of the first 0x0 byte.
    return s_->chunk.code.size() - 2;
  }

  void write_loop(std::size_t loop_start) {
    write_byte(OP_LOOP);

    const std::size_t offset {s_->chunk.code.size() - loop_start + 2};
    if (offset > std::numeric_limits<std::uint16_t>::max())
      diagnostics_.emplace_back("Jump is too large", Diagnostic::ERROR); // TODO: Same as in patch_jump.

    write_byte((offset >> 8) & 0xff);
    write_byte(offset & 0xff);
  }

  void patch_jump(std::size_t offset) {
    const std::size_t jump {s_->chunk.code.size() - offset - 2};

    if (jump > std::numeric_limits<std::uint16_t>::max())
      diagnostics_.emplace_back("Jump is too large", Diagnostic::ERROR); // TODO: Where. TODO: Add context suggesting function.

    s_->chunk.code[offset]     = 0xff & (jump >> 8);
    s_->chunk.code[offset + 1] = 0xff & jump;
  }

  [[nodiscard]] Object* heap_add(Obj obj) const {
    heap_.emplace_back(std::move(obj));
    return heap_.back().get();
  }

  void begin_scope() const { ++s_->scope_depth; }

  void end_scope() const {
    --s_->scope_depth;

    while (s_->local_count > 0) {
      if (s_->locals[s_->local_count - 1].depth == s_->scope_depth) break;
      write_pop();
      --s_->local_count;
    }
  }

  void add_local(const Token* name) {
    if (s_->local_count == s_->locals.size())
      diagnostics_.emplace_back("Too many local variables in one function", name->start_offset, Diagnostic::ERROR);
    // The scope depth is going to be -1 temporarily to say it's uninitialized.
    s_->locals[s_->local_count++] = {name, -1};
  }

  [[nodiscard]] std::optional<int> find_local(const std::string_view name) const {
    int local {s_->local_count - 1};
    while (local >= 0) {
      if (s_->locals[local].depth != -1 && s_->locals[local].where->src_string == name) return local;
      --local;
    }

    return std::nullopt;
  }

  // STATEMENTS --------------------------------------------------

  void visit_program_stmt(const Statements::Program& stmt) override {
    reset();

    for (std::size_t i {0}; i < stmt.items.size(); ++i) {
      const auto expression {
        is_repl_ && i + 1 == stmt.items.size()
        ? std::dynamic_pointer_cast<Statements::Expression>(stmt.items[i])
        : nullptr
      };
      if (expression) {
        has_repl_result_ = true;
        expression->expression->VISIT;
      } else stmt.items[i]->VISIT;
    }

    program_ = std::make_shared<ObjFunction>(std::move(s_->chunk));

    // What it'll be eventually:
    // const Object* program {heap_add(new_function(s_->chunk))};
    // chunks_.pop();
    // write_constant(obj_val(program));
    // write_byte(something to call);
  }

  void visit_block_stmt(const Statements::Block& stmt) override {
    begin_scope();
    for (const auto& item : stmt.statements) item->VISIT;
    end_scope();
  }

  void visit_expression_stmt(const Statements::Expression& stmt) override {
    stmt.expression->VISIT;
    write_pop();
  }

  void visit_variable_stmt(const Statements::Variable& stmt) override {
    if (s_->scope_depth == 0) {
      // Global variables live in a symbol table keyed by strings. Those strings are passed as constants.
      stmt.initializer->VISIT;
      write_string_constant(OP_SET_GLOBAL, std::string {stmt.identifier->src_string});
      write_pop();
    } else {
      // Creating a local variable is simple: just put it on the stack.
      add_local(stmt.identifier);
      stmt.initializer->VISIT;
      // Mark it as initialized so it can be used.
      s_->locals[s_->local_count - 1].depth = s_->scope_depth;
    }
  }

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
    const auto condition_start {s_->chunk.code.size()};
    stmt.condition->VISIT;
    const auto condition_end {s_->chunk.code.size()};

    const std::size_t loop_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    const std::size_t around_jump {write_jump(OP_JUMP)};
    const std::size_t loop_start {s_->chunk.code.size()};

    stmt.around_body->VISIT;
    patch_jump(around_jump);

    stmt.loop_body->VISIT;

    // Copy condition over.
    for (auto b {condition_start}; b < condition_end; ++b)
      write_byte(s_->chunk.code[b]);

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

    const auto condition_start {s_->chunk.code.size()};
    stmt.condition->VISIT;
    const auto condition_end {s_->chunk.code.size()};

    const std::size_t loop_jump {write_jump(OP_JUMP_FALSY)};
    write_pop();
    const std::size_t around_jump {write_jump(OP_JUMP)};
    const std::size_t loop_start {s_->chunk.code.size()};

    stmt.around_body->VISIT;
    patch_jump(around_jump);

    stmt.loop_body->VISIT;
    stmt.end->VISIT;
    write_pop(); // Because the end clause is an expression.

    // Copy condition over.
    for (auto b {condition_start}; b < condition_end; ++b)
      write_byte(s_->chunk.code[b]);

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

  // EXPRESSIONS --------------------------------------------------

  void visit_binary_expr(const Expressions::Binary& expr) override {} // TODO: Not implemented. Check if types are doubles, use OP_DOUBLE_ADD/SUB/MUL/DIV.
  void visit_logical_expr(const Expressions::Logical& expr) override {} // TODO: Not implemented.
  void visit_comparison_expr(const Expressions::Comparison& expr) override {} // TODO: Not implemented.
  void visit_if_expr(const Expressions::If& expr) override {} // TODO: Not implemented.
  void visit_is_expr(const Expressions::Is& expr) override {} // TODO: Not implemented.

  void visit_assignment_expr(const Expressions::Assignment& expr) override {
    expr.value->VISIT;
    switch (expr.kind) {
      case 0: {
        // Variable assignment.
        // TODO MAYBE: Use expr.start_token instead of this cast?
        const auto name {std::dynamic_pointer_cast<Expressions::Variable>(expr.target)->start_token->src_string};
        if (const auto local {find_local(name)})
          write_bytes(OP_SET_LOCAL, static_cast<std::uint8_t>(local.value()));
        else
          write_string_constant(OP_SET_GLOBAL, std::string {name});
        break;
      }
      case 1: {
        // Subscript assignment. TODO.
        break;
      }
      case 2: {
        // Member assignment. TODO... in analyzer first.
        break;
      }
      default:
        throw std::runtime_error("unreachable in generator assignment_expr");
    }
  }

  void visit_call_expr(const Expressions::Call& expr) override {}                        // TODO: Not implemented.
  void visit_subscript_expr(const Expressions::Subscript& expr) override {}              // TODO: Not implemented.
  void visit_member_expr(const Expressions::Member& expr) override {}                    // TODO: Not implemented.
  void visit_namespace_member_expr(const Expressions::NamespaceMember& expr) override {} // TODO: Not implemented.
  void visit_unary_expr(const Expressions::Unary& expr) override {}                      // TODO: Not implemented.
  void visit_interpolation_expr(const Expressions::Interpolation& expr) override {}      // TODO: Not implemented.
  void visit_lambda_expr(const Expressions::Lambda& expr) override {}                    // TODO: Not implemented.
  void visit_grouping_expr(const Expressions::Grouping& expr) override {}                // TODO: Not implemented.
  void visit_list_expr(const Expressions::List& expr) override {}                        // TODO: Not implemented.
  void visit_map_expr(const Expressions::Map& expr) override {}                          // TODO: Not implemented.

  void visit_number_expr(const Expressions::Number& expr) override { write_constant(number_val(expr.value)); }
  void visit_boolean_expr(const Expressions::Boolean& expr) override { write_byte(expr.value ? OP_TRUE : OP_FALSE); }
  void visit_nil_expr(const Expressions::Nil& expr) override { write_byte(OP_NIL); }
  void visit_char_expr(const Expressions::Char& expr) override { write_constant(char_val(expr.value)); }

  void visit_string_expr(const Expressions::String& expr) override {
    write_string_constant(OP_CONSTANT, expr.value);
  }

  void visit_variable_expr(const Expressions::Variable& expr) override {
    if (const std::optional local {find_local(expr.start_token->src_string)})
      write_bytes(OP_GET_LOCAL, static_cast<std::uint8_t>(local.value()));
    else
      write_string_constant(OP_GET_GLOBAL, std::string {expr.start_token->src_string});
  }

  void visit_this_expr(const Expressions::This& expr) override {}   // TODO: Not implemented.
  void visit_super_expr(const Expressions::Super& expr) override {} // TODO: Not implemented.

  void visit_print_expr(const Expressions::Print& expr) override {
    expr.expr->VISIT;
    write_byte(OP_PRINT);
  }

  public:
  explicit CodeGenerator(std::string module_name, std::vector<Obj>& heap, bool is_repl) : module_name_ {std::move(module_name)}, is_repl_ {is_repl},
    heap_ {heap} {}

  std::shared_ptr<ObjFunction> get_program() { return program_; }

  [[nodiscard]] bool has_repl_result() const { return has_repl_result_; }

  void print_bytecode() const { disassemble_and_print(program_->chunk); }

  [[nodiscard]] const std::vector<Diagnostic>& get_diagnostics() const { return diagnostics_; }

  [[nodiscard]] bool encountered_halt() const {
    return std::ranges::any_of(diagnostics_, [](const Diagnostic& d) { return d.is_halting(); });
  }
};
