// Makes JSON text from 200,000 orders, reads it, keeps the paid ones with tea and a high total, and makes JSON text from those.
// Rust has no JSON in its standard library, so a small reader and writer for this kind of record are here.
use std::fmt::Write;

struct Order {
    id: i64,
    customer: String,
    city: String,
    total: i64,
    paid: bool,
    items: Vec<String>,
}

fn make_orders() -> Vec<Order> {
    let cities = ["Lahore", "Karachi", "Quetta", "Multan", "Peshawar"];
    let goods = ["tea", "bread", "milk", "rice", "sugar", "salt", "eggs", "soap"];
    let mut orders = Vec::new();
    let mut x = 42i64;
    for id in 1..=200_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        let r = x >> 8;
        let items = (0..=r % 4).map(|k| goods[((r / 4 + k * 3) % 8) as usize].to_string()).collect();
        orders.push(Order { id, customer: format!("Customer {}", r % 1000), city: cities[(r % 5) as usize].to_string(), total: r % 100000, paid: r % 3 != 0, items });
    }
    orders
}

fn write_text(out: &mut String, text: &str) {
    out.push('"');
    for c in text.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            c if c < ' ' => write!(out, "\\u{:04x}", c as u32).unwrap(),
            c => out.push(c),
        }
    }
    out.push('"');
}

fn write_orders<'a>(orders: impl Iterator<Item = &'a Order>) -> String {
    let mut out = String::from("[");
    for (i, o) in orders.enumerate() {
        if i > 0 {
            out.push(',');
        }
        write!(out, "{{\"id\":{},\"customer\":", o.id).unwrap();
        write_text(&mut out, &o.customer);
        out.push_str(",\"city\":");
        write_text(&mut out, &o.city);
        write!(out, ",\"total\":{},\"paid\":{},\"items\":[", o.total, o.paid).unwrap();
        for (k, item) in o.items.iter().enumerate() {
            if k > 0 {
                out.push(',');
            }
            write_text(&mut out, item);
        }
        out.push_str("]}");
    }
    out.push(']');
    out
}

struct Reader<'a> {
    data: &'a [u8],
    at: usize,
}

impl Reader<'_> {
    fn next(&mut self) -> u8 { // the next sign after spaces
        while matches!(self.data[self.at], b' ' | b'\n' | b'\r' | b'\t') {
            self.at += 1;
        }
        self.data[self.at]
    }
    fn takes(&mut self, sign: u8) -> bool {
        let is = self.next() == sign;
        self.at += is as usize;
        is
    }
    fn expect(&mut self, sign: u8) {
        assert!(self.takes(sign), "wrong JSON at {}", self.at);
    }
    fn text(&mut self) -> String {
        self.expect(b'"');
        let mut out = Vec::new();
        loop {
            let from = self.at;
            while !matches!(self.data[self.at], b'"' | b'\\') {
                self.at += 1;
            }
            out.extend_from_slice(&self.data[from..self.at]);
            self.at += 1;
            if self.data[self.at - 1] == b'"' {
                return String::from_utf8(out).unwrap();
            }
            let sign = self.data[self.at];
            self.at += 1;
            match sign {
                b'n' => out.push(b'\n'),
                b't' => out.push(b'\t'),
                b'r' => out.push(b'\r'),
                b'u' => {
                    let code = u32::from_str_radix(std::str::from_utf8(&self.data[self.at..self.at + 4]).unwrap(), 16).unwrap();
                    out.extend_from_slice(char::from_u32(code).unwrap().to_string().as_bytes());
                    self.at += 4;
                }
                other => out.push(other),
            }
        }
    }
    fn number(&mut self) -> i64 {
        let less = self.takes(b'-');
        assert!(self.next().is_ascii_digit());
        let mut n = 0i64;
        while self.data[self.at].is_ascii_digit() {
            n = n * 10 + (self.data[self.at] - b'0') as i64;
            self.at += 1;
        }
        if less { -n } else { n }
    }
    fn is_true(&mut self) -> bool {
        self.next();
        let yes = self.data[self.at..].starts_with(b"true");
        assert!(yes || self.data[self.at..].starts_with(b"false"));
        self.at += if yes { 4 } else { 5 };
        yes
    }
    fn list<T>(&mut self, one: fn(&mut Self) -> T) -> Vec<T> {
        let mut all = Vec::new();
        self.expect(b'[');
        if !self.takes(b']') {
            loop {
                all.push(one(self));
                if !self.takes(b',') {
                    break;
                }
            }
            self.expect(b']');
        }
        all
    }
    fn order(&mut self) -> Order {
        let mut o = Order { id: 0, customer: String::new(), city: String::new(), total: 0, paid: false, items: Vec::new() };
        let mut seen = 0;
        self.expect(b'{');
        loop {
            let key = self.text();
            self.expect(b':');
            match key.as_str() {
                "id" => o.id = self.number(),
                "customer" => o.customer = self.text(),
                "city" => o.city = self.text(),
                "total" => o.total = self.number(),
                "paid" => o.paid = self.is_true(),
                "items" => o.items = self.list(Self::text),
                _ => panic!("unknown field {}", key),
            }
            seen += 1;
            if !self.takes(b',') {
                break;
            }
        }
        self.expect(b'}');
        assert_eq!(seen, 6);
        o
    }
}

fn main() {
    let text = write_orders(make_orders().iter());
    let orders = Reader { data: text.as_bytes(), at: 0 }.list(Reader::order);
    let chosen: Vec<&Order> = orders.iter().filter(|o| o.paid && o.total >= 50000 && o.items.iter().any(|i| i == "tea")).collect();
    let total: i64 = chosen.iter().map(|o| o.total).sum();
    let result = write_orders(chosen.iter().copied());
    println!("{} {} {} {} {}", text.len(), orders.len(), chosen.len(), total, result.len());
}
