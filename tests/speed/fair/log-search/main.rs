// Writes a log of 800,000 lines, reads it back, finds the errors and one address, and says which services had the most errors.
use std::collections::HashMap;
use std::fmt::Write;
use std::fs;

fn write_log() {
    let mut text = String::new();
    let mut x = 42i64;
    for i in 1..=800_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        let r = x >> 8;
        if i > 1 {
            text.push('\n');
        }
        let level = if r % 100 < 3 { "ERROR" } else if r % 100 < 10 { "WARN" } else { "INFO" };
        write!(text, "{i} {level} service{} GET /items/{} took {} ms", (r >> 3) % 20, r % 5000, (r >> 5) % 900).unwrap();
    }
    fs::write("fair-data.txt", text).unwrap();
}

fn main() {
    write_log();
    let text = fs::read_to_string("fair-data.txt").unwrap();
    let (mut lines, mut found, mut errors, mut time) = (0i64, 0i64, 0i64, 0i64);
    let mut counts: HashMap<&str, i64> = HashMap::new();
    for line in text.split('\n') {
        lines += 1;
        if line.contains("/items/777 ") {
            found += 1;
        }
        if line.contains(" ERROR ") {
            let parts: Vec<&str> = line.split(' ').collect();
            errors += 1;
            time += parts[6].parse::<i64>().unwrap();
            *counts.entry(parts[2]).or_insert(0) += 1;
        }
    }
    let mut services: Vec<(&str, i64)> = counts.into_iter().collect();
    services.sort_unstable_by(|a, b| b.1.cmp(&a.1).then(a.0.cmp(b.0)));
    print!("{lines} {found} {errors} {time}");
    for (name, count) in &services[..3] {
        print!(" {name}:{count}");
    }
    println!();
}
