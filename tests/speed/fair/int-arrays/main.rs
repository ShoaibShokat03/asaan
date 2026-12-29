// The edit distance of two lists: how many changes make one the same as the other?
const SIZE: usize = 12000;

fn next(x: i64) -> i64 {
    (x * 1103515245 + 12345) % 2147483648
}

fn main() {
    let mut x = 42;
    let (mut a, mut b) = (Vec::new(), Vec::new());
    for _ in 0..SIZE {
        x = next(x);
        a.push((x >> 16) % 4);
        x = next(x);
        b.push((x >> 16) % 4);
    }
    let mut before: Vec<i64> = (0..=SIZE as i64).collect();
    let mut now = before.clone();
    for i in 0..SIZE {
        now[0] = i as i64 + 1;
        for j in 0..SIZE {
            let change = before[j] + if a[i] == b[j] { 0 } else { 1 };
            now[j + 1] = change.min(before[j + 1].min(now[j]) + 1);
        }
        std::mem::swap(&mut before, &mut now);
    }
    println!("{}", before[SIZE]);
}
