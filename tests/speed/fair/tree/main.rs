// A sorted tree: 300,000 random keys go in, then 600,000 keys are looked for. Half of them are there.
type Side = Option<Box<Node>>;
struct Node {
    key: i64,
    left: Side,
    right: Side,
}

fn insert(mut side: &mut Side, key: i64) {
    while let Some(node) = side {
        side = if key < node.key { &mut node.left } else { &mut node.right };
    }
    *side = Some(Box::new(Node { key, left: None, right: None }));
}

// Below 0 when the key is not there.
fn steps_to(mut side: &Side, key: i64) -> i64 {
    let mut steps = 0;
    while let Some(node) = side {
        steps += 1;
        if node.key == key {
            return steps;
        }
        side = if key < node.key { &node.left } else { &node.right };
    }
    -steps
}

fn height(side: &Side) -> i64 {
    match side {
        Some(node) => 1 + height(&node.left).max(height(&node.right)),
        None => 0,
    }
}

fn next(x: i64) -> i64 {
    (x * 1103515245 + 12345) % 2147483648
}

fn main() {
    let size = 300_000;
    let mut root: Side = None;
    let mut x = 42;
    for _ in 0..size {
        x = next(x);
        insert(&mut root, x);
    }
    let (mut found, mut steps) = (0, 0);
    x = 42;
    for _ in 0..size * 2 {
        x = next(x);
        let n = steps_to(&root, x);
        if n > 0 {
            found += 1;
            steps += n;
        } else {
            steps -= n;
        }
    }
    println!("{found} {steps} {}", height(&root));
}
