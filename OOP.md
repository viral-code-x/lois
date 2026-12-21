# LOIS Object-Oriented Programming

**Status: Experimental — native OOP foundation under development**

LOIS is developing an object-oriented programming system inside its own C runtime. This is native LOIS functionality: it does not require Python, a Python interpreter, or another language runtime.

The purpose of OOP in LOIS is to extend the language without abandoning its central design principle: **code should be readable through English and mathematics.** OOP syntax should feel like a natural part of LOIS, not like Python, Java, or C++ translated into a different spelling.

This document records the agreed syntax and the implementation status. A syntax example describes the target design; it is not automatically a claim that every operation in the example already works.

---

## 1. Design principles

- LOIS remains the language and defines its own syntax and execution rules.
- Python integration is separate from native OOP. Classes are not Python-backed.
- Indentation does not define scope.
- Explicit declarations and terminators define class boundaries.
- Existing LOIS expressions, assignment rules, conditionals, loops, and collections remain the foundation.
- Class attributes are shared by instances of a class.
- Instance attributes belong to individual objects.
- Object assignment and argument passing should preserve object identity.
- Inheritance should reuse parent attributes and behavior without requiring duplicated code.

## 2. Declaring a class

The agreed class declaration forms are:

```lois
character class has

attributes = name, health, attack, alive

end class
```

and:

```lois
class character has

attributes = name, health, attack, alive

end class
```

Both declare a class named `character`. `end class` closes the class declaration. Whitespace and indentation are visual formatting only; they do not determine scope.

## 3. Class attributes

Class attributes are shared values associated with the class rather than stored separately on every instance. The declaration form is:

```lois
class attributes =
total_characters = 0
```

The intended access form is:

```lois
output is Character.total_characters
```

A change to a class attribute should update the shared value visible through the class and its instances, according to the final lookup rules.

## 4. Instance attributes

The agreed declaration is simply:

```lois
attributes = name, health, max_health, attack, alive
```

The word `instance` is intentionally omitted because the class declaration already makes the meaning clear. Each constructed object receives its own values for these attributes.

Inside a constructor or method, `self` refers to the current object:

```lois
self.health = 100
self.alive is True
```

An object's member is accessed through the object name:

```lois
output is player.health
```

## 5. Constructors

A constructor initializes an object when it is created. Its declaration begins with:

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
self.attack is attack
self.alive is True

end class
```

`self` is the first parameter. The remaining parameters receive the values supplied to the class when constructing an object.

## 6. Creating objects

The intended construction syntax is a call using the class name:

```lois
player is Character("Alex", 120, 25)
enemy is Character("Enemy", 50, 10)
```

Each object should maintain its own instance attributes. Assigning an object to another variable should preserve its identity rather than silently clone it:

```lois
alias is player
```

After this assignment, `alias` and `player` should refer to the same object.

## 7. Methods

A method belongs to a class and receives `self` as its first parameter:

```lois
method heal = self, amount
self.health += amount
```

A method is called through an object:

```lois
player.heal(20)
```

Methods should support normal LOIS expressions, assignments, conditionals, loops, collections, and `return` statements. A method's return value should be available to the calling expression; it should not be printed automatically.

## 8. Conditional instructions inside methods

LOIS keeps its existing conditional style. Multiple `then` instructions belong to the conditional branch:

```lois
if self.health <= 0
then self.health = 0
then self.alive is False
then output is self.name " has been defeated!"
```

Each `then` introduces another instruction in the branch. Indentation does not determine the branch boundary.

## 9. Returning from methods

Methods use LOIS's `return` instruction:

```lois
method is_alive = self
return self.alive
```

A bare `return` exits the current method without a value. A return inside a method should leave that method without accidentally terminating the whole program or printing the returned value.

## 10. Inheritance

A class can declare one parent using `from`:

```lois
class player from character has

attributes = level, inventory, experience

end class
```

The child inherits the parent's declared attributes and available methods, subject to the final inheritance and override rules.

## 11. Parent constructors

A child constructor can explicitly initialize its parent portion:

```lois
constructor = self, name, health, attack, level
parent constructor = name, health, attack
self.level is level
```

The parent constructor initializes the inherited part of the same object. The child constructor then initializes its additional attributes.

## 12. Collections and objects

Objects should work with LOIS's existing collection system. The intended syntax includes:

```lois
self.inventory is {}
add item in self.inventory
```

Collections should be able to contain objects and preserve their identity.

## 13. Complete design example

This is the agreed syntax target. It is included to keep the language design in one place; it is **not yet a fully passing end-to-end test**.

```lois
character class has

class attributes =
total_characters = 0

attributes = name, health, max_health, attack, alive

constructor = self, name, health, attack
self.name is name
self.health = health
self.max_health = health
self.attack is attack
self.alive is True
total_characters += 1

method take_damage = self, amount
if not self.alive
then return

self.health -= amount

if self.health <= 0
then self.health = 0
then self.alive is False
then output is self.name " has been defeated!"

method heal = self, amount
if self.alive
then self.health = min(self.max_health, self.health + amount)

method attack_target = self, target
if self.alive and target.alive
then output is self.name " attacks " target.name "!"
then target.take_damage(self.attack)

end class


class player from character has

attributes = level, inventory, experience

constructor = self, name, health, attack, level
parent constructor = name, health, attack
self.level is level
self.inventory is {}
self.experience is 0

method add_item = self, item
add item in self.inventory

method gain_experience = self, amount
self.experience += amount

if self.experience >= 100
then self.level += 1
then self.experience -= 100
then self.max_health += 20
then self.health is self.max_health
then output is self.name " leveled up!"

end class


player is Player("Alex", 120, 25, 1)
enemy is Character("Enemy", 50, 10)

player.attack_target(enemy)
player.add_item("sword")
player.gain_experience(120)
```

## 14. Runtime architecture

Native OOP is implemented inside the existing LOIS runtime.

| Component | Responsibility |
|---|---|
| Lexer | Recognize member-access punctuation and operators used by OOP. |
| Parser | Parse class declarations, attributes, constructors, methods, inheritance, and member expressions. |
| AST | Retain class declarations and method/constructor bodies. |
| Value system | Represent native object references and their members. |
| Interpreter | Register classes, create instances, resolve members, and execute constructors and methods. |
| Memory management | Release runtime-owned objects and their members safely. |

The current object-storage design uses a runtime-owned object registry. This keeps object references valid during a program run and avoids immediately freeing objects while aliases or member references still exist. A tracing garbage collector or more advanced lifetime model is a separate future improvement.

## 15. Implementation status

### Implemented and built

- Native object value type and member storage.
- Runtime-owned object registry and cleanup hook.
- Object-reference copying in the value layer.
- Lexer support for `.` member-access punctuation.
- Lexer support for `+=` and `-=`.
- Parser AST types for member access and method calls.
- Parser support for multi-instruction `then` bodies.
- Parser support for class declarations, class attributes, instance attributes, constructors, methods, inheritance declarations, and `parent constructor` syntax.
- Parser support for standalone method-call statements and `add item in collection` syntax.
- Native class construction foundation in the interpreter.
- Basic class-level attribute storage and lookup.
- Basic instance attribute initialization and member reading.

### Verified so far

A parser-only test containing the agreed class and child-class declarations completed with exit code `0`.

A basic construction test completed with exit code `0` and produced:

```text
name
100
True
2
```

This verifies that the basic class-registration/construction path and the tested numeric, Boolean, and shared class-attribute operations ran. It also exposed an outstanding defect: the text constructor parameter in `self.name is name` produced the literal text `name`, rather than the supplied value `Alex`.

### Not yet verified or complete

- Correct text/string constructor parameter binding.
- Complete object-member assignment, including all `is`, `=`, `+=`, and `-=` cases.
- Method dispatch and method-body execution.
- Correct nested method-call frames and `self` binding.
- Parent-constructor execution and inherited constructor behavior.
- Inherited method lookup and overriding/polymorphism.
- Collection insertion and object references inside collections.
- Method return propagation and nested calls.
- Comprehensive object cleanup and memory-safety tests.
- Regression tests across the existing LOIS test suite.

## 16. Development milestones

1. Stabilize object construction, text/number/Boolean parameters, and member assignment.
2. Implement method execution, `self`, return handling, and nested calls.
3. Implement parent constructors and inherited methods.
4. Implement overriding and polymorphic dispatch.
5. Integrate objects with collections.
6. Validate cleanup, error handling, and memory safety.
7. Add dedicated OOP regression tests and run the existing LOIS regression suite.

## 17. Compatibility goal

OOP must extend LOIS without breaking existing programs:

- `is` and `=` retain their existing LOIS meanings.
- `if`, `then`, `else`, and `but if` remain LOIS constructs.
- `repeat`, `for`, `while`, `stop`, and `skip` remain available.
- Sets remain native LOIS collections.
- Existing function syntax remains unchanged.
- No indentation-based language blocks are introduced.
- Native OOP does not depend on Python.

**OOP is an extension of LOIS, not a replacement for LOIS.**
