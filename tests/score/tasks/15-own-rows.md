Write a website with users (id, email, secret password, role with the normal value "user") and tasks (id, userId, title). The page /tasks is only for signed-in users. It shows only the titles of their own tasks. There is a page /login for everybody with the heading "Sign in".

## Answer

```js
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }
class Task {
  id: int
  userId: int
  title: string
}
table tasks of Task { id: auto, userId: references users }
page "/login" () allow public { heading("Sign in") }
page "/tasks" () allow user {
  heading("My tasks")
  for task in try await db.all<Task>((t) => t.userId == user.id) { text(task.title) }
}
```

## Tests

```js
test "only the own tasks" {
  let ali = try await db.insert<User>(email: "ali@x.pk", password: "x")
  let sara = try await db.insert<User>(email: "sara@x.pk", password: "x")
  try await db.insert<Task>(userId: ali.id, title: "Call the bank")
  try await db.insert<Task>(userId: sara.id, title: "Water the plants")
  expect(!(try await visit("/tasks")).text.contains("Call the bank"))
  let page = try await visit("/tasks", user: ali)
  expect(page.text.contains("Call the bank"))
  expect(!page.text.contains("Water the plants"))
}
```
