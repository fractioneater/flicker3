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
  /* The runtime's values; only the top should be accessed generally. */
  std::vector<Value> stack_ {};
  /* Allocated memory for objects. */
  std::vector<Obj> heap_ {};
  /* Current chunk being run. TODO LATER: Use CallFrame instead. */
  Chunk* current_ {};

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

  void push(Value value) {
    stack_.emplace_back(value);
  }

  [[nodiscard]] Value top() const {
    return stack_.back();
  }

  [[nodiscard]] Value pop() {
    if (stack_.empty()) throw std::runtime_error("pop() attempted with empty stack");
    const Value ret {stack_.back()};
    stack_.pop_back();
    return ret;
  }

  void pop_unused() {
    if (stack_.empty()) throw std::runtime_error("pop() attempted with empty stack");
    stack_.pop_back();
  }

  Value read_constant() {
    const auto first {*ip_++};
    if ((first & 0x80) == 0) return current_->constants[first];
    return current_->constants[((first & 0x7f) << 8) | *ip_++];
  }

  std::uint16_t read_short() {
    ip_ += 2;
    return (static_cast<std::uint16_t>(ip_[-2]) << 8) | static_cast<std::uint16_t>(ip_[-1]);
  }

  void execute() {
    switch (static_cast<OpCode>(*ip_++)) {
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
  bool run(Chunk chunk) {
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

  std::optional<Value> pop_result() {
    if (stack_.empty()) return std::nullopt;
    return pop();
  }
};
