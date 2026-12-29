// Builds one text of 2 million lines, about 40 MB, and adds up its bytes.
use std::fmt::Write;

fn main() {
    let mut text = String::new();
    let mut x = 42i64;
    for i in 1..=2_000_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        writeln!(text, "item {i}: {}", x % 100000).unwrap();
    }
    let sum: i64 = text.bytes().map(|b| b as i64).sum();
    println!("{} {sum}", text.len());
}
