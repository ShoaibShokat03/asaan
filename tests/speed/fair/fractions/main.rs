// The Mandelbrot picture: how many steps do all points need together?
fn steps_of(cr: f64, ci: f64) -> i64 {
    let (mut r, mut i) = (0.0, 0.0);
    let mut steps = 0;
    while steps < 300 && r * r + i * i <= 4.0 {
        let next = r * r - i * i + cr;
        i = 2.0 * r * i + ci;
        r = next;
        steps += 1;
    }
    steps
}

fn main() {
    let mut total = 0;
    for y in 0..1000 {
        for x in 0..1000 {
            total += steps_of(x as f64 * 0.0025 - 2.0, y as f64 * 0.0025 - 1.25);
        }
    }
    println!("{total}");
}
