#!/bin/sh
# Shows what this computer has: its C compiler, its limits, and the libraries that websites need.
uname -srm
${CC:-cc} --version | head -n 1
echo "stack: $(ulimit -s) KB, at most $(ulimit -Hs) KB. open files: $(ulimit -n), at most $(ulimit -Hn)"
echo "page: $(getconf PAGESIZE) bytes. shell: $(ls -l /bin/sh | sed 's/.* \//\//')"
for tool in node perl openssl sqlite3 nginx; do
  command -v $tool >/dev/null && echo "$tool: $($tool -v 2>&1 </dev/null | grep . | head -n 1 | cut -c1-80)" || echo "$tool: none"
done
if [ "$(uname)" = Darwin ]; then
  ls -d /opt/homebrew/opt/openssl* /opt/homebrew/opt/libpq /opt/homebrew/opt/mysql* /opt/homebrew/opt/maria* /opt/homebrew/opt/jpeg-turbo /opt/homebrew/opt/libpng 2>/dev/null
else
  ldconfig -p 2>/dev/null | grep -E 'lib(crypto|ssl|sqlite3|pq|mysqlclient|mariadb|turbojpeg|png16)\.so' | sed 's/^[[:space:]]*//'
fi
exit 0
