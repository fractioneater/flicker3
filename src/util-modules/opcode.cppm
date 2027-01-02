/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

export module opcode;

export enum OpCode {
  OP_CONSTANT, OP_NIL, OP_TRUE, OP_FALSE,
  OP_POP, OP_DUP,
  OP_GET_LOCAL, OP_SET_LOCAL,
  OP_GET_GLOBAL, OP_SET_GLOBAL,
  OP_JUMP, OP_JUMP_FALSY, OP_JUMP_TRUTHY, OP_LOOP,
  OP_ADD_DOUBLE, OP_SUB_DOUBLE, OP_MULT_DOUBLE, OP_DIV_DOUBLE,
  OP_PRINT, OP_RETURN,
};
