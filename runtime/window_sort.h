// A click on the title of a column sorts a table. Part of window.h. The list of the program stays as it is: only the rows
// on the screen get another order, in n->order.

typedef struct { int kind, at; double number; size_t text; } an_sort_row; // kind 0: a number, 1: text, 2: empty
static const char *an_sort_texts;
static int an_sort_way;

static int an_sort_compare(const void *x, const void *y) {
  const an_sort_row *a = x, *b = y;
  int r = 0;
  if (a->kind == 2 || b->kind == 2) r = (a->kind == 2) - (b->kind == 2); // empty ones are always at the end
  else if (a->kind != b->kind) r = (a->kind - b->kind) * an_sort_way;
  else r = (a->kind ? strcmp(an_sort_texts + a->text, an_sort_texts + b->text) : (a->number > b->number) - (a->number < b->number)) * an_sort_way;
  return r ? r : (a->at > b->at) - (a->at < b->at);
}

// "1,200", "-3.5", "$20" and "12%" are numbers. "Room 12" is text.
static bool an_sort_number(const an_str *s, double *number) {
  static const char *const money[] = {"$", "\u20AC", "\u00A3", "\u20B9", "\u20A8", "Rs.", "Rs"};
  char plain[64];
  int len = 0;
  int64_t i = 0, end = s->len;
  while (i < end && s->data[i] == ' ') i++;
  while (end > i && (s->data[end - 1] == ' ' || s->data[end - 1] == '%')) end--;
  if (i < end && s->data[i] == '-') plain[len++] = '-', i++;
  for (size_t k = 0; k < sizeof money / sizeof *money; k++) {
    int64_t size = (int64_t)strlen(money[k]);
    if (end - i > size && !memcmp(s->data + i, money[k], (size_t)size)) {
      for (i += size; i < end && s->data[i] == ' '; i++) {}
      break;
    }
  }
  if (!len && i < end && s->data[i] == '-') plain[len++] = '-', i++;
  bool digits = false, point = false;
  for (; i < end && len < 60; i++) {
    char c = s->data[i];
    if (c >= '0' && c <= '9') digits = true, plain[len++] = c;
    else if (c == '.' && !point) point = true, plain[len++] = c;
    else if (c == ',' && digits && !point) { // 1,200 or 1,5
      int64_t k = i + 1;
      while (k < end && s->data[k] >= '0' && s->data[k] <= '9') k++;
      if (k - i - 1 != 3) point = true, plain[len++] = '.';
    } else return false;
  }
  if (!digits || i < end) return false;
  plain[len] = 0;
  *number = strtod(plain, NULL);
  return true;
}

// The arrow in the title of the column.
static void an_pane_arrow(an_pane_node *n) {
  struct { UINT mask; int width; wchar_t *text; HBITMAP picture; int text_len, format; LPARAM data; int image, order; UINT type; void *filter; UINT state; } item;
  HWND head = (HWND)SendMessageW(n->control, 0x101F /* LVM_GETHEADER */, 0, 0);
  for (int i = 0; head && i < n->column_count; i++) {
    memset(&item, 0, sizeof item);
    item.mask = 4; // the format
    SendMessageW(head, 0x120B /* HDM_GETITEMW */, (WPARAM)i, (LPARAM)&item);
    int format = (item.format & ~0x600) | (i != n->sorted_by || !n->sorting ? 0 : n->sorting > 0 ? 0x400 : 0x200);
    if (format != item.format) item.format = format, SendMessageW(head, 0x120C /* HDM_SETITEMW */, (WPARAM)i, (LPARAM)&item);
  }
}

// True when the rows have another order now.
static bool an_pane_sort(an_pane_node *n) {
  if (!n->sorts || n->sorted_by >= n->column_count) n->sorting = 0;
  if (n->kind == AN_UI_TABLE) an_pane_arrow(n);
  if (!n->sorting) {
    bool had = n->order != NULL;
    free(n->order);
    n->order = NULL, n->order_count = 0;
    return had;
  }
  uint64_t look = (uint64_t)n->sorted_by * 2 + (n->sorting > 0);
  for (int i = 0; i < n->count; i++) { // the same texts as the last time have the same order
    const an_str *s = an_pane_item_text(n, i, n->sorted_by);
    look = (look ^ (uint64_t)(s ? s->len : -1)) * 1099511628211u;
    for (int64_t c = 0; s && c < s->len; c++) look = (look ^ (unsigned char)s->data[c]) * 1099511628211u;
  }
  if (n->order && n->order_count == n->count && n->sort_look == look) return false;
  n->sort_look = look;
  an_sort_row *rows = an_get(((size_t)n->count + 1) * sizeof *rows);
  size_t used = 0, room = (size_t)n->count * 32 + 1024;
  char *texts = an_get(room);
  for (int i = 0; i < n->count; i++) {
    const an_str *s = an_pane_item_text(n, i, n->sorted_by);
    rows[i] = (an_sort_row){.kind = !s || !s->len ? 2 : 1, .at = i, .text = used};
    if (rows[i].kind == 2) continue;
    if (an_sort_number(s, &rows[i].number)) {
      rows[i].kind = 0;
      continue;
    }
    wchar_t *text = an_wtext(s); // Windows makes a key of it: a is beside A, and "Room 9" is before "Room 10"
    if (wcslen(text) > 500) text[500] = 0;
    int size = LCMapStringEx(NULL, LCMAP_SORTKEY | NORM_IGNORECASE | 8 /* numbers inside */, text, -1, NULL, 0, NULL, NULL, 0);
    if (used + (size_t)size + 1 > room) {
      room = (used + (size_t)size + 1) * 2;
      texts = realloc(texts, room);
      if (!texts) an_no_memory();
    }
    if (size > 0) LCMapStringEx(NULL, LCMAP_SORTKEY | NORM_IGNORECASE | 8, text, -1, (wchar_t *)(texts + used), size, NULL, NULL, 0);
    used += (size_t)size;
    texts[used++] = 0;
    free(text);
  }
  an_sort_texts = texts, an_sort_way = n->sorting;
  qsort(rows, (size_t)n->count, sizeof *rows, an_sort_compare);
  int *order = an_get(((size_t)n->count + 1) * sizeof *order);
  for (int i = 0; i < n->count; i++) order[i] = rows[i].at;
  free(rows), free(texts), free(n->order);
  n->order = order, n->order_count = n->count;
  return true;
}
