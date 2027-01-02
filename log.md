## July 7, 2025

This was when I decided Flicker's compiler needed a rewrite and feature overhaul.
I began to plan what my end goal would be.

## July – November 2025

I'd decided that although C is nice, I didn't want to use it for Flicker 3.
So I learned C++, using the wonderful tutorials on [learncpp](https://learncpp.com).
My plan was to finish before the beginning of December to do the Advent of Code in C++ then begin working on Flicker in the spring.

## December 2025

I was not done with the [learncpp](https://learncpp.com) tutorials. But I knew enough to do Advent of Code anyway.
Because there were only 12 days of AoC, I had more time at the end of the month.
I did the occasional C++ lesson but still made little progress.

## January 27, 2026

It was a snowy day. I was bored. And what better to do when you're bored than start writing tests for a language you're designing?

I got CMake hooked up with Google Test, ready to get going. There was little to test, so it wasn't as satisfying as actual language design.
But testing is important.

## January 28 – 30, 2026

Lexers. Aren't they beautiful? They're also really fun to write.
In my case, it was more rewriting than writing, because Flicker 2 had a very functional lexer that translated easily from C to C++.

Well, that was my expectation, and it was mostly true,
but I did notice the occasional bug in the old code that should've _completely prevented Flicker 2 from working_.
Needless to say, those bugs did not get ported to F3.

I was unfamiliar with GTest and not quite bored enough to go in-depth learning it, so I asked Claude (the LLM) to create a little example test that I could
examine to familiarize myself with the framework.
It wrote an entire test suite for my lexer. The tests were not rigorous—they didn't cover any of the
edge cases I needed to look out for—but there were at about 120 of them.

## January 31, 2026

I was curious how parsers worked. I tried to learn what the different varieties were, but didn't come away with much.
It seemed like a recursive descent parser (the same type Flicker 2 had) was a good idea for F3 as well,
mainly for the quality (helpfulness) of error messages. That's a priority for me.

I needed a good language grammar to write a consistent recursive descent parser with a clear structure. I used the one I'd started writing for the Flicker
IntelliJ Plugin (forgot to mention that short-lived project). I wanted to test Junie, the JetBrains AI agent, so I asked it to write a lexer adapter to turn
my handwritten lexer's tokens into ones ANTLR 4 could read. It did pretty well, and by the end of the day I could write Flicker code in a file and have the
computer lex and parse it.

Note that ANTLR is only temporary. It (and all the AI-written code accompanying it) will be permanently removed once my grammar is stable.

----

## February 3, 2026

The day I created this log file. You can see I've switched to present tense.

For the past couple of days, I've been modifying Flicker's grammar. Today I wrote the outline for classes.
I still haven't finished the [learncpp](https://learncpp.com) tutorials, by the way.

## February 9, 2026

The repository is now public, licensed under the MPL 2.0.
I've done two main things since the last entry:

- Lots of tokens have been shuffled around, and I've added new helpful ones like `?:` (Elvis or Nil Coalescing Operator), `++`, `--`, and all the modifying
  assignment operators (`+=`, `/=`, `^=`, and the rest).

- Error recovery in the lexer. Now, instead of stopping at the first error, it will print a list of all that it finds. It won't continue to parse after
  finding a lexer error, so I don't need too sophisticated error recovery, but I do still need to consume the right number of characters to continue lexing
  after an error.

`CMakePresets.json` now stores two presets: debug and release. A build guide is in the README.

## February 18, 2026

After not working on this project for a long time, I realized I'd forgotten about initializers in the grammar. Now that's fixed.

## February 22 and 23, 2026

I've shifted the data structure of things around; now, instead of storing lines and columns for tokens, errors, lexer state, everything is now done in
"offsets": absolute character positions within the source string. The lexer keeps track of the offset of the start of each line, allowing me to compute line
and column without difficulty, but only when they're necessary (in case of an error).

Errors can now have "contexts" attached to them, which show an additional note when needed (exactly like most C/C++ compilers). In fact, errors are just nicer
in general. They went from this:

```
/test/lexer/numbers.fl@107:6 Unexpected character
 | bx + $3
 |      ^
```

to this:

```
numbers@107:6 Unexpected character
  107 │ bx + $3
             ^
```

And, of course, the module name and position are bold and colored.

## March 10, 2026

I'm very aware that I should get the lexer to a point where I'm satisfied with it, then start a parser (or bytecode VM, depending on what I feel like doing
next). Because of this, `parser.h` now exists, containing a wrapper around my ANTLR4 parser.

A block comment issue has been sorted out now—they can return newlines if they actually cross a newline; double comments (`##`) are the way to override/escape
newlines.

## March 13 – 16, 2026

For the lexer to be considered complete, it needs to stand up to some rigorous testing. I've rewritten the whole lexer test file.

## March 17 – 18, 2026

And yes, I was correct a week ago that I should start working on something new. That is why I now have a few very simple AST node classes: Binary, Unary,
Grouping, and Literal, based on [someone else's implementation of JLox in C++](https://github.com/the-lambda-way/CppLox) (thanks, the-lambda-way!).

After a couple of days of work, I have a Pratt parser—for very basic expressions only—that works as expected! If only I had a way to print its output.

## March 19, 2026

Parser errors can now be printed, just like lexer ones (really, it's the same function). I've been working next on printing DOT output to make a graph of the
parse tree. It should, in theory, be easier than it was with ANTLR, and that's saying a lot, considering I didn't write any code myself for that. I've gotten
experience creating `ExprVisitor`s to play around with the tree now—the visitor pattern is pretty nice. The problem I've faced is that an `ExprVisitor`'s accept
methods must return `std::any`, which allows me to write some pretty atrocious code and not realize. Luckily, there happens to be a way to build a wrapper class
around a templated `ExprVisitor<R>` to force all methods to return `R`.

With that annoyance out of the way, I have both good-looking code _and_ a graphical parse tree printer.

## March 20, 2026

I've done three things:

1. Avoided populating every folder I run `flicker3` in with a `tree.dot` file; it's exported to an absolute path now.
2. Fixed broken logic in `Parser::expect()` which broke parentheses, and would've broken much more if I had anything more for it to break.
3. Made an honestly pretty pointless progress tracker (oh, and by the way, colors are now RGB instead of from the 256 options).

## March 22, 2026

The lexer parser numbers now. I'm now fully satisfied with it. I don't know if I'll ever say the same about the parser, VM, or anything...

Oh, wait. The lexer has too many keywords. Sometime I'll need to turn some of those reserved words into soft keywords. Nothing's perfect after all.

And, what's more, the log is now up to date. I am actually writing this on the day it is listed as, unlike the past five entries.

## March 24 – 25, 2026

Moving closer to what operators will be like in the future, I've now added function names to the parse rule table (like `+` and `not_in`). The AST stores the
name of this function so it can be resolved then called. There are still some iffy things about this—plot holes, you could say—but it makes the DOT printing
much easier.

And, because it has more benefits than drawbacks, `print` is now an expression. `error` is too.

The file `ast.h` is now generated by a Python script. It has statement support as well! That means the next time I get a chance to work on this, Flicker
programs
will actually be a list of statements instead of a single expression. It may be worth noting that all statements can do right now is serve as a wrapper around
an expression.

## March 26, 2026

And just like predicted, statements are now working beautifully. There are pass statements, if statements, while statements, block statements (a wrapper around
_more_ statements), and the fallback: expression statements.

It's hard to convey how easy it is to add a new AST node type—_and parse it._ Flicker 3 is coming along really nicely. The parser isn't going to be overwhelmed
by the duties of resolving identifiers, storing locals, and all that stuff (that's the typechecker's job), so I may be able to focus more on error messages in
the parser.

Speaking of error messages, I haven't even started on error recovery yet.

## April 2, 2026

Statement parsing!

I've taken out `when` statements; they don't feel like idiomatic Flicker, and I'm too lazy to implement parsing for them. No, in reality,
they're really not worth it if all they do is create an if-elif-elif-elif-else AST internally. If they're special (jump tables), they should have
special syntax, but syntactic sugar is misleading.

Something like this will parse now:

```
each item[index] in list
  print "item " + index + " is " + item

for:label ;;
  break:label
```

## April 4, 2026

And now work has begun on declarations. Types are parsed (as completely as they should ever be unless I add algebraic types—see the first snippet below).
Variable declarations are also implemented, at least as far as the parser will see them go.

I'm pleasantly surprised by the amount of work I get to put off to the analyzer pass. In Flicker 2, the parser took almost the entire burden of syntactic and
semantic analysis. In Flicker 3, it is pretty much solely syntactic (I have yet to find a counterpoint).

But yes, now I'm dreading writing an analyzer.

```
String
String?
List of String   # There is a list with strings
List? of String  # If there is a list, it has non-optional strings
List of String?  # There is a list, but it has optional strings
List? of String? # There may be a list, and it may have strings or Nil
Pair of Number, Number
```

```
var a: Number?
val b: Banana    # Errors because vals need an initializer
val c = 32
```

## April 7 – 24, 2026

The next step, in my opinion, is to take care of the rest of the expressions instead of jumping fully into statements—
because classes and functions are going to be hard.

Day 1: `++`, `--`, and if expressions (`... if ... else ...`)  
Day 2: string interpolation  
Day 3: member access, both for namespaces (`::`) and normal objects (`.`, `?.`), calls—but not lambda calls yet  
Day 4: `this` and `super` because I wanted something really easy to do during class  
Day 5: list and map collections, array subscripting  
Day 6: lambdas, which I've been dreading, but were actually really simple

## April 29, 2026

To implement functions more nicely, I'm making a few changes to syntax and restrictions for generic types.

`Pair of String, Number` is now becoming `Pair of String Number`; functions will be declared like `fun a for X Y`, and so on. The only difference: commas are
gone.
And why, do you ask?

To make this situation possible: `(Pair of X Y, Number) -> X`.

Yes, I'm allowing applied types (generics) inside function types. Each "level" of Type can now contain any type less complex than itself. Function types can't
contain function types, but they _can_ contain applied types; Applied types can't contain applied types, but they can contain optionals. And optionals, as it
turns out, can't contain other optionals.

The reason is so when people create functions, they can use generics in parameters without having to do extra work to create an alias, because defining
`List of Bool` as `BoolList` is tedious and not beneficial.

```
fun a for X (b: X)
  print "By the way, functions are parsed to the AST now!"
  print "Only two declarations to go: classes and aliases/imports"
```

## ???

Sometime in between these dates, I added parsing for classes.

Loops also got a nice little feature: "around clauses." They make it really easy to implement `joinToString()`:

```
string a = ""
each item in list
  a += item
around
  a += ", "

print a
```

## May 9, 2026

Error handling is one of the most challenging things to get right, and although a perfect approach would be a lot of work, it can easily be faked with a nice
panic mode and synchronization function.

It's still headache-inducing, in case you're wondering.

After an afternoon of deliberation, I think I've got something working. On an error, the parser will start ignoring everything until one of the following
appears _after a newline:_

- EOF
- Start of a statement or declaration (this doesn't include `print` unfortunately)
- A dedent **that takes the parser out of the current scope**

I haven't tested it on lambdas yet. I think I'll need a new function for that because there's no significant whitespace inside them.

## May 11 & 12, 2026

I've found a couple of cases where two errors are shown when there should be one:

- **Random blocks formed by an unexpected indent**  
  This was fixed by creating a new token type, `TOKEN_IGNORED`, that the lexer never creates. It is created on one occasion: when the parser finds an unexpected
  indent, then silently disables the matching dedent to prevent it from erroring later.
- **Other things with blocks (I don't remember)**  
  I had to redo how blocks report their errors to make sure parsing couldn't end early and leave an extra dedent lying around to cause an error later.

I still haven't gotten to lambda error handling.

## May 17, 2026

Error handling can be finished later. It's time for the analyzer! It is both a `StmtVisitor` and an `ExprVisitor`, which lets me avoid some of the odd
patterns (storing an owner) I used in the DOT printer.

As I've already mentioned, it's a visitor, but the most important things about it are its contexts. All the state frames, blocks, etc. that it keeps track of.
This will involve the following:

- Symbol table for any defined or declared object and its type
- Symbol table for the types themselves
- Loop frames for labels (break and continue)
- Current function return type
- Non-nil objects within a scope (type promotion)

I'm not willing to dive straight into something incredibly complex, so for now, I've just handled loops.

## May 22 – 24, 2026

One of the biggest things to do in preparation of a type checker is, of course, adding types. The parser uses `TypePtr` (now renamed to `SyntacticTypePtr`), but
its structuring is a little different from that of the analyzer.

This is a good excuse to play around with `std::variant`, so here's the definition of the analyzer's types:

```c++
using SemanticType = std::variant<Named, TypeParam, Optional, Function, Applied>;
```

There's a whole type arena to store everything that's been created and used—but don't confuse this with the scopes' symbol tables. To intern types (and make
type equality simpler by turning it into integer equality), they're hashed using a seemingly random function that AI said is "good enough." For more
information, look at the comments in `type.h`.

Also, in doing this, I've completely gotten rid of two `SyntacticType`s that had no use at all: `OverloadSet` and `TypeVar`.

## May 25, 2026

I feel stuck on a type system. Let's see if the nice people of r/programminglanguages can help.

## May 27 – June 3, 2026

One good way to get unstuck is to work on something interesting. In this case, a restructuring of the files. It's time to get a real module loading system,
because before I can do anything else, I'll need to define the core types.

I've created a `ModuleLoader` class, an interface for it to pass information to the analyzer (`AnalyzerHost`).

By the end of the day on June 3rd, the core library imports are working.

## June 5 and 6, 2026

Looking back on this, I cannot understand what I was doing on these two days. It's a lot of random stuff, but some key highlights are:

* Method lookup (which was probably implemented badly, according to the commit message)
* More expression analyzing

## June 16, 2026

No longer are functions stored and overwritten. `OverloadSet`s, a new kind of type, are the compiler's interface for dealing with overloading.

## June 17, 2026

TypeKeys are now obsolete. I'm taking advantage of new C++ features like `is_transparent` in an `unordered_set` to do this. Now every type is only present in
one place, owned by the arena's vector.

## June 17 – 19, 2026

Yet another not-actually-making-progress set of changes. However, this one I think will be one of my greatest decisions.

C++20 modules may not be fully accepted by the community, but it's been six years, so they'd better be working, and it's time to give them a go. I've heard
they'll cut build times, make standard library imports easy (`import std;`) and polish up my interface. Plus, the one thing I'm horrible at is file management.
I don't mind headers, but they throw me off.

And now everything is in modules. `import std` is as good as it sounded, and my build times are... not much different. I had to do some detangling to get rid of
circular dependencies, but I should've done that anyway long ago. Modules forced me to go for it. I do love the intentionality of the `export` keyword.

## June 21 and 21, 2026

Symbol tables need a bit of work.

Classes should be able to hold:

- types (aliases and nested classes)
- objects (fields and methods)
- initializers

Scopes should be able to hold:

- types (aliases and classes)
- objects (vars and functions)
- namespaces

Namespaces should be able to hold:

- types
- objects
- namespaces

Modules should export:

- types
- objects
- namespaces

Let's condense that all into a `SymbolTable` struct. Done. A scope has two `SymbolTable`s—for locals and imports.

There's also a nice `Searchable` interface with three virtual functions, `find_type()`, `find_object()`, and `find_namespace()`, that currently only helps me
out in namespace chaining. Did I mention namespace chaining? Because namespaces should
be able to hold namespaces, I need to handle `A::B::C`. Also done.

## June 28 and 29, 2026

Functions have been working for a while (with overloads), and most of the implementation of functions can easily be applied to lambdas, methods, and
initializers. Initializers are a little different, I guess.

On the 28th, I pretty effortlessly got lambdas working. There's still a lot I need to go back and do for all four types of functions—control flow analysis,
mainly—but that's a task for later.

Having finished that, it was time to move on to methods. And methods may actually be the most complex of the four. I very quickly discovered that not only do
they need overloading, there's something new I have to make for them: a rule table. Many methods have restrictions on two things: parameters and return type.
These aren't normal methods I'm talking about; they're operator methods. Say you want to define the "toggle operator," a new experiment of mine:

```
class Thing
  var isReady = false

  fun ~~()
    ~~isReady
    return this
```

That's a _proper_ implementation. But what if someone tried to do this, below?

```
class Thing
  var isReady = false
  
  fun ~~(a: String, b: () -> Number)
    pass
```

There are two things wrong with this, and now the analyzer will report both as errors:

- It has a `Unit` return type instead of `this`'s type.
- It takes two parameters, which isn't possible.

Now that methods and variables can be stored on classes, testing has become much more fun.

## Planning entry (July 5, 2026)

Flicker 3 is supposed to be **not** behind the times. That's why I added modifying operators (`+=` and such). I'm even trying to keep it _ahead of the
times_ with things like the toggle operator, around clauses, and helpful error reporting. So why are parameters in Flicker so weak compared to other languages?

It's a reasonable time to change that. But while I'm at it, it's time to rethink some things.

Overloading is tricky. It's somewhat intuitive, but could be better, I think. The one thing it's good for is extensibility. However, it introduces
problems as well, and leaving overloading as the primary method of polymorphism (in functions) is not friendly to lambdas. It would be much nicer to lambdas
if _every parameter list_ (including class constructors) could use things like varargs and default arg values.

Also, I've been looking at how Julia does multiple dispatch with runtime types. It's really cool, though probably not usual for a statically typed language.
So, parameter empowering will be a good start, but I think my new ultimate goal is this interface:

- Functions as non-overloadable entities but still-powerful parameters.
- Lambdas just like functions. _Exactly_ like functions.
- "Extensible" functions that are overloadable with the standard method but are not encouraged.
- `op`s or `proc`s (or whatever I want to call them) that handle smarter (runtime) dispatch.

```
op double
  # "tags" or "variants" num and str are the core mechanic here, and they're both implicit, meaning they're handled by their parameters.
  implicit .num (n: Number)
  implicit .str (s: String)
  -> .num {Number}
     .str {String}
proc
  .num do return n * 2 
  .str do return s + s

# Called like this:
double num 4
double str "he"
```

There's more to it, though.

```
class Machine
  # ...

class PopcornMachine
  is Machine

class Bulldozer
  is Machine

op get_status
  .webpage (url: String = "https://example.com")
  implicit .machine
    m covers Machine:
      PopcornMachine => .popcorn
      Bulldozer => .bulldozer
proc
  .webpage
    print fetch(url).result
    return

  print "POPCORN\n-------" if .popcorn else "BULLDOZER\n---------"

  .popcorn
    print "temp = =(m.temp())°C"
  .bulldozer
    print "fuel level = =(m.fuel_remaining())%"    
```

Now if a new `Machine` is created, the compiler will show an error.

```
class DeliSlicer
  is Machine

# thing@12:3 Parameter 'm' does not fully cover Machine subtypes (DeliSlicer is missing)
#    12 |   m covers Machine:
#           ^
```

And calling this does what you'd expect... mostly.

```
get_status
# Error because .webpage isn't implicit, and it can't infer this.

get_status webage
# Outputs the result of fetch("https://example.com").

get_status machine Bulldozer(...)
# fuel level = ...%
# (not necessary to include 'machine;' it's implicit)

fun a(param: Machine)
  get_status param

a(PopcornMachine(...))
# temp = ...°C
# get_status treats param as the PopcornMachine it actually is instead of just a Machine, which the compiler knows it is.
```

Of course, this still requires a little more thought.

Okay, change of plans. Multiple dispatch in a statically typed language is possible, but would not be easy to implement. So I'll set this aside and maybe
come back to it eventually. We'll see.

## December 2, 2026

This is my motivational entry to get back on track and hopefully make something work before the end of the year.

I've done my best to get back into where I left off, which was `visit_call_expr` of the Analyzer. Standard functions (which I don't think will show up) are
handled properly when called now, and overloaded functions are mostly correct with one key flaw: their return type is completely ignored.

I've also noticed and fixed a few bugs, like duplicate errors caused by return type checking not stopping on invalid types and lists resizing themselves
instead of just reserving the desired number of spaces.

Time to keep working!

## December 14 – 19, 2026

Advent of Code is very much over by now. A couple of TODOs have been resolved related to `is` expressions, `if` expressions, and error reporting.

I'm still not brave enough to attempt another big change now, so I'm fixing smaller things like the `TODO: Where?` messages littering the analyzer. It can't
hurt to throw in more tokens to AST nodes, can it?

## December 21, 2026

Most call logic can be centralized. There are many places where a list of args needs to be checked against a list of types of params. At the moment, this is
only done with supertype checking, but later it'll need to include type parameters—and somehow be able to understand the context they're appearing in. Who
knows, maybe it won't be as difficult as I'm afraid it'll be.

Well, anyway, this centralized call logic is all in one function, `ensure_matching_args`, which is surprisingly getting a lot of usage from various places:

- Unary/binary/comparison expressions
- Subscript get and set (remember, these are methods)
- Standard invocation with parentheses

So now I've thrown in a function `check_call` that acts as a wrapper around `ensure_matching_args`, except taking care of both plain functions (non-overloaded
ones that shows up as lambdas or individual overloads) and sets of overloads.

All I see is error messages because the core library hasn't been fleshed out at all, but regardless, I'm liking what I see.
Sort of.

## December 22, 2026

I've fixed how paths are parsed. Now, when a module is imported, its path is relative to the Flicker file it was imported from, not the terminal's CWD. It
should now be possible to get the same outcome no matter the working directory.

## December 24, 2026

I was wrong when I said the analyzer function `ensure_matching_args()` was going to do a lot of work. It's nothing compared to the complexity of
`is_supertype()` in the type arena. And I'm pleased to announce that `is_supertype()` is... almost completely satisfactory.

It creates a new copy of the entire arena sometimes, but other than that, supertype checking is very solid. It uses a combination of recursion and BFS to find
the shortest supertype distance. It handles more than just the `supertypes` property of the type definition, though. These special rules are now taken care of:

- Bottom type (`Nothing`) is a subtype of everything
- Optionals are supertypes of their non-optional class
- Applied types depend on variance
- In many cases substitutions need to be made for type parameters

But it works, and has tests, and now the supertypes array of `Nothing` doesn't get packed full.

In order to use `using` statements for type aliases that'll come in handy for a supertype initialization (something like the code block below), classes can now
have a "preamble." It's just a fancy word for `using`-statements above supertypes.

```
class Example of A
  using Alias = Pair of String A
  is List of Alias
```

Next up will be variance syntax and parsing.

## December 25, 2026

Just a little change for Christmas day: variance parsing. I've gone the simple route and copied Scala, even though their syntax is not the most intuitive.

```
class Example of +A B -C
  ...
```

## December 27, 2026

I'm trying to get this project done in vertical slices instead of horizontal ones. I've been doing a bad job of that—first I made the lexer perfect, then I
made the parser good enough, then I made the analyzer somewhat functional.

It's time to start doing that. I'm going to work on the bytecode and VM to run it. Turning the AST into bytecode should be somewhat similar to Flicker 2 even
though it's in a completely different form (an AST). The VM should be similar as well.

I'd like to get into register-based VMs, but that's uncharted territory, and I can't chase after everything unknown and interesting. So I'll stick with a stack.

The OpCode set is still very small:

```cpp
export enum OpCode {
  OP_CONSTANT, OP_NIL, OP_TRUE, OP_FALSE,
  OP_POP, OP_DUP,
  OP_JUMP, OP_JUMP_FALSY, OP_JUMP_TRUTHY, // And these aren't even used.
  OP_ADD_DOUBLE, OP_SUB_DOUBLE, OP_MULT_DOUBLE, OP_DIV_DOUBLE, // Neither are these, though they're implemented.
  OP_PRINT,
};
```

There are really only three things that work right now: `print true`, `print false`, and `print nil`. It should feel satisfying that those make it past the
entire compilation and runtime process, but it doesn't. What's really satisfying is the fact that as I type, snow is covering the ground for the first time this
winter.

## December 28 and 29, 2026

The bytecode generator is coming along. I suppose right now it's the surrounding interface that's growing more than the generator itself, but these lines now
run:

```
~ > print "Hello, Bagel!" # Finally!
~ > print 'a'
```

Behind the scenes, the string is being stored as an `Object` pointer inside a `uint64_t` (`Value`) in the VM's stack. The char is NaN-boxed. I've now got only
three unused tags in the rightmost bits of `Value`. Let's see if I can use them (joke).

## December 30, 2026

Bytecode generation works for if statements now, and jump instructions are handled correctly in the VM. Should be easy to add loops next.

## January 2, 2027

After a lot of work today, I've implemented local and global variables. They (well, globals) persist across REPL entries and in the Analyzer. It's really neat
to see this working.

I was starting to doubt the performance benefit of having an analyzer pass, but now I see how I could be getting a little bit of efficiency from not having to
check everything in the VM—whether globals exist, whether they're mutable, etc.

I'm going back to Crafting Interpreters for this as a way to get the logic of everything back into my head. The implementations of locals and globals are
essentially the same, but I can do less work (as I mentioned before, there's not as much to check).

And, as a cherry on top, I'm happier with the bytecode generator now. Instead of a stack of bytecode chunks, it stores one per state instance (just like
Flicker 2's `Compiler`). I can just return the program as an `ObjFunction` at the end.

If you're reading this, I recommend building and testing it out. Look:

```
~ > var a = 0xff
  . if a
  .   print a
  .   a = 16
  . else
  .   print "nope"
  .
  . a
255
= > 16
```

It's starting to feel like a programming language.
