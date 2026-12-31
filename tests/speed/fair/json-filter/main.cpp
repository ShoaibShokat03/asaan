// Makes JSON text from 200,000 orders, reads it, keeps the paid ones with tea and a high total, and makes JSON text from those.
// C++ has no JSON in its standard library, so a small reader and writer for this kind of record are here.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

struct Order {
  int64_t id = 0;
  std::string customer, city;
  int64_t total = 0;
  bool paid = false;
  std::vector<std::string> items;
};

static std::vector<Order> make_orders() {
  const char *const cities[] = {"Lahore", "Karachi", "Quetta", "Multan", "Peshawar"};
  const char *const goods[] = {"tea", "bread", "milk", "rice", "sugar", "salt", "eggs", "soap"};
  std::vector<Order> orders;
  int64_t x = 42;
  for (int i = 1; i <= 200000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    const int64_t r = x >> 8;
    std::vector<std::string> items;
    for (int64_t k = 0; k <= r % 4; k++) items.emplace_back(goods[(r / 4 + k * 3) % 8]);
    orders.push_back({i, "Customer " + std::to_string(r % 1000), cities[r % 5], r % 100000, r % 3 != 0, std::move(items)});
  }
  return orders;
}

static void write_text(std::string &out, const std::string &text) {
  out += '"';
  for (const char c : text) {
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += "\\n";
    else if (static_cast<unsigned char>(c) < ' ') { char code[8]; std::snprintf(code, sizeof code, "\\u%04x", c); out += code; }
    else out += c;
  }
  out += '"';
}
static std::string write_orders(const std::vector<const Order *> &orders) {
  std::string out = "[";
  for (const Order *o : orders) {
    if (out.size() > 1) out += ',';
    out += "{\"id\":" + std::to_string(o->id) + ",\"customer\":";
    write_text(out, o->customer);
    out += ",\"city\":";
    write_text(out, o->city);
    out += ",\"total\":" + std::to_string(o->total) + ",\"paid\":" + (o->paid ? "true" : "false") + ",\"items\":[";
    for (size_t k = 0; k < o->items.size(); k++) {
      if (k) out += ',';
      write_text(out, o->items[k]);
    }
    out += "]}";
  }
  return out + "]";
}

struct Reader { // the text ends with a 0, so it never reads too far
  const char *at;
  char next() { while (*at == ' ' || *at == '\n' || *at == '\r' || *at == '\t') at++; return *at; }
  bool takes(char sign) { if (next() != sign) return false; at++; return true; }
  void expect(char sign) { if (!takes(sign)) std::exit(1); }
  std::string text() {
    expect('"');
    std::string out;
    for (;;) {
      const char *from = at;
      while (*at && *at != '"' && *at != '\\') at++;
      out.append(from, at);
      if (!*at) std::exit(1);
      if (*at++ == '"') return out;
      switch (const char sign = *at++) {
        case 0: std::exit(1);
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'u': {
          unsigned code = 0;
          for (int i = 0; i < 4; i++) {
            const char *digit = *at ? std::strchr("0123456789abcdef", *at | 32) : nullptr;
            if (!digit) std::exit(1);
            code = code * 16 + static_cast<unsigned>(digit - "0123456789abcdef");
            at++;
          }
          if (code < 0x80) out += static_cast<char>(code);
          else if (code < 0x800) { out += static_cast<char>(0xC0 | code >> 6); out += static_cast<char>(0x80 | (code & 63)); }
          else { out += static_cast<char>(0xE0 | code >> 12); out += static_cast<char>(0x80 | (code >> 6 & 63)); out += static_cast<char>(0x80 | (code & 63)); }
          break;
        }
        default: out += sign;
      }
    }
  }
  int64_t number() {
    const bool less = takes('-');
    if (next() < '0' || *at > '9') std::exit(1);
    int64_t n = 0;
    for (; *at >= '0' && *at <= '9'; at++) n = n * 10 + (*at - '0');
    return less ? -n : n;
  }
  bool is_true() {
    next();
    if (!std::strncmp(at, "true", 4)) { at += 4; return true; }
    if (std::strncmp(at, "false", 5)) std::exit(1);
    at += 5;
    return false;
  }
  template <class T> std::vector<T> list(T (Reader::*one)()) {
    std::vector<T> all;
    expect('[');
    if (takes(']')) return all;
    do all.push_back((this->*one)()); while (takes(','));
    expect(']');
    return all;
  }
  Order order() {
    Order o;
    int seen = 0;
    expect('{');
    do {
      const std::string key = text();
      expect(':');
      if (key == "id") o.id = number();
      else if (key == "customer") o.customer = text();
      else if (key == "city") o.city = text();
      else if (key == "total") o.total = number();
      else if (key == "paid") o.paid = is_true();
      else if (key == "items") o.items = list(&Reader::text);
      else std::exit(1);
      seen++;
    } while (takes(','));
    expect('}');
    if (seen != 6) std::exit(1);
    return o;
  }
};

int main() {
  std::string text;
  {
    const auto made = make_orders();
    std::vector<const Order *> all;
    for (const Order &o : made) all.push_back(&o);
    text = write_orders(all);
  }
  const auto orders = Reader{text.c_str()}.list(&Reader::order);
  std::vector<const Order *> chosen;
  int64_t total = 0;
  for (const Order &o : orders) {
    if (!o.paid || o.total < 50000 || std::find(o.items.begin(), o.items.end(), "tea") == o.items.end()) continue;
    chosen.push_back(&o);
    total += o.total;
  }
  std::cout << text.size() << ' ' << orders.size() << ' ' << chosen.size() << ' ' << total << ' ' << write_orders(chosen).size() << '\n';
}
