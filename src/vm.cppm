/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "common.h"

export module vm;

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

  void push(Value value) {
    stack_.emplace_back(value);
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
    const auto first {*++ip_};
    if ((first & 0x80) == 0) return current_->constants[first];
    return current_->constants[((first & 0x7f) << 8) | *++ip_];
  }

  void execute() {
    switch (static_cast<OpCode>(*ip_)) {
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
      case OP_JUMP:
        break;
      case OP_JUMP_FALSY:
        break;
      case OP_JUMP_TRUTHY:
        break;
      case OP_ADD_DOUBLE: {
        const double b {as_number(stack_.back())};
        stack_.pop_back();
        const double a {as_number(stack_.back())};
        stack_.pop_back();
        stack_.push_back(number_val(a + b));
        break;
      }
      case OP_SUB_DOUBLE: {
        const double b {as_number(stack_.back())};
        stack_.pop_back();
        const double a {as_number(stack_.back())};
        stack_.pop_back();
        stack_.push_back(number_val(a - b));
        break;
      }
      case OP_MULT_DOUBLE: {
        const double b {as_number(stack_.back())};
        stack_.pop_back();
        const double a {as_number(stack_.back())};
        stack_.pop_back();
        stack_.push_back(number_val(a * b));
        break;
      }
      case OP_DIV_DOUBLE: {
        const double b {as_number(stack_.back())};
        stack_.pop_back();
        const double a {as_number(stack_.back())};
        stack_.pop_back();
        stack_.push_back(number_val(a / b));
        break;
      }
      case OP_PRINT:
        std::cout << value_to_string(stack_.back()) << '\n';
    }
  }

  public:
  bool run(Chunk chunk) {
    current_ = &chunk;
    ip_      = chunk.code.data();
    const auto* end {chunk.code.data() + chunk.code.size()};
    while (ip_ != end) {
      execute();
      ++ip_;
    }

    return true;
  }

  std::vector<Obj>& heap_ref() { return heap_; }
};
