// Counts 3 million numbers in a map, then asks for 3 million.
use std::collections::HashMap;

fn main() {
    let count = 3_000_000;
    let mut counts: HashMap<i64, i64> = HashMap::new();
    let (mut x, mut sum, mut missing) = (42i64, 0i64, 0);
    for _ in 0..count {
        x = (x * 1103515245 + 12345) % 2147483648;
        *counts.entry((x >> 8) % 500000).or_insert(0) += 1;
    }
    for _ in 0..count {
        x = (x * 1103515245 + 12345) % 2147483648;
        match counts.get(&((x >> 8) % 1000000)) {
            Some(n) => sum += n,
            None => missing += 1,
        }
    }
    println!("{} {sum} {missing}", counts.len());
}
