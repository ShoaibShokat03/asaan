// Checks that all parts work pasted into one file. run.ps1 puts them in front of this text.
int main(void) {
  an_start("joined");
  char hash[AN_PASSWORD_TEXT];
  DWORD start = GetTickCount();
  bool ok = an_password_hash("a password", 10, NULL, hash) && an_password_check("a password", 10, hash, strlen(hash), NULL) == AN_PASSWORD_RIGHT;
  printf("%s joined: hash and check took %lu ms without optimizing\n", ok ? "ok  " : "FAIL", GetTickCount() - start);
  an_log_to = 1;
  an_log(AN_LOG_INFO, NULL, "joined", 6, 0, NULL);
  return ok ? an_finish() : 1;
}
