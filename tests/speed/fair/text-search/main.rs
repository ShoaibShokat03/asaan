// 400,000 lines of 10 words: looks for "w77 " in each line, then splits the line and looks at each word.
use std::fmt::Write;

fn main() {
    let mut text = String::new();
    let mut x = 42i64;
    for i in 0..4_000_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        if i > 0 {
            text.push(if i % 10 == 0 { '\n' } else { ' ' });
        }
        write!(text, "w{}", (x >> 16) % 1000).unwrap();
    }
    let (mut lines, mut hits, mut places, mut words, mut letters, mut starts) = (0, 0, 0, 0, 0, 0);
    for line in text.split('\n') {
        lines += 1;
        if let Some(at) = line.find("w77 ") {
            hits += 1;
            places += at;
        }
        for word in line.split(' ') {
            words += 1;
            letters += word.len();
            if word.starts_with("w1") {
                starts += 1;
            }
        }
    }
    println!("{} {lines} {hits} {places} {words} {letters} {starts}", text.len());
}
