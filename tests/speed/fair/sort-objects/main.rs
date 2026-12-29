// Sorts 400,000 people by a number, and then the first list again by a text.
#[derive(Clone)]
struct Person {
    id: i64,
    score: i64,
    name: String,
}

fn check(list: &[Person]) -> i64 {
    list.iter().enumerate().map(|(i, p)| p.id % 1000 * (i as i64 % 1000)).sum()
}

fn main() {
    let mut people = Vec::with_capacity(400_000);
    let mut x = 42i64;
    for id in 0..400_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        people.push(Person { id, score: x, name: format!("n{x}") });
    }
    let mut by_score = people.clone();
    let mut by_name = people.clone();
    by_score.sort_unstable_by_key(|p| p.score);
    by_name.sort_unstable_by(|a, b| a.name.cmp(&b.name));
    println!("{} {} {} {}", check(&by_score), by_score[0].name, check(&by_name), by_name[0].name);
}
