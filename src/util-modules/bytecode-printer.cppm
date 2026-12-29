/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

export module bytecodeprinter;

import chunk;
import opcode;
import value;

import std;

std::size_t simple_instruction(std::string_view name, const Chunk& chunk, std::size_t counter) {
  std::cout << name << '\n';
  return counter + 1;
}

std::size_t constant_instruction(std::string_view name, const Chunk& chunk, std::size_t counter) {
  const auto first {chunk.code[counter + 1]};
  if ((first & 0x80) == 0) {
    std::cout << std::format("{:16s} {:4d} '{}'\n", name, first, value_to_string(chunk.constants[first]));
    return counter + 2;
  }
  const auto full {((first & 0x7f) << 8) | chunk.code[counter + 2]};
  std::cout << std::format("{:16s} {:4d} '{}'\n", name, full, value_to_string(chunk.constants[full]));
  return counter + 3;
}

std::size_t disassemble_instruction(const Chunk& chunk, std::size_t counter) {
  std::cout << std::format("{:04d} | ", counter);

  std::uint8_t instruction {chunk.code[counter]};
  switch (static_cast<OpCode>(instruction)) {
    case OP_CONSTANT: return constant_instruction("CONSTANT", chunk, counter);
    case OP_NIL: return simple_instruction("NIL", chunk, counter);
    case OP_TRUE: return simple_instruction("TRUE", chunk, counter);
    case OP_FALSE: return simple_instruction("FALSE", chunk, counter);
    case OP_POP: return simple_instruction("POP", chunk, counter);
    case OP_DUP: break;
    case OP_JUMP: break;
    case OP_JUMP_FALSY: break;
    case OP_JUMP_TRUTHY: break;
    case OP_ADD_DOUBLE: break;
    case OP_SUB_DOUBLE: break;
    case OP_MULT_DOUBLE: break;
    case OP_DIV_DOUBLE: break;
    case OP_PRINT: return simple_instruction("PRINT", chunk, counter);
  }

  std::cout << "unknown opcode\n";
  return counter + 1;
}

export void disassemble_and_print(const Chunk& chunk) {
  std::cout << "=== " << chunk.name << " ===\n";
  for (std::size_t counter {0}; counter < chunk.code.size();)
    counter = disassemble_instruction(chunk, counter);
}
