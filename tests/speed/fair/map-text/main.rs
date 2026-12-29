// Makes 2 million texts and counts them in a map, then asks for 400,000.
use std::collections::HashMap;

fn main() {
    let mut counts: HashMap<String, i64> = HashMap::new();
    let (mut x, mut sum, mut missing) = (42i64, 0i64, 0);
    for _ in 0..2_000_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        *counts.entry(format!("key{}", (x >> 8) % 200000)).or_insert(0) += 1;
    }
    for i in 0..400_000i64 {
        match counts.get(&format!("key{i}")) {
            Some(n) => sum += n * (i % 7),
            None => missing += 1,
        }
    }
    println!("{} {sum} {missing}", counts.len());
}
