#include <gtest/gtest.h>

import type;
import module_;
import analyzer;
import lexer;
import parser;

import std;

TEST(TypeArenaSubstitution, ReplacesOnlyMatchingParametersInNestedTypes) {
  TypeArena arena;
  const auto number {arena.new_named("Number", 0)};
  const auto list {arena.new_named("List", 1)};
  const auto param {arena.add(TypeParam {0, "Parent"})};
  const auto other {arena.add(TypeParam {0, "Child"})};
  const auto missing {arena.add(TypeParam {1, "Parent"})};
  const auto optional {arena.add(Optional {param})};
  const auto applied {arena.add(Applied {list, {optional}})};
  const auto function {arena.add(Function {{applied, other, missing}, param})};
  const auto number_optional {arena.add(Optional {number})};
  const auto number_list {arena.add(Applied {list, {number_optional}})};
  const auto expected {arena.add(Function {{number_list, other, missing}, number})};

  EXPECT_EQ(arena.substitute_type_params(function, "Parent", {number}), expected);
  EXPECT_EQ(arena.substitute_type_params(function, "Parent", {number}), expected);
  EXPECT_EQ(arena.substitute_type_params(function, "Other", {number}), function);
  EXPECT_EQ(arena.substitute_type_params(param, "Parent", {other}), other);
  EXPECT_EQ(arena.substitute_type_params(TypeId {}, "Parent", {number}), TypeId {});
}

TEST(TypeArenaSubstitution, FailTest) {
  const std::string path {"../test/type/generic-constructor-invalid.fl"};
  ASSERT_TRUE(std::ifstream {path}.is_open()) << "Could not open " << path;
  ModuleLoader loader;
  const auto [module, loaded] {loader.load_by_path(path)};
  ASSERT_TRUE(loaded);
  ASSERT_TRUE(module->second.lexer->get_diagnostics().empty());
  ASSERT_TRUE(module->second.parser->get_diagnostics().empty());
  EXPECT_EQ(module->second.status, MODULE_COMPILE_ERROR);
  EXPECT_EQ(module->second.analyzer.get_diagnostics().size(), 2);
  EXPECT_TRUE(module->second.analyzer.encountered_halt());
}

TEST(TypeArenaSubstitution, SuccessTest) {
  const std::string path {"../test/type/generic-constructor-valid.fl"};
  ASSERT_TRUE(std::ifstream {path}.is_open()) << "Could not open " << path;
  ModuleLoader loader;
  const auto [module, loaded] {loader.load_by_path(path)};
  ASSERT_TRUE(loaded);
  ASSERT_TRUE(module->second.lexer->get_diagnostics().empty());
  ASSERT_TRUE(module->second.parser->get_diagnostics().empty());
  EXPECT_TRUE(module->second.analyzer.get_diagnostics().empty());
  EXPECT_EQ(module->second.status, MODULE_COMPILED);
}

TEST(TypeArenaSupertype, ShortestPathAndInvalidTypes) {
  TypeArena arena;
  const auto leaf {arena.new_named("Leaf", 0)};
  const auto long_path {arena.new_named("Long", 0)};
  const auto middle {arena.new_named("Middle", 0)};
  const auto root {arena.new_named("Root", 0)};
  const auto unrelated {arena.new_named("Unrelated", 0)};
  arena.define_supertypes(leaf, {long_path, root});
  arena.define_supertypes(long_path, {middle});
  arena.define_supertypes(middle, {root});

  EXPECT_EQ(arena.is_supertype(leaf, leaf), 0);
  EXPECT_EQ(arena.is_supertype(leaf, root), 1);
  EXPECT_EQ(arena.is_supertype(long_path, root), 2);
  EXPECT_FALSE(arena.is_supertype(root, leaf));
  EXPECT_FALSE(arena.is_supertype(leaf, unrelated));
  EXPECT_FALSE(arena.is_supertype(TypeId {}, root));
  EXPECT_FALSE(arena.is_supertype(leaf, TypeId {}));
}

TEST(TypeArenaSupertype, AppliedSupertypesPreserveArguments) {
  TypeArena arena;
  const auto item {arena.new_named("Item", 0)};
  const auto other {arena.new_named("Other", 0)};
  const auto base {arena.new_named("Base", 1)};
  const auto child {arena.new_named("Child", 0)};
  const auto base_item {arena.add(Applied {base, {item}})};
  const auto base_other {arena.add(Applied {base, {other}})};
  arena.define_supertypes(child, {base_item});

  EXPECT_EQ(arena.is_supertype(child, base_item), 1);
  EXPECT_FALSE(arena.is_supertype(child, base_other));
  EXPECT_EQ(arena.is_supertype(base_item, base), 0);
}

TEST(TypeArenaSupertype, SubstitutesGenericParents) {
  TypeArena arena;
  const auto item {arena.new_named("Item", 0)};
  const auto other {arena.new_named("Other", 0)};
  const auto list {arena.new_named("List", 1)};
  const auto parent {arena.new_named("Parent", 1)};
  const auto child {arena.new_named("Child", 1)};
  const auto param {arena.add(TypeParam {0, "Child"})};
  const auto list_param {arena.add(Applied {list, {param}})};
  const auto parent_list_param {arena.add(Applied {parent, {list_param}})};
  arena.define_supertypes(child, {parent_list_param});
  const auto child_item {arena.add(Applied {child, {item}})};
  const auto list_item {arena.add(Applied {list, {item}})};
  const auto list_other {arena.add(Applied {list, {other}})};
  const auto parent_item {arena.add(Applied {parent, {list_item}})};
  const auto parent_other {arena.add(Applied {parent, {list_other}})};

  EXPECT_EQ(arena.is_supertype(child_item, parent_item), 1);
  EXPECT_FALSE(arena.is_supertype(child_item, parent_other));
  EXPECT_EQ(arena.is_supertype(child_item, parent_item), 1);
}

TEST(TypeArenaSupertype, Optionals) {
  TypeArena arena;
  const auto animal {arena.new_named("Animal", 0)};
  const auto dog {arena.new_named("Dog", 0)};
  const auto rock {arena.new_named("Rock", 0)};
  arena.define_supertypes(dog, {animal});
  const auto maybe_animal {arena.add(Optional {animal})};
  const auto maybe_dog {arena.add(Optional {dog})};
  const auto maybe_rock {arena.add(Optional {rock})};

  EXPECT_EQ(arena.is_supertype(dog, maybe_animal), 2);
  EXPECT_EQ(arena.is_supertype(maybe_dog, maybe_animal), 1);
  EXPECT_EQ(arena.is_supertype(maybe_animal, maybe_animal), 0);
  EXPECT_FALSE(arena.is_supertype(maybe_dog, animal));
  EXPECT_FALSE(arena.is_supertype(maybe_rock, maybe_animal));
}

TEST(TypeArenaSupertype, Variance) {
  TypeArena arena;
  const auto animal {arena.new_named("Animal", 0)};
  const auto dog {arena.new_named("Dog", 0)};
  arena.define_supertypes(dog, {animal});
  using V = decltype(Named {}.variance);
  const auto invariant {arena.add(Named {"Invariant", 1, V::INVARIANT})};
  const auto covariant {arena.add(Named {"Covariant", 1, V::COVARIANT})};
  const auto contravariant {arena.add(Named {"Contravariant", 1, V::CONTRAVARIANT})};
  const auto inv_dog {arena.add(Applied {invariant, {dog}})};
  const auto inv_animal {arena.add(Applied {invariant, {animal}})};
  const auto cov_dog {arena.add(Applied {covariant, {dog}})};
  const auto cov_animal {arena.add(Applied {covariant, {animal}})};
  const auto contra_dog {arena.add(Applied {contravariant, {dog}})};
  const auto contra_animal {arena.add(Applied {contravariant, {animal}})};

  EXPECT_FALSE(arena.is_supertype(inv_dog, inv_animal));
  EXPECT_FALSE(arena.is_supertype(inv_animal, inv_dog));
  EXPECT_TRUE(arena.is_supertype(cov_dog, cov_animal));
  EXPECT_FALSE(arena.is_supertype(cov_animal, cov_dog));
  EXPECT_TRUE(arena.is_supertype(contra_animal, contra_dog));
  EXPECT_FALSE(arena.is_supertype(contra_dog, contra_animal));
}

TEST(TypeArenaSupertype, CyclesTerminateAndFindReachableTypes) {
  TypeArena arena;
  const auto a {arena.new_named("A", 0)};
  const auto b {arena.new_named("B", 0)};
  const auto reachable {arena.new_named("Reachable", 0)};
  const auto missing {arena.new_named("Missing", 0)};
  arena.define_supertypes(a, {b});
  arena.define_supertypes(b, {a, reachable});

  EXPECT_EQ(arena.is_supertype(a, reachable), 2);
  EXPECT_FALSE(arena.is_supertype(a, missing));
}
