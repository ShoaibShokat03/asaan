// Simple loops over lists of fractions: a[i] = b[i] * 0.5 + c[i], and back.
const SIZE: usize = 10000;
const ROUNDS: usize = 20000;

fn step(to: &mut [f64], from: &[f64], more: &[f64]) {
    for ((t, f), m) in to.iter_mut().zip(from).zip(more) {
        *t = f * 0.5 + m;
    }
}

fn main() {
    let mut a = vec![0.0f64; SIZE];
    let mut b: Vec<f64> = (0..SIZE).map(|i| (i % 7) as f64).collect();
    let c: Vec<f64> = (0..SIZE).map(|i| (i % 100) as f64 * 0.25).collect();
    for _ in 0..ROUNDS {
        step(&mut a, &b, &c);
        step(&mut b, &a, &c);
    }
    let mut sum = 0.0;
    for (x, y) in a.iter().zip(&b) {
        sum += x - y * 0.25;
    }
    println!("{}", (sum * 1000.0) as i64);
}
