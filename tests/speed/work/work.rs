// The work without the web. WORK picks the part and N its size, as in the other languages.
use std::collections::HashMap;
use std::fmt::Write;

fn primes(n: i64) -> String {
    let (mut count, mut sum) = (0i64, 0i64);
    for i in 2..=n {
        let mut is_prime = true;
        let mut d = 2;
        while d * d <= i {
            if i % d == 0 {
                is_prime = false;
                break;
            }
            d += 1;
        }
        if is_prime {
            count += 1;
            sum += i;
        }
    }
    format!("{count} {sum}")
}

fn words(n: i64) -> String {
    let mut x = 42i64;
    let mut text = String::new();
    for i in 0..n {
        x = x * 16807 % 2147483647;
        if i > 0 {
            text.push(' ');
        }
        write!(text, "w{}", x % 5000).unwrap();
    }
    let mut counts: HashMap<&str, i64> = HashMap::new();
    for word in text.split(' ') {
        *counts.entry(word).or_insert(0) += 1;
    }
    format!("{} {} {}", text.len(), counts.len(), counts.get("w7").unwrap_or(&0))
}

fn sorting(n: i64) -> String {
    let mut x = 42i64;
    let mut list = Vec::new();
    for _ in 0..n {
        x = x * 16807 % 2147483647;
        list.push(x);
    }
    list.sort();
    let sum: i64 = list.iter().enumerate().map(|(i, item)| item % 1000 * (i as i64 % 1000)).sum();
    format!("{} {} {}", list[0], list[list.len() - 1], sum)
}

struct Node {
    left: Option<Box<Node>>,
    right: Option<Box<Node>>,
}
fn tree(depth: i64) -> Box<Node> {
    if depth == 0 {
        return Box::new(Node { left: None, right: None });
    }
    Box::new(Node { left: Some(tree(depth - 1)), right: Some(tree(depth - 1)) })
}
fn count_nodes(node: &Node) -> i64 {
    let mut count = 1;
    if let Some(left) = &node.left {
        count += count_nodes(left);
    }
    if let Some(right) = &node.right {
        count += count_nodes(right);
    }
    count
}
fn objects(n: i64) -> String {
    let sum: i64 = (0..n).map(|_| count_nodes(&tree(14))).sum();
    format!("{sum}")
}

// Not every language here has a square root built in, so all of them use this one.
fn root(x: f64) -> f64 {
    let mut r = x / 2.0 + 0.5;
    for _ in 0..12 {
        r = (r + x / r) / 2.0;
    }
    r
}
struct Body {
    x: f64,
    y: f64,
    z: f64,
    vx: f64,
    vy: f64,
    vz: f64,
    mass: f64,
}
fn body(x: f64, y: f64, z: f64, vx: f64, vy: f64, vz: f64, mass: f64) -> Body {
    Body { x, y, z, vx, vy, vz, mass }
}
fn energy(bodies: &[Body]) -> f64 {
    let mut e = 0.0;
    for (i, a) in bodies.iter().enumerate() {
        e += 0.5 * a.mass * (a.vx * a.vx + a.vy * a.vy + a.vz * a.vz);
        for b in &bodies[i + 1..] {
            let (dx, dy, dz) = (a.x - b.x, a.y - b.y, a.z - b.z);
            e -= a.mass * b.mass / root(dx * dx + dy * dy + dz * dz);
        }
    }
    e
}
fn nbody(n: i64) -> String {
    let mut bodies = vec![
        body(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 39.5),
        body(4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037),
        body(8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011),
        body(12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017),
        body(15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002),
    ];
    for _ in 0..n {
        for i in 0..bodies.len() {
            let (first, rest) = bodies.split_at_mut(i + 1);
            let a = &mut first[i];
            for b in rest {
                let (dx, dy, dz) = (a.x - b.x, a.y - b.y, a.z - b.z);
                let square = dx * dx + dy * dy + dz * dz;
                let force = 0.01 / (square * root(square));
                a.vx -= dx * b.mass * force;
                a.vy -= dy * b.mass * force;
                a.vz -= dz * b.mass * force;
                b.vx += dx * a.mass * force;
                b.vy += dy * a.mass * force;
                b.vz += dz * a.mass * force;
            }
        }
        for a in &mut bodies {
            a.x += 0.01 * a.vx;
            a.y += 0.01 * a.vy;
            a.z += 0.01 * a.vz;
        }
    }
    format!("{}", (energy(&bodies) * 1000000000.0) as i64)
}

fn main() {
    let n: i64 = std::env::var("N").ok().and_then(|n| n.parse().ok()).unwrap_or(10);
    let work = std::env::var("WORK").unwrap_or("primes".to_string());
    let result = match work.as_str() {
        "primes" => primes(n),
        "words" => words(n),
        "sort" => sorting(n),
        "objects" => objects(n),
        "nbody" => nbody(n),
        _ => "Rust has no JSON built in".to_string(),
    };
    println!("{result}");
}
