// A sorted tree: 300,000 random keys go in, then 600,000 keys are looked for. Half of them are there.
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { SIZE = 300000 };

typedef struct Node { i64 key; struct Node *left, *right; } Node;
static Node *node(i64 key) {
  Node *n = malloc(sizeof *n);
  if (!n) exit(1);
  *n = (Node){key, NULL, NULL};
  return n;
}
static void insert(Node *at, i64 key) {
  while (1) {
    Node **side = key < at->key ? &at->left : &at->right;
    if (!*side) { *side = node(key); return; }
    at = *side;
  }
}
static i64 steps_to(const Node *at, i64 key) { // below 0 when the key is not there
  i64 steps = 0;
  while (at) {
    steps++;
    if (at->key == key) return steps;
    at = key < at->key ? at->left : at->right;
  }
  return -steps;
}
static i64 height(const Node *at) {
  if (!at) return 0;
  i64 left = height(at->left), right = height(at->right);
  return 1 + (left > right ? left : right);
}
static void free_tree(Node *at) {
  if (!at) return;
  free_tree(at->left);
  free_tree(at->right);
  free(at);
}
static i64 next(i64 x) { return (x * 1103515245 + 12345) % 2147483648; }

int main(void) {
  i64 x = next(42), found = 0, steps = 0;
  Node *root = node(x);
  for (int i = 2; i <= SIZE; i++) { x = next(x); insert(root, x); }
  x = 42;
  for (int i = 1; i <= SIZE * 2; i++) {
    x = next(x);
    i64 n = steps_to(root, x);
    if (n > 0) { found++; steps += n; } else steps -= n;
  }
  printf("%lld %lld %lld\n", found, steps, height(root));
  free_tree(root);
}
