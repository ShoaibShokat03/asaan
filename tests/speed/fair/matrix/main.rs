// Two tables of 800 x 800 fractions, multiplied. The values are whole, so the sum is exact.
const SIZE: usize = 800;

fn main() {
    let mut a = vec![0.0f64; SIZE * SIZE];
    let mut b = vec![0.0f64; SIZE * SIZE];
    let mut c = vec![0.0f64; SIZE * SIZE];
    for i in 0..SIZE {
        for j in 0..SIZE {
            a[i * SIZE + j] = ((i * 3 + j * 7) % 100) as f64;
            b[i * SIZE + j] = ((i * 5 + j * 11) % 100) as f64;
        }
    }
    for i in 0..SIZE {
        let row = &mut c[i * SIZE..(i + 1) * SIZE];
        for k in 0..SIZE {
            let value = a[i * SIZE + k];
            for (to, from) in row.iter_mut().zip(&b[k * SIZE..(k + 1) * SIZE]) {
                *to += value * from;
            }
        }
    }
    let sum: f64 = c.iter().sum();
    let corner: f64 = (0..SIZE).map(|i| c[i * SIZE + i]).sum();
    println!("{} {}", sum as i64, corner as i64);
}
