// The work without the web. WORK picks the part and N its size, as in the other languages.
const n = Number(process.env.N ?? 10)

function primes() {
  let count = 0, sum = 0
  for (let i = 2; i <= n; i++) {
    let isPrime = true
    for (let d = 2; d * d <= i; d++) if (i % d === 0) { isPrime = false; break }
    if (isPrime) { count++; sum += i }
  }
  return `${count} ${sum}`
}

function words() {
  let x = 42, text = ''
  for (let i = 0; i < n; i++) {
    x = x * 16807 % 2147483647
    if (i) text += ' '
    text += 'w' + x % 5000
  }
  const counts = new Map()
  for (const word of text.split(' ')) counts.set(word, (counts.get(word) ?? 0) + 1)
  return `${text.length} ${counts.size} ${counts.get('w7') ?? 0}`
}

function sorting() {
  let x = 42, sum = 0
  const list = []
  for (let i = 0; i < n; i++) { x = x * 16807 % 2147483647; list.push(x) }
  list.sort((a, b) => a - b)
  for (let i = 0; i < n; i++) sum += list[i] % 1000 * (i % 1000)
  return `${list[0]} ${list[n - 1]} ${sum}`
}

class Node { constructor(left, right) { this.left = left; this.right = right } }
function tree(depth) { return depth === 0 ? new Node(null, null) : new Node(tree(depth - 1), tree(depth - 1)) }
function countNodes(node) {
  let count = 1
  if (node.left !== null) count += countNodes(node.left)
  if (node.right !== null) count += countNodes(node.right)
  return count
}
function objects() {
  let sum = 0
  for (let i = 0; i < n; i++) sum += countNodes(tree(14))
  return `${sum}`
}

// Not every language here has a square root built in, so all of them use this one.
function root(x) {
  let r = x / 2 + 0.5
  for (let i = 0; i < 12; i++) r = (r + x / r) / 2
  return r
}
class Body { constructor(x, y, z, vx, vy, vz, mass) { this.x = x; this.y = y; this.z = z; this.vx = vx; this.vy = vy; this.vz = vz; this.mass = mass } }
function energy(bodies) {
  let e = 0
  for (let i = 0; i < bodies.length; i++) {
    const a = bodies[i]
    e += 0.5 * a.mass * (a.vx * a.vx + a.vy * a.vy + a.vz * a.vz)
    for (let j = i + 1; j < bodies.length; j++) {
      const b = bodies[j], dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z
      e -= a.mass * b.mass / root(dx * dx + dy * dy + dz * dz)
    }
  }
  return e
}
function nbody() {
  const bodies = [
    new Body(0, 0, 0, 0, 0, 0, 39.5),
    new Body(4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037),
    new Body(8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011),
    new Body(12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017),
    new Body(15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002)
  ]
  for (let step = 0; step < n; step++) {
    for (let i = 0; i < bodies.length; i++) {
      const a = bodies[i]
      for (let j = i + 1; j < bodies.length; j++) {
        const b = bodies[j], dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z
        const square = dx * dx + dy * dy + dz * dz, force = 0.01 / (square * root(square))
        a.vx -= dx * b.mass * force
        a.vy -= dy * b.mass * force
        a.vz -= dz * b.mass * force
        b.vx += dx * a.mass * force
        b.vy += dy * a.mass * force
        b.vz += dz * a.mass * force
      }
    }
    for (const a of bodies) {
      a.x += 0.01 * a.vx
      a.y += 0.01 * a.vy
      a.z += 0.01 * a.vz
    }
  }
  return `${Math.trunc(energy(bodies) * 1000000000)}`
}

function json() {
  const items = []
  for (let i = 1; i <= n; i++) items.push({ id: i, name: `item ${i}`, price: i + 0.5, tags: [`a${i % 10}`, 'b'] })
  const text = JSON.stringify(items)
  let ids = 0, price = 0, tags = 0
  for (const item of JSON.parse(text)) { ids += item.id; price += item.price; tags += item.tags.length + item.name.length }
  return `${text.length} ${ids} ${Math.trunc(price)} ${tags}`
}

console.log({ primes, words, sort: sorting, objects, nbody, json }[process.env.WORK ?? 'primes']())
