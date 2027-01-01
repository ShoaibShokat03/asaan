#!/bin/sh
# Builds the compiler on Linux and macOS: build/asaan
# CC chooses another compiler, EXTRA_FLAGS adds to its settings.
set -e
cd "$(dirname "$0")"
CC=${CC:-cc}
command -v "$CC" >/dev/null || { echo "A C compiler is needed. Ubuntu and Debian: sudo apt install gcc libc6-dev. macOS: xcode-select --install" >&2; exit 1; }
mkdir -p build
FLAGS="-std=gnu11 -D_GNU_SOURCE -fsigned-char -O2 -Wall -Wextra -Wshadow $EXTRA_FLAGS"
[ "$(uname)" = Darwin ] && LINK=-Wl,-stack_size,0x4000000 || LINK=
"$CC" -O1 -o build/embed tools/embed.c
build/embed build/runtime_text.c runtime_text runtime/runtime.h \
  library_text runtime/library.h \
  values_text runtime/values.h \
  task_text runtime/task.h \
  std_text runtime/std.h \
  library_std_text runtime/library_std.h \
  gzip_text runtime/gzip.h \
  style_text runtime/style.h \
  http_text runtime/http.h \
  web_text runtime/web.h \
  style_css runtime/style.css \
  look_js runtime/look.js \
  table_js runtime/table.js \
  form_js runtime/form.js \
  form_more_js runtime/form_more.js \
  docs_js runtime/docs.js \
  docs_css runtime/docs.css \
  browser_js runtime/browser.js \
  library_js runtime/library.js \
  dev_js runtime/dev.js \
  hot_js runtime/hot.js \
  move_js runtime/move.js \
  login_text runtime/login.h \
  client_text runtime/client.h \
  sock_text runtime/sock.h \
  disk_text runtime/disk.h \
  big_an runtime/big.an \
  net_an runtime/net.an \
  storage_an runtime/storage.an \
  pictures_an runtime/pictures.an \
  screens_an runtime/screens.an \
  editor_an runtime/editor.an \
  editor_js runtime/editor.js \
  qr_reader_an runtime/qr_reader.an \
  qr_reader_js runtime/qr_reader.js \
  redis_an runtime/redis.an \
  login_an runtime/login.an \
  supabase_an runtime/supabase.an \
  firebase_an runtime/firebase.an \
  notify_an runtime/notify.an \
  markdown_an runtime/markdown.an \
  video_an runtime/video.an \
  ai_an runtime/ai.an \
  service_an runtime/service.an \
  ai_text runtime/ai.h \
  talk_an runtime/talk.an \
  talk_text runtime/talk.h \
  work_an runtime/work.an \
  halt_an runtime/halt.an \
  knows_an runtime/knows.an \
  far_an runtime/far.an \
  mcp_an runtime/mcp.an \
  near_an runtime/near.an \
  logs_an runtime/logs.an \
  agent_an runtime/agent.an \
  work_text runtime/work.h \
  work_js runtime/work.js \
  system_an runtime/system.an \
  system_text runtime/system.h \
  chat_js runtime/chat.js \
  voice_js runtime/voice.js \
  markdown_text runtime/markdown.h \
  table_text runtime/table.h \
  samples_text runtime/samples.h \
  tries_text runtime/tries.h \
  fakes_text runtime/fakes.h \
  debug_text runtime/debug.h \
  profile_text runtime/profile.h \
  keyboard_text runtime/keyboard.h \
  memory_text runtime/memory.h \
  trace_text runtime/trace.h \
  args_text runtime/args.h \
  cache_text runtime/cache.h \
  email_text runtime/email.h \
  image_text runtime/image.h \
  pdf_text runtime/pdf.h \
  expand_text runtime/expand.h \
  zip_text runtime/zip.h \
  office_xml_text runtime/xml.h \
  excel_text runtime/excel.h \
  word_text runtime/word.h \
  pdf_read_text runtime/pdf_read.h \
  pdf_small_text runtime/pdf_small.h \
  process_text runtime/program_run.h \
  parallel_text runtime/parallel.h \
  window_text runtime/window.h \
  calls_text runtime/calls.h \
  setup_text runtime/setup.h \
  c_library_text runtime/c_library.h \
  db_page_text runtime/db_page.h \
  db_page_html runtime/db_page.html \
  db_page_css runtime/db_page.css \
  db_page_js runtime/db_page.js \
  learn_css runtime/learn.css \
  learn_js runtime/learn.js \
  website_text templates/website.an \
  api_text templates/api.an \
  accounts_text samples/12-private-notes.an \
  package_text templates/package.an \
  agents_text templates/agents.md \
  app_text templates/app.an \
  program_text templates/program.an
# The guide, for asaan guide
build/embed --guide build/guide_text.c docs/guide/README.md
# shellcheck disable=SC2086
"$CC" $FLAGS -o build/asaan src/*.c build/runtime_text.c build/guide_text.c -lm -ldl $LINK
echo "Built build/asaan"
