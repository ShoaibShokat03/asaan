// Collatz: which start up to a million needs the most steps to reach 1?
fn main() {
    let (mut best, mut most) = (0i64, 0i64);
    for start in 1..=1_000_000i64 {
        let (mut n, mut steps) = (start, 0);
        while n != 1 {
            n = if n % 2 == 0 { n / 2 } else { n * 3 + 1 };
            steps += 1;
        }
        if steps > most {
            most = steps;
            best = start;
        }
    }
    println!("{best} {most}");
}
