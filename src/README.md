### `grammar/`

Flicker grammar.

- `flicker.g4` — Grammar specification used originally for the ANTLR parser. Out of date now.

### `script/`

Python scripts and related files.

- `generate-ast.py` — Writes file `util-modules/ast.cppm` from specification in `script/ast-spec.json`.
- `ast-spec.json` — Outline for AST generator.
- `stringify-core.py` — Turns `util-modules/core.fl` into a string for use in C++ code (`util-modules/core.fl.cppm`).

### `util-modules/`

Modules that aren't key steps of the compilation process. They range from one line to over 600 (the DOT printer, type arena, AST), but in general this isn't 
where the meat of Flicker's code is.

- `analyzer-host.cppm` — Class to expose certain members of the module loader to the analyzer. Created to avoid circular dependency.
- `ast.cppm` — Generated file containing declarations of syntax tree nodes (both expression and statement) and their visitors.
- `bytecode-chunk.cppm` — Class that stores sections of bytecode.
- `bytecode-printer.cppm` — A disassembler of sorts; for debugging.
- `core.fl` — Flicker file run before any user code to initialize the standard library.
- `core.fl.cppm` — File described above as a string.
- `diagnostic.cppm` — Definitions and print functions for `Diagnostic`, the universal compile-time diagnostic class.
- `dot-printer.cppm` — To output AST into a GraphViz tree; for debugging.
- `linenoise-wrapper.cppm` — What the name suggests. This file exists only to replace the original repo's nice doc comments with my unhelpful ones. _Ahem._
  That was sarcasm. I'm not entirely sure why this exists, actually.
- `object.cppm` — Class + print and creation functions for all sorts of heap-allocated runtime values.
- `opcode.cppm` — Enum for the various opcodes (bytecode instructions).
- `param.cppm` — A little class that I've forgotten about. Stores param info, or so I'm told.
- `type.cppm` — Syntactic AND semantic types, type arena (with supertype checking and printing for types). Has class symbol tables/definitions as well.
- `value.cppm` — All of the NaN-boxing logic for runtime values
- `value-representation.cppm` — This one's nice :)

### `./`

Main compilation steps. I'm putting these in order by step instead of alphabetically.

- `common.h` — Header file containing modifiable constants.
- `main.cpp` — Command-line interface.
- `module.cppm` — The file that holds everything together. It's split into logic for three types of modules: REPL, the core module, and normal `.fl` modules.
- `lexer.cppm` — Logic for turning a source string into tokens. Also contains the `TokenType` enum.
- `parser.cppm` — Parser class, which builds an AST given a list of tokens.
- `analyzer.cppm` — Type system and other semantic checks.
- `bytecode-gen.cppm` — Traverses the AST to build bytecode.
- `vm.cppm` — Class that runs the bytecode.
- `README.md` — You are here.