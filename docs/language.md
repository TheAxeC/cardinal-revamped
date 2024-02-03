# Syntax
Scripts are stored in plain text files with a .crd file extension. This language does not compile ahead of time: programs are run directly from source, from top to bottom like a typical scripting language. (Internally, programs are compiled to bytecode for efficiency, but that’s an implementation detail.)

## Comments
> // This is a comment.
/* This
   is
   a
   multi-line
   comment. */

## Reserved words
> as break class construct continue else false for foreign if import
    in is null return static super this true var while

## Identifiers
Naming rules are similar to other programming languages. Identifiers start with a letter or underscore and may contain letters, digits, and underscores. Case is sensitive.
Identifiers that start with underscore (_) are special. They are used to indicate fields in classes.

## Newlines
Newlines (\n) are meaningful. They are used to separate statements

Sometimes, though, a statement doesn’t fit on a single line and jamming a newline in the middle would trip it up. To handle that, there is a very simple rule: It ignores a newline following any token that can’t end a statement.
```dart
> System.print( // Newline here is ignored.
        "hi")
```
## Blocks
The language uses curly braces to define blocks. You can use a block anywhere a statement is allowed, like in control flow statements. Method and function bodies are also blocks. 
```dart
    if (happy && knowIt) {
        hands.clap()
    } else System.print("sad")
```
Blocks have two similar but not identical forms. Typically, blocks contain a series of statements like:
```dart
    {
    System.print("one")
    System.print("two")
    System.print("three")
    }
```
Blocks of this form when used for method and function bodies automatically return null after the block has completed. If you want to return a different value, you need an explicit return statement.

However, it’s pretty common to have a method or function that just evaluates and returns the result of a single expression. Some other languages use => to define these.
```dart
    { "single expression" }
```
If there is no newline after the { (or after the parameter list in a function), then the block may only contain a single expression, and it automatically returns the result of it. It’s exactly the same as doing:
```dart
    {
    return "single expression"
    }
```
Statements are not allowed in this form (since they don’t produce values), which means nothing starting with class, for, if, import, return, var, or while. If you want a block that contains a single statement, put a newline in there:
```dart
    {
        if (happy) {
            System.print("I'm feelin' it!")
        }
    }
```
Using an initial newline after the { does feel a little weird or magical, but newlines are already significant, so it’s not totally unreasonable. The nice thing about this syntax as opposed to something like => is that the end of the block has an explicit delimiter. That helps when chaining:
```dart
    numbers.map {|n| n * 2 }.where {|n| n < 100 }
```
## Prcedence and associativity
PREC    OPERATOR    DESCRIPTION	                        ASSOCIATES
1	    () [] .	    Grouping, Subscript, Method call	Left
2	    - ! ~	    Negate, Not, Complement	            Right
3	    * / %	    Multiply, Divide, Modulo	        Left
4	    + -	        Add, Subtract	                    Left
5	    .. ...	    Inclusive range, Exclusive range	Left
6	    << >>	    Left shift, Right shift	            Left
7	    &	        Bitwise and	                        Left
8	    ^	        Bitwise xor	                        Left
9	    |	        Bitwise or	                        Left
10	    < <= > >=	Comparison	                        Left
11	    is	        Type test	                        Left
12	    == !=	    Equals, Not equal	                Left
13	    &&	        Logical and                     	Left
14	    ||	        Logical or	                        Left
15	    ?:	        Conditional	                        Right
16	    =	        Assignment, Setter	                Right

# Values
Values are the built-in atomic object types that all other objects are composed of. They can be created through literals, expressions that evaluate to a value. All values are immutable—once created, they do not change. The number 3 is always the number 3. The string "frozen" can never have its character array modified in place.

## Booleans
A boolean value represents truth or falsehood. There are two boolean literals, true and false. Their class is Bool.

## Numbers
Like other scripting languages, there is a single numeric type: double-precision floating point. Numbers are instances of the Num class.

## Strings
A string is an array of bytes. Typically, they store characters encoded in UTF-8, but you can put any byte values in there, even zero or invalid UTF-8 sequences. (You might have some trouble printing the latter to your terminal, though.) String literals are surrounded in double quotes: "hi there". They can also span multiple lines with """ as raw strings.

## Range
A range is a little object that represents a consecutive range of numbers. They don’t have their own dedicated literal syntax. Instead, the number class implements the .. and ... operators to create them: 
```dart
    3..8
```
This creates a range from three to eight, including eight itself. If you want a half-inclusive range, use ...:
```dart
    4...6
```
This creates a range from four to six not including six itself. Ranges are commonly used for iterating over a sequences of numbers, but are useful in other places too. You can pass them to a list‘s subscript operator to return a subset of the list, for example, or on a String, the substring in that range.

## Null 
There is a special value null, which is the only instance of the class Null. (Note the difference in case.) It functions a bit like void in some languages: it indicates the absence of a value. If you call a method that doesn’t return anything and get its returned value, you get null back.

# List
A list is a compound object that holds a collection of elements identified by integer index. You can create a list by placing a sequence of comma-separated expressions inside square brackets:
```dart
    [1, "banana", true]
```
## Accessing elements
You can access an element from a list by calling the subscript operator on it with the index of the element you want. Like most languages, indexes start at zero. Negative indices counts backwards from the end. It’s a runtime error to pass an index outside of the bounds of the list. If you don’t know what those bounds are, you can find out using count. 

## Slice and range
Sometimes you want to copy a chunk of elements from a list. You can do that by passing a range to the subscript operator. This returns a new list containing the elements of the original list whose indices are within the given range. Both inclusive and exclusive ranges work and do what you expect. Negative bounds also work like they do when passing a single number, so to copy a list, you can just do:
```dart
    trees[0..-1]
```
## Adding elements
Lists are mutable, meaning their contents can be changed. You can swap out an existing element in the list using the subscript setter. It’s an error to set an element that’s out of bounds. To grow a list, you can use add to append a single item to the end
```dart
    trees.add("maple")
```
You can insert a new element at a specific position using insert:
```dart
    trees.insert(2, "hickory")
```
The first argument is the index to insert at, and the second is the value to insert. All elements following the inserted one will be pushed down to make room for it.

It’s valid to “insert” after the last element in the list, but only right after it. Like other methods, you can use a negative index to count from the back. Doing so counts back from the size of the list after it’s grown by one:
```dart
    var letters = ["a", "b", "c"]
    letters.insert(3, "d")   // OK: inserts at end.
    System.print(letters)    //> [a, b, c, d]
    letters.insert(-2, "e")  // Counts back from size after insert.
    System.print(letters)    //> [a, b, c, e, d]
```
## Adding lists together
Lists have the ability to be added together via the + operator. This is often known as concatenation.

## Removing elements
The opposite of insert is removeAt. It removes a single element from a given position in the list. To remove a specific value instead, use remove. The first value that matches using regular equality will be removed. In both cases, all following items are shifted up to fill in the gap.
```dart
    var letters = ["a", "b", "c", "d"]
    letters.removeAt(1)
    System.print(letters) //> [a, c, d]
    letters.remove("a")
    System.print(letters) //> [c, d]
```
Both the remove and removeAt method return the removed item:
```dart
    System.print(letters.removeAt(1)) //> c
```
If remove couldn’t find the value in the list, it returns null:
```dart
    System.print(letters.remove("not found")) //> null
```
If you want to remove everything from the list, you can clear it:
```dart
    trees.clear()
    System.print(trees) //> []
```
# Map
A map is an associative collection. It holds a set of entries, each of which maps a key to a value. The same data structure has a variety of names in other languages: hash table, dictionary, association, table, etc.

You can create a map by placing a series of comma-separated entries inside curly braces. Each entry is a key and a value separated by a colon:
```dart
    {
    "maple":  "Sugar Maple (Acer Saccharum)",
    "larch":  "Alpine Larch (Larix Lyallii)",
    "oak":    "Red Oak (Quercus Rubra)",
    "fir":    "Fraser Fir (Abies Fraseri)"
    }
```
This creates a map that associates a type of tree (key) to a specific tree within that family (value). Syntactically, in a map literal, keys can be any literal, a variable name, or a parenthesized expression. Values can be any expression. Here, we’re using string literals for both keys and values. Semantically, values can be any object, and multiple keys may map to the same value.

Keys have a few limitations. They must be one of the immutable built-in value types. That means a number, string, range, bool, or null. You can also use a class object as a key (not an instance of that class, the actual class itself).

The reason for this limitation—and the reason maps are called “hash tables” in other languages—is that each key is used to generate a numeric hash code. This lets a map locate the value associated with a key in constant time, even in very large maps. Since we only knows how to hash certain built-in types, only those can be used as keys.

## Adding entries
You add new key-value pairs to the map using the subscript operator:
```dart
    var capitals = {}
    capitals["Georgia"] = "Atlanta"
    capitals["Idaho"] = "Boise"
    capitals["Maine"] = "Augusta"
```
If the key isn’t already present, this adds it and associates it with the given value. If the key is already there, this just replaces its value.

## Looking up values
To find the value associated with some key, again you use your friend the subscript operator. If the key is present, this returns its value. Otherwise, it returns null. Of course, null itself can also be used as a value, so seeing null here doesn’t necessarily mean the key wasn’t found. To tell definitively if a key exists, you can call containsKey(). You can see how many entries a map contains using count.

## Removing entries
To remove an entry from a map, call remove() and pass in the key for the entry you want to delete. If the key was found, this returns the value that was associated with it. If the key wasn’t in the map to begin with, remove() just returns null. If you want to remove everything from the map, like with lists, you call clear():

## Iterating
The subscript operator works well for finding values when you know the key you’re looking for, but sometimes you want to see everything that’s in the map. You can use a regular for loop to iterate the contents, and map exposes two additional methods to access the contents: keys and values.

The keys method on a map returns a Sequence that iterates over all of the keys in the map, and the values method returns one that iterates over the values.

Regardless of how you iterate, the order that things are iterated in isn’t defined. No promises are made about what order keys and values are iterated. All it promises is that every entry will appear exactly once.

### Iterating with for(entry in map)
When you iterate a map with for, you’ll be handed an entry, which contains a key and a value field. That gives you the info for each element in the map.
```dart
    var birds = {
        "Arizona": "Cactus wren",
        "Hawaii": "Nēnē",
        "Ohio": "Northern Cardinal"
    }

    for (bird in birds) {
        System.print("The state bird of %(bird.key) is %(bird.value)")
    }
```
### Iterating using the keys
You can also iterate over the keys and use each to look up its value:
```dart
        var birds = {
            "Arizona": "Cactus wren",
            "Hawaii": "Nēnē",
            "Ohio": "Northern Cardinal"
        }
        for (state in birds.keys) {
            System.print("The state bird of %(state) is " + birds[state])
        }
```
# Method calls

The language is deeply object oriented, so most code consists of invoking methods on objects. The VM executes a method call like so:
1. Evaluate the receiver and arguments from left to right.
2. Look up the method on the receiver’s class.
3. Invoke it, passing in the argument values.

## Signature

Unlike most other dynamically-typed languages, a class can have multiple methods with the same name, as long as they have different signatures. The signature includes the method’s name along with the number of arguments it takes. In technical terms, this means you can overload by arity.

## Getters

Some methods exist to expose a stored or computed property of an object. These are getters and have no parentheses. A getter is not the same as a method with an empty argument list. The () is part of the signature, so count and count() have different signatures. Unlike Ruby’s optional parentheses, we wants to make sure you call a getter like a getter and a () method like a () method. These don’t work:

If you’re defining some member that doesn’t need any parameters, you need to decide if it should be a getter or a method with an empty () parameter list. The general guidelines are:

If it modifies the object or has some other side effect, make it a method:
```dart
    list.clear()
```
If the method supports multiple arities, make the zero-parameter case a () method to be consistent with the other versions:
```dart
    Fiber.yield()
    Fiber.yield("value")
```
Otherwise, it can probably be a getter.

## Setters

A getter lets an object expose a public “property” that you can read. Likewise, a setter lets you write to a property. 
```dart
    person.height = 74 // Grew up!
```
Despite the =, this is just another syntax for a method call. From the language’s perspective, the above line is just a call to the height=(_) method on person, passing in 74.

Since the =(_) is in the setter’s signature, an object can have both a getter and setter with the same name without a collision. Defining both lets you provide a read/write property.

## Operators

This language has most of the same operators you know and love with the same precedence and associativity. We have three prefix operators:

    ! ~ -
They are just method calls on their operand without any other arguments. An expression like !possible means “call the ! method on possible”.

We also have a slew of infix operators—they have operands on both sides. They are:

    * / % + - .. ... << >> < <= > >= == != & ^ | is
Like prefix operators, they are all funny ways of writing method calls. The left operand is the receiver, and the right operand gets passed to it. So a + b is semantically interpreted as “invoke the +(_) method on a, passing it b”.

Note that - is both a prefix and an infix operator. Since they have different signatures (- and -(_)), there’s no ambiguity between them.

Most of these are probably familiar already. The .. and ... operators are “range” operators. The number type implements those to create range objects, but they are method calls like other operators.

The is keyword is a “type test” operator. The base Object class implements it to tell if an object is an instance of a given class. You’ll rarely need to, but you can override is in your own classes. That can be useful for things like mocks or proxies where you want an object to masquerade as a certain class.

## Subscripts
Another familiar syntax from math is subscripting using square brackets ([]). It’s handy for working with collection-like objects. For example:
```dart
    list[0]    // Get the first item in a list.
    map["key"] // Get the value associated with "key".
```
You know the refrain by now. These are method calls. In the above examples, the signature is [_]. Subscript operators may also take multiple arguments, which is useful for things like multi-dimensional arrays:
```dart
    matrix[3, 5]
```
These examples are subscript “getters”, and there are also corresponding subscript setters:
```dart
    list[0] = "item"
    map["key"] = "value"
```
These are equivalent to method calls whose signature is [_]=(_) and whose arguments are both the subscript (or subscripts) and the value on the right-hand side.

# Control Flow

Control flow is used to determine which chunks of code are executed and how many times. Branching statements and expressions decide whether or not to execute some code and looping ones execute something more than once.

## Truth

All control flow is based on deciding whether or not to do something. This decision depends on some expression’s value. We take the entire universe of possible objects and divide them into two buckets: some we consider “true” and the rest are “false”. If the expression results in a value in the true bucket, we do one thing. Otherwise, we do something else. Obviously, the boolean true is in the “true” bucket and false is in “false”, but what about values of other types? The choice is ultimately arbitrary, and different languages have different rules. This language’s rules follow Ruby:

- The boolean value false is false.
- The null value null is false.
- Everything else is true.

This means 0, empty strings, and empty collections are all considered “true” values.

## If Statements
The simplest branching statement, if lets you conditionally skip a chunk of code. It looks like this:
```dart
    if (ready) System.print("go!")
```
That evaluates the parenthesized expression after if. If it’s true, then the statement after the condition is evaluated. Otherwise it is skipped. Instead of a statement, you can have a block. You may also provide an else branch. It will be executed if the condition is false (and, of course, it can take a block too):
```dart
    if (ready) System.print("go!") else System.print("not ready!")
```
## Logical operators 

Unlike most other operators which are just a special syntax for method calls, the && and || operators are special. This is because they only conditionally evaluate the right operand—they short-circuit.

A && (“logical and”) expression evaluates the left-hand argument. If it’s false, it returns that value. Otherwise it evaluates and returns the right-hand argument.

A || (“logical or”) expression is reversed. If the left-hand argument is true, it’s returned, otherwise the right-hand argument is evaluated and returned:

## The conditional operator ?:
Also known as the “ternary” operator since it takes three arguments, this language has the little “if statement in the form of an expression” you know and love from C and similar languages. It takes a condition expression, followed by ?, followed by a then expression, a :, then an else expression. Just like if, it evaluates the condition. If true, it evaluates and returns the then expression. Otherwise it does the else expression.

## While Statements
It’s hard to write a useful program without executing some chunk of code repeatedly. To do that, you use looping statements. There are two, and they should be familiar if you’ve used other imperative languages.

The simplest, a while statement executes a chunk of code as long as a condition continues to hold. For example:
```dart
    // Hailstone sequence.
    var n = 27
    while (n != 1) {
        if (n % 2 == 0) {
            n = n / 2
        } else {
            n = 3 * n + 1
        }
    }
```
The condition for a while loop can be any expression, and must be surrounded by parentheses. The body of the loop is usually a curly block but can also be a single statement:
```dart
    var n = 27
    while (n != 1) if (n % 2 == 0) n = n / 2 else n = 3 * n + 1
```
## For statements
While statements are useful when you want to loop indefinitely or according to some complex condition. But in most cases, you’re looping through a list, a series of numbers, or some other “sequence” object. That’s what for is, uh, for. It looks like this:
```dart
    for (beatle in ["george", "john", "paul", "ringo"]) {
        System.print(beatle)
    }
```
A for loop has three components:

1. A variable name to bind. In the example, that’s beatle. The language will create a new variable with that name whose scope is the body of the loop.
2. A sequence expression. This determines what you’re looping over. It gets evaluated once before the body of the loop. In this case, it’s a list literal, but it can be any expression.
3. A body. This is a curly block or a single statement. It gets executed once for each iteration of the loop.

## Break statements
Sometimes, right in the middle of a loop body, you decide you want to bail out and stop. To do that, you can use a break statement. It’s just the break keyword all by itself. That immediately exits out of the nearest enclosing while or for loop.
```dart
    for (i in [1, 2, 3, 4]) {
        System.print(i)           //> 1
        if (i == 3) break         //> 2
    }                           //> 3
```
## Continue statements
During the execution of a loop body, you might decide that you want to skip the rest of this iteration and move on to the next one. You can use a continue statement to do that. It’s just the continue keyword all by itself. Execution will immediately jump to the beginning of the next loop iteration (and check the loop conditions).
```dart
    for (i in [1, 2, 3, 4]) {
        if (i == 2) continue      //> 1
        System.print(i)           //> 3
    }                           //> 4
```
## Numeric ranges
Lists are one common use for for loops, but sometimes you want to walk over a sequence of numbers, or loop a number of times. For that, you can create a range, like so:
```dart
    for (i in 1..100) {
        System.print(i)
    }
```
## The iterator protocol
Lists and ranges cover the two most common kinds of loops, but you should also be able to define your own sequences. To enable that, the semantics of for are defined in terms of an “iterator protocol”. The loop itself doesn’t know anything about lists or ranges, it just knows how to call two particular methods on the object that resulted from evaluating the sequence expression.

When you write a loop like this:
```dart
    for (i in 1..100) {
        System.print(i)
    }
```
The language sees it something like this:
```dart
    var iter_ = null
    var seq_ = 1..100
    while (iter_ = seq_.iterate(iter_)) {
        var i = seq_.iteratorValue(iter_)
        System.print(i)
    }
```
First, the language evaluates the sequence expression and stores it in a hidden variable (written seq_ in the example but in reality it doesn’t have a name you can use). It also creates a hidden “iterator” variable and initializes it to null.

Each iteration, it calls iterate() on the sequence, passing in the current iterator value. (In the first iteration, it passes in null.) The sequence’s job is to take that iterator and advance it to the next element in the sequence. (Or, in the case where the iterator is null, to advance it to the first element). It then returns either the new iterator, or false to indicate that there are no more elements.

If false is returned, the language exits out of the loop and we’re done. If anything else is returned, that means that we have advanced to a new valid element. To get that, the language then calls iteratorValue() on the sequence and passes in the iterator value that it just got from calling iterate(). The sequence uses that to look up and return the appropriate element.

The built-in List and Range types implement iterate() and iteratorValue() to walk over their respective sequences. You can implement the same methods in your classes to make your own types iterable.

# Variables

Variables are named slots for storing values. You define a new variable using a var statement, like so:
```dart
    var a = 1 + 2
```
This creates a new variable a in the current scope and initializes it with the result of the expression following the =. Once a variable has been defined, it can be accessed by name as you would expect.

True block scope applies, a variable exists from the point where it is defined until the end of the block where that definition appears. Variables defined at the top level of a script are top-level and are visible to the module system. All other variables are local. Declaring a variable in an inner scope with the same name as an outer one is called shadowing and is not an error (although it’s not something you likely intend to do much). Declaring a variable with the same name in the same scope is an error.

After a variable has been declared, you can assign to it using =. An assignment walks up the scope stack to find where the named variable is declared. It’s an error to assign to a variable that isn’t defined. this language doesn’t roll with implicit variable definition. When used in a larger expression, an assignment expression evaluates to the assigned value.
```dart
    var a = "before"
    System.print(a = "after") //> after
```
If the left-hand side is some more complex expression than a bare variable name, then it isn’t an assignment. Instead, it’s calling a setter method.

# Classes
Every value is an object, and every object is an instance of a class. Even true and false are full-featured objects—instances of the Bool class.

Classes define an objects behavior and state. Behavior is defined by methods which live in the class. Every object of the same class supports the same methods. State is defined in fields, whose values are stored in each instance.

## Defining a class
Classes are created using the class keyword, unsurprisingly:
```dart
    class Unicorn {}
    This creates a class named Unicorn with no methods or fields.
```
## Methods
To let our unicorn do stuff, we need to give it methods.
```dart
    class Unicorn {
        prance() {
            System.print("The unicorn prances in a fancy manner!")
        }
    }
```
This defines a prance() method that takes no arguments. To add parameters, put their names inside the parentheses:
```dart
    class Unicorn {
        prance(where, when) {
            System.print("The unicorn prances in %(where) at %(when).")
        }
    }
```
It’s often natural to have the same conceptual operation work with different sets of arguments. In other languages, you’d define a single method for the operation and have to check for missing optional arguments. They are different methods that you implement separately.

In addition to named methods with parameter lists, this language has a bunch of other different syntaxes for methods. Your classes can define all of them.

## Getters
A getter leaves off the parameter list and the parentheses:
```dart
    class Unicorn {
        // Unicorns are always fancy.
        isFancy { true }
    }
```
## Setters
A setter has = after the name, followed by a single parenthesized parameter:
```dart
    class Unicorn {
        rider=(value) {
            System.print("I am being ridden by %(value).")
        }
    }
```
By convention, the parameter is usually named value but you can call it whatever makes your heart flutter.

## Operators
Prefix operators, like getters, have no parameter list:
```dart
    class Unicorn {
        - {
            System.print("Negating a unicorn is weird.")
        }
    }
```
Infix operators, like setters, have a single parenthesized parameter for the right-hand operand:
```dart
    class Unicorn {
        -(other) {
            System.print("Subtracting %(other) from a unicorn is weird.")
        }
    }
```
A subscript operator puts the parameters inside square brackets and can have more than one:
```dart
    class Unicorn {
        [index] {
            System.print("Unicorns are not lists!")
        }

        [x, y] {
            System.print("Unicorns are not matrices either!")
        }
    }
```
Unlike with named methods, you can’t define a subscript operator with an empty parameter list.

As the name implies, a subscript setter looks like a combination of a subscript operator and a setter:
```dart
    class Unicorn {
        [index]=(value) {
            System.print("You can't stuff %(value) into me at %(index)!")
        }
    }
```
## Method Scope

The this keyword works sort of like a variable, but has special behavior. It always refers to the instance whose method is currently being executed. This lets you invoke methods on “yourself”.

It’s an error to refer to this outside of a method. However, it’s perfectly fine to use it inside a function declared inside a method. When you do, this still refers to the instance whose method is being called.

This is unlike Lua and JavaScript which can “forget” this when you create a callback inside a method. This language does what you want here and retains the reference to the original object.

(In technical terms, a function’s closure includes this. This language can do this because it makes a distinction between methods and functions.)

Every language has to decide how to handle this and there is a surprising plethora of approaches. Our approach to resolving a name inside a method works like this:

1. If there is a local variable inside the method with that name, that wins.
2. Else, if the name starts with a lowercase letter, treat it like a method on this.
3. Otherwise, look for a variable with that name in the surrounding scope.

Distinguishing self sends from outer variables based on the case of the first letter in the name probably seems weird but it works surprisingly well. Method names are lowercase. Class names are capitalized.

## Constructors
We’ve seen how to define kinds of objects and how to declare methods on them. Our unicorns can prance around, but we don’t actually have any unicorns to do it. To create instances of a class, we need a constructor. You define one like so:
```dart
    class Unicorn {
        construct new(name, color) {
            System.print("My name is " + name + " and I am " + color + ".")
        }
    }
```
The construct keyword says we’re defining a constructor, and new is its name. All constructors have names. The word “new” isn’t special, it’s just a common constructor name. Giving constructors names is handy because it means you can have more than one, and each can clarify how it creates the instance. There is no default constructor. This is useful because some classes aren’t designed to be constructed. If you have an abstract base class that just contains methods to be inherited by other classes, it doesn’t need and won’t have a constructor.

Like other methods, constructors can obviously have arguments, and can be overloaded by arity. A constructor must be a named method with a (possibly empty) argument list. Operators, getters, and setters cannot be constructors.

A constructor returns the instance of the class being created, even if you don’t explicitly use return. It is valid to use return inside of a constructor, but it is an error to have an expression after the return. That rule applies to return this as well, return handles that implicitly inside a constructor, so just return is enough.

## Fields
All state stored in instances is stored in fields. Each field has a name that starts with an underscore. Unlike variables, fields are implicitly declared by simply assigning to them. If you access a field before it has been initialized, its value is null.

### Encapsulation
All fields are private—an object’s fields can only be directly accessed from within methods defined on the object’s class. In short, if you want to make a property of an object visible, you need to define a getter to expose it. To allow outside code to modify the field, you need to provide setters to provide access. 

This might be different from what you’re used to, so here are two important facts:

- You can’t access fields from a base class.
- You can’t access fields on another instance of your own class.

One thing we’ve learned in the past forty years of software engineering is that encapsulating state tends to make code easier to maintain, so we default to keeping your object’s state pretty tightly bundled up. Don’t feel that you have to or even should define getters or setters for most of your object’s fields.

## Static Fields
A name that starts with two underscores is a static field. They work similar to fields except the data is stored on the class itself, and not the instance. They can be used in both instance and static methods. 

## Inheritance 
A class can inherit from a “parent” or superclass. When you invoke a method on an object of some class, if it can’t be found, it walks up the chain of superclasses looking for it there.

By default, any new class inherits from Object, which is the superclass from which all other classes ultimately descend. You can specify a different parent class using is when you declare the class:
```dart
    class Pegasus is Unicorn {}
```
The metaclass hierarchy does not parallel the regular class hierarchy. So, if Pegasus inherits from Unicorn, Pegasus’s metaclass does not inherit from Unicorn’s metaclass. In more prosaic terms, this means that static methods are not inherited.

### Super

Sometimes you want to invoke a method on yourself, but using methods defined in one of your superclasses. You typically do this in an overridden method when you want to access the original method being overridden.

To do that, you can use the special super keyword as the receiver in a method call
```dart
    class Pegasus is Unicorn {
        construct new(name) {
            super(name)
            super.method()
        }
    }
```
## Attributes

A class and methods within a class can be tagged with ‘meta attributes’.
Like this:
```dart
    #hidden = true
    class Example {}
```
These attributes are metadata, they give you a way to annotate and store any additional information about a class, which you can optionally access at runtime. This information can also be used by external tools, to provide additional hints and information from code to the tool.

Attributes are placed before a class or method definition, and use the # hash/pound symbol. They can be
- a #key on it’s own
- a #key = value
- a #group(with, multiple = true, keys = "value")

An attribute key can only be a Name. This is the same type of name as a method name, a class name or variable name, an identifier that matches the identifier rules. A name results in a String value at runtime.

An attribute value can be any of these literal values: Name, String, Bool, Num. Values cannot contain expressions, just a value, there is no compile time evaluation. Groups can span multiple lines, methods have their own attributes, and duplicate keys are valid.

### Accessing attributes at runtime

By default, attributes are compiled out and ignored.

For an attribute to be visible at runtime, mark it for runtime access using an exclamation:
```dart
    #doc = "not runtime data"
    #!runtimeAccess = true
    #!maxIterations = 16
```
Attributes at runtime are stored on the class. You can access them via YourClass.attributes. The attributes field on a class will be null if a class has no attributes or if it’s attributes aren’t marked.

If the class contains class or method attributes, it will be an object with two getters:

YourClass.attributes.self for the class attributes
YourClass.attributes.methods for the method attributes
Attributes are stored by group in a regular Map. Keys that are not grouped, use null as the group key.

Values are stored in a list, since duplicate keys are allowed, multiple values need to be stored. They’re stored in order of definition.

Method attributes are stored in a map by method signature, and each method has it’s own attributes that match the above structure. The method signature is prefixed by static or foreign static as needed.

Let’s see what that looks like:
```dart
    // Example.attributes.self = 
    // { 
    //   null: { "key":[null] }, 
    //   group: { "key":[value, 32, false] }
    // }

    #!key
    #ignored //compiled out
    #!group(key=value, key=32, key=false)
    class Example {
        #!getter
        getter {}

        // { regular(_,_): { null: { regular:[null] } } }
        #!regular
        regular(arg0, arg1) {}

        // { static other(): { null: { isStatic:[true] } } }
        #!isStatic = true
        static other() {}

        // { foreign static example(): { null: { isForeignStatic:[32] } } }
        #!isForeignStatic=32
        foreign static example()
    }
```
# Functions

Like many languages today, functions are little bundles of code you can store in a variable, or pass as an argument to a method. Notice there’s a difference between function and method. Since this language is object-oriented, most of your code will live in methods on classes, but free-floating functions are still eminently handy. Functions are objects like everything else, instances of the Fn class.

To create a function, we call Fn.new, which takes a block to execute. To call the function, we use .call() on the function instance.

## Function parameters
Of course, functions aren’t very useful if you can’t pass values to them. The function above takes no arguments. To change that, you can provide a parameter list surrounded by | immediately after the opening brace of the body.

To pass arguments to the function, pass them to the call method:
```dart
    var sayMessage = Fn.new {|recipient, message|
    System.print("message for %(recipient): %(message)")
    }
```
It’s an error to call a function with fewer arguments than its parameter list expects. If you pass too many arguments, the extras are ignored.

## Function returns
The body of a function is a block. If it is a single expression—more precisely if there is no newline after the { or parameter list—then the function implicitly returns the value of the expression Otherwise, the body returns null by default. You can explicitly return a value using a return statement.

## Closures
As you expect, functions are closures—they can access variables defined outside of their scope. They will hold onto closed-over variables even after leaving the scope where the function is defined:
```dart
    class Counter {
        static create() {
            var i = 0
            return Fn.new { i = i + 1 }
        }
    }
```
Here, the create method returns the function created on its second line. That function references a variable i declared outside of the function. Even after the function is returned from create, it is still able to read and assign toi:
```dart
    var counter = Counter.create()
    System.print(counter.call()) //> 1
    System.print(counter.call()) //> 2
    System.print(counter.call()) //> 3
```
## Block arguments

Very frequently, functions are passed to methods to be called. There are countless examples of this, like list can be filtered using a method where which accepts a function:
```dart
    var list = [1, 2, 3, 4, 5]
    var filtered = list.where(Fn.new {|value| value > 3 }) 
    System.print(filtered.toList) //> [4, 5]
```
This syntax is a bit less fun to read and write, so we implement the block argument concept. When a function is being passed to a method, and is the last argument to the method, it can use a shorter syntax: just the block part.

Let’s use a block argument for list.where, it’s the last (only) argument:
```dart
    var list = [1, 2, 3, 4, 5]
    var filtered = list.where {|value| value > 3 } 
    System.print(filtered.toList) //> [4, 5]
```
We’ve seen this before in a previous page using map and where:
```dart
    numbers.map {|n| n * 2 }.where {|n| n < 100 }
```
# Concurrency
Lightweight concurrency is a key feature and it is expressed using fibers. They control how all code is executed, and take the place of exceptions in error handling.

Fibers are a bit like threads except they are cooperatively scheduled. That means this language doesn’t pause one fiber and switch to another until you tell it to. You don’t have to worry about context switches at random times and all of the headaches those cause.

The language takes care of all of the fibers in the VM, so they don’t use OS thread resources, or require heavyweight context switches. Each just needs a bit of memory for its stack. A fiber will get garbage collected like any other object when not referenced any more, so you can create them freely.

They are lightweight enough that you can, for example, have a separate fiber for each entity in a game. We can handle thousands of them without breaking a sweat.

You can spawn new fibers using the Fiber class’s constructor:
```dart
    var fiber = Fiber.new {
        System.print("This runs in a separate fiber.")
    }
```
It takes a function containing the code the fiber should execute. The function can take zero or one parameter, but no more than that. Creating the fiber does not immediately run it. It just wraps the function and sits there, waiting to be activated.

Once you’ve created a fiber, you run it by calling its call() method:
```dart
    fiber.call()
```
This suspends the current fiber and executes the called one until it reaches the end of its body or until it passes control to yet another fiber. If it reaches the end of its body, it is considered done.

## Yield
The main difference between fibers and functions is that a fiber can be suspended in the middle of its operation and then resumed later. Calling another fiber is one way to suspend a fiber, but that’s more or less the same as one function calling another.

Things get interesting when a fiber yields. A yielded fiber passes control back to the fiber that ran it, but remembers where it is. The next time the fiber is called, it picks up right where it left off and keeps going. You make a fiber yield by calling the static yield() method on Fiber.

Note that even though this program uses concurrency, it is still deterministic. You can reason precisely about what it’s doing and aren’t at the mercy of a thread scheduler playing Russian roulette with your code.

## Passing values
Calling and yielding fibers is used for passing control, but it can also pass data. When you call a fiber, you can optionally pass a value to it. If you create a fiber using a function that takes a parameter, you can pass a value to it through call(). If the fiber has yielded and is waiting to resume, the value you pass to call becomes the return value of the yield() call when it resumes:

Fibers can also pass values back when they yield. If you pass an argument to yield(), that will become the return value of the call() that was used to invoke the fiber.

This is sort of like how a function call may return a value, except that a fiber may return a whole sequence of values, one every time it yields.

## Full coroutines
What we’ve seen so far is very similar to what you can do with languages like Python and C# that have generators. Those let you define a function call that you can suspend and resume. When using the function, it appears like a sequence you can iterate over.

Our fibers can do that, but they can do much more. Like Lua, they are full coroutines—they can suspend from anywhere in the callstack. The function you use to create a fiber can call a method that calls another method that calls some third method which finally calls yield. When that happens, all of those method calls — the entire callstack — gets suspended. For example:
```dart
    var fiber = Fiber.new {
        (1..10).each {|i|
            Fiber.yield(i)
        }
    }
```
Here, we’re calling yield() from within a function being passed to the each() method. This works fine because that inner yield() call will suspend the call to each() and the function passed to it as a callback.

## Transferring control
Fibers have one more trick up their sleeves. When you execute a fiber using call(), the fiber tracks which fiber it will return to when it yields. This lets you build up a chain of fiber calls that will eventually unwind back to the main fiber when all of the called ones yield or finish.

This is usually what you want. But if you’re doing something low level, like writing your own scheduler to manage a pool of fibers, you may not want to treat them explicitly like a stack.

For rare cases like that, fibers also have a transfer() method. This switches execution to the transferred fiber and “forgets” the fiber that was transferred from. The previous one is suspended, leaving it in whatever state it was in. You can resume the previous fiber by explicitly transferring back to it, or even calling it. If you don’t, execution stops when the last transferred fiber returns.

Where call() and yield() are analogous to calling and returning from functions, transfer() works more like an unstructured goto. It lets you freely switch control between a number of fibers, all of which act as peers to one another.

# Error Handling
## Syntax errors
The first errors you’re likely to run into are syntax errors. These include simple bugs where your code doesn’t follow the language’s grammar. Some slightly more “semantic” errors fall into this bucket too. Things like using a variable that hasn’t been defined, or declaring two variables with the same name in the same scope. Note that it does this before it executes any code. Unlike some other scripting languages, this language tries to help you find your errors as soon as possible when it can. If it starts running your code, you can be sure you don’t have any errors related to syntax or variable scope.

## Runtime errors
Alas, just fixing all of the “compile-time” errors doesn’t mean your code does what you want. Your program may still have errors that can’t be detected statically. Since they can’t be found until your code is run, they’re called “runtime” errors.

Most runtime errors come from the VM itself. They arise from code trying to perform an operation that the VM can’t do. The most common error is a “method not found” one. If you call a method on an object and its class (and all of its superclasses) don’t define that method, there’s nothing the VM can do.

Then it stops executing code. Unlike some other languages, this language doesn’t keep plugging away after a runtime error has occurred. A runtime error implies there’s a bug in your code and it wants to draw your attention to it. To help you out, it prints a stack trace showing where in the code the error occurred, and all of the method calls that led to it.

## Handling runtime errors
Most of the time, runtime errors indicate a bug in your code and the best solution is to fix the bug. However, sometimes it’s useful to be able to handle them at, uh, runtime.

When a runtime error occurs, the current fiber is aborted. Normally, the VM will also abort any fibers that invoked that one, all the way to the main fiber, and then exit the VM. However, you can run a fiber using the try method. If a runtime error occurs in the called fiber, the error is captured and the try method returns the error message as a string.

Most runtime errors come from within the VM, but you may want to be able to cause your own runtime errors to occur. This can be done by calling the abort() static method on Fiber.

## Failures
The last flavor of errors is the highest-level one. All of the above errors indicate bugs—places where the code itself is incorrect. But some errors indicate that the code simply couldn’t accomplish its task for unforeseeable reasons. We’ll call these “failures”.

Consider a program that reads in a string of input from the user and parses it to a number. Many strings are not valid numbers, so this parsing can fail. The only way the program could prevent that failure is by validating the string before its parsed, but validating that a string is a number is pretty much the same thing as parsing it.

For cases like this where failure can occur and the program will want to handle it, fibers and try() are too coarse-grained to work with. Instead, these operations will indicate failure by returning some sort of error indication.

For example, a method for parsing a number could return a number on success and null to indicate parsing failed. Since the language is dynamically typed, it’s easy and natural for a method to return different types of values.

# Modularity
Once you start writing programs that are more than little toys, you quickly run into two problems:

- You want to break them down into multiple smaller files to make it easier to find your way around them.
- You want to reuse pieces of them across different programs.

To address those, the language has a simple module system. A file containing code defines a module. A module can use the code defined in another module by importing it. You can break big programs into smaller modules that you import, and you can reuse code by having multiple programs share the use of a single module.

The language does not have a single global scope. Instead, each module has its own top-level scope independent of all other modules. This means, for example, that two modules can define a top-level variable with the same name without causing a name collision. Each module is, well, modular.

## Importing
To load and execute other modules, you use an import statement:
```dart
    import "beverages" for Coffee, Tea
```
This finds a module named “beverages” and executes its source code. Then, it looks up two top-level variables, Coffee and Tea in that module and creates new variables in this module with their values. This statement can appear anywhere a variable declaration is allowed, even inside blocks.

If you need to import a variable under a different name, you can use import "..." for Name as OtherName. This looks up the top-level variable Name in that module, but declares a variable called OtherName in this module with its value. If you want to load a module, but not bind any variables from it, you can omit the for clause.  That’s the basic idea. Now let’s break it down into each of the steps it performs:

1. Locate the source code for the module.
2. Execute the imported module’s code.
3. Bind new variables in the importing module to values defined in the imported module.

## Locating a module

The first thing you need to do to import a module is actually find the code for it. The import specifies a name—some arbitrary string that is used to uniquely identify the module. The embedding application controls how that string is used to locate a blob of source code.

## Executing the module

Once we have the source code for a module, we need to run it. First, the VM takes the fiber that is executing the import statement in the importing module and pauses it.

Then it creates a new module object—a new fresh top-level scope, basically—and a new fiber. It executes the new module’s code in that fiber and scope. The module can run whatever imperative code it wants and define whatever top-level variables it wants.

When the module’s code is done being executed and its fiber completes, the suspended fiber for the importing module is resumed. This suspending and resuming is recursive. So, if “a” imports “b” which imports “c”, both “a” and “b” will be suspended while “c” is running. When “c” is done, “b” is resumed. Then, when “b” completes, “a” is resumed.

Think of it like traversing the tree of imports, one node at a time. At any given point in time, only one module’s code is running.

## Binding variables

Once the module is done executing, the last step is to actually import some data from it. Any module can define “top-level” variables. These are simply variables declared outside of any method or function. These are visible to anything inside the module, but they can also be exported and used by other modules. 

## Shared imports

Earlier, I described a program’s set of modules as a tree. Of course, it’s only a tree of modules if there are no shared imports. But consider a program like:
```dart
    // main.crd
    import "a"
    import "b"

    // a.crd
    import "shared"

    // b.crd
    import "shared"

    // shared.crd
    System.print("Shared!")
```
Here, “a” and “b” both want to use “shared”. If “shared” defines some top-level state, we only want a single copy of that in memory. To handle this, a module’s code is only executed the first time it is loaded. After that, importing the module again just looks up the previously loaded module. Internally, the VM maintains a map of every module it has previously loaded. When a module is imported, the VM looks for it in that map first before it calls out to the embedder for its source. In other words, in that list of steps above, there’s an implicit zeroth step: “See if we already loaded the module and reuse it if we did”. That means the above program only prints “Shared!” once.

## Cyclic imports

You can even have cycles in your imports, provided you’re a bit careful with them. The loading process, in detail, is:

- See if we have already created a module with the given name.
- If so, use it.
- Otherwise, create a new module with the name and store it in the module registry.
- Create a fiber for it and execute its code.

Note the order of the last two steps. When a module is loaded, it is added to the registry before it is executed. This means if an import for that same module is reached while the module itself or one of its imports is executing, it will be found in the registry and the cycle is short-circuited.

## Exiting a module early
Although the return statement is normally used to exit from a method or a function, it can also be used from a module’s top-level code to exit the module. For example, if the script consists of a single module, this code would exit the module (and therefore the script) early.