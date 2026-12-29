// A picture of 1920 x 1080: makes the colours, turns them to gray, and blurs the gray picture 20 times.
const WIDTH: usize = 1920;
const HEIGHT: usize = 1080;
const POINTS: usize = WIDTH * HEIGHT;

fn main() {
    let mut colours = vec![0u8; POINTS * 3];
    let mut x = 42i64;
    for (i, point) in colours.chunks_exact_mut(3).enumerate() {
        x = (x * 1103515245 + 12345) % 2147483648;
        point[0] = (i % WIDTH & 255) as u8;
        point[1] = (i / WIDTH & 255) as u8;
        point[2] = (x >> 16 & 255) as u8;
    }
    let mut gray: Vec<u8> = colours
        .chunks_exact(3)
        .map(|p| ((p[0] as i32 * 77 + p[1] as i32 * 150 + p[2] as i32 * 29) >> 8) as u8)
        .collect();
    let mut next = gray.clone();
    for _ in 0..20 {
        for row in 1..HEIGHT - 1 {
            let above = &gray[(row - 1) * WIDTH..row * WIDTH];
            let here = &gray[row * WIDTH..(row + 1) * WIDTH];
            let below = &gray[(row + 1) * WIDTH..(row + 2) * WIDTH];
            let to = &mut next[row * WIDTH..(row + 1) * WIDTH];
            for at in 1..WIDTH - 1 {
                let mut sum = 0;
                for line in [above, here, below] {
                    sum += line[at - 1] as i32 + line[at] as i32 + line[at + 1] as i32;
                }
                to[at] = (sum / 9) as u8;
            }
        }
        std::mem::swap(&mut gray, &mut next);
    }
    let check = gray.iter().fold(0i64, |check, &value| (check * 31 + value as i64) % 1000000007);
    println!("{check}");
}
