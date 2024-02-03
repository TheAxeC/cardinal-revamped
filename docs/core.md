# Object Class
## Static Methods
### **same**(obj1, obj2)
Returns `true` if *obj1* and *obj2* are the same. For value types, this returns `true` if the objects have equivalent state. In other words, numbers, strings, booleans, and ranges compare by value. For all other objects, this returns `true` only if *obj1* and *obj2* refer to the exact same object in memory. This is similar to the built in `==` operator in Object except that this cannot be overriden. It allows you to reliably access the built-in equality semantics even on user-defined classes.
## Methods
### **!** operator
Returns `false`, since most objects are considered true.
### **==**(other) and **!=**(other) operators
Compares two objects using built-in equality. This compares value types by value, and all other objects are compared by identity, two objects are equal only if they are the exact same object.
### **is**(class) operator
Returns `true` if this object's class or one of its superclasses is `class`. 
It is a runtime error if `class` is not a Class.
### **toString**
A default string representation of the object.
### **type**
The Class of the object.


# Class Class
## Methods
### **name**
The name of the class.
### **supertype**
The superclass of this class. A class with no explicit superclass implicitly inherits Object. Object forms the root of the class hierarchy and has no supertype.
### **toString**
A default string representation of the object.
### **attributes**
The attributes of the class.


# Bool Class
Boolean values. There are two instances, true and false.
## Methods
### **! operator**
Returns the logical complement of the value.
### **toString**
The string representation of the value, either "true" or "false".


# Fiber Class
A lightweight coroutine.
## Static Methods
## Fiber.**abort**(message)
Raises a runtime error with the provided message. If the message is null, does nothing.
### Fiber.**current**
The currently executing fiber.
### Fiber.**new**(function)
Creates a new fiber that executes `function` in a separate coroutine when the fiber is run. Does not immediately start running the fiber.  `function` must be a function (an actual Fn instance, not just an object with a `call()` method) and it may only take zero or one parameters.
### Fiber.**suspend**()
Pauses the current fiber, and stops the interpreter. Control returns to the host application. Typically, you store a reference to the fiber using `Fiber.current` before calling this. The fiber can be resumed later by calling or transferring to that reference. If there are no references to it, it is eventually garbage collected. Much like `yield()`, returns the value passed to `call()` or `transfer()` when the fiber is resumed.
### Fiber.**yield**()
Pauses the current fiber and transfers control to the parent fiber. "Parent" here means the last fiber that was started using `call` and not `transfer`. When resumed, the parent fiber's `call()` method returns `null`. If a yielded fiber is resumed by calling `call()` or `transfer()` with an argument, `yield()` returns that value. If it was resumed by calling `call()` or `transfer()` with no argument, it returns `null`. If there is no parent fiber to return to, this exits the interpreter. This can be useful to pause execution until the host application wants to resume it later.
### Fiber.**yield**(value)
Similar to `Fiber.yield` but provides a value to return to the parent fiber's `call`.
## Methods
### **call**()
Starts or resumes the fiber if it is in a paused state.
### **call**(value)
Start or resumes the fiber if it is in a paused state. If the fiber is being
started for the first time, and its function takes a parameter, `value` is
passed to it. If the fiber is being resumed, `value` becomes the returned value of the fiber's call to `yield`
### **error**
The error message that was passed when aborting the fiber, or `null` if the fiber has not been aborted.
### **isDone**
Whether the fiber's main function has completed and the fiber can no longer be run. This returns `false` if the fiber is currently running or has yielded.
### **try**()
Tries to run the fiber. If a runtime error occurs in the called fiber, the error is captured and is returned as a string. If the called fiber raises an error, it can no longer be used.
### **try**(value)
If the fiber is being started for the first time, and its function takes a parameter, `value` is passed to it.
### **transfer**()
Pauses execution of the current running fiber, and transfers control to this fiber. Unlike `call`, `transfer` doesn't track the origin of the transfer.
### **transfer**(value)
Pauses execution of the current running fiber, and transfers control to this fiber. Similar to `transfer`, but a value can be passed between the fibers.
### **transferError**(error)
Transfer to this fiber, but set this fiber into an error state.  The `fiber.error` value will be populated with the value in `error`.


# Fn Class
A first class function, an object that wraps an executable chunk of code.
## Static Methods
### Fn.**new**(function)
Creates a new function from... `function`. Of course, `function` is already a
function, so this really just returns the argument. It exists mainly to let you
create a "bare" function when you don't want to immediately pass it as a block
argument to some other method. 
It is a runtime error if `function` is not a function.
## Methods
### **arity**
The number of arguments the function requires.
### **toString**
A default string representation of the object.
### **call**(args...)
Invokes the function with the given arguments. 
It is a runtime error if the number of arguments given is less than the arity of the function. If more arguments are given than the function's arity they are ignored.


# Null Class
## Methods
### **! operator**
Returns `true`, since `null` is considered
### **toString**
The string representation of the value, "null".


# Num Class
## Static Methods
### Num.**fromString**(value)
Attempts to parse `value` as a decimal literal and return it as an instance of `Num`. If the number cannot be parsed `null` will be returned. 
It is a runtime error if `value` is not a string.
### Num.**infinity**
The value of infinity.
### Num.**nan**
One value representing a NaN. Provides a default NaN number suitable for the vm internal values.
### Num.**pi**
The value of pi.
## Methods
### **toString**
The string representation of the number.
### **-** operator
Negates the number.
### **-**(other), **+**(other), **/**(other), **\***(other) operators
The usual arithmetic operators you know and love. All of them do 64-bit floating point arithmetic. 
It is a runtime error if the right-hand operand is not a number. The language doesn't roll with implicit conversions.
### **%**(denominator) operator
Also known as mod or modulus. The floating-point remainder of this number divided by `denominator`. The returned value has the same sign as `this`. 
It is a runtime error if `denominator` is not a number.
### **&lt;**(other), **&gt;**(other), **&lt;=**(other), **&gt;=**(other) operators
Compares this and `other`, returning `true` or `false` based on how the numbers are ordered. 
It is a runtime error if `other` is not a number.
### **~** operator
Performs *bitwise* negation on the number. The number is first converted to a 32-bit unsigned value, which will truncate any floating point value. The bits of the result of that are then negated, yielding the result.
### **&**(other) operator
Performs bitwise and on the number. Both numbers are first converted to 32-bit unsigned values. The result is then a 32-bit unsigned number where each bit is `true` only where the corresponding bits of both inputs were `true`. 
It is a runtime error if `other` is not a number.
### **|**(other) operator
Performs bitwise or on the number. Both numbers are first converted to 32-bit unsigned values. The result is then a 32-bit unsigned number where each bit is `true` only where the corresponding bits of one or both inputs were `true`. 
It is a runtime error if `other` is not a number.
### **^**(other) operator
Performs bitwise exclusive or on the number. Both numbers are first converted to 32-bit unsigned values. The result is then a 32-bit unsigned number where each bit is `true` only where the corresponding bits of one (but not both) inputs were `true`. Each bit is therefore `false` if the corresponding bits of both inputs were either both `true` or both `false`. 
It is a runtime error if `other` is not a number.
### **&lt;&lt;**(other) operator
Performs a bitwise left shift on the number. Internally, both numbers are first converted to 32-bit unsigned values and C's left shift operator is then applied to them. 
It is a runtime error if `other` is not a number.
### **&gt;&gt;**(other) operator
Performs a bitwise right shift on the number. Internally, both numbers are first converted to 32-bit unsigned values and C's right shift operator is then applied to them. 
It is a runtime error if `other` is not a number.
### **..**(other) operator
Creates a Range representing a consecutive range of numbers from the beginning number to the ending number.
### **...**(other) operator
Creates a Range representing a consecutive range of numbers from the beginning number to the ending number not including the ending number.


# List Class
An indexable contiguous collection of elements.
## Static Methods
### List.**filled**(size, element)
Creates a new list with `size` elements, all set to `element`. 
It is a runtime error if `size` is not a non-negative integer.
### List.**new**()
Creates a new empty list. Equivalent to `[]`.
## Methods
### **add**(item)
Appends `item` to the end of the list. Returns the added item.
### **clear**()
Removes all elements from the list.
### **count**
The number of elements in the list.
### **indexOf**(value)
Returns the index of `value` in the list, if found. If not found, returns -1.
### **insert**(index, item)
Inserts the `item` at `index` in the list. The `index` may be one past the last index in the list to append an element.
If `index` is negative, it counts backwards from the end of the list. It bases this on the length of the list *after* inserted the element, so that `-1` will append the element, not insert it before the last element.
Returns the inserted item.
It is a runtime error if the index is not an integer or is out of bounds.
### **iterate**(iterator), **iteratorValue**(iterator)
Implements the iterator protocol for iterating over the elements in the list.
### **remove**(value)
Removes the first value found in the list that matches the given `value`, using regular equality to compare them. All trailing elements are shifted up to fill in where the removed element was. Returns the removed value, if found. If the value is not found in the list, returns null.
### **removeAt**(index)
Removes the element at `index`. If `index` is negative, it counts backwards from the end of the list where `-1` is the last element. All trailing elements are shifted up to fill in where the removed element was. Returns the removed item. 
It is a runtime error if the index is not an integer or is out of bounds.
### **[**index**]** operator
Gets the element at `index`. If `index` is negative, it counts backwards from the end of the list where `-1` is the last element. If `index` is a [Range](range.html), a new list is populated from the elements in the range. You can use `list[0..-1]` to shallow-copy a list. 
It is a runtime error if the index is not an integer or range, or is out of bounds.
### **[**index**]=**(item) operator
Replaces the element at `index` with `item`. If `index` is negative, it counts backwards from the end of the list where `-1` is the last element. 
It is a runtime error if the index is not an integer or is out of bounds.


# Map Class
An associative collection that maps keys to values. 
## Static Method
### Map.**new**()
Creates a new empty map. Equivalent to `{}`.
## Methods
### **clear**()
Removes all entries from the map.
### **containsKey**(key)
Returns `true` if the map contains `key` or `false` otherwise.
### **count**
The number of entries in the map.
### **keys**
A Sequence that can be used to iterate over the keys in the map. Note that iteration order is undefined. All keys will be iterated over, but may be in any order, and may even change between invocations.
### **remove**(key)
Removes `key` and the value associated with it from the map. Returns the value. If the key was not present, returns `null`.
### **values**
A Sequence that can be used to iterate over the values in the map. Note that iteration order is undefined. All values will be iterated over, but may be in any order, and may even change between invocations. If multiple keys are associated with the same value, the value will appear multiple times in the sequence.
### **[**key**]** operator
Gets the value associated with `key` in the map. If `key` is not present in the map, returns `null`.
### **[**key**]=**(value) operator
Associates `value` with `key` in the map. If `key` was already in the map, this replaces the previous association. 
It is a runtime error if the key is not a Bool, Class, Null, Num, Range,or String.
### **iterate**(iterator), **iteratorValue**(iterator)
Implements the iterator protocol for iterating over the keys and values of a map at the same time.
When a map (as opposed to its keys or values separately) is iterated over, each key/value pair is wrapped in a `MapEntry` object. `MapEntry` is a small helper class which has read-only `key` and `value` properties and a familiar `toString` representation. All map entries will be iterated over, but may be in any order, and may even change between invocations.


# Range Class
A range defines a bounded range of values from a starting point to a possibly exclusive endpoint.
## Methods
### **from**
The starting point of the range. A range may be backwards, so this can be
greater than to.
### **to**
The endpoint of the range. If the range is inclusive, this value is included,
otherwise it is not.
### **isInclusive**
Whether or not the range includes `to`. (`from` is always included.)
### **iterate**(iterator), **iteratorValue**(iterator)
Iterates over the range. Starts at `from` and increments by one towards `to` until the endpoint is reached.
### **toString**
The string representation of the range.


# String Class
A string is an immutable array of bytes. Strings usually store text, in which
case the bytes are the UTF-8 encoding of the text's code points. But you can put
any kind of byte values in there you want, including null bytes or invalid
UTF-8. There are a few ways to think of a string:
* As a searchable chunk of text composed of a sequence of textual code points.
* As an iterable sequence of code point numbers.
* As a flat array of directly indexable bytes.

All of those are useful for some problems, so the string API supports all three.
The first one is the most common, so that's what methods directly on the string
class cater to.

In UTF-8, a single Unicode code point&mdash;very roughly a single
"character"&mdash;may encode to one or more bytes. This means you can't
efficiently index by code point. There's no way to jump directly to, say, the
fifth code point in a string without walking the string from the beginning and
counting them as you go.
## Methods
### **contains**(other)
Checks if `other` is a substring of the string. 
It is a runtime error if `other` is not a string.
### **count**
Returns the number of code points in the string. Since UTF-8 is a variable-length encoding, this requires iterating over the entire string, which is relatively slow. If the string contains bytes that are invalid UTF-8, each byte adds one to the count as well.
### **endsWith**(suffix)
Checks if the string ends with `suffix`. 
It is a runtime error if `suffix` is not a string.
### **indexOf**(search)
Returns the index of the first byte matching `search` in the string or `-1` if `search` was not found. 
It is a runtime error if `search` is not a string.
### **indexOf**(search, start)
Returns the index of the first byte matching `search` in the string or `-1` if
`search` was not found, starting at byte offset `start`. The `start` offset can
also be negative, which will be offset relative to end of the string instead.
Searches forward, from the offset to the end of the string. 
It is a runtime error if `search` is not a string or `start` is not an integer
index within the string's byte length.
### **iterate**(iterator), **iteratorValue**(iterator)
Implements the iterator protocol for iterating over the *code points* in the string. If the string contains any bytes that are not valid UTF-8, this iterates over those too, one byte at a time.
### **replace**(old, swap)
Returns a new string with all occurrences of `old` replaced with `swap`.
### **split**(separator)
Returns a list of one or more strings separated by `separator`. 
It is a runtime error if `separator` is not a string or is an empty string.
### **startsWith**(prefix)
Checks if the string starts with `prefix`. 
It is a runtime error if `prefix` is not a string.
### **trim**(chars)
Returns a new string with all code points in `chars` removed from the beginning and end of this string.
### **+**(other) operator
Returns a new string that concatenates this string and `other`. 
It is a runtime error if `other` is not a string.
### **==**(other) operator
Checks if the string is equal to `other`.
### **!=**(other) operator
Check if the string is not equal to `other`.
### **[**index**]** operator
Returns a string containing the code point starting at byte `index`. 
It is a runtime error if `index` is greater than the number of bytes in the string.


# Sequence Class
An abstract base class for any iterable object. Any class that implements the core iterator protocol can extend this to get a number of helpful methods.
## Methods
### **all**(predicate)
Tests whether all the elements in the sequence pass the `predicate`.
Iterates over the sequence, passing each element to the function `predicate`. If it returns something false, stops iterating and returns the value. Otherwise, returns `true`.
```dart
    System.print([1, 2, 3].all {|n| n > 2}) //> false
    System.print([1, 2, 3].all {|n| n < 4}) //> true
```
### **any**(predicate)
Tests whether any element in the sequence passes the `predicate`.
Iterates over the sequence, passing each element to the function `predicate`. If it returns something true, stops iterating and returns that value. Otherwise, returns `false`.
```dart
    System.print([1, 2, 3].any {|n| n < 1}) //> false
    System.print([1, 2, 3].any {|n| n > 2}) //> true
```
### **contains**(element)
Returns whether the sequence contains any element equal to the given element.
### **count**
The number of elements in the sequence.
Unless a more efficient override is available, this will iterate over the sequence in order to determine how many elements it contains.
### **count**(predicate)
Returns the number of elements in the sequence that pass the `predicate`.
Iterates over the sequence, passing each element to the function `predicate` and counting the number of times the returned value evaluates to `true`.
```dart
    System.print([1, 2, 3].count {|n| n > 2}) //> 1
    System.print([1, 2, 3].count {|n| n < 4}) //> 3
```
### **each**(function)
Iterates over the sequence, passing each element to the given `function`.
```dart
    ["one", "two", "three"].each {|word| System.print(word) }
```
### **isEmpty**
Returns whether the sequence contains any elements.
This can be more efficient that `count == 0` because this does not iterate over the entire sequence.
### **join**(separator)
Converts every element in the sequence to a string and then joins the results together into a single string, each separated by `separator`. 
It is a runtime error if `separator` is not a string.
### **join**()
Converts every element in the sequence to a string and then joins the results together into a single string.
### **map**(transformation)
Creates a new sequence that applies the `transformation` to each element in the original sequence while it is iterated.
```dart
    var doubles = [1, 2, 3].map {|n| n * 2 }
    for (n in doubles) {
        System.print(n) //> 2
                        //> 4
                        //> 6
    }
```
The returned sequence is *lazy*. It only applies the mapping when you iterate over the sequence, and it does so by holding a reference to the original sequence.
This means you can use `map(_)` for things like infinite sequences or sequences that have side effects when you iterate over them. But it also means that changes to the original sequence will be reflected in the mapped sequence. To force eager evaluation, just call `.toList` on the result.
```dart
    var numbers = [1, 2, 3]
    var doubles = numbers.map {|n| n * 2 }.toList
    numbers.add(4)
    System.print(doubles) //> [2, 4, 6]
```
### **reduce**(function)
Reduces the sequence down to a single value. `function` is a function that takes two arguments, the accumulator and sequence item and returns the new accumulator value. The accumulator is initialized from the first item in the sequence. Then, the function is invoked on each remaining item in the sequence, iteratively updating the accumulator.  to call this on an empty sequence.
### **reduce**(seed, function)
Similar to above, but uses `seed` for the initial value of the accumulator. If the sequence is empty, returns `seed`.
### **skip**(count)
Creates a new sequence that skips the first `count` elements of the original sequence. The returned sequence is *lazy*. The first `count` elements are only skipped once you start to iterate the returned sequence. Changes to the original sequence will be reflected in the filtered sequence.
### **take**(count)
Creates a new sequence that iterates only the first `count` elements of the original sequence. The returned sequence is *lazy*. Changes to the original sequence will be reflected in the filtered sequence.
### **toList**
Creates a list containing all the elements in the sequence. If the sequence is already a list, this creates a copy of it.
### **where**(predicate)
Creates a new sequence containing only the elements from the original sequence
that pass the `predicate`.
During iteration, each element in the original sequence is passed to the
function `predicate`. If it returns `false`, the element is skipped.
```dart
    var odds = (1..6).where {|n| n % 2 == 1 }
    for (n in odds) {
        System.print(n) //> 1
                        //> 3
                        //> 5
    }
```
The returned sequence is *lazy*. It only applies the filtering when you iterate
over the sequence, and it does so by holding a reference to the original
sequence.
This means you can use `where(_)` for things like infinite sequences or
sequences that have side effects when you iterate over them. But it also means
that changes to the original sequence will be reflected in the filtered
sequence.
To force eager evaluation, just call `.toList` on the result.


# System Class
The System class is a grab-bag of functionality exposed by the VM, mostly for
use during development or debugging.
## Static Methods
### System.**gc**()
Requests that the VM perform an immediate garbage collection to free unused
memory.
### System.**print**(string)
Prints `string` to the console followed by a newline. 
### System.**assert**(condition, expected, message)
Assert the `condition` with `expected`, print PASS or FAIL with message depending on success.


# Meta Class
This class contains static methods to list a module’s top-level variables and to compile expressions and source code into closures (i.e. functions) at runtime.
## Static Methods
### Meta.**getModuleVariables**(module)
Returns a list of all module level variables defined or visible in module. This includes any variables explicitly imported from other modules or implicitly imported from the built-in modules. 
It is a runtime error if module is not a string or cannot be found.
### Meta.**eval**(source)
Compiles source code into a closure and then executes the closure automatically. 
It is a runtime error if source is not a string. It is also an error if the source code cannot be compiled though the compilation errors themselves are not printed.
For example:
```dart
    var a = 2
    var b = 3
    var source = """
    var c = a * b
    System.print(c)
    """
    Meta.eval(source)  //> 6
```
### Meta.**compileExpression**(expression)
Compiles a expression into a closure and then returns the closure. It does not execute it. The closure returns the value of the expression. 
It is a runtime error if expression is not a string. Prints any compilation errors - in which event the closure will be null - but does not throw an error.
For example:
```dart
    var d = 4
    var e = 5
    var expression = "d * e"
    var closure = Meta.compileExpression(expression)
    System.print(closure.call()) //> 20
```
### Meta.**compile**(source)
Compiles source code into a closure and then returns the closure. It does not execute it. 
It is a runtime error if source is not a string. Prints any compilation errors - in which event the closure will be null - but does not throw an error.
For example:
```dart
    /* Enum creates an enum with any number of read-only static members.
    Members are assigned in order an initial integer value (often 0), incremented by 1 each time.
    The enum has:
    1. static property getters for each member,
    2. a static 'startsFrom' property, and
    3. a static 'members' property which returns a list of its members as strings.
    */
    class Enum {
        // Creates a class for the Enum (with an underscore after the name to avoid duplicate definition)
        // and returns a reference to it.
        static create(name, members, startsFrom) {
            if (name.type != String || name == "") Fiber.abort("Name must be a non-empty string.")
            if (members.isEmpty) Fiber.abort("An enum must have at least one member.")
            if (startsFrom.type != Num || !startsFrom.isInteger) {
            Fiber.abort("Must start from an integer.")
            }
            name = name +  "_"
            var s = "class %(name) {\n"
            for (i in 0...members.count) {
            var m = members[i]
            s = s + "  static %(m) { %(i + startsFrom) }\n"
            }
            var mems = members.map { |m| "\"%(m)\"" }.join(", ")
            s = s + "  static startsFrom { %(startsFrom) }\n"
            s = s + "  static members { [%(mems)] }\n}\n"
            s = s + "return %(name)"
            return Meta.compile(s).call()
        }
    }

    var Fruits = Enum.create("Fruits", ["orange", "apple", "banana", "lemon"], 0)
    System.print(Fruits.banana)     //> 2
    System.print(Fruits.startsFrom) //> 0
    System.print(Fruits.members)    //> [orange, apple, banana, lemon]
```