/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "common.h"

export module bytecodeprinter;

import chunk;
import opcode;
import value;

import std;

std::size_t simple_instruction(std::string_view name, const Chunk& chunk, std::size_t offset) {
  std::cout << BOLD << name << CLEAR_FORMAT << '\n';
  return offset + 1;
}

std::size_t byte_instruction(std::string_view name, const Chunk& chunk, std::size_t offset) {
  std::uint8_t slot {chunk.code[offset + 1]};
  std::cout << std::format("{}{:16s}{} {:4d}{}\n", BOLD, name, UNBOLD, slot, CLEAR_FORMAT);
  return offset + 2;
}

std::size_t constant_instruction(std::string_view name, const Chunk& chunk, std::size_t offset) {
  const auto first {chunk.code[offset + 1]};
  if ((first & 0x80) == 0) {
    std::cout << std::format("{}{:16s}{} {:4d} '{}'{}\n", BOLD, name, UNBOLD, first, value_to_string(chunk.constants[first]), CLEAR_FORMAT);
    return offset + 2;
  }
  const auto full {((first & 0x7f) << 8) | chunk.code[offset + 2]};
  std::cout << std::format("{}{:16s}{} {:4d} '{}'{}\n", BOLD, name, UNBOLD, full, value_to_string(chunk.constants[full]), CLEAR_FORMAT);
  return offset + 3;
}

std::size_t jump_instruction(std::string_view name, const Chunk& chunk, int sign, std::size_t offset) {
  const std::uint16_t jump {static_cast<std::uint16_t>((chunk.code[offset + 1] << 8) | chunk.code[offset + 2])};
  std::cout << std::format("{}{:16s}{} {:4d} -> {}{}\n", BOLD, name, UNBOLD, offset, offset + 3 + jump * sign, CLEAR_FORMAT);
  return offset + 3;
}

export std::size_t disassemble_instruction(const Chunk& chunk, std::size_t offset) {
  #if PRINT_COLORS
  std::cout << BYTECODE_PRINT_COLOR;
  #endif
  std::cout << std::format("{:04d} | ", offset);

  std::uint8_t instruction {chunk.code[offset]};
  switch (static_cast<OpCode>(instruction)) {
    case OP_CONSTANT: return constant_instruction("CONSTANT", chunk, offset);
    case OP_NIL: return simple_instruction("NIL", chunk, offset);
    case OP_TRUE: return simple_instruction("TRUE", chunk, offset);
    case OP_FALSE: return simple_instruction("FALSE", chunk, offset);
    case OP_POP: return simple_instruction("POP", chunk, offset);
    case OP_DUP: return byte_instruction("DUP", chunk, offset);
    case OP_GET_LOCAL: return byte_instruction("GET_LOCAL", chunk, offset);
    case OP_SET_LOCAL: return byte_instruction("SET_LOCAL", chunk, offset);
    case OP_GET_GLOBAL: return constant_instruction("GET_GLOBAL", chunk, offset);
    case OP_SET_GLOBAL: return constant_instruction("SET_GLOBAL", chunk, offset);
    case OP_JUMP: return jump_instruction("JUMP", chunk, 1, offset);
    case OP_JUMP_FALSY: return jump_instruction("JUMP_FALSY", chunk, 1, offset);
    case OP_JUMP_TRUTHY: return jump_instruction("JUMP_TRUTHY", chunk, 1, offset);
    case OP_LOOP: return jump_instruction("LOOP", chunk, -1, offset);
    case OP_ADD_DOUBLE: return simple_instruction("ADD_DOUBLE", chunk, offset);
    case OP_SUB_DOUBLE: return simple_instruction("SUB_DOUBLE", chunk, offset);
    case OP_MULT_DOUBLE: return simple_instruction("MULT_DOUBLE", chunk, offset);
    case OP_DIV_DOUBLE: return simple_instruction("DIV_DOUBLE", chunk, offset);
    case OP_PRINT: return simple_instruction("PRINT", chunk, offset);
    case OP_RETURN: return simple_instruction("RETURN", chunk, offset);
  }

  std::cout << "unknown opcode\n";
  return offset + 1;
}

export void disassemble_and_print(const Chunk& chunk) {
  #if PRINT_COLORS
  std::cout << BYTECODE_PRINT_COLOR;
  #endif
  std::cout << "=== " << chunk.name << " ===" << CLEAR_FORMAT << '\n';
  for (std::size_t offset {0}; offset < chunk.code.size();)
    offset = disassemble_instruction(chunk, offset);
}
