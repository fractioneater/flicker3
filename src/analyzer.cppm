/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

export module analyzer;

import analyzer_host;
import ast;
import diagnostic;
import lexer;
import param;
import type;

import std;

#define VISIT accept(*this)
#define ARENA (host_.type_arena())
#define LAST_SCOPE (scopes_.size() - 1)

struct ScopeFrame {
  /** The symbols (objects, types, and namespaces) defined in the scope. */
  SymbolTable locals {};
  /** Objects, types, and namespaces imported into the scope. These will not be exported, even if their name is requested to be. */
  SymbolTable imports {};
  /**
   * Arena ID for the current class, if the scope is for a class instead of a block.
   * Use @c current_class() to get the ID of the innermost class (or @c std::nullopt if there is no class in scope).
   */
  std::optional<TypeId> class_id {};
};

// These two types of context frames (loop and function) don't define any identifiers, so they can be separated from the symbol table stack.
// Any scope that does define identifiers must be consolidated into ScopeFrame. RIP ClassFrame.

struct LoopFrame {
  bool labeled {};
  std::string_view label {};

  explicit LoopFrame(const Token* token) : labeled {token != nullptr}, label {token ? token->src_string : ""} {}
};

struct FunctionFrame {
  /**
   * Used to check return statements against the function's return type and infer the return type from returns.
   * @c Token* points to the keyword "return," so if the value isn't @c core_types().unit_t, the token plus one should be the start of the value expr.
   * It is possible for the type to be invalid, but only in the case where a return value is not inferrable.
   */
  std::vector<std::pair<TypeId, const Token*>> returns {};
};

enum class SymbolKind { OBJECT, TYPE, NAMESPACE };

// Tiny interface for some fun exceptions.
enum class ExceptionKind { REDECLARED_NAME, SHADOWED_NAME };

struct AnalyzerException : std::exception {
  ExceptionKind kind;
  explicit AnalyzerException(ExceptionKind k) : kind {k} {}
};

export class Analyzer : public StmtVisitorVoid, public ExprVisitorVoid, Searchable {
  // Interface to connect the Analyzer to the ModuleLoader that created it.
  AnalyzerHost& host_;

  // Errors/warnings/notes.
  std::vector<Diagnostic> diagnostics_ {};

  // CONTEXT --------------------------------------------------
  // Scopes for symbol tables. Workaround to avoid 2 global scopes: program block node is parsed as its statements.
  std::vector<ScopeFrame> scopes_ {{}};
  // Loop contexts (for labels).
  std::vector<LoopFrame> loops_ {};
  // Function contexts (for return types).
  std::vector<FunctionFrame> functions_ {};

  void report_error(
    const std::string& message, const Token* error_token, Diagnostic::Severity severity = Diagnostic::ERROR, const Diagnostic* context = nullptr
  ) {
    if (error_token)
      diagnostics_.emplace_back(message, error_token->start_offset, severity, context);
    else
      diagnostics_.emplace_back(message, severity, context);
  }

  /**
   * Searches symbol tables, traversing outward, throwing an error if a name is redeclared and producing a warning if a name is shadowed.
   * @param kind What's being searched for: object, type, or namespace
   * @param name Name to check for duplicates of
   * @param target_scope ID in the scopes vector of the innermost scope to be searched
   */
  void check_duplicate_name(SymbolKind kind, const std::string& name, std::size_t target_scope) const {
    for (std::size_t i {target_scope + 1}; i-- > 0;) {
      const auto& scope {scopes_[i]};
      bool contains {};
      switch (kind) {
        case SymbolKind::OBJECT: contains = scope.locals.objects.contains(name) || scope.imports.objects.contains(name);
          break;
        case SymbolKind::TYPE: contains = scope.locals.types.contains(name) || scope.imports.types.contains(name);
          break;
        case SymbolKind::NAMESPACE: contains = scope.locals.namespaces.contains(name) || scope.imports.namespaces.contains(name);
          break;
      }
      if (contains) throw AnalyzerException {i == target_scope ? ExceptionKind::REDECLARED_NAME : ExceptionKind::SHADOWED_NAME};
    }
  }

  /**
   * Checks for duplicate names, handles error reporting, and calls a lambda to create symbol table entries.
   * @tparam Action Lambda type for @p action
   * @param kind For error reporting: whether an object, type, or namespace is being added
   * @param token Token for error location
   * @param name Symbol name to add (could be different from the token source string)
   * @param target Scope ID in @c scopes_
   * @param action Lambda containing the @c try_emplace() into the symbol table
   * @param imported Whether this is an import or local var
   */
  template <typename Action>
  void symbol_table_add(SymbolKind kind, const Token* token, const std::string& name, std::size_t target, Action action, bool imported = false) {
    try {
      check_duplicate_name(kind, name, target);
    } catch (const AnalyzerException& e) {
      const char* noun {};
      switch (kind) {
        case SymbolKind::OBJECT: noun = "an object";
          break;
        case SymbolKind::TYPE: noun = "a type";
          break;
        case SymbolKind::NAMESPACE: noun = "a namespace";
          break;
      }
      const bool redeclared {e.kind == ExceptionKind::REDECLARED_NAME};
      const std::string subject {imported ? std::format("Import '{}'", name) : "Name"};
      const std::string message {
        std::format(
          "{} {} {} declaration {}", subject,
          redeclared ? "conflicts with" : "shadows", noun,
          redeclared ? "in this scope" : "from another scope"
        )
      };
      const Diagnostic tip {"Use '->' to create an import alias: using \"...\" for a -> b", Diagnostic::NOTE};
      report_error(message, token, redeclared ? Diagnostic::ERROR : Diagnostic::WARNING, imported ? &tip : nullptr);
      if (redeclared) return;
    }
    action();
  }

  void add_object_safe(const Token* token, ObjectSymbol symbol, std::optional<std::size_t> scope = std::nullopt) {
    const std::size_t target {scope.value_or(LAST_SCOPE)};
    const std::string name {token->src_string};
    symbol_table_add(SymbolKind::OBJECT, token, name, target, [&] { scopes_[target].locals.objects.try_emplace(name, symbol); });
  }

  void add_type_safe(const Token* token, TypeId type, std::optional<std::size_t> scope = std::nullopt) {
    const std::size_t target {scope.value_or(LAST_SCOPE)};
    const std::string name {token->src_string};
    symbol_table_add(SymbolKind::TYPE, token, name, target, [&] { scopes_[target].locals.types.try_emplace(name, type); });
  }

  void add_namespace_safe(const Token* token, const Namespace& ns, const std::optional<std::string>& name = std::nullopt) {
    const std::string actual_name {name.value_or(std::string {token->src_string})};
    const std::size_t target {LAST_SCOPE};
    symbol_table_add(SymbolKind::NAMESPACE, token, actual_name, target, [&] { scopes_[target].locals.namespaces.try_emplace(actual_name, ns); });
  }

  void import_object_safe(const Token* token, const std::string& name, ObjectSymbol symbol) {
    const std::size_t target {LAST_SCOPE};
    symbol_table_add(SymbolKind::OBJECT, token, name, target, [&] { scopes_[target].imports.objects.try_emplace(name, symbol); }, true);
  }

  void import_type_safe(const Token* token, const std::string& name, TypeId type) {
    const std::size_t target {LAST_SCOPE};
    symbol_table_add(SymbolKind::TYPE, token, name, target, [&] { scopes_[target].imports.types.try_emplace(name, type); }, true);
  }

  void import_namespace_safe(const Token* token, const std::string& name, Namespace ns) {
    const std::size_t target {LAST_SCOPE};
    symbol_table_add(SymbolKind::NAMESPACE, token, name, target, [&] { scopes_[target].imports.namespaces.try_emplace(name, std::move(ns)); }, true);
  }

  // Statements --------------------------------------------------

  void visit_program_stmt(const Statements::Program& stmt) override {
    // Scope is already created!
    for (const auto& s : stmt.items) s->VISIT;
  }

  void visit_block_stmt(const Statements::Block& stmt) override {
    begin_scope();
    for (const auto& s : stmt.statements) s->VISIT;
    end_scope();
  }

  void visit_expression_stmt(const Statements::Expression& stmt) override {
    stmt.expression->VISIT;
  }

  void visit_variable_stmt(const Statements::Variable& stmt) override {
    const std::optional declared_type {stmt.type ? resolve_syntactic_type(stmt.type) : std::optional<TypeId> {}};
    if (stmt.initializer) {
      stmt.initializer->VISIT;
      if (stmt.initializer->type && declared_type.has_value()) {
        const auto super_dist {ARENA.is_supertype(stmt.initializer->type, *declared_type)};
        if (!super_dist.has_value())
          report_error("Value type does not match annotation", stmt.identifier + 2);
        else if (*super_dist == 0 && declared_type != host_.core_types().nothing_opt_t) // Nothing? is special because it can only hold nil.
          report_error("Unnecessary type annotation", stmt.identifier + 2, Diagnostic::NOTE);
      } else if (!(stmt.initializer->type || declared_type.has_value())) {
        report_error("Not enough type information to declare variable", stmt.identifier);
      }
    }

    if (const TypeId type {declared_type.value_or(stmt.initializer->type)})
      add_object_safe(stmt.identifier, {stmt.is_mutable, type});
  }

  struct OverloadResult {
    enum class Kind { CREATE, UPDATE, ALREADY_HANDLED };

    Kind kind {Kind::ALREADY_HANDLED};
    TypeId new_type {};
  };

  OverloadResult overload(const Token* identifier, TypeId sig_id, const std::string& name, std::optional<TypeId> existing_type) {
    // Lots of work just for a little overloading.
    if (existing_type) {                        // If there's an object with this name...
      if (const TypeId type {*existing_type}) { // And its type is valid...
        const SemanticType& it {ARENA.at(type)};
        if (std::holds_alternative<OverloadSet>(it)) {
          // Symbol found and is an overload.
          const OverloadSet& current {std::get<OverloadSet>(it)};
          if (current.has(sig_id)) {
            report_error("A function with this signature has already been declared in this scope", identifier);
          } else {
            OverloadSet updated {current};
            updated.add(sig_id);
            const TypeId new_set {ARENA.add(std::move(updated))};
            return {OverloadResult::Kind::UPDATE, new_set};
          }
        } else {
          // If it's defined as something other than an overload, give an error through this centralized function.
          // Note that this doesn't actually add anything (because the lambda is empty).
          symbol_table_add(SymbolKind::OBJECT, identifier, name, LAST_SCOPE, [] {});
        }
        return {OverloadResult::Kind::ALREADY_HANDLED, {}};
      }
    }
    return {OverloadResult::Kind::CREATE};
  }

  void visit_function_stmt(const Statements::Function& stmt) override {
    // Define type params.
    begin_scope();
    for (auto param_iter {std::begin(stmt.type_params)}; param_iter != std::end(stmt.type_params); ++param_iter) {
      add_type_safe(
        *param_iter,
        ARENA.add(TypeParam {static_cast<int>(param_iter - std::begin(stmt.type_params)), std::string {stmt.identifier->src_string}})
      );
    }

    // Define regular params.
    std::vector<TypeId> param_types {};
    param_types.reserve(stmt.params.size());
    for (const auto& [identifier, param_type, _] : stmt.params) {
      const TypeId t {resolve_syntactic_type(param_type)};
      param_types.emplace_back(t);
      add_object_safe(identifier, {true, t});
    }

    // Store return type as state.
    // Explicit return types are required. If there's no value given, it must be Unit. This may be invalid if resolve_syntactic_type() encounters an error.
    std::optional return_type {stmt.return_type ? resolve_syntactic_type(stmt.return_type) : host_.core_types().unit_t};
    if (return_type.has_value() && !return_type) return_type = std::nullopt;
    // And now return_type is either an actual type (could be Unit) or std::nullopt if an error was found.

    // Define the function signature and attempt to overload it.
    const Function signature {param_types, return_type.value_or(host_.core_types().unit_t)};
    const TypeId sig_id {ARENA.add(signature)};
    const std::string name {stmt.identifier->src_string};
    const auto found {find_object(name)};
    const auto [result, new_type] {overload(stmt.identifier, sig_id, name, found ? found->declared_type : std::optional<TypeId> {})};
    if (result == OverloadResult::Kind::UPDATE) {
      if (!edit_object_type(name, new_type))
        report_error("Cannot overload imported function", stmt.identifier);
    } else if (result == OverloadResult::Kind::CREATE) {
      // Symbol does not exist; create a new overload set.
      add_object_safe(
        stmt.identifier,
        {false, ARENA.add(OverloadSet {name, {sig_id}})}, LAST_SCOPE - 1
      );
    }

    functions_.emplace_back();
    // Function body
    stmt.body->VISIT;
    for (const auto& [ret , where] : functions_.back().returns) {
      if (return_type.has_value() && ret && ret != return_type)
        report_error("Return type mismatch", where + 1);
    }

    // TODO: Error if there's a control path that doesn't return a value.

    // Leave params and function scopes.
    functions_.pop_back();
    end_scope();
  }

  void visit_method_stmt(const Statements::Method& stmt) override {
    // See visit_function_stmt() for more explanation of what's going on here.
    begin_scope();

    std::vector<TypeId> param_types {};
    for (const auto& [identifier, param_type, _] : stmt.params) {
      const TypeId t {resolve_syntactic_type(param_type)};
      param_types.emplace_back(t);
      add_object_safe(identifier, {true, t});
    }

    std::optional return_type {stmt.return_type ? resolve_syntactic_type(stmt.return_type) : std::optional<TypeId> {std::nullopt}};
    if (return_type.has_value() && !return_type.value()) return_type = std::nullopt;

    functions_.emplace_back();
    stmt.body->VISIT;
    for (const auto& [ret , where] : functions_.back().returns) {
      if (return_type.has_value() && ret && ret != return_type)
        report_error("Return type mismatch", where + 1);
    }

    // Just like in function(), implicit return types are not allowed (unless it's Unit).
    if (!return_type) return_type = host_.core_types().unit_t;
    // TODO: Error if a control flow path doesn't return a value

    functions_.pop_back();
    end_scope();

    const Function sig {param_types, return_type.value_or(host_.core_types().unit_t)};

    // Just a little checking to make sure this method is allowed.
    const auto [is_method, rule_param_count, rule_return_type, rule_name] {METHOD_RULES[stmt.identifier->type]};
    if (is_method) {
      // Param checking
      if (rule_param_count == MethodRule::ParamCount::NONE && !sig.params.empty())
        report_error("Method cannot take any parameters", stmt.params.front().identifier);
      else if (rule_param_count == MethodRule::ParamCount::ONE && sig.params.size() != 1)
        report_error("Method must take exactly one parameter", stmt.identifier);
      else if (rule_param_count == MethodRule::ParamCount::COULD_BE_NONE_OR_ONE && sig.params.size() > 1)
        report_error("Method cannot take more than one parameter", stmt.identifier);
      // Return checking
      if (rule_return_type == MethodRule::ReturnRestriction::BOOL && sig.return_type != host_.core_types().bool_t)
        report_error("Method must return a Bool", stmt.identifier);
      else if (rule_return_type == MethodRule::ReturnRestriction::THIS && sig.return_type != *current_class())
        report_error(std::format("Method must return the current class type ('{}')", ARENA.to_string(*current_class())), stmt.identifier);
    } else return;

    const TypeId sig_id {ARENA.add(sig)};
    const auto [result, new_type] {overload(stmt.identifier, sig_id, rule_name, ARENA.member_type(*current_class(), rule_name))};

    if (result == OverloadResult::Kind::UPDATE) {
      ARENA.edit_member_type(*current_class(), rule_name, new_type);
    } else if (result == OverloadResult::Kind::CREATE) {
      // Doesn't exist yet. Create a temporary scope, then put it into the class.
      begin_scope();
      add_object_safe(stmt.identifier, {false, ARENA.add(OverloadSet {rule_name, {sig_id}})});
      store_scope_as_members();
    }
  }

  /**
   * Checks that each param is a subtype of what it should be.
   * @param expected Desired/valid parameter signature
   * @param actual Parameter signature given
   * @return How many levels up the type hierarchy the parameters are in total, or @c std::nullopt if an arg isn't a subtype
   */
  [[nodiscard]] std::optional<int> supertype_match(const std::vector<TypeId>& expected, const std::vector<TypeId>& actual) const {
    if (expected.size() != actual.size()) return std::nullopt;
    int levels_removed {0};
    for (int i {0}; i < expected.size(); ++i)
      if (const auto l {ARENA.is_supertype(actual[i], expected[i])})
        levels_removed += l.value();
      else return std::nullopt;
    return levels_removed;
  }

  [[nodiscard]] std::optional<int> args_fit_params(const std::vector<TypeId>& expected, const std::vector<TypeId>& actual) const {
    // TODO: Check type params as well as supertypes.
    return supertype_match(expected, actual);
  }

  /**
   * Scans parameter list options to report the best error possible in case of a mismatch.
   * This function is going to do a lot of work.
   * @param argument_description For the error message "{} has no parameter signatures that match..."
   * @param valid_signatures Everything that could work as a parameter signature—what to check against
   * @param found_signature Signature being checked
   * @param where Token for error reporting location
   * @return The return type of the matching signature, or invalid if it does not exist
   */
  TypeId ensure_matching_args(
    std::string_view argument_description, const std::vector<Function>& valid_signatures, const std::vector<TypeId>& found_signature, const Token* where
  ) {
    std::vector<std::pair<Function, std::optional<int>>> matches {};
    // Put each valid signature into here with its relatedness/distance rating (from supertype_match, based on type hierarchy).
    for (const auto& sig : valid_signatures) matches.emplace_back(sig, args_fit_params(sig.params, found_signature));

    // Sort by distance, ascending.
    if (matches.size() > 1)
      std::ranges::sort(
        matches, {}, [](const std::pair<Function, std::optional<int>>& match) {
          return match.second.has_value() ? match.second.value() : std::numeric_limits<int>::max();
        }
      );

    // Make a copy of it to create strings in case of an error.
    std::vector valid_sorted {matches};
    // And take out the ones that don't have the correct number of parameters.
    std::erase_if(matches, [](const auto& match) { return !match.second.has_value(); });

    // General error if-statement with more if-statements inside.
    if (matches.empty() || (matches.size() > 1 && matches.front().second == std::next(matches.begin())->second)) {
      // Create a string representation for error reporting.
      std::vector<std::string> option_strings {};
      for (const auto& sig : valid_sorted | std::views::keys) {
        std::string option_pattern {"("};
        for (int i {0}; i < sig.params.size(); ++i) {
          if (i > 0) option_pattern += ", ";
          option_pattern += ARENA.to_string(sig.params[i]);
        }
        option_pattern += ')';
        option_strings.emplace_back(option_pattern);
      }

      // Individual error cases handled here.
      if (matches.empty()) {
        const Diagnostic context {
          option_strings.empty()
          ? "Possible signatures: none"
          : std::format("Possible signatures: {}", option_strings | std::views::join_with(std::string(", ")) | std::ranges::to<std::string>()),
          Diagnostic::NOTE
        };
        report_error(std::format("{} has no parameter signatures that match these arguments", argument_description), where, Diagnostic::ERROR, &context);
      } else {
        // If two options are equal candidates, there's a problem.
        report_error("Can't determine which signature is being called", where);
      }

      return {};
    }

    return matches.front().first.return_type;
  }

  /**
   * For either a lambda or overloaded function, catch and report errors related to arguments having the wrong type.
   * @param argument_description For error messages "{} does not accept these arguments" and "{} has no parameter signatures that match..."
   * @param id Type ID for the function/overload being called
   * @param arg_types Arguments given
   * @param where Token for error reporting—use an opening parenthesis or bracket
   * @return Return type (for storing in @c expr.type), or invalid if an error happened along the way
   * @throw std::runtime_error Type ID is invalid
   */
  TypeId check_call(std::string_view argument_description, TypeId id, const std::vector<TypeId>& arg_types, const Token* where) {
    if (!id) throw std::runtime_error("Invalid type ID in check_call()");
    const auto obj_type {ARENA.at(id)};

    // If the object is a basic function...
    if (std::holds_alternative<Function>(obj_type)) {
      const auto& [params, return_type] {std::get<Function>(obj_type)};

      // This function, supertype_match, returns a distance number but that doesn't matter unless we have an overload.
      if (args_fit_params(params, arg_types).has_value())
        return return_type;

      report_error(std::format("{} does not accept these arguments", argument_description), where);
      return TypeId {};
    }

    // But chances are, it's not a basic function, it's an overload set.
    if (std::holds_alternative<OverloadSet>(obj_type)) {
      const auto& [name, overloads] {std::get<OverloadSet>(obj_type)};
      std::vector<Function> overload_fns {};
      // Map each overload set into its parameter list.
      std::ranges::transform(
        overloads, std::back_inserter(overload_fns), [this](const TypeId& it) {
          if (!it) return Function {};
          const auto& fn_overload {ARENA.at(it)};
          return std::get<Function>(fn_overload);
        }
      );

      return ensure_matching_args(argument_description, overload_fns, arg_types, where);
    }

    // If it's not an overload or function, it shouldn't be called.
    return TypeId {};
  }

  void visit_class_stmt(const Statements::Class& stmt) override {
    // Create the class type, but we won't define it in the scope yet.
    const TypeId id {ARENA.new_named(std::string {stmt.identifier->src_string}, static_cast<int>(stmt.type_params.size()))};

    const std::size_t class_containing_scope {LAST_SCOPE};
    begin_scope();
    const std::size_t class_scope {LAST_SCOPE};

    // Define type params.
    for (auto param_iter {std::begin(stmt.type_params)}; param_iter != std::end(stmt.type_params); ++param_iter)
      add_type_safe(
        *param_iter,
        ARENA.add(TypeParam {static_cast<int>(param_iter - std::begin(stmt.type_params)), std::string {stmt.identifier->src_string}})
      );

    std::vector<TypeId> params {};
    std::vector<std::pair<const Token*, ObjectSymbol>> ctor_only_params {};
    for (const auto& [identifier, param_type, modifier] : stmt.constructor_params) {
      const TypeId semantic_param_type {resolve_syntactic_type(param_type)};
      params.emplace_back(semantic_param_type);
      if (modifier == Param::NONE) {
        // Put it in the scope that only superclass initializers and init block can access.
        ctor_only_params.emplace_back(identifier, ObjectSymbol {true, semantic_param_type});
      } else {
        // Put it in the class scope as a field.
        add_object_safe(identifier, {modifier == Param::VAR, semantic_param_type});
      }
    }
    ARENA.define_constructor(id, std::move(params));

    // Superclass initializers may use constructor-only params (without var or val prefix), so we open a temporary scope and toss them in.
    begin_scope();
    for (const auto& [token, symbol] : ctor_only_params) add_object_safe(token, symbol);
    // Find supertypes.
    std::vector<TypeId> supertypes {};
    for (const auto& [where, syntactic_t, args] : stmt.supertypes) {
      for (const auto& arg : args) arg->VISIT;
      if (auto semantic_t {resolve_syntactic_type(syntactic_t)}) {
        // Validate superclass constructor and type params.
        std::vector<TypeId> arg_types(args.size());
        std::ranges::transform(args, std::begin(arg_types), [](const ExprNode& arg) { return arg->type; });
        if (!semantic_t) continue;

        int actual_type_param_count {0};
        const SemanticType* arena_type {&ARENA.at(semantic_t)};
        if (std::holds_alternative<Applied>(*arena_type)) {
          const auto& [base, args_] {std::get<Applied>(*arena_type)};
          actual_type_param_count = static_cast<int>(args_.size());
          arena_type              = &ARENA.at(base);
        }

        if (!std::holds_alternative<Named>(*arena_type)) {
          report_error("Supertype must be a class (a named type)", where);
          continue;
        }

        const auto& [super_name, expected_type_param_count, constructor] {std::get<Named>(*arena_type)};
        // Possible error #1: mismatch in type parameters.
        if (actual_type_param_count != expected_type_param_count) {
          // All this for helpful error messages.
          std::string blah {" of"};
          blah.reserve(2 * expected_type_param_count);
          for (int i {0}; i < expected_type_param_count; ++i) {
            blah += ' ';
            blah += static_cast<char>(65 + i);
          }
          Diagnostic context {
            std::format("Expecting something like this: 'is {}{}'", super_name, expected_type_param_count > 0 ? blah : ""),
            Diagnostic::NOTE
          };
          report_error(
            std::format(
              "Supertype constructor for '{}' requires {} type parameter{} (found {})", super_name, expected_type_param_count,
              expected_type_param_count == 1 ? "" : "s", actual_type_param_count
            ),
            where, Diagnostic::ERROR, &context
          );
        }
        // Possible error #2: mismatch in constructor parameters.
        // Temporary function is constructed but the return value (semantic_t) is ignored—it would be passed back from check_parameter_lists_match
        std::vector valid_signatures {Function {constructor, semantic_t}};
        ensure_matching_args("Superclass constructor", valid_signatures, arg_types, where);

        supertypes.emplace_back(semantic_t);
        // TODO: Add supertype members to class_scope.
      } else report_error(std::format("Unresolved reference to type '{}'", syntactic_t->to_string()), where);
    }
    end_scope(); // End the temp scope for constructor-only params.

    // TODO THIRD: Fix this somehow: Currently, String isn't a subclass of Sequence because it's a subclass of "Sequence of Char" instead.

    // If it doesn't have something else to link it to Any, we'll fix that.
    if (supertypes.empty()) supertypes.emplace_back(host_.core_types().any_t);
    std::vector<TypeId> optional_supertypes {};
    for (const auto super : supertypes) {
      // This will run into duplicates, but add() should ignore them.
      optional_supertypes.emplace_back(ARENA.add(Optional {super}));
    }
    ARENA.define_supertypes(id, std::move(supertypes));
    const TypeId opt_id {ARENA.add(Optional {id})};
    ARENA.define_supertypes(opt_id, std::move(optional_supertypes));
    // Make this a supertype of Nothing.
    ARENA.add_supertype(host_.core_types().nothing_t, id);
    // Nothing? and the class itself need to be a subtype of its optional form.
    ARENA.add_supertype(host_.core_types().nothing_opt_t, opt_id);
    ARENA.add_supertype(id, opt_id);

    // Now it's time to define the class name so it can be used inside itself.
    add_type_safe(stmt.identifier, id);

    // Visit namespace items first—they don't need anything but the constructor to be declared already, but other members rely on them being declared.
    if (!stmt.namespace_items.empty()) {
      begin_scope();
      for (const auto& it : stmt.namespace_items) it->VISIT;
      // Namespace definitions are treated as imports to the class.
      const auto& [o, t, n] {scopes_.back().locals};
      scopes_[class_scope].imports.objects    = o;
      scopes_[class_scope].imports.types      = t;
      scopes_[class_scope].imports.namespaces = n;
      // And then the scope is ended with this, which puts everything into a namespace in the scope outside the class.
      store_scope_as_namespace(class_containing_scope, stmt.identifier);
    }

    scopes_.back().class_id = id; // This marks the start of the region where 'this' is allowed.

    // TODO: Bad to have these sequential.
    // This needs to be inside the class scope to make members accessible in the initializer.
    for (const auto& it : stmt.declarations) it->VISIT;

    // Visit initializer. It can actually be null (as opposed to just Statements::Pass), so it's best to use an if check.
    if (stmt.initializer) {
      // And because nothing inside it needs to be stored, we'll just use a temporary scope.
      begin_scope();
      // Another benefit of this temporary scope: it's simple to throw in the constructor-only parameters to make them accessible here.
      for (const auto& [token, symbol] : ctor_only_params) add_object_safe(token, symbol);
      stmt.initializer->VISIT;
      end_scope();
    }

    // Storing as members will also add any type params and the class's name to the type table, but that's okay, because a class's
    // type table is never used—I think.
    store_scope_as_members(); // End class scope.
    // Yes, this happened above, and now it's happening below. It's because this is the outer scope.
    add_type_safe(stmt.identifier, id);
  }

  void visit_namespace_stmt(const Statements::Namespace& stmt) override {
    begin_scope();
    for (const auto& it : stmt.declarations) it->VISIT;
    store_scope_as_namespace(LAST_SCOPE, stmt.identifier);
  }

  void visit_import_stmt(const Statements::Import& stmt) override {
    const std::string pathname {std::any_cast<std::string>(stmt.path->value)};
    // Calling exports() will load the file, analyze it, and return its exports. It does all the work.
    const auto module {host_.exports(std::string {pathname})};
    if (!module) {
      const Diagnostic context {"Ensure module has no errors and is not trying to import itself", Diagnostic::NOTE};
      report_error(std::format("Failed to load '{}'", pathname), stmt.path, Diagnostic::ERROR, &context);
      return;
    }

    const auto& [name, exports] {*module};

    if (stmt.imports.empty()) {
      // Import all as a namespace.
      const auto& [objects, types, namespaces] {exports};
      begin_scope();
      for (const auto& [name, symbol] : objects)
        import_object_safe(stmt.path, name, symbol);
      for (const auto& [name, type] : types)
        import_type_safe(stmt.path, name, type);
      for (const auto& [name, ns] : namespaces)
        import_namespace_safe(stmt.path, name, ns);
      store_scope_as_namespace(LAST_SCOPE, stmt.path, name);
    } else if (stmt.import_all) {
      // Import all by name.
      // The first (and only) token in stmt.imports is the '.' or '*' character.
      const auto& [objects, types, namespaces] {exports};
      for (const auto& [name, symbol] : objects)
        import_object_safe(stmt.imports.front(), name, symbol);
      for (const auto& [name, type] : types)
        import_type_safe(stmt.imports.front(), name, type);
      for (const auto& [name, ns] : namespaces)
        import_namespace_safe(stmt.imports.front(), name, ns);
    } else {
      // Use the explicit imports list.
      for (const Token* identifier : stmt.imports) {
        const std::string import_name {identifier->src_string};

        const auto o {exports.find_object(import_name)};
        const auto t {exports.find_type(import_name)};
        const auto n {exports.find_namespace(import_name)};

        if (o) import_object_safe(identifier, import_name, *o);
        if (t) import_type_safe(identifier, import_name, *t);
        if (n) import_namespace_safe(identifier, import_name, *n);

        if (!(o || t || n)) report_error(std::format("Module '{}' does not export '{}'", name, import_name), identifier);
      }
    }
  }

  void visit_typealias_stmt(const Statements::Typealias& stmt) override {
    add_type_safe(stmt.identifier, resolve_syntactic_type(stmt.type));
  }

  void visit_if_stmt(const Statements::If& stmt) override {
    stmt.condition->VISIT;
    stmt.then_body->VISIT;
    stmt.else_body->VISIT;
  }

  void visit_while_stmt(const Statements::While& stmt) override {
    stmt.condition->VISIT;
    // Create a loop frame to store the label for scopes inside.
    if (stmt.label && loop_id_with_label(stmt.label))
      report_error("A loop with this label already exists", stmt.label, Diagnostic::WARNING);
    loops_.emplace_back(stmt.label);

    stmt.loop_body->VISIT;
    stmt.around_body->VISIT;

    loops_.pop_back(); // Because the else clause shouldn't have access to the label for break or continue.
    stmt.else_body->VISIT;
  }

  void visit_each_stmt(const Statements::Each& stmt) override {
    // Create a loop frame to store the label for scopes inside.
    if (stmt.label && loop_id_with_label(stmt.label))
      report_error("A loop with this label already exists", stmt.label, Diagnostic::WARNING);
    loops_.emplace_back(stmt.label);

    stmt.iterator->VISIT;
    if (stmt.iterator->type && !ARENA.is_supertype(stmt.iterator->type, host_.core_types().sequence_t))
      report_error(std::format("'{}' is not iterable (is not a subtype of Sequence)", ARENA.to_string(stmt.iterator->type)), stmt.iter_var);
    else return;

    add_object_safe(stmt.iter_var, {false, TypeId {}}); // TODO: Type of the iter var is the type param of iterator.
    if (stmt.index_var) add_object_safe(stmt.index_var, {false, host_.core_types().number_t});

    stmt.loop_body->VISIT;
    stmt.around_body->VISIT;

    loops_.pop_back();
    stmt.else_body->VISIT;
  }

  void visit_for_stmt(const Statements::For& stmt) override {
    stmt.begin->VISIT; // Adds any initialization variables to the scope.

    // These two could happen at the same time as far as I care.
    stmt.condition->VISIT;
    stmt.end->VISIT;

    // Create a loop frame to store the label for scopes inside.
    if (stmt.label && loop_id_with_label(stmt.label))
      report_error("A loop with this label already exists", stmt.label, Diagnostic::WARNING);
    loops_.emplace_back(stmt.label);

    stmt.loop_body->VISIT;
    stmt.around_body->VISIT;

    loops_.pop_back(); // Because the else clause shouldn't have access to the label for break or continue.
    stmt.else_body->VISIT;
  }

  void visit_break_stmt(const Statements::Break& stmt) override { stmt.distance = break_or_continue("Break", stmt.keyword, stmt.label); }
  void visit_continue_stmt(const Statements::Continue& stmt) override { stmt.distance = break_or_continue("Continue", stmt.keyword, stmt.label); }

  void visit_return_stmt(const Statements::Return& stmt) override {
    // Better to show this error first (before any errors inside the value).
    if (functions_.empty())
      report_error("Return statement outside of function", stmt.where);

    if (stmt.value) stmt.value->VISIT;
    if (!functions_.empty())
      functions_.back().returns.emplace_back(stmt.value ? stmt.value->type : host_.core_types().unit_t, stmt.where);
  }

  void visit_pass_stmt(const Statements::Pass& stmt) override {} // Nothing to check.

  // Expressions --------------------------------------------------

  void visit_binary_expr(const Expressions::Binary& expr) override {
    expr.left->VISIT;
    expr.right->VISIT;
    const TypeId base_type {expr.left->type};
    if (!base_type) return;

    // Check if it has a function with the name of the operator.
    const auto fn = ARENA.member_type(base_type, expr.fn_name);
    if (!fn) {
      report_error(std::format("'{}' does not implement '{}'", ARENA.to_string(base_type), expr.fn_name), expr.op);
      return;
    }
    // Shouldn't be invalid, but in case it is:
    if (!fn.value()) return;

    // Right side of the expression is the only arg.
    expr.type = check_call(std::format("Method '{}'", expr.fn_name), fn.value(), {expr.right->type}, expr.op);
  }

  void visit_logical_expr(const Expressions::Logical& expr) override {
    expr.left->VISIT;
    expr.right->VISIT;
    expr.type = host_.core_types().bool_t;
  }

  void visit_comparison_expr(const Expressions::Comparison& expr) override {
    for (const auto& term : expr.expressions) term->VISIT;

    for (int i {0}; i < expr.fn_names.size(); ++i) {
      const ExprNode left {expr.expressions[i]};
      const ExprNode right {expr.expressions[i + 1]};
      const auto& [where, name] {expr.fn_names[i]};
      if (!left->type) continue;

      const auto fn {ARENA.member_type(left->type, name)};
      if (!fn) {
        report_error(std::format("'{}' does not implement '{}'", ARENA.to_string(left->type), name), where);
        continue;
      }
      if (!fn.value()) continue;

      // The only arg is the right-hand side.
      check_call(std::format("Method '{}'", name), fn.value(), {right->type}, where);
    }

    expr.type = host_.core_types().bool_t;
  }

  void visit_if_expr(const Expressions::If& expr) override {
    // They're in this order (___ if ___ else ___).
    expr.then->VISIT;
    expr.condition->VISIT;
    expr.else_expr->VISIT;
    // Condition doesn't need to be a bool. Flicker's truthy checking is very simple: only false and nil are falsy.
    if (expr.then->type && expr.else_expr->type) {
      if (expr.then->type != expr.else_expr->type) {
        // It's okay that these pointers will go out of scope; creating a diagnostic out of them clones them into a unique_ptr.
        const Diagnostic context2 {
          std::format("Else branch has type '{}'", ARENA.to_string(expr.else_expr->type)),
          expr.else_expr->start_token->start_offset,
          Diagnostic::Severity::NOTE
        };
        const Diagnostic context1 {
          std::format("Then branch has type '{}'", ARENA.to_string(expr.then->type)),
          expr.then->start_token->start_offset,
          Diagnostic::Severity::NOTE,
          &context2
        };

        report_error("Mismatched types between branches", nullptr, Diagnostic::ERROR, &context1);
      } else
        expr.type = expr.then->type;
    }
  }

  void visit_is_expr(const Expressions::Is& expr) override {
    const auto check {resolve_syntactic_type(expr.checked_type)};
    if (!check) return;
    // TODO: I probably want to leave information from this (ie. it can be determined to be true or unknown at compile time, and could type promote).
  }

  /**
   * Visit a vector of expression nodes and return their types.
   * @param args List of expressions to visit and collect types from
   * @param visit Whether to visit the node or (if false) just return the type that's already stored
   * @return List of argument types
   */
  std::vector<TypeId> visit_args(const std::vector<ExprNode>& args, bool visit = true) {
    std::vector<TypeId> arg_types {};
    arg_types.reserve(args.size());
    for (const auto& arg : args) {
      if (visit) arg->VISIT;
      arg_types.emplace_back(arg->type);
    }

    return arg_types;
  }

  void visit_assignment_expr(const Expressions::Assignment& expr) override {
    expr.target->VISIT;
    expr.value->VISIT;
    // The only valid assignment targets are variables, subscripts, and members.
    // If super and this are used, it has to be with subscript or member.
    if (const auto var {std::dynamic_pointer_cast<Expressions::Variable>(expr.target)}) {
      const std::string name {var->start_token->src_string};
      const auto obj {find_object(name)};

      // First, make sure it exists.
      if (!obj) {
        report_error("Cannot assign a variable which does has not been declared", expr.op);
        return;
      }

      // Second, make sure it's mutable. Don't return from this one because future errors are possible.
      if (!obj->is_mutable) {
        const Diagnostic context {"Declare it with 'var' for mutability", Diagnostic::NOTE};
        report_error("Cannot reassign an immutable variable", expr.target->start_token, Diagnostic::ERROR, &context);
      }

      // Third, make sure the type matches.
      if (expr.value->type && obj->declared_type && !ARENA.is_supertype(expr.value->type, obj->declared_type)) {
        report_error("Reassignment cannot change the type of a variable", expr.op);
      }
    } else if (const auto subscript {std::dynamic_pointer_cast<Expressions::Subscript>(expr.target)}) {
      // Make sure the object has a type.
      const TypeId base_type {subscript->object->type};
      if (!base_type) return;

      // Subscript assignment is done with the set() method.
      const auto get_fn {ARENA.member_type(base_type, "set")};
      if (!get_fn.has_value()) {
        report_error(std::format("'{}' does not implement set() method necessary for subscript assignment", ARENA.to_string(base_type)), expr.op);
      } else {
        std::vector arg_types {visit_args(subscript->arguments, false)};
        // Last argument of set() is the value type.
        arg_types.emplace_back(expr.value->type);

        check_call("Subscript assignment", get_fn.value(), arg_types, expr.op);
      }
    } else if (const auto member {std::dynamic_pointer_cast<Expressions::Member>(expr.target)}) {
      // TODO.
    } else {
      const Diagnostic context {"Did you mean to use '=='?", Diagnostic::NOTE, nullptr};
      report_error("Invalid assignment target", expr.target->start_token, Diagnostic::ERROR, &context);
    }

    expr.type = expr.value->type;
  }

  void visit_call_expr(const Expressions::Call& expr) override {
    expr.object->VISIT;
    const std::vector arg_types {visit_args(expr.arguments)};
    if (!expr.object->type) return;

    expr.type = check_call("Function", expr.object->type, arg_types, expr.opening_parenthesis);
  }

  void visit_subscript_expr(const Expressions::Subscript& expr) override {
    expr.object->VISIT;
    const std::vector arg_types {visit_args(expr.arguments)};
    const TypeId base_type {expr.object->type};
    if (!base_type) return;

    // Subscript access is done with the get() method.
    const auto get_fn {ARENA.member_type(base_type, "get")};
    if (!get_fn.has_value()) {
      report_error(
        std::format("'{}' does not implement get() method necessary for subscript access", ARENA.to_string(base_type)),
        expr.object->start_token
      );
      return;
    }

    expr.type = check_call("Subscript access", get_fn.value(), arg_types, expr.opening_bracket);
  }

  void visit_member_expr(const Expressions::Member& expr) override {
    expr.object->VISIT;
    const std::string member_name {expr.member->src_string};
    if (!expr.object->type) return;
    const std::optional type {ARENA.member_type(expr.object->type, member_name)};
    if (!type)
      report_error(std::format("'{}' does not have member '{}'", ARENA.to_string(expr.object->type), member_name), expr.member);
    expr.type = type.value_or(TypeId {});
  }

  void visit_namespace_member_expr(const Expressions::NamespaceMember& expr) override {
    const Searchable* search_scope {this};
    std::string outer_name {"Scope"};
    for (const auto& ns : expr.namespace_ids) {
      const std::string ns_name {ns->src_string};
      const std::optional found {search_scope->find_namespace(ns_name)};
      if (!found) {
        report_error(std::format("{} does not contain namespace '{}'", outer_name, ns_name), ns);
        return;
      }
      search_scope = found.value().get(); // Looks better than &**found.
      outer_name   = "Namespace '" + ns_name + "'";
    }

    const std::string member_name {expr.member->src_string};
    const auto found {search_scope->find_object(member_name)};
    if (!found) {
      report_error(std::format("{} does not contain member '{}'", outer_name, member_name), expr.member);
      return;
    }
    expr.type = found->declared_type;
  }

  void visit_unary_expr(const Expressions::Unary& expr) override {
    expr.expr->VISIT;
    const TypeId base_type {expr.expr->type};
    if (!base_type) return;

    // Check if it has a function with the name of the operator.
    const auto fn = ARENA.member_type(base_type, expr.fn_name);
    if (!fn) {
      report_error(std::format("'{}' does not implement '{}'", ARENA.to_string(base_type), expr.fn_name), expr.op);
      return;
    }
    // Shouldn't be invalid, but in case it is:
    if (!fn.value()) return;

    // Right side of the expression is the only arg.
    expr.type = check_call(std::format("Method '{}'", expr.fn_name), fn.value(), {}, expr.op);
  }

  void visit_interpolation_expr(const Expressions::Interpolation& expr) override {
    for (const auto& e : expr.expressions) e->VISIT;
    expr.type = host_.core_types().string_t;
  }

  void visit_lambda_expr(const Expressions::Lambda& expr) override {
    begin_scope();

    // Define params.
    std::vector<TypeId> param_types {};
    for (const auto& [identifier, param_type, _] : expr.params) {
      const TypeId t {resolve_syntactic_type(param_type)};
      param_types.emplace_back(t);
      add_object_safe(identifier, {true, t});
    }

    functions_.emplace_back();

    // Lambda body.
    expr.body->VISIT;

    TypeId expected_return_type {};
    for (const auto& [found_return_type , where] : functions_.back().returns) {
      if (!expected_return_type && found_return_type) expected_return_type = found_return_type;
      else if (found_return_type && expected_return_type != found_return_type)
        report_error("Return type mismatch", where + 1);
    }

    // TODO: Find return type (common supertype, warn if Any or Any?).
    // TODO: Error if there's a control path that doesn't return a value.

    functions_.pop_back();
    end_scope();

    expr.type = ARENA.add(Function {param_types, expected_return_type});
  }

  void visit_grouping_expr(const Expressions::Grouping& expr) override {
    expr.expr->VISIT;
    expr.type = expr.expr->type;
    // Expr doesn't look like a word anymore...
    // wait, it never was.
  }

  void visit_list_expr(const Expressions::List& expr) override {
    for (const auto& item : expr.items) item->VISIT;
    // Find superclass for all item types. TODO. (and warn if it's Any or Any?). Don't forget to pass it below.
    expr.type = ARENA.add(Applied {host_.core_types().list_t, {host_.core_types().any_t}});
  }

  void visit_map_expr(const Expressions::Map& expr) override {
    // Keys are always strings, which makes this easier for us. Instead of Map of A B, we just have Map of A.
    for (const auto& item : expr.values) item->VISIT;
    // Find superclass for all item types. TODO. (and warn if it's Any or Any?). Don't forget to pass it below.
    expr.type = ARENA.add(Applied {host_.core_types().map_t, {host_.core_types().any_t}});
  }

  void visit_number_expr(const Expressions::Number& expr) override { expr.type = host_.core_types().number_t; }
  void visit_boolean_expr(const Expressions::Boolean& expr) override { expr.type = host_.core_types().bool_t; }
  void visit_nil_expr(const Expressions::Nil& expr) override { expr.type = ARENA.add(Optional {host_.core_types().nothing_t}); }
  void visit_char_expr(const Expressions::Char& expr) override { expr.type = host_.core_types().char_t; }
  void visit_string_expr(const Expressions::String& expr) override { expr.type = host_.core_types().string_t; }

  void visit_variable_expr(const Expressions::Variable& expr) override {
    const std::string name {expr.start_token->src_string};
    const std::optional symbol {find_object(name)};
    if (!symbol) {
      report_error(std::format("Undefined variable '{}'", name), expr.start_token);
      return;
    }

    expr.type = symbol->declared_type;
  }

  void visit_this_expr(const Expressions::This& expr) override {
    if (!current_class()) {
      report_error("'this' expression outside of class", expr.start_token);
      return;
    }
    expr.type = *current_class();
  }

  void visit_super_expr(const Expressions::Super& expr) override {} // TODO: Not implemented. Consider that multiple inheritance exists.

  void visit_print_expr(const Expressions::Print& expr) override {
    expr.expr->VISIT;
    expr.type = expr.expr->type;
  }

  /**
   * Scans loop frames looking for one with a specific label, traversing backward through @c loops_.
   * @param match_label Label token to match against the name of
   * @return @c std::nullopt if the label isn't found, otherwise the number of loops from the innermost out until it was matched (0 for innermost)
   */
  std::optional<int> loop_id_with_label(const Token* match_label) {
    for (auto riter {loops_.rbegin()}; riter != loops_.rend(); ++riter) {
      if (riter->labeled && riter->label == match_label->src_string)
        // Distance from the end of loops_, not the beginning.
        return std::distance(loops_.rbegin(), riter);
    }

    return std::nullopt;
  }

  std::optional<int> break_or_continue(const char* name, const Token* keyword, const Token* label) {
    if (loops_.empty()) {
      report_error(std::string {name} + " statement outside of loop", keyword);
      return std::nullopt;
    }
    if (label) {
      // TODO: Break or continue can't cross function or class boundaries.
      const auto dist {loop_id_with_label(label)};
      if (!dist.has_value()) report_error("Label does not match any loop", label);
      std::cout << dist.value_or(-1) << '\n';
      return dist;
    }
    // There isn't a label, so break/continue applies to the innermost loop.
    return 0;
  }

  /**
   * Parses a syntactic type and converts it to a semantic type in the type arena, reporting all errors.
   * May return @c TypeId::INVALID.
   * @param type Syntactic type
   * @return Arena type ID
   */
  TypeId resolve_syntactic_type(const SyntacticTypePtr& type) {
    switch (type->kind()) {
      case TypeKind::NAMED: {
        const auto named {std::dynamic_pointer_cast<NamedType>(type)};
        // If the type being used already exists, this should never add a type to the arena. We get it instead from the scopes.
        if (const auto found {find_type(named->name)}) return *found;
        report_error(std::format("Unresolved reference to type '{}'", named->name), named->identifier);
        return TypeId {};
      }
      case TypeKind::APPLIED: {
        const auto applied {std::dynamic_pointer_cast<AppliedType>(type)};
        const TypeId base {resolve_syntactic_type(applied->constructor)};
        std::vector<TypeId> args {};
        for (const auto& arg : applied->args) args.emplace_back(resolve_syntactic_type(arg));
        return ARENA.add(Applied {base, args});
      }
      case TypeKind::OPTIONAL: {
        const auto optional {std::dynamic_pointer_cast<OptionalType>(type)};
        return ARENA.add(Optional {resolve_syntactic_type(optional->inner)});
      }
      case TypeKind::FUNCTION: {
        const auto function {std::dynamic_pointer_cast<FunctionType>(type)};
        std::vector<TypeId> params {};
        for (const auto& param : function->params) params.emplace_back(resolve_syntactic_type(param));
        return ARENA.add(Function {params, resolve_syntactic_type(function->return_type)});
      }
      case TypeKind::NAMESPACED: {
        const auto namespaced {std::dynamic_pointer_cast<NamespacedType>(type)};
        std::string outer_name {"Scope"};
        const Searchable* search_scope {this};
        for (auto iter {std::begin(namespaced->namespace_path)}; iter != std::end(namespaced->namespace_path); ++iter) {
          std::optional found {search_scope->find_namespace(*iter)};
          if (!found) {
            // Error for when an inner namespace doesn't exist.
            report_error(std::format("{} does not contain namespace '{}'", outer_name, *iter), namespaced->where);
            return TypeId {};
          }
          search_scope = found.value().get();
          outer_name   = "Namespace '" + *iter + "'";
        }
        if (const auto found {search_scope->find_type(namespaced->name)}) return *found;
        // Error for when the type doesn't exist in the final namespace.
        report_error(std::format("Namespace '{}' does not contain type '{}'", namespaced->namespace_path.back(), namespaced->name), namespaced->where);
        return TypeId {};
      }
      default:
        throw std::runtime_error("Unhandled type kind");
    }
  }

  void begin_scope() {
    scopes_.emplace_back();
  }

  void end_scope() {
    scopes_.pop_back();
  }

  /**
   * Moves the current scope's objects and types to the member table of the current class and ends the scope.
   */
  void store_scope_as_members() {
    if (const auto t {current_class()})
      ARENA.add_members(*t, std::move(scopes_.back().locals.objects), std::move(scopes_.back().locals.types));
    end_scope();
  }

  /**
   * Moves the current scope's objects to a namespace and ends the scope.
   * @param location Scope to add the namespace to
   * @param token Identifier token for error reporting
   * @param name Optional name if different from the error reporting token
   */
  void store_scope_as_namespace(std::size_t location, const Token* const token, const std::optional<std::string>& name = std::nullopt) {
    const auto temp {std::make_shared<SymbolTable>(scopes_[location].locals)};
    end_scope();
    add_namespace_safe(token, temp, name);
  }

  /**
   * Rebinds an object symbol to a new type. Used for overload sets (when a new overload is added).
   * @param name Object name to rebind
   * @param t The symbol's new type
   * @return Whether the object was found in the local scope—an imported object will not be rebound, and this will return false
   */
  bool edit_object_type(const std::string& name, TypeId t) {
    for (auto scope {scopes_.rbegin()}; scope != scopes_.rend(); ++scope) {
      if (auto e {scope->locals.objects.find(name)}; e != scope->locals.objects.end()) {
        e->second.declared_type = t; // Keep is_mutable.
        return true;
      }
    }
    return false;
  }

  [[nodiscard]] std::optional<TypeId> current_class() const {
    for (auto it {scopes_.rbegin()}; it != scopes_.rend(); ++it)
      if (it->class_id) return it->class_id;
    return std::nullopt;
  }

  struct MethodRule {
    // Because non-methods technically have a method rule.
    bool is_method {};

    enum class ParamCount { NONE, ONE, COULD_BE_NONE_OR_ONE, UNRESTRICTED } param_count {ParamCount::UNRESTRICTED};

    enum class ReturnRestriction { UNRESTRICTED, BOOL, THIS } return_type {ReturnRestriction::UNRESTRICTED};

    std::string name {};
  };

  #define NOT_A_METHOD                  {false, MethodRule::ParamCount::UNRESTRICTED, MethodRule::ReturnRestriction::UNRESTRICTED, ""}
  #define UNARY_METHOD(name)            {true, MethodRule::ParamCount::NONE, MethodRule::ReturnRestriction::UNRESTRICTED, name}
  #define BINARY_METHOD(name)           {true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::UNRESTRICTED, name}
  #define EITHER(name)                  {true, MethodRule::ParamCount::COULD_BE_NONE_OR_ONE, MethodRule::ReturnRestriction::UNRESTRICTED, name}
  #define UNARY_MODIFYING_METHOD(name)  {true, MethodRule::ParamCount::NONE, MethodRule::ReturnRestriction::THIS, name}
  #define BINARY_MODIFYING_METHOD(name) {true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::THIS, name}

  // @formatter:off
  static constexpr std::array<MethodRule, 93> METHOD_RULES {{
    // MAKE SURE THE NAMES OF THE FUNCTIONS IN HERE MATCH THE ONES IN THE PARSER RULE TABLE EXACTLY!
    /* TOKEN_LEFT_PAREN     */ NOT_A_METHOD,
    /* TOKEN_RIGHT_PAREN    */ NOT_A_METHOD,
    /* TOKEN_LEFT_BRACKET   */ NOT_A_METHOD,
    /* TOKEN_RIGHT_BRACKET  */ NOT_A_METHOD,
    /* TOKEN_LEFT_BRACE     */ NOT_A_METHOD,
    /* TOKEN_RIGHT_BRACE    */ NOT_A_METHOD,
    /* TOKEN_SEMICOLON      */ NOT_A_METHOD,
    /* TOKEN_COMMA          */ NOT_A_METHOD,
    /* TOKEN_STAR           */ BINARY_METHOD("*"),
    /* TOKEN_STAR_STAR      */ BINARY_METHOD("**"),
    /* TOKEN_STAR_EQ        */ BINARY_MODIFYING_METHOD("*="),
    /* TOKEN_STAR_STAR_EQ   */ BINARY_MODIFYING_METHOD("**="),
    /* TOKEN_MINUS          */ EITHER("-"),
    /* TOKEN_MINUS_MINUS    */ UNARY_MODIFYING_METHOD("--"),
    /* TOKEN_RIGHT_ARROW    */ NOT_A_METHOD,
    /* TOKEN_MINUS_EQ       */ BINARY_MODIFYING_METHOD("-="),
    /* TOKEN_PLUS           */ BINARY_METHOD("+"),
    /* TOKEN_PLUS_PLUS      */ UNARY_MODIFYING_METHOD("++"),
    /* TOKEN_PLUS_EQ        */ BINARY_MODIFYING_METHOD("+="),
    /* TOKEN_DOT            */ NOT_A_METHOD,
    /* TOKEN_DOT_DOT        */ BINARY_METHOD(".."),
    /* TOKEN_DOT_DOT_LT     */ BINARY_METHOD("..<"),
    /* TOKEN_QUEST          */ NOT_A_METHOD,
    /* TOKEN_QUEST_COLON    */ NOT_A_METHOD,
    /* TOKEN_QUEST_DOT      */ NOT_A_METHOD,
    /* TOKEN_GT             */ { true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::BOOL, ">",},
    /* TOKEN_GT_GT          */ BINARY_METHOD(">>"),
    /* TOKEN_GT_EQ          */ { true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::BOOL, ">="},
    /* TOKEN_LT             */ { true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::BOOL, "<"},
    /* TOKEN_LT_LT          */ BINARY_METHOD("<<"),
    /* TOKEN_LT_EQ          */ { true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::BOOL, "<="},
    /* TOKEN_COLON          */ NOT_A_METHOD,
    /* TOKEN_COLON_COLON    */ NOT_A_METHOD,
    /* TOKEN_SLASH          */ BINARY_METHOD("/"),
    /* TOKEN_SLASH_EQ       */ BINARY_MODIFYING_METHOD("/="),
    /* TOKEN_PERCENT        */ BINARY_METHOD("%"),
    /* TOKEN_PERCENT_EQ     */ BINARY_MODIFYING_METHOD("%="),
    /* TOKEN_PIPE           */ BINARY_METHOD("|"),
    /* TOKEN_PIPE_EQ        */ BINARY_MODIFYING_METHOD("|="),
    /* TOKEN_CARET          */ BINARY_METHOD("^"),
    /* TOKEN_CARET_EQ       */ BINARY_MODIFYING_METHOD("^="),
    /* TOKEN_AMPERSAND      */ BINARY_METHOD("&"),
    /* TOKEN_AMPERSAND_EQ   */ BINARY_MODIFYING_METHOD("&="),
    /* TOKEN_TILDE          */ UNARY_METHOD("~"),
    /* TOKEN_TILDE_TILDE    */ UNARY_MODIFYING_METHOD("~~"),
    /* TOKEN_BANG           */ UNARY_METHOD("!"),
    /* TOKEN_BANG_EQ        */ { true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::BOOL, "!="},
    /* TOKEN_EQ             */ NOT_A_METHOD,
    /* TOKEN_EQ_EQ          */ { true, MethodRule::ParamCount::ONE, MethodRule::ReturnRestriction::BOOL, "=="},
    /* TOKEN_IDENTIFIER     */ { true, MethodRule::ParamCount::UNRESTRICTED, MethodRule::ReturnRestriction::UNRESTRICTED, ""},
    /* TOKEN_STRING         */ NOT_A_METHOD,
    /* TOKEN_INTERPOLATION  */ NOT_A_METHOD,
    /* TOKEN_CHAR           */ NOT_A_METHOD,
    /* TOKEN_NUMBER         */ NOT_A_METHOD,
    /* TOKEN_AND            */ NOT_A_METHOD,
    /* TOKEN_AROUND         */ NOT_A_METHOD,
    /* TOKEN_BREAK          */ NOT_A_METHOD,
    /* TOKEN_CLASS          */ NOT_A_METHOD,
    /* TOKEN_CONTINUE       */ NOT_A_METHOD,
    /* TOKEN_DO             */ NOT_A_METHOD,
    /* TOKEN_EACH           */ NOT_A_METHOD,
    /* TOKEN_ELIF           */ NOT_A_METHOD,
    /* TOKEN_ELSE           */ NOT_A_METHOD,
    /* TOKEN_FALSE          */ NOT_A_METHOD,
    /* TOKEN_FOR            */ NOT_A_METHOD,
    /* TOKEN_FUN            */ NOT_A_METHOD,
    /* TOKEN_IF             */ NOT_A_METHOD,
    /* TOKEN_IN             */ BINARY_METHOD("in"),
    /* TOKEN_IS             */ NOT_A_METHOD,
    /* TOKEN_NAMESPACE      */ NOT_A_METHOD,
    /* TOKEN_NIL            */ NOT_A_METHOD,
    /* TOKEN_NOT            */ NOT_A_METHOD, // I don't mean "Not, a method." Not is not a method. It's really not.
    /* TOKEN_OF             */ NOT_A_METHOD,
    /* TOKEN_OR             */ NOT_A_METHOD,
    /* TOKEN_OVERRIDE       */ NOT_A_METHOD,
    /* TOKEN_PASS           */ NOT_A_METHOD,
    /* TOKEN_PRINT          */ NOT_A_METHOD,
    /* TOKEN_PRINT_ERROR    */ NOT_A_METHOD,
    /* TOKEN_PRIVATE        */ NOT_A_METHOD,
    /* TOKEN_RETURN         */ NOT_A_METHOD,
    /* TOKEN_STATIC         */ NOT_A_METHOD,
    /* TOKEN_SUPER          */ NOT_A_METHOD,
    /* TOKEN_THIS           */ NOT_A_METHOD,
    /* TOKEN_TRUE           */ NOT_A_METHOD,
    /* TOKEN_USING          */ NOT_A_METHOD,
    /* TOKEN_VAL            */ NOT_A_METHOD,
    /* TOKEN_VAR            */ NOT_A_METHOD,
    /* TOKEN_WHILE          */ NOT_A_METHOD,
    /* TOKEN_INDENT         */ NOT_A_METHOD,
    /* TOKEN_DEDENT         */ NOT_A_METHOD,
    /* TOKEN_LINE           */ NOT_A_METHOD,
    /* TOKEN_EOF            */ NOT_A_METHOD,
    /* TOKEN_IGNORED_DEDENT */ NOT_A_METHOD,
  }};
  // @formatter:on

  public:
  explicit Analyzer(AnalyzerHost& host) : host_ {host} {}

  explicit Analyzer(AnalyzerHost& host, Analyzer& parent) : host_ {host} {
    const auto& [o, t, n] {parent.global_scope().locals};
    // Copy all of parent's top-level declarations into this analyzer's imports.
    scopes_.back().imports.objects    = o;
    scopes_.back().imports.types      = t;
    scopes_.back().imports.namespaces = n;
  }

  [[nodiscard]] const std::vector<Diagnostic>& get_diagnostics() const { return diagnostics_; }

  void clear_diagnostics() { diagnostics_.clear(); }

  [[nodiscard]] ScopeFrame& global_scope() { return scopes_.front(); }

  [[nodiscard]] const ScopeFrame& global_scope() const { return scopes_.front(); }

  void define_core_class(const std::string& name, TypeId t) {
    global_scope().locals.types.try_emplace(name, t);
  }

  /**
   * @param name Symbol name
   * @return Imported or declared-in-module type with the specified name
   */
  [[nodiscard]] std::optional<TypeId> find_type(const std::string& name) const override {
    for (auto scope {scopes_.rbegin()}; scope != scopes_.rend(); ++scope) {
      if (scope->locals.types.contains(name))
        return scope->locals.types.at(name);
      if (scope->imports.types.contains(name))
        return scope->imports.types.at(name);
    }
    return std::nullopt;
  }

  /**
   * @param name Symbol name
   * @return Imported or declared-in-module object with the specified name
   */
  [[nodiscard]] std::optional<ObjectSymbol> find_object(const std::string& name) const override {
    for (auto scope {scopes_.rbegin()}; scope != scopes_.rend(); ++scope) {
      if (scope->locals.objects.contains(name))
        return scope->locals.objects.at(name);
      if (scope->imports.objects.contains(name))
        return scope->imports.objects.at(name);
    }
    return std::nullopt;
  }

  /**
   * @param name Symbol name
   * @return Imported or declared-in-module namespace with the specified name
   */
  [[nodiscard]] std::optional<Namespace> find_namespace(const std::string& name) const override {
    for (auto scope {scopes_.rbegin()}; scope != scopes_.rend(); ++scope) {
      if (scope->locals.namespaces.contains(name))
        return scope->locals.namespaces.at(name);
      if (scope->imports.namespaces.contains(name))
        return scope->imports.namespaces.at(name);
    }
    return std::nullopt;
  }

  [[nodiscard]] bool encountered_halt() const {
    return std::ranges::any_of(diagnostics_, [](const Diagnostic& d) { return d.is_halting(); });
  }
};
