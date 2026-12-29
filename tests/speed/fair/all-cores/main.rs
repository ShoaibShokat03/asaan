// Finds the prime numbers up to 2 million on several cores, in 40 parts. The first word says how many cores, 4 without it.
use std::sync::atomic::{AtomicI64, Ordering};
use std::thread;

const PARTS: i64 = 40;
const PART_SIZE: i64 = 50000;

fn work(part: i64) -> (i64, i64) {
    let (mut count, mut sum) = (0, 0);
    for n in part * PART_SIZE + 1..=(part + 1) * PART_SIZE {
        let mut is_prime = n > 1;
        let mut d = 2;
        while d * d <= n {
            if n % d == 0 {
                is_prime = false;
                break;
            }
            d += 1;
        }
        if is_prime {
            count += 1;
            sum += n;
        }
    }
    (count, sum)
}

fn main() {
    let cores: usize = std::env::args().nth(1).map_or(4, |word| word.parse().unwrap());
    let next = AtomicI64::new(0);
    let worker = || {
        let (mut count, mut sum) = (0, 0);
        loop {
            let part = next.fetch_add(1, Ordering::Relaxed);
            if part >= PARTS {
                return (count, sum);
            }
            let found = work(part);
            count += found.0;
            sum += found.1;
        }
    };
    let (mut count, mut sum) = (0, 0);
    thread::scope(|scope| {
        let threads: Vec<_> = (0..cores).map(|_| scope.spawn(&worker)).collect();
        for t in threads {
            let found = t.join().unwrap();
            count += found.0;
            sum += found.1;
        }
    });
    println!("{count} {sum}");
}
