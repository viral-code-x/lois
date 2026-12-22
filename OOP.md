# LOIS Native Object-Oriented Programming

**Status: 100% Implemented — Native OOP Core**

LOIS now has a native object-oriented programming system implemented directly inside its own C runtime.

This is not Python OOP running behind LOIS syntax. Classes, objects, constructors, attributes, methods, inheritance and method execution are handled by LOIS itself.

The agreed native OOP core is implemented and verified through a dedicated regression suite containing 30 tests.

**100% means the agreed core feature set is implemented, not that every possible OOP feature or edge case is perfected.**

---

## 1. Design Philosophy

LOIS is designed around readability through English and mathematics.

The goal is to make programming understandable through concepts and notation people already recognize, rather than requiring them to memorize unfamiliar machine-oriented commands.

Native OOP follows the same philosophy:

- Explicit class declarations.
- Readable constructors and methods.
- Familiar mathematical operators.
- No indentation-based scope.
- Explicit `end class` boundaries.
- Existing LOIS syntax remains the foundation.

Python integration is separate from native OOP. LOIS owns its classes, objects and execution.

## 2. Class Declaration

LOIS supports two class declaration forms.

```lois
character class has

attributes = name, health, attack

end class
```

Alternative:

```lois
class character has

attributes = name, health, attack

end class
```

Both declare a class named `character`.

`end class` closes the declaration. Indentation is visual formatting and does not determine scope.

## 3. Instance Attributes

Declare instance attributes using:

```lois
attributes = name, health, attack, alive
```

Each object receives its own instance attributes.

Inside a constructor or method, `self` refers to the current object.

```lois
self.name is name
self.health = 100
self.alive is True
```

Access and modify object attributes through dot notation:

```lois
output is player.name
output = player.health

player.health = 80
```

## 4. Shared Class Attributes

Class attributes are shared values associated with a class rather than independently stored on each instance.

```lois
character class has

class attributes =
total_characters = 0

attributes = name

constructor = self, name
self.name is name
total_characters += 1

end class
```

Access shared attributes through their class:

```lois
output = Character.total_characters
```

Inherited shared attribute lookup is also supported.

## 5. Constructors

Constructors initialize objects when they are created.

Syntax:

```lois
constructor = self, name, health, attack
```

Example:

```lois
character class has

attributes = name, health, attack, alive

constructor = self, name, health, attack
self.name is name
self.health = health
self.attack = attack
self.alive is True

end class
```

The constructor receives `self` followed by its declared parameters.

## 6. Object Creation

Objects are created by calling their class name.

```lois
player is Character("Alex", 120, 25)
enemy is Character("Enemy", 50, 10)
```

Each object has its own instance attributes.

## 7. Object References and Aliases

Object assignments preserve object identity.

```lois
alex is Character("Alex", 100, 25)

alias is (alex)

alias.health = 80

output = alex.health
```

Output:

```text
80
```

Both variables refer to the same object. Changes through one reference are visible through the other.

Object references can also be passed to methods and returned from methods.

## 8. Methods

Methods define behavior belonging to a class.

```lois
method take_damage = self, amount
self.health -= amount
```

Call methods through an object:

```lois
player.take_damage(20)
```

Methods support:
- Object attributes.
- Parameters.
- Local variables.
- Other methods.
- Conditional statements.
- Loops.
- Collections.
- Return statements.
- Existing LOIS expressions and operators.

## 9. Method-Local Scope

Each OOP method invocation has its own variable scope.

For example:

```lois
method calculate = self
temporary = 99
self.health = temporary
```

The variable `temporary` is removed when the method finishes.

Nested method calls have independent scopes. An inner method can use the same variable name as its caller without overwriting the caller's local variable.

Existing global variables retain their assignment behavior. Methods can modify existing global variables when they are not shadowed by a local variable or parameter.

Method parameters are restored after execution, including when an existing variable has the same name.

## 10. Return Values

Methods use LOIS's `return` instruction.

```lois
method get_health = self
return self.health
```

Returned values are available to the calling expression and are not automatically printed.

Supported and tested return types:

- Numbers.
- Strings.
- Booleans.
- Collections.
- Object references.

Example:

```lois
health = player.get_health()
output = health
```

For evaluated string and object-reference results, parentheses can be used with the `is` assignment form:

```lois
name is (alex.get_name())
target is (holder.get_target())
```

Nested method calls, recursive methods and return-state restoration are also tested.

## 11. Inheritance

A class can inherit from one parent class using `from`.

```lois
class player from character has

attributes = level, inventory, experience

end class
```

The child inherits the parent's declared attributes and available methods.

The child can also introduce its own attributes and methods.

Parent classes must be declared before their children are used.

## 12. Parent Constructors

A child constructor can explicitly invoke its parent constructor.

```lois
class player from character has

attributes = level, inventory

constructor = self, name, health, attack, level
parent constructor = name, health, attack

self.level = level
self.inventory is {}

end class
```

The parent constructor initializes the inherited part of the same object. The child constructor then initializes its additional attributes.

A child class without its own constructor can also use the inherited constructor path.

## 13. Method Overriding

A child class can define a method with the same name as an inherited method.

```lois
base class has

method value = self
return 1

end class

class child from base has

method value = self
return 2

end class

object is Child()
output = object.value()
```

The child implementation is selected when the method is called on a child object.

Other inherited methods remain accessible.

## 14. Compound Assignment

LOIS supports compound addition and subtraction:

```lois
self.health += amount
self.health -= amount

self.experience += amount
```

These operations work with object members as well as ordinary variables.

## 15. Collections and Objects

Objects can contain LOIS collections.

```lois
player class has

attributes = inventory

constructor = self
self.inventory is {}

method add_item = self, item
add item in self.inventory

end class
```

Usage:

```lois
alex is Player()
alex.add_item("sword")
alex.add_item("shield")

output is alex.inventory
```

Output:

```text
{sword,shield}
```

Collections can also be returned from methods.

## 16. Member-Based Output Concatenation

LOIS output expressions can combine text and object member expressions without requiring explicit concatenation operators.

```lois
method announce_attack = self, target
output is self.name " attacks " target.name "!"
```

Example output:

```text
Alex attacks Enemy!
```

## 17. Runtime Error Handling

The implementation detects tested invalid OOP operations, including:

- Calling an unknown method.
- Accessing an unknown attribute.
- Calling a method on a non-object.
- Accessing a member on a non-object.
- Supplying an incorrect method argument count.
- Supplying an incorrect constructor argument count.
- Using an undefined parent class.
- Registering a duplicate class.

## 18. Runtime Architecture

Native OOP is implemented inside LOIS's existing C runtime.

| Component | Responsibility |
|---|---|
| Lexer | Recognizes member-access punctuation and compound operators. |
| Parser | Parses classes, constructors, methods, inheritance, members and calls. |
| AST | Stores class declarations, attributes and method/constructor bodies. |
| Value system | Represents native objects, members and object references. |
| Interpreter | Handles registration, construction, member access, inheritance and method execution. |
| Memory management | Tracks runtime-owned objects and releases their storage. |

The value system supports copying object references without cloning the objects.

Objects are currently owned by a runtime object registry and released during interpreter cleanup. This is not a tracing garbage collector or an individual object-destruction system.

## 19. Implementation Status

**Native OOP Core: 100% Implemented.**

Implemented functionality:

- Native classes and objects.
- Instance attributes.
- Shared class attributes.
- Constructors.
- Parent constructors.
- Object creation.
- Object member access and mutation.
- Object aliases and reference identity.
- Methods and method calls.
- Method-local variable scopes.
- Nested method execution.
- Recursive method calls.
- Method return values.
- Inheritance.
- Inherited method lookup.
- Method overriding.
- Compound assignment on object members.
- Collection insertion into object members.
- Collection returns.
- Member-based output concatenation.
- Runtime error checks for tested invalid operations.
- Runtime object registry and interpreter cleanup.

## 20. OOP Regression Tests

LOIS has a dedicated OOP-only regression suite.

Run it using:

```bash
cmake --build build-oop-native --parallel
python3 tests/oop/run.py
```

The suite contains:

| Test category | Tests |
|---|---:|
| OOP behavior | 22 |
| Runtime error handling | 8 |
| **Total** | **30** |

Behavior tests cover construction, independent instances, member mutation, shared attributes, inheritance, parent constructors, overriding, nested calls, recursion, variable scopes, aliases, collections, output concatenation and return values.

Runtime-error tests cover invalid methods, missing attributes, argument-count errors, undefined inheritance, duplicate classes and invalid member access.

**Latest verified result: 30 passed, 0 failed.**

This result applies to the dedicated OOP suite. It is not a claim that every historical LOIS test is valid or that every possible runtime edge case has been tested.

## 21. Future Improvements

The agreed native OOP core is implemented. Future work can strengthen it through:

- More extensive memory-safety and stress testing.
- More comprehensive runtime diagnostics.
- Additional object lifecycle controls.
- A tracing garbage collector or alternative lifetime-management system.
- More advanced inheritance and polymorphism capabilities.
- Broader regression testing.

These improvements extend the existing implementation; they do not change the completion status of the agreed native OOP core.

---

**Native OOP is part of LOIS itself. It extends the language without replacing its syntax, runtime identity or readability philosophy.**
