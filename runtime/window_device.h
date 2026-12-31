// camera(), choosePhoto(), record() and sound.play(...) of a phone app, on the computer. Part of window.h.
// There the camera is a picture that the person chooses. A photo becomes a small jpg in the folder `photos`, as on a phone.

static an_str *an_device_name(const char *folder, const char *end) { // photos/20261228-124512-123.jpg
  char name[100];
  wchar_t place[40];
  SYSTEMTIME t;
  GetLocalTime(&t);
  swprintf(place, 40, L"%hs", folder);
  CreateDirectoryW(place, NULL);
  snprintf(name, sizeof name, "%s/%04d%02d%02d-%02d%02d%02d-%03d%s", folder, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, end);
  return an_from_c(name);
}

static void an_device_says(const char *words) {
  an_str *text = an_from_c(words);
  an_win_ask(text, MB_OK | MB_ICONWARNING);
  an_release(text);
}

#ifdef AN_IMAGE_H
static an_str *an_choose_photo(void) {
  an_str *kinds[] = {an_from_c("jpg"), an_from_c("jpeg"), an_from_c("png")}, *chosen = an_choose_file(false, 3, (const an_str *const *)kinds), *name = NULL;
  for (int i = 0; i < 3; i++) an_release(kinds[i]);
  if (!chosen) return NULL;
  wchar_t *path = an_wtext(chosen);
  int64_t len = 0;
  unsigned char *data = an_win_file(path, &len);
  free(path), an_release(chosen);
  an_str *whole = data ? an_new_text(len) : NULL, *small = NULL;
  if (whole) memcpy(whole->data, data, (size_t)len);
  free(data);
  if (whole) small = an_image_shrink(whole, "jpg", 1600, 1600, 80, 0), an_release(whole);
  if (!small && an_failure) an_release(an_take_failure());
  if (small) {
    DWORD put = 0;
    name = an_device_name("photos", ".jpg");
    path = an_wtext(name);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, small->data, (DWORD)small->len, &put, NULL) && put == small->len;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (!ok) DeleteFileW(path), an_release(name), name = NULL;
    free(path), an_release(small);
  }
  if (!name) an_device_says("This picture cannot be used");
  return name;
}
static an_str *an_camera(void) { return an_choose_photo(); }
#endif

// ---------- Sound ----------
// winmm of Windows plays and records. One thread does all the playing, because a sound belongs to the thread that opened it.

typedef DWORD(WINAPI *an_mci_call)(const wchar_t *command, wchar_t *answer, UINT size, HWND window);

static an_mci_call an_mci_find(void) {
  HMODULE sounds = LoadLibraryExW(L"winmm.dll", NULL, 0x800); // only from Windows itself
  return sounds ? (an_mci_call)(void *)GetProcAddress(sounds, "mciSendStringW") : NULL;
}

static struct {
  SRWLOCK lock;
  CONDITION_VARIABLE more, still;
  wchar_t file[MAX_PATH];
  bool news, temp, runs;
} an_sound;

static DWORD WINAPI an_sound_run(void *unused) {
  (void)unused;
  an_mci_call mci = an_mci_find();
  wchar_t file[MAX_PATH] = L"", command[MAX_PATH + 100];
  bool temp = false;
  for (;;) {
    AcquireSRWLockExclusive(&an_sound.lock);
    while (!an_sound.news) SleepConditionVariableSRW(&an_sound.more, &an_sound.lock, INFINITE, 0);
    if (mci) mci(L"close asaan_sound", NULL, 0, NULL);
    if (temp) DeleteFileW(file);
    wcscpy(file, an_sound.file), temp = an_sound.temp, an_sound.news = false;
    WakeAllConditionVariable(&an_sound.still);
    ReleaseSRWLockExclusive(&an_sound.lock);
    if (!*file) continue;
    size_t len = wcslen(file);
    swprintf(command, sizeof command / sizeof *command, L"open \"%ls\" %ls alias asaan_sound", file, len > 4 && !_wcsicmp(file + len - 4, L".wav") ? L"type waveaudio" : L"type mpegvideo");
    if (!mci || mci(command, NULL, 0, NULL) || mci(L"play asaan_sound", NULL, 0, NULL)) fprintf(stderr, "This sound cannot be played: %ls\n", file), fflush(stderr);
  }
}

static void an_sound_set(const wchar_t *file, bool temp) { // an empty name: silence
  AcquireSRWLockExclusive(&an_sound.lock);
  if (an_sound.news && an_sound.temp) DeleteFileW(an_sound.file); // it was never played
  wcscpy(an_sound.file, file), an_sound.temp = temp, an_sound.news = true;
  if (!an_sound.runs) {
    HANDLE thread = CreateThread(NULL, 1 << 18, an_sound_run, NULL, 0, NULL);
    if (thread) an_sound.runs = true, CloseHandle(thread);
  }
  WakeConditionVariable(&an_sound.more);
  ReleaseSRWLockExclusive(&an_sound.lock);
}

static void an_sound_stop(void) { if (an_sound.runs) an_sound_set(L"", false); }

static void an_sound_end(void) { // the program ends: its sound too, and the file of it goes away
  if (!an_sound.runs) return;
  an_sound_set(L"", false);
  AcquireSRWLockExclusive(&an_sound.lock);
  if (an_sound.news) SleepConditionVariableSRW(&an_sound.still, &an_sound.lock, 1000, 0);
  ReleaseSRWLockExclusive(&an_sound.lock);
}

// sound.play("done.mp3"): inside the program, or a file such as the one of record().
static void an_sound_play(const an_str *name) {
  static int count;
  wchar_t file[MAX_PATH] = L"", folder[MAX_PATH];
  int kept = 0;
  if (!count) atexit(an_sound_end);
  while (kept < an_win_kept.count && (strlen(an_win_kept.names[kept]) != (size_t)name->len || memcmp(an_win_kept.names[kept], name->data, (size_t)name->len))) kept++;
  if (kept < an_win_kept.count) { // winmm wants a file
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(100 + kept), MAKEINTRESOURCEW(10));
    DWORD put = 0, size = found ? SizeofResource(NULL, found) : 0, len = GetTempPathW(MAX_PATH, folder);
    if (!found || !len || len > MAX_PATH - 60) return;
    swprintf(file, MAX_PATH, L"%lsasaan-sound-%lu-%d.%hs", folder, GetCurrentProcessId(), ++count, name->data + name->len - 3);
    HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, LockResource(LoadResource(NULL, found)), size, &put, NULL);
    CloseHandle(f);
    an_sound_set(file, true);
    return;
  }
  count += !count;
  wchar_t *path = an_wtext(name);
  DWORD len = wcschr(path, L'"') ? 0 : GetFullPathNameW(path, MAX_PATH, file, NULL);
  free(path);
  if (len && len < MAX_PATH && GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES) an_sound_set(file, false);
  else fprintf(stderr, "There is no sound `%.*s`\n", (int)name->len, name->data), fflush(stderr);
}

typedef struct { const wchar_t *file; HWND owner; int answer; } an_record_job; // answer: 1 good, 0 the person does not want it, -1 no microphone

static void an_record_run(void *data) {
  an_record_job *j = data;
  wchar_t command[MAX_PATH + 100];
  an_mci_call mci = an_mci_find();
  j->answer = -1;
  if (!mci || mci(L"open new type waveaudio alias asaan_record", NULL, 0, NULL)) return;
  bool ok = !mci(L"set asaan_record time format ms bitspersample 16 channels 1 samplespersec 22050 bytespersec 44100 alignment 2", NULL, 0, NULL) && !mci(L"record asaan_record", NULL, 0, NULL);
  if (ok) {
    j->answer = MessageBoxW(j->owner, L"Recording.\n\nOK: ready. Cancel: do not keep it.", L"Microphone", MB_OKCANCEL | MB_ICONINFORMATION | MB_SETFOREGROUND) == IDOK;
    mci(L"stop asaan_record", NULL, 0, NULL);
    swprintf(command, sizeof command / sizeof *command, L"save asaan_record \"%ls\" wait", j->file);
    if (j->answer && mci(command, NULL, 0, NULL)) j->answer = -1;
  }
  mci(L"close asaan_record", NULL, 0, NULL);
}

static an_str *an_record(void) {
  an_sound_stop();
  an_str *name = an_device_name("sounds", ".wav");
  wchar_t *path = an_wtext(name);
  an_record_job j = {.file = path, .owner = an_win_front()};
  an_off_thread(an_record_run, &j);
  free(path);
  if (j.answer == 1) return name;
  an_release(name);
  if (j.answer < 0) an_device_says("The microphone does not work. Look in the settings of Windows if programs may use it");
  return NULL;
}

// ---------- copy, share, printPage, phone.buzz(), phone.place(), phone.unlock(...) ----------

static void an_device_toast(const char *words) {
  an_str *text = an_from_c(words);
  an_toast(text);
  an_release(text);
}

static void an_device_copy(const an_str *text) {
  wchar_t *wide = an_wtext(text);
  size_t size = (wcslen(wide) + 1) * sizeof *wide;
  HGLOBAL kept = GlobalAlloc(GMEM_MOVEABLE, size);
  if (kept) memcpy(GlobalLock(kept), wide, size), GlobalUnlock(kept);
  free(wide);
  if (!kept) return;
  if (!OpenClipboard(an_win_front())) { GlobalFree(kept); return; }
  EmptyClipboard();
  if (!SetClipboardData(CF_UNICODETEXT, kept)) GlobalFree(kept);
  CloseClipboard();
}

static void an_device_share(const an_str *text) {
  printf("Shared: %.*s\n", (int)text->len, text->data), fflush(stdout);
  an_device_toast("A phone shows here the apps that can send this");
}

static void an_device_print(const an_str *title, const an_str *text) {
  printf("Printed: %.*s\n%.*s\n", (int)title->len, title->data, (int)text->len, text->data), fflush(stdout);
  an_device_toast("A phone sends this to the printer");
}

static void an_device_buzz(void) { MessageBeep(MB_OK); }

static bool an_device_yes(const char *words) {
  an_str *text = an_from_c(words);
  bool yes = an_confirm(text);
  an_release(text);
  return yes;
}

static bool an_device_place(double *latitude, double *longitude, int64_t *within) { // always Lahore
  if (!an_device_yes("The app asks where the phone is.\n\nYes: in Lahore. No: you do not allow it.")) return false;
  *latitude = 31.5204, *longitude = 74.3587, *within = 20;
  return true;
}

static bool an_device_unlock(const an_str *why) {
  char words[400];
  snprintf(words, sizeof words, "%.*s\n\nA phone asks for the finger, the face or the PIN. Yes: it was right.", (int)(why->len < 300 ? why->len : 300), why->data);
  return an_device_yes(words);
}
