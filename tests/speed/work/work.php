<?php
// The work without the web. WORK picks the part and N its size, as in the other languages.
declare(strict_types=1);
ini_set('memory_limit', '-1');

function primes(int $n): string {
  $count = 0; $sum = 0;
  for ($i = 2; $i <= $n; $i++) {
    $isPrime = true;
    for ($d = 2; $d * $d <= $i; $d++) if ($i % $d === 0) { $isPrime = false; break; }
    if ($isPrime) { $count++; $sum += $i; }
  }
  return "$count $sum";
}

function words(int $n): string {
  $x = 42; $text = '';
  for ($i = 0; $i < $n; $i++) {
    $x = $x * 16807 % 2147483647;
    if ($i) $text .= ' ';
    $text .= 'w' . $x % 5000;
  }
  $counts = [];
  foreach (explode(' ', $text) as $word) $counts[$word] = ($counts[$word] ?? 0) + 1;
  return strlen($text) . ' ' . count($counts) . ' ' . ($counts['w7'] ?? 0);
}

function sorting(int $n): string {
  $x = 42; $sum = 0; $list = [];
  for ($i = 0; $i < $n; $i++) { $x = $x * 16807 % 2147483647; $list[] = $x; }
  sort($list);
  for ($i = 0; $i < $n; $i++) $sum += $list[$i] % 1000 * ($i % 1000);
  return $list[0] . ' ' . $list[$n - 1] . ' ' . $sum;
}

final class Node { public function __construct(public ?Node $left, public ?Node $right) {} }
function tree(int $depth): Node { return $depth === 0 ? new Node(null, null) : new Node(tree($depth - 1), tree($depth - 1)); }
function countNodes(Node $node): int {
  $count = 1;
  if ($node->left !== null) $count += countNodes($node->left);
  if ($node->right !== null) $count += countNodes($node->right);
  return $count;
}
function objects(int $n): string {
  $sum = 0;
  for ($i = 0; $i < $n; $i++) $sum += countNodes(tree(14));
  return "$sum";
}

// Not every language here has a square root built in, so all of them use this one.
function root(float $x): float {
  $r = $x / 2.0 + 0.5;
  for ($i = 0; $i < 12; $i++) $r = ($r + $x / $r) / 2.0;
  return $r;
}
final class Body { public function __construct(public float $x, public float $y, public float $z, public float $vx, public float $vy, public float $vz, public float $mass) {} }
function energy(array $bodies): float {
  $e = 0.0; $count = count($bodies);
  for ($i = 0; $i < $count; $i++) {
    $a = $bodies[$i];
    $e += 0.5 * $a->mass * ($a->vx * $a->vx + $a->vy * $a->vy + $a->vz * $a->vz);
    for ($j = $i + 1; $j < $count; $j++) {
      $b = $bodies[$j]; $dx = $a->x - $b->x; $dy = $a->y - $b->y; $dz = $a->z - $b->z;
      $e -= $a->mass * $b->mass / root($dx * $dx + $dy * $dy + $dz * $dz);
    }
  }
  return $e;
}
function nbody(int $n): string {
  $bodies = [
    new Body(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 39.5),
    new Body(4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037),
    new Body(8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011),
    new Body(12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017),
    new Body(15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002),
  ];
  $count = count($bodies);
  for ($step = 0; $step < $n; $step++) {
    for ($i = 0; $i < $count; $i++) {
      $a = $bodies[$i];
      for ($j = $i + 1; $j < $count; $j++) {
        $b = $bodies[$j]; $dx = $a->x - $b->x; $dy = $a->y - $b->y; $dz = $a->z - $b->z;
        $square = $dx * $dx + $dy * $dy + $dz * $dz; $force = 0.01 / ($square * root($square));
        $a->vx -= $dx * $b->mass * $force;
        $a->vy -= $dy * $b->mass * $force;
        $a->vz -= $dz * $b->mass * $force;
        $b->vx += $dx * $a->mass * $force;
        $b->vy += $dy * $a->mass * $force;
        $b->vz += $dz * $a->mass * $force;
      }
    }
    foreach ($bodies as $a) {
      $a->x += 0.01 * $a->vx;
      $a->y += 0.01 * $a->vy;
      $a->z += 0.01 * $a->vz;
    }
  }
  return (string)(int)(energy($bodies) * 1000000000.0);
}

function jsonWork(int $n): string {
  $items = [];
  for ($i = 1; $i <= $n; $i++) $items[] = ['id' => $i, 'name' => "item $i", 'price' => $i + 0.5, 'tags' => ['a' . $i % 10, 'b']];
  $text = json_encode($items);
  $ids = 0; $price = 0.0; $tags = 0;
  foreach (json_decode($text, true) as $item) { $ids += $item['id']; $price += $item['price']; $tags += count($item['tags']) + strlen($item['name']); }
  return strlen($text) . " $ids " . (int)$price . " $tags";
}

$n = (int)(getenv('N') ?: 10);
echo match (getenv('WORK') ?: 'primes') {
  'primes' => primes($n), 'words' => words($n), 'sort' => sorting($n), 'objects' => objects($n), 'nbody' => nbody($n), 'json' => jsonWork($n),
}, "\n";
