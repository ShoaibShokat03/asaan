// Writes a file of a million lines such as "17,name42,1234", reads it back, splits it and adds up the numbers.
use std::fmt::Write;
use std::fs;

fn write_file() {
    let mut text = String::new();
    let mut x = 42i64;
    for i in 1..=1_000_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        if i > 1 {
            text.push('\n');
        }
        write!(text, "{i},name{},{}", x % 1000, (x >> 8) % 100000).unwrap();
    }
    fs::write("fair-data.txt", text).unwrap();
}

fn main() {
    write_file();
    let text = fs::read_to_string("fair-data.txt").unwrap();
    let (mut lines, mut ids, mut names, mut total) = (0, 0, 0, 0);
    for line in text.split('\n') {
        let mut parts = line.split(',');
        let id: i64 = parts.next().unwrap().parse().unwrap();
        names += parts.next().unwrap().len();
        let price: i64 = parts.next().unwrap().parse().unwrap();
        total += price * (id % 10);
        ids += id;
        lines += 1;
    }
    println!("{lines} {ids} {names} {total}");
}
