// 40 million small numbers, one byte each: fills them, adds neighbours, and counts how often each value is there.
const SIZE: usize = 40_000_000;

fn main() {
    let mut data = vec![0u8; SIZE];
    let mut counts = [0i64; 256];
    let mut x = 42i64;
    for value in data.iter_mut() {
        x = (x * 1103515245 + 12345) % 2147483648;
        *value = (x >> 16 & 255) as u8;
    }
    for round in 1..=3 {
        for i in 1..data.len() {
            data[i] = data[i].wrapping_add(data[i - 1]);
        }
        for &value in &data {
            counts[value as usize] += round;
        }
    }
    let sum: i64 = counts.iter().enumerate().map(|(i, n)| n * i as i64).sum();
    println!("{sum} {} {}", counts[0], counts[255]);
}
