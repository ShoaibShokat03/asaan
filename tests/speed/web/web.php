<?php
// For PHP's own server: php -S 127.0.0.1:port web.php
declare(strict_types=1);

function send(string $type, string $body): void {
  header("Content-Type: $type; charset=utf-8");
  header('Content-Length: ' . strlen($body));
  echo $body;
}
function page(string $title, array $lines): void {
  $body = file_get_contents(getenv('HEAD_FILE')) . '<h1 class="an-heading">' . htmlspecialchars($title) . "</h1>\n";
  foreach ($lines as $line) $body .= '<p class="an-text">' . htmlspecialchars($line) . "</p>\n";
  send('text/html', $body . "</main>\n</body>\n</html>\n");
}

switch ($_SERVER['REQUEST_URI']) {
  case '/':
    $lines = [];
    for ($i = 1; $i <= 5; $i++) $lines[] = "Line $i: 1 < 2 & more";
    page('Hello', $lines);
    break;
  case '/json':
    send('application/json', json_encode(['name' => 'Asaan', 'numbers' => [1, 2, 3, 4, 5], 'ok' => true]));
    break;
  case '/rows':
    $db = new PDO('sqlite:' . getenv('DB'));
    $lines = [];
    foreach ($db->query('select id, text from notes order by id limit 20', PDO::FETCH_ASSOC) as $note) $lines[] = "{$note['id']}: {$note['text']}";
    page('Notes', $lines);
    break;
  default:
    http_response_code(404);
}
