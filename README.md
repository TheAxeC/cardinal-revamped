## Cardinal is a small, fast, class-based concurrent scripting language

<p align="center">
<img src="logo.png" alt="Cardinal Logo" width="500"/>
</p>

Think Smalltalk in a Lua-sized package with a dash of Erlang and wrapped up in
a familiar, modern syntax.

```dart
System.print("Hello, world!")

class Cardinal {
  flyTo(city) {
    System.print("Flying to %(city)")
  }
}

var adjectives = Fiber.new {
  ["small", "clean", "fast"].each {|word| Fiber.yield(word) }
}

while (!adjectives.isDone) System.print(adjectives.call())
```

 *  **Cardinal is small.** The VM implementation is under 4,000 semicolons.
    You can skim the whole thing in an afternoon. It's *small*, but not
    *dense*. It is readable and lovingly-commented.

 *  **Cardinal is fast.** A fast single-pass compiler to tight bytecode, and a
    compact object representation help Cardinal compete with other dynamic
    languages.

 *  **Cardinal is class-based.** There are lots of scripting languages out there,
    but many have unusual or non-existent object models. Cardinal places
    classes front and center.

 *  **Cardinal is concurrent.** Lightweight fibers are core to the execution
    model and let you organize your program into an army of communicating
    coroutines.

 *  **Cardinal is a scripting language.** Cardinal is intended for embedding in
    applications. It has no dependencies, a small standard library,
    and an easy-to-use C++ API. It compiles cleanly as C++20.

* **Cardinal offers a header-only API.** A single header-only file of the entire 
    language is available to use instead of using a library. This will increase 
    compile times. Additionally, there is a performance (about 15% slower) 
    decrease in the Foreign Method calling (calling C++ code from Cardinal). 
    Requires C++20 due to usage of inline variables.

### Refactoring

- remove buffers and symboltable
- encapsulate objects
- object creation with new / std::pmr
- extract environment from interpreter
- encapsulate value

### Future additions

- adding a type system
- adding effects with handlers
- multishot continuations
- updating language
    - Ocaml like?
    - lisp like?