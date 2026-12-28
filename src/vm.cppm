/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "common.h"

export module vm;

import opcode;

import std;

using Value = std::uint64_t;

// Pointer     QNaN                                             Type bits
// |           |                                                |
// 0[NaN      ]1------------------------------------------------[T]

#define SIGN_BIT static_cast<std::uint64_t>(0x8000000000000000)
#define QNAN     static_cast<std::uint64_t>(0x7ffc000000000000)

#define MASK_TAG      (7)

#define TAG_NAN       (0)
#define TAG_NIL       (1)
#define TAG_FALSE     (2)
#define TAG_TRUE      (3)
#define TAG_UNUSED1   (4)
#define TAG_UNUSED2   (5)
#define TAG_UNUSED3   (6)
#define TAG_UNUSED4   (7)

// Value access:

#define GET_TAG(value)      static_cast<int>(((value) & MASK_TAG))

#define IS_BOOL(value)      (((value) | 1) == TRUE_VAL)
#define IS_NIL(value)       ((value) == NIL_VAL)
#define IS_NUMBER(value)    (((value) & QNAN) != QNAN)
#define IS_OBJ(value)       (((value) & (QNAN | SIGN_BIT)) == (QNAN | SIGN_BIT))

#define AS_BOOL(value)      ((value) == TRUE_VAL)
#define AS_NUMBER(value)    std::bit_cast<double>(value)
#define AS_OBJ(value)       ((Obj*)(uintptr_t)((value) & ~(SIGN_BIT | QNAN)))

#define BOOL_VAL(b)         ((b) ? TRUE_VAL : FALSE_VAL)
#define FALSE_VAL           static_cast<Value>(static_cast<std::uint64_t>(QNAN | TAG_FALSE))
#define TRUE_VAL            static_cast<Value>(static_cast<std::uint64_t>(QNAN | TAG_TRUE))
#define NIL_VAL             static_cast<Value>(static_cast<std::uint64_t>(QNAN | TAG_NIL))
#define NUMBER_VAL(num)     static_cast<Value>(std::bit_cast<std::uint64_t>(num))
#define OBJ_VAL(obj)        static_cast<Value>(SIGN_BIT | QNAN | (uint64_t)(uintptr_t)(obj))

std::string number_to_string(double value) {
  if (std::isnan(value)) return "NaN";
  if (std::isinf(value)) {
    if (value > 0.0) return "infinity";
    return "-infinity";
  }

  return std::format("{:.14g}", value);
}

std::string value_to_string(Value v) {
  if (IS_BOOL(v)) return AS_BOOL(v) ? "true" : "false";
  if (IS_NIL(v)) return "nil";
  if (IS_NUMBER(v)) return number_to_string(AS_NUMBER(v));
  return "invalid";
}

export class VirtualMachine {
  // Later: move to call frame
  /* All bytecode instructions. */
  std::vector<std::uint8_t> instructions_ {};
  /* Instruction pointer. The current bytecode instruction being read. */
  std::uint8_t* ip_ {};
  /* The runtime's values; only the top should be accessed generally. */
  std::vector<Value> stack_ {};

  void execute() {
    switch (static_cast<OpCode>(*ip_)) {
      case OP_CONSTANT:
        break;
      case OP_NIL:
        stack_.emplace_back(NIL_VAL);
        break;
      case OP_TRUE:
        stack_.emplace_back(TRUE_VAL);
        break;
      case OP_FALSE:
        stack_.emplace_back(FALSE_VAL);
        break;
      case OP_POP:
        stack_.pop_back();
        break;
      case OP_DUP:
        stack_.emplace_back(stack_.back());
        break;
      case OP_JUMP:
        break;
      case OP_JUMP_FALSY:
        break;
      case OP_JUMP_TRUTHY:
        break;
      case OP_ADD_DOUBLE: {
        const double b {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        const double a {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        stack_.push_back(NUMBER_VAL(a + b));
        break;
      }
      case OP_SUB_DOUBLE: {
        const double b {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        const double a {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        stack_.push_back(NUMBER_VAL(a - b));
        break;
      }
      case OP_MULT_DOUBLE: {
        const double b {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        const double a {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        stack_.push_back(NUMBER_VAL(a * b));
        break;
      }
      case OP_DIV_DOUBLE: {
        const double b {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        const double a {AS_NUMBER(stack_.back())};
        stack_.pop_back();
        stack_.push_back(NUMBER_VAL(a / b));
        break;
      }
      case OP_PRINT:
        std::cout << value_to_string(stack_.back()) << '\n';
    }
  }

  public:
  explicit VirtualMachine(std::vector<std::uint8_t> bytecode) : instructions_ {std::move(bytecode)}, ip_ {instructions_.data()} {}

  bool run() {
    const auto* end {instructions_.data() + instructions_.size()};
    while (ip_ != end) {
      execute();
      ++ip_;
    }

    return true;
  }
};
