# The work without the web. WORK picks the part and N its size, as in the other languages.
import json as js
import os

def primes(n):
    count = total = 0
    for i in range(2, n + 1):
        is_prime = True
        d = 2
        while d * d <= i:
            if i % d == 0:
                is_prime = False
                break
            d += 1
        if is_prime:
            count += 1
            total += i
    return f"{count} {total}"

def words(n):
    x = 42
    parts = []
    for _ in range(n):
        x = x * 16807 % 2147483647
        parts.append(f"w{x % 5000}")
    text = " ".join(parts)
    counts = {}
    for word in text.split(" "):
        counts[word] = counts.get(word, 0) + 1
    return f"{len(text)} {len(counts)} {counts.get('w7', 0)}"

def sorting(n):
    x = 42
    items = []
    for _ in range(n):
        x = x * 16807 % 2147483647
        items.append(x)
    items.sort()
    total = 0
    for i, item in enumerate(items):
        total += item % 1000 * (i % 1000)
    return f"{items[0]} {items[-1]} {total}"

class Node:
    __slots__ = ("left", "right")
    def __init__(self, left, right):
        self.left = left
        self.right = right

def tree(depth):
    return Node(None, None) if depth == 0 else Node(tree(depth - 1), tree(depth - 1))

def count_nodes(node):
    count = 1
    if node.left is not None:
        count += count_nodes(node.left)
    if node.right is not None:
        count += count_nodes(node.right)
    return count

def objects(n):
    return str(sum(count_nodes(tree(14)) for _ in range(n)))

# Not every language here has a square root built in, so all of them use this one.
def root(x):
    r = x / 2 + 0.5
    for _ in range(12):
        r = (r + x / r) / 2
    return r

class Body:
    __slots__ = ("x", "y", "z", "vx", "vy", "vz", "mass")
    def __init__(self, x, y, z, vx, vy, vz, mass):
        self.x, self.y, self.z, self.vx, self.vy, self.vz, self.mass = x, y, z, vx, vy, vz, mass

def energy(bodies):
    e = 0.0
    for i, a in enumerate(bodies):
        e += 0.5 * a.mass * (a.vx * a.vx + a.vy * a.vy + a.vz * a.vz)
        for b in bodies[i + 1:]:
            dx, dy, dz = a.x - b.x, a.y - b.y, a.z - b.z
            e -= a.mass * b.mass / root(dx * dx + dy * dy + dz * dz)
    return e

def nbody(n):
    bodies = [
        Body(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 39.5),
        Body(4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037),
        Body(8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011),
        Body(12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017),
        Body(15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002),
    ]
    pairs = [(a, b) for i, a in enumerate(bodies) for b in bodies[i + 1:]]
    for _ in range(n):
        for a, b in pairs:
            dx = a.x - b.x
            dy = a.y - b.y
            dz = a.z - b.z
            square = dx * dx + dy * dy + dz * dz
            force = 0.01 / (square * root(square))
            a.vx -= dx * b.mass * force
            a.vy -= dy * b.mass * force
            a.vz -= dz * b.mass * force
            b.vx += dx * a.mass * force
            b.vy += dy * a.mass * force
            b.vz += dz * a.mass * force
        for a in bodies:
            a.x += 0.01 * a.vx
            a.y += 0.01 * a.vy
            a.z += 0.01 * a.vz
    return str(int(energy(bodies) * 1000000000.0))

def json(n):
    items = [{"id": i, "name": f"item {i}", "price": i + 0.5, "tags": [f"a{i % 10}", "b"]} for i in range(1, n + 1)]
    text = js.dumps(items, separators=(",", ":"))
    ids = tags = 0
    price = 0.0
    for item in js.loads(text):
        ids += item["id"]
        price += item["price"]
        tags += len(item["tags"]) + len(item["name"])
    return f"{len(text)} {ids} {int(price)} {tags}"

work = {"primes": primes, "words": words, "sort": sorting, "objects": objects, "nbody": nbody, "json": json}
print(work[os.environ.get("WORK", "primes")](int(os.environ.get("N", "10"))))
