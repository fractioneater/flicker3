/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "common.h"

export module vm;

import bytecodeprinter;
import chunk;
import object;
import opcode;
import value;

import std;

export class VirtualMachine {
  /* Instruction pointer. The current bytecode instruction being read. */
  std::uint8_t* ip_ {};
  /* The runtime's values; only the top should be accessed generally, but for some exceptions it has to be a vector instead of std::stack. */
  std::vector<Value> stack_ {};
  /* Allocated memory for objects. */
  std::vector<Obj> heap_ {};
  /* Current chunk being run. TODO LATER: Use CallFrame instead. */
  Chunk* current_ {};
  /* Global variables. Not cleared between REPL lines. */
  std::unordered_map<std::string, Value> globals_ {};

  // Helpers

  static bool is_falsy(Value v) {
    return is_nil(v) || (is_bool(v) && !as_bool(v));
  }

  void print_stack() const {
    #if PRINT_COLORS
    std::cout << EXECUTION_STACK_COLOR;
    #endif
    for (const auto& value : stack_)
      std::cout << "[ " << value_to_string(value) << " ]";
    std::cout << '\n';
    #if PRINT_COLORS
    std::cout << CLEAR_FORMAT;
    #endif
  }

  // Shortcuts

  /**
   * Add a value to the top of the stack.
   * @param value Value to add to the stack
   */
  void push(Value value) {
    stack_.emplace_back(value);
  }

  /**
   * @return Topmost stack value (without popping it)
   */
  [[nodiscard]] Value top() const {
    return stack_.back();
  }

  /**
   * @return Topmost stack value (pops it as well)
   */
  [[nodiscard]] Value pop() {
    if (stack_.empty()) throw std::runtime_error("pop() attempted with empty stack");
    const Value ret {stack_.back()};
    stack_.pop_back();
    return ret;
  }

  /**
   * Pops the topmost stack value.
   */
  void pop_unused() {
    if (stack_.empty()) throw std::runtime_error("pop() attempted with empty stack");
    stack_.pop_back();
  }

  inline std::uint8_t read_byte() { return *ip_++; }

  std::uint16_t read_short() {
    ip_ += 2;
    return (static_cast<std::uint16_t>(ip_[-2]) << 8) | static_cast<std::uint16_t>(ip_[-1]);
  }

  Value read_constant() {
    const auto first {read_byte()};
    if ((first & 0x80) == 0) return current_->constants[first];
    return current_->constants[((first & 0x7f) << 8) | read_byte()];
  }

  void execute() {
    switch (static_cast<OpCode>(read_byte())) {
      case OP_CONSTANT:
        push(read_constant());
        break;
      case OP_NIL:
        push(nil_val());
        break;
      case OP_TRUE:
        push(bool_val(true));
        break;
      case OP_FALSE:
        push(bool_val(false));
        break;
      case OP_POP:
        pop_unused();
        break;
      case OP_DUP:
        push(stack_.back());
        break;
      case OP_GET_LOCAL: {
        const std::uint8_t slot {read_byte()};
        push(stack_[slot]);
        break;
      }
      case OP_SET_LOCAL: {
        const std::uint8_t slot {read_byte()};
        stack_[slot] = top();
        break;
      }
      case OP_GET_GLOBAL: {
        auto& obj {as_obj(read_constant())->data};
        const auto name {std::get_if<ObjString>(&obj)};
        if (name == nullptr) throw std::runtime_error {"nullptr or non-string global name"};
        push(globals_.at(name->str));
        break;
      }
      case OP_SET_GLOBAL: {
        // This handles assignment and declaration. The analyzer knows (even in a REPL) whether it's already declared and whether it's mutable,
        // and won't let it get to this point if the code is attempting something illegal.
        // The one difference is that assignment doesn't pop whereas declaration does. It's simple enough to add an OP_POP after declaration.
        auto& obj {as_obj(read_constant())->data};
        const auto name {std::get_if<ObjString>(&obj)};
        if (name == nullptr) throw std::runtime_error {"nullptr or non-string global name"};
        globals_[name->str] = top();
        break;
      }
      case OP_JUMP: {
        const auto offset {read_short()};
        ip_ += offset;
        break;
      }
      case OP_JUMP_FALSY: {
        const auto offset {read_short()};
        if (is_falsy(top())) ip_ += offset;
        break;
      }
      case OP_JUMP_TRUTHY: {
        const auto offset {read_short()};
        if (!is_falsy(top())) ip_ += offset;
        break;
      }
      case OP_LOOP: {
        const auto offset {read_short()};
        ip_ -= offset;
        break;
      }
      case OP_ADD_DOUBLE: {
        const double b {as_number(top())};
        pop_unused();
        const double a {as_number(top())};
        pop_unused();
        push(number_val(a + b));
        break;
      }
      case OP_SUB_DOUBLE: {
        const double b {as_number(top())};
        pop_unused();
        const double a {as_number(top())};
        pop_unused();
        push(number_val(a - b));
        break;
      }
      case OP_MULT_DOUBLE: {
        const double b {as_number(top())};
        pop_unused();
        const double a {as_number(top())};
        pop_unused();
        push(number_val(a * b));
        break;
      }
      case OP_DIV_DOUBLE: {
        const double b {as_number(top())};
        pop_unused();
        const double a {as_number(top())};
        pop_unused();
        push(number_val(a / b));
        break;
      }
      case OP_PRINT:
        std::cout << value_to_string(stack_.back()) << '\n';
        break;
      case OP_RETURN:
        break;
    }
  }

  public:
  bool run(Chunk& chunk) {
    stack_.clear();
    current_ = &chunk;
    ip_      = chunk.code.data();
    const auto* end {chunk.code.data() + chunk.code.size()};
    while (ip_ != end) {
      #if DEBUG_TRACE_EXECUTION // TODO: Handle levels (1 and 2)
      std::cout << "     ";
      print_stack();
      disassemble_instruction(*current_, ip_ - chunk.code.data());
      #endif

      execute();
    }

    return true;
  }

  std::vector<Obj>& heap_ref() { return heap_; }

  Value pop_result() { return pop(); }
};
