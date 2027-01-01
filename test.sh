#!/bin/sh
# Runs the tests on Linux and macOS. First: ./build.sh
#   ./test.sh                 all groups
#   ./test.sh run errors      only these groups: run samples checks warnings errors crashes visit dev parts website https packages types pictures guide
# website, https, packages, types and guide need Node.js, https also needs the command openssl and the internet, and pictures needs two libraries.
# JOBS says how many tests run side by side. The full output of each failing test stays in build/test-log.
cd "$(dirname "$0")" || exit 1
root=$PWD
log=build/test-log

# limit SECONDS COMMAND...: stops a command that takes too long, with everything it started. Exit code 124.
limit() {
  perl -e 'my $most = shift; my $late = 0; my $child = fork;
    if (!$child) { setpgrp(0, 0); exec { $ARGV[0] } @ARGV; exit 127 }
    $SIG{ALRM} = sub { $late = 1; kill "KILL", -$child }; alarm $most;
    1 while waitpid($child, 0) < 0 && $!{EINTR}; my $end = $?;
    exit($late ? 124 : $end & 127 ? 128 + ($end & 127) : $end >> 8)' "$@"
}

# One test. Its result goes to a file, because several run at the same time.
one() {
  file=$1 kind=$(basename "$(dirname "$1")") name=$(basename "$1" .an) problem=
  base=$log/$kind-$name
  command=run
  case $kind in checks) command=test ;; warnings) command=check ;; esac
  most=120
  [ $kind = crashes ] && most=400 # a program that goes as deep as it can needs long on an old Mac
  limit $most build/asaan "$command" "$file" >"$base.stdout" 2>"$base.stderr" </dev/null
  code=$?
  case $kind in
    run | samples | checks)
      want=${file%.an}.out
      [ $kind = samples ] && want=tests/samples/$name.out
      tr -d '\r' <"$want" >"$base.want"
      if [ $kind = checks ]; then # the names of files: from the main folder, and with /. A CSV file has \r\n also here
        tr -d '\r' <"$base.stdout" | sed "s|$root/||g" >"$base.new" && mv "$base.new" "$base.stdout"
        sed '/^  tests/s|\\|/|g' "$base.want" >"$base.new" && mv "$base.new" "$base.want"
      fi
      right=0
      [ $kind = checks ] && grep -q FAIL "$base.want" && right=1
      [ $code = $right ] || problem="exit code $code and not $right"
      cmp -s "$base.want" "$base.stdout" || problem="$problem, other output"
      said=$(head -n 1 "$file" | tr -d '\r' | sed -n 's|^// errors: ||p')
      if [ -n "$said" ]; then grep -qF -- "$said" "$base.stderr" || problem="$problem, the error was not said"; elif [ -s "$base.stderr" ]; then problem="$problem, there are errors"; fi ;;
    *)
      right=1
      [ $kind = warnings ] && right=0
      head -n 1 "$file" | tr -d '\r' | sed 's|^// expect: ||' >"$base.want"
      [ $code = $right ] || problem="exit code $code and not $right"
      grep -qF -- "$(cat "$base.want")" "$base.stderr" || grep -qF -- "$(tr '\\' / <"$base.want")" "$base.stderr" || problem="$problem, the text was not found"
      [ $kind = warnings ] && [ "$(grep -o 'Warning: ' "$base.stderr" | wc -l)" -ne 1 ] && problem="$problem, not one warning" ;;
  esac
  if [ -z "$problem" ]; then
    echo ok >"$base.result"
    rm -f "$base.want" "$base.stdout" "$base.stderr"
    return
  fi
  {
    echo "FAIL $kind/$name.an: ${problem#, }"
    case $kind in
      run | samples | checks)
        [ $code = $right ] && diff "$base.want" "$base.stdout" | head -n 8 | cut -c1-200 | sed 's/^/    /' ;;
      *) echo "    wanted: $(cut -c1-200 "$base.want")" ;;
    esac
    # The first real problem of a C compiler says the most.
    { grep -E 'error:|undefined|ERROR: |runtime error' "$base.stderr" || cat "$base.stderr"; } | head -n 4 | cut -c1-240 | sed 's/^/    /'
  } >"$base.result"
}

if [ "$1" = --one ]; then
  shift
  for file; do one "$file"; done
  exit 0
fi

[ -x build/asaan ] || { echo "Run ./build.sh first" >&2; exit 1; }
rm -rf "$log" build/home build/test-files settings.json
mkdir -p "$log" build/home
# The kept runtime of the tests stays here, away from the one of an installed Asaan.
export HOME="$root/build/home" ASAAN_CHECK_MEMORY=1
unset XDG_CACHE_HOME
bad=0
[ $# -gt 0 ] || set -- run samples checks warnings errors crashes visit dev parts website https packages types pictures clicks speed-page web-check learn guide
for group; do
  rm -f "$log/$group"-*
  case $group in
    samples) for f in tests/samples/*.out; do echo "samples/$(basename "$f" .out).an"; done >"$log/list" ;;
    visit) # the second visit finds the file of the first one
      build/asaan run samples/06-files-and-json.an >/dev/null 2>&1 </dev/null
      text=$(build/asaan run samples/06-files-and-json.an 2>&1 </dev/null | head -n 4 | cut -c1-200)
      rm -f settings.json
      if [ "$text" = "Welcome Guest, visit number 2" ]; then echo "visit: ok"; else echo "FAIL visit: $text"; bad=1; fi
      continue ;;
    dev) # changes a file while `asaan dev` runs, and then stops it as Ctrl+C does
      echo 'print("one")' >"$log/dev.an"
      build/asaan dev "$log/dev.an" >"$log/dev.txt" 2>&1 </dev/null &
      server=$!
      for text in one two mistake three; do
        case $text in two | three) echo "print(\"$text\")" >"$log/dev.an" ;; mistake) echo 'print(mistake)' >"$log/dev.an" ;; esac
        for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30; do grep -q "^$text\|\`$text\`" "$log/dev.txt" && break; sleep 1; done
        sleep 1
      done
      kill -TERM $server
      wait $server
      code=$?
      if [ $code = 0 ] && [ "$(grep -cE '^(one|two|three)$|`mistake` does not exist' "$log/dev.txt")" = 4 ]; then echo "dev: ok"; else echo "FAIL dev: exit code $code"; head -n 30 "$log/dev.txt" | cut -c1-200; bad=1; fi
      continue ;;
    parts) # programs in C that test one part of the runtime
      ASAAN_CC=${ASAAN_CC:-$(command -v cc)}
      # The code for smaller answers, with several settings: they show which one makes a wrong program.
      for how in "-O0" "-O1" "-O2" "-O2 -DAN_GZIP_AS_IT_IS" "-O1 -DAN_GZIP_AS_IT_IS" "-O2 -DAN_GZIP_AS_IT_IS -fno-tree-vectorize" "-O2 -DAN_GZIP_AS_IT_IS -fno-strict-aliasing" "-O2 -DAN_GZIP_AS_IT_IS -fno-schedule-insns -fno-schedule-insns2" "-O2 -DAN_GZIP_AS_IT_IS -fno-tree-pre" "-O2 -DAN_GZIP_AS_IT_IS -fno-ivopts" "-O2 -DAN_GZIP_AS_IT_IS -DAN_GZIP_PLAIN_CODES"; do
        # shellcheck disable=SC2086
        "$ASAAN_CC" -std=gnu11 -fsigned-char $how -o build/test-log/gzip_test tests/http/gzip_test.c >"$log/gzip.txt" 2>&1 && limit 100 build/test-log/gzip_test >"$log/gzip.txt" 2>&1 </dev/null
        code=$?
        [ $code = 0 ] && continue
        case $how in
          *AS_IT_IS*) echo "parts/gzip: this C compiler makes a wrong program with $how. Asaan goes around it"; head -n 3 "$log/gzip.txt" | cut -c1-200 | sed 's/^/    /' ;;
          *) bad=1; echo "FAIL parts/gzip with $how: exit code $code"; head -n 4 "$log/gzip.txt" | cut -c1-240 | sed 's/^/    /' ;;
        esac
      done
      echo "parts/gzip: tested"
      for test in json/json_test library/library auth/twostep db/store task/task_test http/server_test memory/maps; do
        exe=build/test-log/$(basename "$test")
        if "$ASAAN_CC" -std=gnu11 -D_GNU_SOURCE -fsigned-char -O1 -g -Wall -Wno-unused-function -Wno-unused-variable -Wno-pointer-sign -Wno-unknown-pragmas -Wno-unknown-warning-option \
          -o "$exe" "tests/$test.c" -lm -lpthread -ldl >"$exe.txt" 2>&1; then
          warned=$(grep -c 'warning:' "$exe.txt")
          [ "$warned" = 0 ] || { echo "$test: $warned warnings of the C compiler"; grep 'warning:' "$exe.txt" | sort -u | head -n 5 | cut -c1-240; }
          limit 200 "$exe" >"$exe.txt" 2>&1 </dev/null
          code=$?
        else code=build; fi
        if [ "$code" = 0 ] && ! grep -q '^FAIL' "$exe.txt"; then echo "parts/$test: ok"; continue; fi
        bad=1
        echo "FAIL parts/$test: exit code $code"
        grep -E 'FAIL|error|ERROR|undefined|Sanitizer|^ +#[0-9] ' "$exe.txt" | head -n 25 | cut -c1-240 | sed 's/^/    /'
        echo "    the end: $(tail -n 4 "$exe.txt" | tr '\n' ' ' | cut -c1-300)"
      done
      continue ;;
    website) # a whole website with everything: pages, forms, users, sockets, files, jobs, emails, webhooks
      command -v node >/dev/null || { echo "website: not tested, Node.js is missing"; bad=1; continue; }
      for test in test job-stops data shared small-files offline events signature needed window without-js browser-library; do
        script="tests/live/$test.mjs"
        case $test in data) script=tests/live-data/test.mjs ;; shared) script=tests/live-data/shared.mjs ;; small-files) script=tests/small-files/test.mjs ;; offline) script=tests/offline/test.mjs ;; events) script=tests/events/test.mjs ;; signature) script=tests/signature/test.mjs ;; needed) script=tests/needed/test.mjs ;; window) script=tests/window/test.mjs ;; without-js) script=tests/without-js/test.mjs ;; browser-library) script=tests/browser-library/test.mjs ;; esac
        limit 400 node --no-warnings --expose-internals "$script" >"$log/live-$test.txt" 2>&1 </dev/null
        code=$?
        if [ $code = 0 ]; then echo "website/$test: ok, $(tail -n 1 "$log/live-$test.txt")"; continue; fi
        bad=1
        echo "FAIL website/$test: exit code $code"
        head -n 60 "$log/live-$test.txt" | cut -c1-500
      done
      limit 200 node --no-warnings tests/cores/test.mjs build/asaan >"$log/cores.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/cores: ok"; else bad=1; echo "FAIL website/cores"; head -n 60 "$log/cores.txt" | cut -c1-500; fi
      limit 200 node --no-warnings tests/sockets/test.mjs >"$log/sockets.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/sockets: ok"; else bad=1; echo "FAIL website/sockets"; head -n 60 "$log/sockets.txt" | cut -c1-500; fi
      limit 200 node --no-warnings tests/features/test.mjs build/asaan >"$log/features.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/features: ok"; else bad=1; echo "FAIL website/features"; head -n 60 "$log/features.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/pause.mjs build/asaan >"$log/pause.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/pause: ok"; else bad=1; echo "FAIL website/pause"; head -n 60 "$log/pause.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/many-servers.mjs build/asaan >"$log/many-servers.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/many-servers: ok"; else bad=1; echo "FAIL website/many-servers"; head -n 60 "$log/many-servers.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/user-language.mjs build/asaan >"$log/user-language.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/user-language: ok"; else bad=1; echo "FAIL website/user-language"; head -n 60 "$log/user-language.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/send-zip.mjs build/asaan >"$log/send-zip.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/send-zip: ok"; else bad=1; echo "FAIL website/send-zip"; head -n 60 "$log/send-zip.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/picture-sizes.mjs build/asaan >"$log/picture-sizes.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/picture-sizes: ok"; else bad=1; echo "FAIL website/picture-sizes"; head -n 60 "$log/picture-sizes.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/traces.mjs build/asaan >"$log/traces.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/traces: ok"; else bad=1; echo "FAIL website/traces"; head -n 60 "$log/traces.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/ready-libraries/qr.mjs build/asaan >"$log/ready-qr.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ready-qr: ok"; else bad=1; echo "FAIL website/ready-qr"; head -n 60 "$log/ready-qr.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/ready-libraries/browser.mjs build/asaan >"$log/ready-browser.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ready-browser: ok"; else bad=1; echo "FAIL website/ready-browser"; head -n 60 "$log/ready-browser.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/features/supabase-login.mjs build/asaan >"$log/supabase-login.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/supabase-login: ok"; else bad=1; echo "FAIL website/supabase-login"; head -n 60 "$log/supabase-login.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/pdf-read/test.mjs build/asaan >"$log/pdf-read.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "pdf-read: ok"; else bad=1; echo "FAIL pdf-read"; head -n 60 "$log/pdf-read.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/webp/test.mjs build/asaan >"$log/webp.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "webp: ok"; else bad=1; echo "FAIL webp"; head -n 60 "$log/webp.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/gif/test.mjs build/asaan >"$log/gif.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "gif: ok"; else bad=1; echo "FAIL gif"; head -n 60 "$log/gif.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/members/test.mjs build/asaan >"$log/members.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "members: ok"; else bad=1; echo "FAIL members"; head -n 90 "$log/members.txt" | cut -c1-9000; fi
      limit 200 node --no-warnings tests/pdf-small/test.mjs build/asaan >"$log/pdf-small.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "pdf-small: ok"; else bad=1; echo "FAIL pdf-small"; head -n 60 "$log/pdf-small.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/parts-page/test.mjs build/asaan >"$log/parts-page.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "parts-page: ok"; else bad=1; echo "FAIL parts-page"; head -n 60 "$log/parts-page.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/client-sockets/test.mjs build/asaan >"$log/client-sockets.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "client-sockets: ok"; else bad=1; echo "FAIL client-sockets"; head -n 60 "$log/client-sockets.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/services/test.mjs build/asaan >"$log/services.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "services: ok"; else bad=1; echo "FAIL services"; head -n 60 "$log/services.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/video/test.mjs build/asaan >"$log/video.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "video: ok"; else bad=1; echo "FAIL video"; head -n 60 "$log/video.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/storage/test.mjs build/asaan >"$log/storage.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/storage: ok"; else bad=1; echo "FAIL website/storage"; head -n 60 "$log/storage.txt" | cut -c1-900; fi
      limit 150 node --no-warnings tests/more/test.mjs >"$log/more.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/more: ok"; else bad=1; echo "FAIL website/more"; head -n 60 "$log/more.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/ai/test.mjs >"$log/ai-test.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-test: ok"; else bad=1; echo "FAIL website/ai-test"; head -n 60 "$log/ai-test.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/ai/talk.mjs >"$log/ai-talk.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-talk: ok"; else bad=1; echo "FAIL website/ai-talk"; head -n 60 "$log/ai-talk.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/ai/system.mjs >"$log/ai-system.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-system: ok"; else bad=1; echo "FAIL website/ai-system"; head -n 60 "$log/ai-system.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/ai/work.mjs >"$log/ai-work.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-work: ok"; else bad=1; echo "FAIL website/ai-work"; head -n 60 "$log/ai-work.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/agent.mjs >"$log/ai-agent.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-agent: ok"; else bad=1; echo "FAIL website/ai-agent"; head -n 60 "$log/ai-agent.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/team.mjs >"$log/ai-team.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-team: ok"; else bad=1; echo "FAIL website/ai-team"; head -n 60 "$log/ai-team.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/voice.mjs >"$log/ai-voice.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-voice: ok"; else bad=1; echo "FAIL website/ai-voice"; head -n 60 "$log/ai-voice.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/company.mjs >"$log/ai-company.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-company: ok"; else bad=1; echo "FAIL website/ai-company"; head -n 60 "$log/ai-company.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/computers.mjs >"$log/ai-computers.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-computers: ok"; else bad=1; echo "FAIL website/ai-computers"; head -n 60 "$log/ai-computers.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/servers.mjs >"$log/ai-servers.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-servers: ok"; else bad=1; echo "FAIL website/ai-servers"; head -n 60 "$log/ai-servers.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/ai/services.mjs >"$log/ai-services.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-services: ok"; else bad=1; echo "FAIL website/ai-services"; head -n 60 "$log/ai-services.txt" | cut -c1-900; fi
      limit 500 node --no-warnings tests/ai/office.mjs >"$log/ai-office.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/ai-office: ok"; else bad=1; echo "FAIL website/ai-office"; head -n 60 "$log/ai-office.txt" | cut -c1-900; fi
      limit 300 node --no-warnings tests/helper/tools.mjs >"$log/tools.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/tools: ok"; else bad=1; echo "FAIL website/tools"; head -n 60 "$log/tools.txt" | cut -c1-900; fi
      limit 200 node --no-warnings tests/data-page/test.mjs >"$log/data-page.txt" 2>&1 </dev/null
      if [ $? = 0 ]; then echo "website/data-page: ok"; else bad=1; echo "FAIL website/data-page"; head -n 60 "$log/data-page.txt" | cut -c1-900; fi
      for f in 08-counter 09-todo-styled 10-notes-app 11-notes-website 12-private-notes 14-shop 15-shop-website 24-chat 26-live-extras; do
        [ -f "samples/$f.an" ] || continue
        (cd build/test-log && limit 200 ../asaan build "../../samples/$f.an") >"$log/build-$f.txt" 2>&1 </dev/null && continue
        bad=1
        echo "FAIL website: samples/$f.an cannot be made: $(grep -E 'error|Error|undefined' "$log/build-$f.txt" | head -n 3 | cut -c1-300)"
      done
      continue ;;
    https) # a certificate that nobody signed must be refused, and a real website must work
      command -v openssl >/dev/null || { echo "https: not tested, the command openssl is missing"; bad=1; continue; }
      openssl req -x509 -newkey rsa:2048 -nodes -keyout "$log/key.pem" -out "$log/cert.pem" -days 2 -subj /CN=localhost >"$log/https.txt" 2>&1
      openssl s_server -accept 20443 -cert "$log/cert.pem" -key "$log/key.pem" -www -quiet >>"$log/https.txt" 2>&1 </dev/null &
      server=$!
      sleep 1
      text=$(limit 120 build/asaan run tests/port/https.an https://localhost:20443/ https://example.com/ http://no-such-name.invalid/ 2>&1 </dev/null)
      kill $server 2>/dev/null
      wait $server 2>/dev/null
      want="error: The certificate of the other server is not trusted
status 200, long
error: The other server was not found"
      if [ "$text" = "$want" ]; then echo "https, other servers: ok"; else echo "FAIL https, other servers:"; echo "$text" | head -n 12 | cut -c1-300; bad=1; fi
      # The website itself has the certificate: HTTPS_CERT, HTTP/2, new files of the certificate, wrong visitors.
      command -v node >/dev/null || { echo "https, own website: not tested, Node.js is missing"; bad=1; continue; }
      mkdir -p build/https
      if build/asaan build tests/https/site.an -o build/https/site >"$log/https-site.txt" 2>&1 </dev/null; then
        limit 500 node --no-warnings tests/https/test.mjs >"$log/https-site.txt" 2>&1 </dev/null
        code=$?
      else code=build; fi
      if [ $code = 0 ]; then echo "https, own website: ok, $(tail -n 1 "$log/https-site.txt")"; else echo "FAIL https, own website: exit code $code"; head -n 60 "$log/https-site.txt" | cut -c1-400; bad=1; fi
      # asaan dev --https makes its own certificate, only for this computer.
      PORT=20444 build/asaan dev --https tests/https/site.an >"$log/dev-https.txt" 2>&1 </dev/null &
      server=$!
      text=
      for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30; do
        text=$(curl -s -o /dev/null -w '%{http_code}' --cacert "$HOME/.cache/asaan/https/localhost.pem" https://localhost:20444/ 2>/dev/null)
        [ "$text" = 200 ] && break
        sleep 1
      done
      kill -TERM $server
      wait $server
      if [ "$text" = 200 ]; then echo "https, asaan dev --https: ok"; else echo "FAIL https, asaan dev --https: $text"; head -n 12 "$log/dev-https.txt" | cut -c1-300; bad=1; fi
      continue ;;
    clicks | speed-page | web-check) # long lists, the speed in `asaan dev`, and `asaan check --web`. Without a browser, the first two say so
      command -v node >/dev/null || { echo "$group: not tested, Node.js is missing"; bad=1; continue; }
      if limit 300 node --no-warnings "tests/$group/test.mjs" >"$log/$group.txt" 2>&1 </dev/null; then echo "$group: ok, $(tail -n 1 "$log/$group.txt")"
      else echo "FAIL $group:"; head -n 40 "$log/$group.txt" | cut -c1-400; bad=1; fi
      continue ;;
    packages | types) # packages: adding, changing and refusing them, with a small GitHub on this computer. types: values of several types
      command -v node >/dev/null || { echo "$group: not tested, Node.js is missing"; bad=1; continue; }
      limit 600 node --no-warnings "tests/$group/test.mjs" >"$log/$group.txt" 2>&1 </dev/null
      code=$?
      if [ $code = 0 ]; then echo "$group: ok, $(tail -n 1 "$log/$group.txt")"; else echo "FAIL $group: exit code $code"; head -n 60 "$log/$group.txt" | cut -c1-500; bad=1; fi
      continue ;;
    pictures)
      mkdir -p "$log/pictures" && cp tests/port/picture.* "$log/pictures/"
      (cd "$log/pictures" && limit 120 ../../asaan run picture.an) >"$log/pictures/text" 2>&1 </dev/null
      if tr -d '\r' <tests/port/picture.out | cmp -s - "$log/pictures/text"; then echo "pictures: ok"; else echo "FAIL pictures:"; head -n 12 "$log/pictures/text" | cut -c1-300; bad=1; fi
      continue ;;
    learn) # `asaan learn`: the website of Asaan, with all its pages
      command -v node >/dev/null || { echo "learn: not tested, Node.js is missing"; bad=1; continue; }
      if limit 400 node --no-warnings tests/learn/test.mjs build/asaan >"$log/learn.txt" 2>&1 </dev/null; then echo "learn: ok, $(tail -n 1 "$log/learn.txt")"
      else echo "FAIL learn:"; head -n 40 "$log/learn.txt" | cut -c1-600; bad=1; fi
      continue ;;
    guide) # every program in the guide
      command -v node >/dev/null || { echo "guide: not tested, Node.js is missing"; bad=1; continue; }
      if limit 900 node --no-warnings tests/check-guide.mjs >"$log/guide.txt" 2>&1 </dev/null; then echo "guide: ok, $(tail -n 1 "$log/guide.txt")"
      else echo "FAIL guide:"; head -n 40 "$log/guide.txt" | cut -c1-300; tail -n 1 "$log/guide.txt"; bad=1; fi
      continue ;;
    run | checks | warnings | errors | crashes) ls "tests/$group"/*.an >"$log/list" ;;
    *) echo "There is no group $group" >&2; exit 1 ;;
  esac
  # 2500 times `else if` in a row stops the C compiler of Apple itself on an Intel Mac.
  [ "$(uname -sm)" != "Darwin x86_64" ] || [ "$group" != run ] || { echo "run/many-else-if.an: not tested, the C compiler of this Mac cannot take it"; sed -i.old "/many-else-if/d" "$log/list"; }
  # A program that uses the whole stack on purpose cannot work with the checks of the C compiler.
  # The checks themselves need more memory than `app.memory(most:)` allows.
  [ -z "$ASAAN_SANITIZED" ] || { while read -r f; do grep -q '^// expect: .*called itself\|^app.memory(most:' "$f" || echo "$f"; done <"$log/list" >"$log/list2"; mv "$log/list2" "$log/list"; }
  xargs -n 8 -P "${JOBS:-2}" sh ./test.sh --one <"$log/list"
  [ "$group" = samples ] && rm -f settings.json
  all=$(wc -l <"$log/list" | tr -d ' ') good=$(cat "$log/$group"-*.result | grep -c '^ok')
  echo "$group: $good of $all passed"
  [ "$good" = "$all" ] && continue
  bad=1
  cat "$log/$group"-*.result | grep -v '^ok' >"$log/$group.failed"
  head -n "${SHOW:-150}" "$log/$group.failed"
  echo "--- $group: the problems that come most"
  grep '^    ' "$log/$group.failed" | grep -E 'error|undefined' | sed -E 's/^ *[^ ]*:[0-9]+:[0-9]*:? //' | sort | uniq -c | sort -rn | head -n 12
  echo "--- $group: all that failed"
  grep '^FAIL' "$log/$group.failed" | sed 's/^FAIL //; s/:.*//' | tr '\n' ' ' | cut -c1-4000
  echo
done
[ $bad = 0 ] && echo "All good"
exit $bad
