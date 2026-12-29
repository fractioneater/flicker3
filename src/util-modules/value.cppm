/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

export module value;

import object;
export import value_representation;

import std;

// Pointer     QNaN                                             Type bits
// |           |                                                |
// 0[NaN      ]1------------------------------------------------[T]

#define SIGN_BIT      __UINT64_C(0x8000000000000000)
#define QNAN          __UINT64_C(0x7ffc000000000000)

#define MASK_TAG      __UINT64_C(7)

export enum class Tag {
  // Don't add values to this. It stays at 0 through 7.
  NAN = 0, NIL, FALSE, TRUE, CHAR,
  UNUSED2, UNUSED3, UNUSED4
};

#define TRUE_VAL  (QNAN | static_cast<std::uint64_t>(Tag::TRUE))
#define FALSE_VAL (QNAN | static_cast<std::uint64_t>(Tag::FALSE))
#define NIL_VAL   (QNAN | static_cast<std::uint64_t>(Tag::NIL))

export constexpr std::uint64_t get_tag(Value value) { return value & MASK_TAG; }

// @formatter:off
export constexpr bool is_bool(Value value)   { return (value | 1) == TRUE_VAL; }
export constexpr bool is_char(Value value)    { return (value & (SIGN_BIT | QNAN | MASK_TAG)) == (QNAN | static_cast<Value>(Tag::CHAR)); }
export constexpr bool is_nil(Value value)    { return value == NIL_VAL; }
export constexpr bool is_number(Value value) { return (value & QNAN) != QNAN; }
export constexpr bool is_obj(Value value)    { return (value & (QNAN | SIGN_BIT)) == (QNAN | SIGN_BIT); }

export constexpr bool as_bool(Value value)         { return value == TRUE_VAL; }
export constexpr char as_char(Value value)         { return std::bit_cast<char>(static_cast<unsigned char>(value >> 3)); }
export constexpr double as_number(Value value)     { return std::bit_cast<double>(value); }
export Object* as_obj(Value value) { return reinterpret_cast<Object*>(value & ~(SIGN_BIT | QNAN)); }

export constexpr Value bool_val(bool value)        { return value ? TRUE_VAL : FALSE_VAL; }
export constexpr Value char_val(char value)        { return QNAN | (static_cast<Value>(static_cast<unsigned char>(value)) << 3) | static_cast<Value> (Tag::CHAR); }
export constexpr Value nil_val()                   { return NIL_VAL; }
export constexpr Value number_val(double number)   { return std::bit_cast<Value>(number); }
export constexpr Value obj_val(Object* obj)        { return SIGN_BIT | QNAN | reinterpret_cast<std::uintptr_t>(obj); }
// @formatter:on

export std::string number_to_string(double value) {
  if (std::isnan(value)) return "NaN";
  if (std::isinf(value)) {
    if (value > 0.0) return "infinity";
    return "-infinity";
  }

  return std::format("{:.14g}", value);
}

export std::string value_to_string(Value v) {
  if (is_bool(v)) return as_bool(v) ? "true" : "false";
  if (is_char(v)) return std::string(1, as_char(v));
  if (is_nil(v)) return "nil";
  if (is_number(v)) return number_to_string(as_number(v));
  if (is_obj(v)) return object_to_string(as_obj(v));
  return "invalid";
}
