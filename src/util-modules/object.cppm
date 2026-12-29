/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "common.h"

export module object;

import chunk;

import std;

// Helpers

std::uint32_t hash_string(std::string_view str) {
  std::uint32_t hash = 2166136261u;
  const auto length {str.length()};
  for (int i = 0; i < length; i++) {
    hash ^= static_cast<std::uint8_t>(str[i]);
    hash *= 16777619;
  }
  return hash;
}

// Object structs

export struct ObjFunction {
  Chunk chunk;
  std::uint8_t arity {}; // TODO: It can store more than just arity now.
  int upvalue_count {};

  explicit ObjFunction(Chunk&& chunk) : chunk {std::move(chunk)} {}
};

export struct ObjString {
  std::string str {};
  std::uint32_t hash {};

  explicit ObjString(std::string&& str) : str {std::move(str)}, hash {hash_string(this->str)} {}
};

// Generic object interface

using ObjectData = std::variant<ObjFunction, ObjString>;

export struct Object {
  // For GC, when I get to that.
  bool marked {false};
  ObjectData data;

  explicit Object(ObjectData data) : data {std::move(data)} {}
};

export using Obj = std::unique_ptr<Object>;

// Object creation

export Obj new_function(Chunk chunk) {
  return std::make_unique<Object>(ObjFunction {std::move(chunk)});
}

export Obj new_string(std::string value) {
  return std::make_unique<Object>(ObjString {std::move(value)});
}

// Other

export std::string object_to_string(const Object* object) {
  return std::visit([]<typename T>(const T& data) -> std::string {
    using A = std::decay_t<T>;
    if constexpr (std::is_same_v<A, ObjString>) return data.str;
    else return std::format("<fn {}>", data.chunk.name);
  }, object->data);
}