@echo off
rem Builds the compiler: build\asaan.exe
setlocal
cd /d "%~dp0"
call :build
set RESULT=%errorlevel%
rem Keep the window open when this file was double-clicked.
if not defined NO_PAUSE echo %cmdcmdline% | findstr /i /c:"/c \"\"" >nul && pause
exit /b %RESULT%

:build
if not exist build mkdir build
set FLAGS=%EXTRA_FLAGS% -std=gnu11 -O2 -Wall -Wextra -Wshadow -Wl,--stack,67108864
rem A folder with headers that a small gcc does not have.
if defined ASAAN_HEADERS set FLAGS=%FLAGS% -I"%ASAAN_HEADERS%"
gcc -O1 -o build\embed.exe tools\embed.c || exit /b 1
build\embed.exe build\runtime_text.c runtime_text runtime\runtime.h ^
  library_text runtime\library.h ^
  values_text runtime\values.h ^
  task_text runtime\task.h ^
  std_text runtime\std.h ^
  library_std_text runtime\library_std.h ^
  gzip_text runtime\gzip.h ^
  style_text runtime\style.h ^
  http_text runtime\http.h ^
  web_text runtime\web.h ^
  style_css runtime\style.css ^
  look_js runtime\look.js ^
  table_js runtime\table.js ^
  form_js runtime\form.js ^
  form_more_js runtime\form_more.js ^
  docs_js runtime\docs.js ^
  docs_css runtime\docs.css ^
  browser_js runtime\browser.js ^
  library_js runtime\library.js ^
  dev_js runtime\dev.js ^
  hot_js runtime\hot.js ^
  move_js runtime\move.js ^
  login_text runtime\login.h ^
  client_text runtime\client.h ^
  sock_text runtime\sock.h ^
  disk_text runtime\disk.h ^
  big_an runtime\big.an ^
  net_an runtime\net.an ^
  storage_an runtime\storage.an ^
  pictures_an runtime\pictures.an ^
  screens_an runtime\screens.an ^
  editor_an runtime\editor.an ^
  editor_js runtime\editor.js ^
  qr_reader_an runtime\qr_reader.an ^
  qr_reader_js runtime\qr_reader.js ^
  redis_an runtime\redis.an ^
  login_an runtime\login.an ^
  supabase_an runtime\supabase.an ^
  firebase_an runtime\firebase.an ^
  notify_an runtime\notify.an ^
  markdown_an runtime\markdown.an ^
  video_an runtime\video.an ^
  ai_an runtime\ai.an ^
  service_an runtime\service.an ^
  ai_text runtime\ai.h ^
  talk_an runtime\talk.an ^
  talk_text runtime\talk.h ^
  work_an runtime\work.an ^
  halt_an runtime\halt.an ^
  knows_an runtime\knows.an ^
  far_an runtime\far.an ^
  mcp_an runtime\mcp.an ^
  near_an runtime\near.an ^
  logs_an runtime\logs.an ^
  agent_an runtime\agent.an ^
  work_text runtime\work.h ^
  work_js runtime\work.js ^
  system_an runtime\system.an ^
  system_text runtime\system.h ^
  chat_js runtime\chat.js ^
  voice_js runtime\voice.js ^
  markdown_text runtime\markdown.h ^
  table_text runtime\table.h ^
  samples_text runtime\samples.h ^
  tries_text runtime\tries.h ^
  fakes_text runtime\fakes.h ^
  debug_text runtime\debug.h ^
  profile_text runtime\profile.h ^
  keyboard_text runtime\keyboard.h ^
  memory_text runtime\memory.h ^
  trace_text runtime\trace.h ^
  args_text runtime\args.h ^
  cache_text runtime\cache.h ^
  email_text runtime\email.h ^
  image_text runtime\image.h ^
  pdf_text runtime\pdf.h ^
  expand_text runtime\expand.h ^
  zip_text runtime\zip.h ^
  office_xml_text runtime\xml.h ^
  excel_text runtime\excel.h ^
  word_text runtime\word.h ^
  pdf_read_text runtime\pdf_read.h ^
  pdf_small_text runtime\pdf_small.h ^
  process_text runtime\program_run.h ^
  parallel_text runtime\parallel.h ^
  window_text runtime\window.h ^
  calls_text runtime\calls.h ^
  setup_text runtime\setup.h ^
  c_library_text runtime\c_library.h ^
  db_page_text runtime\db_page.h ^
  db_page_html runtime\db_page.html ^
  db_page_css runtime\db_page.css ^
  db_page_js runtime\db_page.js ^
  learn_css runtime\learn.css ^
  learn_js runtime\learn.js ^
  website_text templates\website.an ^
  api_text templates\api.an ^
  accounts_text samples\12-private-notes.an ^
  package_text templates\package.an ^
  agents_text templates\agents.md ^
  app_text templates\app.an ^
  program_text templates\program.an || exit /b 1
rem The same parts for apps on Android phones, with the files for Linux.
build\embed.exe --posix build\android_text.c android_runtime_text runtime\runtime.h ^
  android_library_text runtime\library.h ^
  android_values_text runtime\values.h ^
  android_task_text runtime\task.h ^
  android_std_text runtime\std.h ^
  android_library_std_text runtime\library_std.h ^
  android_gzip_text runtime\gzip.h ^
  android_expand_text runtime\expand.h ^
  android_zip_text runtime\zip.h ^
  android_xml_text runtime\xml.h ^
  android_excel_text runtime\excel.h ^
  android_word_text runtime\word.h ^
  android_style_text runtime\style.h ^
  android_data_text runtime\window_data.h ^
  android_window_text runtime\window_android.h ^
  android_calls_text runtime\calls.h ^
  android_parallel_text runtime\parallel.h ^
  android_java_text runtime\android\Main.java ^
  android_more_text runtime\android\More.java ^
  android_extra_text runtime\android\Extra.java ^
  android_server_text runtime\android\Server.java ^
  android_phone_text runtime\android\Phone.java || exit /b 1
rem The guide, for asaan guide
build\embed.exe --guide build\guide_text.c docs\guide\README.md || exit /b 1
rem The icon. A gcc without windres builds the same program, only without its picture.
set ICON=
windres installer\icon\icon.rc -O coff -o build\icon.o 2>nul && set ICON=build\icon.o
gcc %FLAGS% -s -o build\asaan.exe src\*.c build\runtime_text.c build\android_text.c build\guide_text.c %ICON% -lshell32 -lws2_32 || exit /b 1
echo Built build\asaan.exe
exit /b 0
