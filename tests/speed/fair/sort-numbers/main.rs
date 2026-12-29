// Makes 3 million numbers and sorts them.
const SIZE: usize = 3_000_000;

fn main() {
    let mut x = 42i64;
    let mut list = Vec::with_capacity(SIZE);
    for _ in 0..SIZE {
        x = (x * 1103515245 + 12345) % 2147483648;
        list.push(x);
    }
    list.sort_unstable();
    let mut sum = 0;
    for (i, item) in list.iter().enumerate() {
        sum += item % 1000 * (i as i64 % 1000);
    }
    println!("{} {} {}", list[0], list[SIZE - 1], sum);
}
