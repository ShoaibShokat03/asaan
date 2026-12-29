// Large files in parts, for runtime/storage.an: never fully in memory. The work with the disk itself is in std.h.
#ifndef AN_DISK_H
#define AN_DISK_H
#include "std.h"
#include "task.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// The size of a file, and the time of its last change.
static an_list *an_disk_look(const an_type *type, const an_str *path, int line) {
  an_std_error e;
  an_file_job *j = an_path_ok(path, &e) ? an_file_run(AN_FILE_PART, path, an_base(), NULL, &e) : NULL;
  if (!j || !an_file_ok(j, path, &e)) return an_std_failed(&e, line), NULL;
  an_list *l = an_list_of(type, 2, (int64_t[]){j->whole, j->time});
  an_file_job_free(j);
  return l;
}

// `size` bytes of a file, starting at `from`
static an_str *an_disk_part(const an_str *path, int64_t from, int64_t size, int line) {
  an_std_error e;
  an_file_job *j = an_path_ok(path, &e) ? an_file_job_new(AN_FILE_PART, path, an_base(), NULL, &e) : NULL;
  if (!j) return an_std_failed(&e, line), NULL;
  an_str *data = an_new_text(size); // when this task is stopped, it is freed after the worker is ready with it
  j->room = data->data, j->from = from, j->size = size;
  j = an_file_job_run(j, &e);
  bool ok = j && an_file_ok(j, path, &e);
  if (ok && j->len != size) ok = an_std_fail(&e, AN_STD_SERVER, "The file `%` changed while it was read", path);
  if (ok) return an_file_job_free(j), data;
  an_release(data);
  an_std_failed(&e, line);
  return NULL;
}

typedef struct { const char *data; int64_t len; unsigned char hash[AN_HASH]; bool ok; } an_disk_hash_job;
static void an_disk_hash_work(void *data) {
  an_disk_hash_job *j = data;
  j->ok = an_sha256(j->data, (size_t)j->len, j->hash);
}
// Like hash.sha256Bytes, but other tasks go on, because a part is large.
static an_str *an_disk_hash(const an_str *data, int line) {
  an_disk_hash_job j = {.data = data->data, .len = data->len};
  an_off_thread(an_disk_hash_work, &j);
  if (!j.ok) return an_fail(an_from_c("The part of the file could not be checked"), false, line), NULL;
  an_str *hex = an_new_text(AN_HASH * 2);
  for (int i = 0; i < AN_HASH * 2; i++) hex->data[i] = "0123456789abcdef"[j.hash[i / 2] >> (i % 2 ? 0 : 4) & 15];
  return hex;
}

// ---------- A new file that grows ----------

typedef struct an_disk {
  int64_t id;
  an_file_job *job;
  an_end *end; // a task that is stopped leaves no half file behind
  const char *data;
  int64_t len;
  bool ok, held; // held: the folder must be closed, see posix_files.h
  struct an_disk *next;
} an_disk;
static struct { an_disk *first; int64_t last_id; } an_disks;

static void an_disk_gone(void *data) {
  an_disk *d = data, **at = &an_disks.first;
  while (*at != d) at = &(*at)->next;
  *at = d->next;
#ifdef _WIN32
  an_file_new_end(d->job, false); // nothing is left to do after the last step
#else
  int folder = d->job->made.folder;
  an_file_new_end(d->job, false);
  if (d->held) an_file_leave(folder);
#endif
  an_file_job_free(d->job);
  free(d);
}

static an_disk *an_disk_of(int64_t id) {
  an_disk *d = an_disks.first;
  while (d && d->id != id) d = d->next;
  return d;
}

static void an_disk_open_work(void *data) {
  an_disk *d = data;
  an_file_work(d->job);
  d->held = d->job->result == AN_FILE_GOOD;
}
static void an_disk_add_work(void *data) {
  an_disk *d = data;
  d->ok = an_file_put(d->job, d->job->made.file, d->data, d->len);
}
static void an_disk_end_work(void *data) {
  an_disk *d = data;
  d->ok = an_file_new_end(d->job, true);
}

// The error of the job, and the end of the file
static void an_disk_failed(an_disk *d, const an_str *path, int line) {
  an_std_error e;
  an_file_job said = {.what = AN_FILE_NEW, .result = d->job->result, .code = d->job->code}, *copy = malloc(sizeof *copy);
  if (!copy) an_no_memory();
  *copy = said;
  an_file_ok(copy, path, &e); // frees the copy
  an_end_done(d->end, true);
  an_std_failed(&e, line);
}

// Starts a new file next to the place of `path`. The old one stays until an_disk_done.
static int64_t an_disk_start(const an_str *path, int line) {
  an_std_error e;
  an_file_job *j = an_path_ok(path, &e) ? an_file_job_new(AN_FILE_NEW, path, an_base(), NULL, &e) : NULL;
  if (!j) return an_std_failed(&e, line), 0;
  an_disk *d = calloc(1, sizeof *d);
  if (!d) an_no_memory();
  *d = (an_disk){.id = ++an_disks.last_id, .job = j, .next = an_disks.first};
  an_disks.first = d;
  if (!(d->end = an_on_end(an_disk_gone, d))) an_no_memory();
  an_off_thread(an_disk_open_work, d);
  if (j->result != AN_FILE_GOOD) return an_disk_failed(d, path, line), 0;
  return d->id;
}

static void an_disk_add(int64_t id, const an_str *path, const an_str *data, int line) {
  an_disk *d = an_disk_of(id);
  d->data = data->data, d->len = data->len;
  an_off_thread(an_disk_add_work, d);
  if (!d->ok) an_disk_failed(d, path, line);
}

static void an_disk_done(int64_t id, const an_str *path, int line) {
  an_disk *d = an_disk_of(id);
  an_off_thread(an_disk_end_work, d);
  if (!d->ok) an_disk_failed(d, path, line);
  else an_end_done(d->end, true);
}

// Fine when it is already gone.
static void an_disk_drop(int64_t id) {
  an_disk *d = an_disk_of(id);
  if (d) an_end_done(d->end, true);
}

#pragma GCC diagnostic pop
#endif
