# One class from another: `extends`

A manager is an employee, with something more. You do not write everything again. The class `Manager` takes over what `Employee` has.

## Take over

```js
class Person {
  name: string
  fn hello() { print("I am {this.name}") }
}

class Teacher extends Person {
  subject: string
  fn teach() { print("{this.name} teaches {this.subject}") }
}

let sara = Teacher("Sara", "Math")
sara.hello()
sara.teach()
```

```output
I am Sara
Sara teaches Math
```

`Teacher` has everything of `Person`, and its own things after that. `Person` is the **parent**.

## Do something in another way: `override`

```js
class Person {
  name: string
  fn title(): string { return this.name }
}

class Doctor extends Person {
  override fn title(): string { return "Dr. {super.title()}" }
}

let people: [Person] = [Person("Ali"), Doctor("Zainab")]
for person in people { print(person.title()) }
```

```output
Ali
Dr. Zainab
```

- `override` says that you replace the function on purpose.
- `super.title()` calls the one of the parent.
- A list of `Person` can hold doctors too. Each object uses **its own** `title`.

## Values that are worked out: `get`, and functions of the class: `static`

```js
class Circle {
  radius: float
  get area: float { return math.round(3.14159 * this.radius * this.radius, 2) }
  static fn fromDiameter(size: float): Circle { return Circle(size / 2) }
}

print(Circle(2).area)
print(Circle.fromDiameter(10).radius)
```

```output
12.57
5
```

- `area` looks like a field, without `( )`. It is calculated each time.
- `Circle.fromDiameter(10)` is called on the class, not on one circle. It is another way to make one.

## Real example: the salaries of a company

Everybody gets money, but each kind is paid in another way. The list does not care which kind it has:

```js
class Employee {
  name: string
  monthly: decimal
  fn pay(): decimal { return this.monthly }
  fn job(): string { return "Staff" }
}

class Manager extends Employee {
  team: int
  override fn pay(): decimal { return super.pay() + decimal(this.team) * 2000 }
  override fn job(): string { return "Manager of {this.team}" }
}

class Seller extends Employee {
  sold: decimal
  override fn pay(): decimal { return super.pay() + this.sold * 3 / 100 }
  override fn job(): string { return "Seller" }
}

let staff: [Employee] = [
  Employee("Ali", 45000),
  Manager("Sara", 90000, 6),
  Seller("Zain", 30000, 850000),
]

for person in staff {
  print("{person.name.padEnd(6)} {person.job().padEnd(14)} {person.pay().format(0).padStart(9)}")
}
print("All together: {staff.sum((person) => person.pay()).format(0)}")
```

```output
Ali    Staff             45,000
Sara   Manager of 6     102,000
Zain   Seller            55,500
All together: 202,500
```

Next month there is a new kind, `Driver`. You add one class. The list, the loop and the sum stay as they are.

## When is it right?

Say the sentence aloud: "A manager **is an** employee." Yes, so `extends` is right. "A car **has an** engine." Then the engine is a field of the car:

```js
class Engine { power: int }
class Car {
  name: string
  engine: Engine
}
print(Car("Mehran", Engine(39)).engine.power)
```

```output
39
```

## Common mistakes

| You wrote | Write this |
|---|---|
| the same function name, without `override` | `override fn pay()` |
| `class Manager : Employee` | `class Manager extends Employee` |
| `parent.pay()` | `super.pay()` |
| two parents | one parent, and [interfaces](learn-interfaces.md) for the rest |

## Try it yourself

Make `Animal` with `sound()`, and a `Cat` and a `Cow` with their own sound. Show both from one list. One answer:

```js
class Animal {
  name: string
  fn sound(): string { return "..." }
}
class Cat extends Animal { override fn sound(): string { return "Meow" } }
class Cow extends Animal { override fn sound(): string { return "Moo" } }

let animals: [Animal] = [Cat("Mano"), Cow("Gauri")]
for animal in animals { print("{animal.name}: {animal.sound()}") }
```

```output
Mano: Meow
Gauri: Moo
```

**Next:** [Interfaces](learn-interfaces.md). More about this: [Classes](../guide/classes.md#one-class-from-another-extends)
