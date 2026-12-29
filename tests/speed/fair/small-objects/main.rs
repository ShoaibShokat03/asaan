// Makes 10 million small objects. A list keeps the last ones, so each new object takes the place of an old one.
struct Point {
    x: i64,
    y: i64,
}

fn main() {
    let mut places: Vec<Box<Point>> = (0..1000).map(|i| Box::new(Point { x: i, y: 0 })).collect();
    let (mut x, mut sum) = (42i64, 0i64);
    for i in 1..=10_000_000i64 {
        x = (x * 1103515245 + 12345) % 2147483648;
        let place = &mut places[((x >> 16) % 1000) as usize];
        sum += place.x - place.y;
        *place = Box::new(Point { x: i, y: x % 1000 });
    }
    println!("{sum}");
}
