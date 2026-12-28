/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

module;
#include "../common.h"

export module type;

import lexer;

import std;

// There are two types of types: the parser's types, and the analyzer's types. Look for a comment above each category for an explanation of the structure.

// SYNTACTIC (PARSER) TYPES --------------------------------------------------
//
// Don't assume that just because the parser doesn't do any type-checking, it doesn't have a complex type interface. It still has to handle the syntax,
// and Flicker has a somewhat complex type syntax.
//
// This structure is taken care of by shared pointers because the parser and its ownership are a little messy. The base SyntacticType class is abstract and
// includes basically no methods, instead acting mostly just as a parent for the actual type classes. Each class stores its "kind" (it's easier to say
// type-kind than type-type) as an enumeration.
//
// The TypeKind enum stores these options:                                     EXAMPLE:
//   Named: A simple type or type alias.                                       String
//   Applied: Generic instantiation of a named constructor—like a container.  List of String
//   Optional: Wrapper to add the possibility of nil value.                    String?
//   Function: Callable type.                                                  (String, String) -> String

/**
 * Couldn't be TypeType now, could it?
 */
export enum class TypeKind {
  NAMED,
  APPLIED,
  OPTIONAL,
  FUNCTION,
  NAMESPACED,
};

class SyntacticType {
  public:
  virtual ~SyntacticType() = default;
  [[nodiscard]] virtual TypeKind kind() const = 0;
  [[nodiscard]] virtual std::string to_string() const = 0;
};

export using SyntacticTypePtr = std::shared_ptr<SyntacticType>;

export struct NamedType final : SyntacticType {
  std::string name {};
  const Token* identifier {};

  explicit NamedType(std::string name, const Token* token) : name {std::move(name)}, identifier {token} {}
  [[nodiscard]] TypeKind kind() const override { return TypeKind::NAMED; }
  [[nodiscard]] std::string to_string() const override { return name; }
};

export struct AppliedType final : SyntacticType {
  SyntacticTypePtr constructor {};
  std::vector<SyntacticTypePtr> args {};

  AppliedType(SyntacticTypePtr constructor, std::vector<SyntacticTypePtr> args) : constructor {std::move(constructor)}, args {std::move(args)} {}
  [[nodiscard]] TypeKind kind() const override { return TypeKind::APPLIED; }
  [[nodiscard]] std::string to_string() const override { return constructor->to_string() + " of " + args_to_string(); }

  [[nodiscard]] std::string args_to_string() const {
    std::string result {};
    for (const auto& arg : args) {
      if (arg != args.front()) result += ' ';
      result += arg->to_string();
    }
    return result;
  }
};

export struct OptionalType final : SyntacticType {
  SyntacticTypePtr inner {};

  explicit OptionalType(SyntacticTypePtr inner) : inner {std::move(inner)} {}
  [[nodiscard]] TypeKind kind() const override { return TypeKind::OPTIONAL; }
  [[nodiscard]] std::string to_string() const override { return inner->to_string() + "?"; }
};

export struct FunctionType final : SyntacticType {
  std::vector<SyntacticTypePtr> params {};
  SyntacticTypePtr return_type {};

  FunctionType(std::vector<SyntacticTypePtr> params, SyntacticTypePtr return_type) : params {std::move(params)}, return_type {std::move(return_type)} {}
  [[nodiscard]] TypeKind kind() const override { return TypeKind::FUNCTION; }

  [[nodiscard]] std::string to_string() const override {
    std::string result {"("};
    for (const auto& param : params) {
      if (param != params.front()) result += ", ";
      result += param->to_string();
    }
    result += ") -> " + return_type->to_string();
    return result;
  }
};

export struct NamespacedType final : SyntacticType {
  std::vector<std::string> namespace_path {};
  std::string name {};
  const Token* where {};

  NamespacedType(std::vector<std::string> namespace_path, std::string name, const Token* token)
    : namespace_path {std::move(namespace_path)}, name {std::move(name)}, where {token} {}

  [[nodiscard]] TypeKind kind() const override { return TypeKind::NAMESPACED; }

  [[nodiscard]] std::string to_string() const override {
    std::string result {};
    for (const auto& path_name : namespace_path) {
      result += path_name;
      result += "::";
    }
    result += name;
    return result;
  }
};

// SEMANTIC (ANALYZER) TYPES --------------------------------------------------
//
// After parsing, the analyzer converts syntactic types into semantic ones to determine the validity of names, members, and such. This system uses interning
// to possibly increase performance—each type seen in code is assigned a TypeId (std::uint32_t wrapper), so equality is just integer comparison.
//
// Unlike the shared_ptr weirdness of SyntacticType, SemanticType is a variant of Named, TypeParam, Optional, Function, and Applied. Most of these classes are
// exactly the same as their syntactic counterparts, but instead of storing a SyntacticTypePtr, they store a TypeId.
//
// All types are stored in the type arena, which maintains a vector for storage and an unordered_set for interning. Types are accessed via
// TypeId (by index in the vector) rather than pointers/references since the vector can reallocate when resized. Interning is done by storing TypeId indices
// in the set, whose transparent hash/equality functors dereference back into the storage vector. Finally, each type lives in exactly one place (the vector)
// and is never copied for interning.

/**
 * Wrapper around @c std::uint32_t for type arena access.
 */
export struct TypeId {
  std::uint32_t value {};

  static constexpr std::uint32_t INVALID {std::numeric_limits<std::uint32_t>::max()};

  constexpr TypeId() : value {INVALID} {}
  constexpr explicit TypeId(std::uint32_t value) : value {value} {}

  constexpr bool operator==(const TypeId& other) const { return value == other.value; }
  constexpr bool operator!=(const TypeId& other) const { return value != other.value; }
  constexpr explicit operator bool() const { return value != INVALID; }
};

export struct Named {
  // For hashing and error messages.
  std::string name {};
  bool operator==(const Named& other) const = default;
};

export struct TypeParam {
  int index {};
  std::string host_name {}; // Just for hashing.
  bool operator==(const TypeParam& other) const = default;
};

export struct Optional {
  TypeId inner;
  bool operator==(const Optional& other) const = default;
};

export struct Function {
  std::vector<TypeId> params {};
  TypeId return_type;
  bool operator==(const Function& other) const = default;
};

export struct OverloadSet {
  std::string name {};              // For hashing.
  std::vector<TypeId> overloads {}; // Should only hold Function TypeIds. DO NOT MUTATE! It would throw off interning.

  [[nodiscard]] bool has(const TypeId signature) const {
    return std::ranges::any_of(overloads, [&](const TypeId& id) { return id == signature; });
  }

  void add(const TypeId signature) {
    // We're just going to hope very optimistically (and nervously) that a Function is passed.
    overloads.emplace_back(signature);
  }

  bool operator==(const OverloadSet& other) const = default;
};

export struct Applied {
  TypeId base;
  std::vector<TypeId> args {};
  bool operator==(const Applied& other) const = default;
};

export using SemanticType = std::variant<Named, TypeParam, Optional, Function, OverloadSet, Applied>;

// Hashing functions for SemanticType
template <>
struct std::hash<TypeId> {
  std::size_t operator()(const TypeId& id) const noexcept {
    return std::hash<std::uint32_t> {}(id.value);
  }
};

namespace {
  void hash_combine(std::size_t& seed, std::size_t h) noexcept {
    seed ^= h + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
  }

  template <class T>
  void hash_combine(std::size_t& seed, const T& v) noexcept {
    hash_combine(seed, std::hash<T> {}(v));
  }

  template <class T>
  std::size_t hash_vec(const std::vector<T>& v) noexcept {
    std::size_t seed {0};
    hash_combine(seed, v.size());
    for (auto& x : v) hash_combine(seed, x);
    return seed;
  }

  std::size_t hash_named(const Named& t) noexcept {
    std::size_t seed {0};
    hash_combine(seed, 1u);
    hash_combine(seed, t.name);
    return seed;
  }

  std::size_t hash_typeparam(const TypeParam& t) noexcept {
    std::size_t seed {0};
    hash_combine(seed, 2u);
    hash_combine(seed, t.index);
    hash_combine(seed, t.host_name);
    return seed;
  }

  std::size_t hash_optional(const Optional& t) noexcept {
    std::size_t seed {0};
    hash_combine(seed, 3u);
    hash_combine(seed, t.inner);
    return seed;
  }

  std::size_t hash_function(const Function& t) noexcept {
    std::size_t seed {0};
    hash_combine(seed, 4u);
    hash_combine(seed, hash_vec(t.params));
    hash_combine(seed, t.return_type);
    return seed;
  }

  std::size_t hash_overload_set(const OverloadSet& t) noexcept {
    std::size_t seed {0};
    hash_combine(seed, 5u);
    hash_combine(seed, t.name);
    hash_combine(seed, hash_vec(t.overloads));
    return seed;
  }

  std::size_t hash_applied(const Applied& t) noexcept {
    std::size_t seed {0};
    hash_combine(seed, 6u);
    hash_combine(seed, t.base);
    hash_combine(seed, hash_vec(t.args));
    return seed;
  }

  std::size_t hash_semantic_type(const SemanticType& t) noexcept {
    return std::visit(
      []<typename T>(T&& k) -> std::size_t {
        using A = std::decay_t<T>;
        if constexpr (std::is_same_v<A, Named>) return hash_named(k);
        else if constexpr (std::is_same_v<A, TypeParam>) return hash_typeparam(k);
        else if constexpr (std::is_same_v<A, Optional>) return hash_optional(k);
        else if constexpr (std::is_same_v<A, Function>) return hash_function(k);
        else if constexpr (std::is_same_v<A, OverloadSet>) return hash_overload_set(k);
        else if constexpr (std::is_same_v<A, Applied>) return hash_applied(k);
        else static_assert(false, "SemanticType visitor isn't exhaustive!");
      }, t
    );
  }

  // Hash and equality functors for interning by TypeId index. They dereference into the arena's type vector, so the type lives in one place and never needs
  // to be copied for interning. TypeIds (indices) are stored instead of pointers or refs, because a vector resize won't invalidate them.
  struct ArenaTypeHash {
    // ReSharper disable once CppInconsistentNaming; is_transparent has to be written this way.
    using is_transparent = void;
    const std::vector<SemanticType>* types {};

    std::size_t operator()(const TypeId id) const noexcept { return hash_semantic_type((*types)[id.value]); }
    std::size_t operator()(const SemanticType& t) const noexcept { return hash_semantic_type(t); }
  };

  struct ArenaTypeEq {
    // ReSharper disable once CppInconsistentNaming; is_transparent has to be written this way.
    using is_transparent = void;
    const std::vector<SemanticType>* types {};

    bool operator()(const TypeId a, const TypeId b) const { return (*types)[a.value] == (*types)[b.value]; }
    bool operator()(const TypeId a, const SemanticType& b) const { return (*types)[a.value] == b; }
    bool operator()(const SemanticType& a, const TypeId b) const { return a == (*types)[b.value]; }
  };
}

/**
 * An lvalue. Stores a bool @c is_mutable and a Type ID @c declared_type.
 * Its type may be @c INVALID if an error occurs in the user's code (or Flicker's code, but... you know what I mean).
 */
export struct ObjectSymbol {
  bool is_mutable {false};
  TypeId declared_type {};
};

export struct SymbolTable;

export class Searchable {
  public:
  virtual ~Searchable() = default;

  [[nodiscard]] virtual std::optional<TypeId> find_type(const std::string& name) const = 0;
  [[nodiscard]] virtual std::optional<ObjectSymbol> find_object(const std::string& name) const = 0;
  [[nodiscard]] virtual std::optional<std::shared_ptr<SymbolTable>> find_namespace(const std::string& name) const = 0;
};

export struct SymbolTable : Searchable {
  std::unordered_map<std::string, ObjectSymbol> objects {};
  std::unordered_map<std::string, TypeId> types {};
  std::unordered_map<std::string, std::shared_ptr<SymbolTable>> namespaces {};

  [[nodiscard]] std::optional<ObjectSymbol> find_object(const std::string& name) const override {
    const auto it {objects.find(name)};
    if (it != objects.end()) return it->second;
    return std::nullopt;
  }

  [[nodiscard]] std::optional<TypeId> find_type(const std::string& name) const override {
    const auto it {types.find(name)};
    if (it != types.end()) return it->second;
    return std::nullopt;
  }

  [[nodiscard]] std::optional<std::shared_ptr<SymbolTable>> find_namespace(const std::string& name) const override {
    const auto it {namespaces.find(name)};
    if (it != namespaces.end()) return it->second;
    return std::nullopt;
  }
};

export using Namespace = std::shared_ptr<SymbolTable>;

export enum class Variance { INVARIANT, CONTRAVARIANT, COVARIANT };

namespace {
  struct TypeDefinition {
    SymbolTable symbols {};
    std::vector<TypeId> constructor {};
    std::vector<TypeId> supertypes {};
    std::vector<Variance> variances {};
  };
}

/**
 * The location where the compiler's (semantic) types are stored. Consists of a vector of type objects, accessible with @c at(),
 * and an @c unordered_set for interning, so type equality can be determined cheaply by ID.
 *
 * Because the data type for storage is a vector, references and pointers are not stable (all will be invalidated on resize),
 * so access is done with a Type ID (@c std::uint32_t wrapper).
 */
export class TypeArena {
  std::vector<SemanticType> types_ {};
  std::unordered_set<TypeId, ArenaTypeHash, ArenaTypeEq> interned_;

  std::vector<TypeDefinition> definitions_ {};

  TypeId top_type_ {};
  TypeId bottom_type_ {};

  [[nodiscard]] const SemanticType& at_(TypeId id) const {
    return types_[id.value];
  }

  /**
   * @brief Exposed publicly through @c substitute_type_params().
   */
  template <typename Intern>
  static TypeId substitute_(const TypeArena*& arena, TypeId id, const std::string& host, const std::vector<TypeId>& args, Intern& intern) {
    if (!id) return id;
    const SemanticType type {arena->at_(id)};
    if (const auto* param {std::get_if<TypeParam>(&type)}) {
      if (param->host_name == host && param->index >= 0 && static_cast<std::size_t>(param->index) < args.size()) return args[param->index];
      return id;
    }

    SemanticType replacement {type};
    if (auto* optional {std::get_if<Optional>(&replacement)}) optional->inner = substitute_(arena, optional->inner, host, args, intern);
    else if (auto* applied {std::get_if<Applied>(&replacement)}) {
      applied->base = substitute_(arena, applied->base, host, args, intern);
      for (auto& arg : applied->args) arg = substitute_(arena, arg, host, args, intern);
    } else if (auto* function {std::get_if<Function>(&replacement)}) {
      for (auto& param : function->params) param = substitute_(arena, param, host, args, intern);
      function->return_type = substitute_(arena, function->return_type, host, args, intern);
    } else return id;
    return replacement == type ? id : intern(std::move(replacement));
  }

  public:
  TypeArena() : interned_(TYPE_ARENA_RESERVE_SIZE, ArenaTypeHash {&types_}, ArenaTypeEq {&types_}) {
    types_.reserve(TYPE_ARENA_RESERVE_SIZE);
    definitions_.reserve(TYPE_ARENA_RESERVE_SIZE);
  }

  void set_top_bottom_types(TypeId top, TypeId bottom) {
    top_type_    = top;
    bottom_type_ = bottom;
  }

  TypeId new_named(std::string&& name) {
    return add(Named {std::move(name)});
  }

  /**
   * Adds a type to the arena if it does not already exist, and creates its @c TypeDefinition.
   * @param t Type object to put into the arena
   * @return The ID of @p t for future lookup
   */
  TypeId add(SemanticType&& t) {
    // Check by value with transparent lookup—no copy needed!
    if (const auto existing {interned_.find(t)}; existing != interned_.end()) return *existing;

    // Not interned, so put it in the vector and intern the index.
    types_.emplace_back(std::move(t));
    const TypeId id {static_cast<std::uint32_t>(types_.size() - 1)};
    interned_.insert(id);

    // And finally, create its definition.
    definitions_.emplace_back();
    return id;
  }

  /**
   * Assumes a type exists and returns its struct/object.
   * @param id ID to search for
   * @return Type information for the ID given
   * @throw std::runtime_error Type is invalid
   */
  [[nodiscard]] const SemanticType& at(TypeId id) const {
    if (!id) throw std::runtime_error("Invalid type ID in at()");
    return at_(id);
  }

  /**
   * Returns the type of a class member.
   * @param id Class holding the member
   * @param member_name Name of the object in the class's symbol table
   * @return @c std::nullopt if an error needs to be handled (class or member doesn't exist), and a @c TypeId —which could be invalid in the case of an error
   *         that's already been handled—otherwise
   */
  [[nodiscard]] std::optional<TypeId> member_type(TypeId id, const std::string& member_name) const {
    if (!id) return std::nullopt;
    const SymbolTable& symbols {definitions_[id.value].symbols};
    const auto it {symbols.find_object(member_name)};
    if (!it) return std::nullopt;
    return it->declared_type;
  }

  /**
   * Gives a class member a new type, not altering its mutability. For method overloading.
   * @param id Class holding the member to edit
   * @param member_name Name of the member being edited
   * @param new_type New type to assign to the member
   */
  void edit_member_type(TypeId id, const std::string& member_name, TypeId new_type) {
    if (!id) return;
    SymbolTable& symbols {definitions_[id.value].symbols};
    const auto it {symbols.objects.find(member_name)};
    if (it == symbols.objects.end()) return;
    it->second.declared_type = new_type;
  }

  /**
   * Defines supertypes for a type definition.
   * Why do we call it inheritance in programming? You're only supposed to inherit things when the ancestor dies in real life. I don't get it.
   * As the usage of the word "define" suggests, this should only be called once per type, because it overwrites the supertype vector.
   * @param id Type ID to add @p supertypes to
   * @param supertypes Supertypes to add to the definition at @p id
   */
  void define_supertypes(TypeId id, std::vector<TypeId>&& supertypes) {
    if (id) definitions_[id.value].supertypes = std::move(supertypes);
  }

  /**
   * Adds a supertype to a type definition unless it's already present.
   * @param id Type ID to add @p super to
   * @param super Supertype to add to the definition at @p id
   */
  void add_supertype(TypeId id, TypeId super) {
    if (id && super)
      if (!std::ranges::contains(definitions_[id.value].supertypes, super))
        definitions_[id.value].supertypes.emplace_back(super);
  }

  /**
   * Checks whether a type contains a type parameter, like T in List of T.
   * Looks inside optional types, applied types, and function types—but not named types or overload sets.
   * @param id Type to check; an invalid ID is treated as having no type parameter
   * @return Whether a type parameter was found
   */
  [[nodiscard]] bool contains_type_param(TypeId id) const {
    if (!id) return false;
    const auto& type {at_(id)};
    if (std::holds_alternative<TypeParam>(type)) return true;
    if (const auto* optional {std::get_if<Optional>(&type)}) return contains_type_param(optional->inner);
    if (const auto* applied {std::get_if<Applied>(&type)})
      return contains_type_param(applied->base) || std::ranges::any_of(applied->args, [this](TypeId arg) { return contains_type_param(arg); });
    if (const auto* function {std::get_if<Function>(&type)})
      return contains_type_param(function->return_type) || std::ranges::any_of(function->params, [this](TypeId param) { return contains_type_param(param); });
    return false;
  }

  /**
   * Fills in one class's type parameters throughout a type. For example, replacing T with Number turns List of T into List of Number.
   * Parameters from other classes, or without a corresponding argument, are left alone. New types are added to this arena as needed.
   * @param id Type to fill in; an invalid ID is returned unchanged
   * @param host Name of the class whose parameters should be replaced
   * @param args Arguments in the same order as the class's type parameters
   * @return The filled-in type's ID
   */
  TypeId substitute_type_params(TypeId id, const std::string& host, const std::vector<TypeId>& args) {
    const TypeArena* arena {this};
    auto intern = [this](SemanticType&& type) { return add(std::move(type)); };
    return substitute_(arena, id, host, args, intern);
  }

  /**
   * Checks whether one type is a supertype of another, and finds the distance between them.
   * @param test Class that may be a subtype
   * @param possible_supertype Class that may be its supertype
   * @return @c std::nullopt if @p possible_supertype isn't a supertype of @p test, otherwise an int, the distance in the type hierarchy between the two
   */
  [[nodiscard]] std::optional<int> is_supertype(TypeId test, TypeId possible_supertype) const {
    using Pair = std::pair<TypeId, TypeId>;
    std::vector<Pair> active {};
    std::unique_ptr<TypeArena> scratch {};
    auto arena {this};

    const auto intern = [&](SemanticType&& replacement) -> TypeId {
      // The filled-in type might be new. Make an arena copy only when needed and add the new type there, so this query doesn't change the original arena.
      // Consider: it makes a copy even if the type is already in the arena.
      if (!scratch) {
        scratch               = std::make_unique<TypeArena>();
        scratch->types_       = types_;
        scratch->definitions_ = definitions_;
        for (std::uint32_t i {0}; i < scratch->types_.size(); ++i) scratch->interned_.insert(TypeId {i});
        arena = scratch.get();
      }

      return scratch->add(std::move(replacement));
    };

    // The main logic of supertype checking is all handled in here; what is_supertype() was formerly is now contained in this lambda.
    // Self is this function (for recursion).
    const auto check = [this, &arena, &active, &intern](auto&& self, TypeId from, TypeId target) -> std::optional<int> {
      if (!from || !target) return std::nullopt;
      if (from == target) return 0;
      const Pair pair {from, target};
      // Checking optionals or type arguments can lead to recursive cycles, but this prevents that.
      if (std::ranges::contains(active, pair)) return std::nullopt;
      active.emplace_back(pair);

      std::optional<int> best {};
      struct Entry {
        TypeId id {};
        int distance {};
        std::vector<TypeId> bases {};
      };

      std::vector<Entry> queue {{from, 0, {}}};
      std::unordered_set<TypeId> visited {};
      const SemanticType target_type {arena->at_(target)};

      // Visit parents breadth-first to keep the smallest distance. This handles rules other than basic supertypes:
      // - Optionals (Number -> Number?)
      // - Applied types with variance (List of Number -> Sequence of Number)
      // - Bottom type (Nothing) to any other type
      for (std::size_t i {0}; i < queue.size(); ++i) {
        auto [candidate, distance, bases] {queue[i]};
        if (!candidate || !visited.insert(candidate).second) continue;
        if (best && distance >= best.value()) continue;
        const SemanticType type {arena->at_(candidate)};
        // Helper function to keep track of the shortest path.
        const auto consider = [&](int extra) {
          const int total {distance + extra};
          if (!best || total < best.value()) best = total;
        };
        if (candidate == target) consider(0);

        // The bottom type (Nothing) is a subtype of anything.
        if (bottom_type_ == candidate) consider(1);

        // Compare the types inside the optionals. If only the target is optional, compare against what's inside it as a shortcut of sorts.
        if (const auto* target_optional {std::get_if<Optional>(&target_type)}) {
          if (const auto* optional {std::get_if<Optional>(&type)}) {
            if (const auto result {self(self, optional->inner, target_optional->inner)}) consider(*result);
          } else if (const auto result {self(self, candidate, target_optional->inner)}) consider(*result + 1);
        }

        if (const auto* applied {std::get_if<Applied>(&type)}) {
          if (const auto* target_applied {std::get_if<Applied>(&target_type)}; target_applied && applied->base == target_applied->base) {
            // Variance checking.
            const auto base {std::get<Named>(arena->at_(applied->base))};
            const auto variance_list {definitions_[applied->base.value].variances};
            bool is_match {applied->args.size() == target_applied->args.size()};
            for (std::size_t j {0}; is_match && j < applied->args.size(); ++j) {
              if (variance_list[j] == Variance::INVARIANT) is_match = applied->args[j] == target_applied->args[j];
              else if (variance_list[j] == Variance::COVARIANT) is_match = self(self, applied->args[j], target_applied->args[j]).has_value();
              else is_match                                              = self(self, target_applied->args[j], applied->args[j]).has_value();
            }
            if (is_match) consider(1);
          }

          // Applied types match their plain base, which is really just for each-statements—checking if the iterator is a Sequence.
          if (applied->base == target) consider(0);
          // And avoid following bases more than once.
          if (!std::ranges::contains(bases, applied->base)) {
            bases.emplace_back(applied->base);
            const auto parents {arena->definitions_[applied->base.value].supertypes};
            const auto host {std::get<Named>(arena->at_(applied->base)).name};
            for (TypeId super : parents) {
              if (!super) continue;
              super = substitute_(arena, super, host, applied->args, intern);
              queue.push_back({super, distance + 1, bases});
            }
          }
        }

        // All special rules have been handled. The last step is to check the definition table to see if it has a basic supertype connection.
        const auto parents {arena->definitions_[candidate.value].supertypes};
        for (const TypeId super : parents)
          if (super && !arena->contains_type_param(super)) queue.push_back({super, distance + 1, bases});
      }

      active.pop_back();
      return best;
    };

    return check(check, test, possible_supertype);
  }

  int get_type_param_arity(TypeId id) const {
    if (!id) throw std::runtime_error("get_type_param_arity() called on invalid type");
    return static_cast<int>(definitions_[id.value].variances.size());
  }

  void define_variances(TypeId id, std::vector<Variance> variances) {
    if (!id) throw std::runtime_error("define_variances() called on invalid type");
    definitions_[id.value].variances = std::move(variances);
  }

  void define_constructor(TypeId id, std::vector<TypeId> params) {
    if (!id) throw std::runtime_error("define_constructor() called on invalid type");
    definitions_[id.value].constructor = std::move(params);
  }

  // Mutable constructor.
  std::vector<TypeId>& get_constructor(TypeId id) {
    if (!id) throw std::runtime_error("get_constructor() called on invalid type");
    return definitions_[id.value].constructor;
  }

  void add_members(TypeId id, std::unordered_map<std::string, ObjectSymbol>&& objects, std::unordered_map<std::string, TypeId>&& types) {
    if (!id) throw std::runtime_error("add_members() called on invalid type");
    auto& symbols {definitions_[id.value].symbols};
    symbols.objects.insert(std::begin(objects), std::end(objects));
    symbols.types.insert(std::begin(types), std::end(types));
  }

  [[nodiscard]] std::string to_string(TypeId id) const {
    if (!id) return "<invalid type>";
    return std::visit(
      [this]<typename T>(const T& t) -> std::string {
        using A = std::decay_t<T>;
        if constexpr (std::is_same_v<A, Named>) return t.name;
        else if constexpr (std::is_same_v<A, TypeParam>) return t.host_name + "@" + std::to_string(t.index);
        else if constexpr (std::is_same_v<A, Optional>) return std::string {to_string(t.inner) + "?"};
        else if constexpr (std::is_same_v<A, Function>) {
          std::string result {"("};
          for (std::size_t i {0}; i < t.params.size(); ++i) {
            if (i > 0) result += ", ";
            result += to_string(t.params[i]);
          }
          result += ") -> " + to_string(t.return_type);
          return result;
        } else if constexpr (std::is_same_v<A, OverloadSet>) {
          std::string result {"<fn " + t.name + ", overloading [ "};
          for (std::size_t i {0}; i < t.overloads.size(); ++i) {
            if (i > 0) result += "; ";
            result += to_string(t.overloads[i]);
          }
          return result + " ]>";
        } else if constexpr (std::is_same_v<A, Applied>) {
          std::string result {to_string(t.base) + " of"};
          for (std::size_t i {0}; i < t.args.size(); ++i) {
            result += ' ';
            result += to_string(t.args[i]);
          }
          return result;
        } else static_assert(false, "as_string visitor isn't exhaustive!");
      }, at_(id)
    );
  }

  [[nodiscard]] bool empty() const {
    return types_.empty();
  }
};
