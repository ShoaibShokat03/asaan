#!/bin/sh
# Installs Asaan for you alone on Linux and macOS: it copies build/asaan to ~/.local/bin. First: ./build.sh
#   ./install.sh [another folder]
# It installs nothing else and never asks for the password of the administrator. It says what is missing.
cd "$(dirname "$0")" || exit 1
[ -x build/asaan ] || { echo "Run ./build.sh first" >&2; exit 1; }
to=${1:-$HOME/.local/bin}
mkdir -p "$to" && cp build/asaan "$to/asaan.new" && chmod 755 "$to/asaan.new" && mv -f "$to/asaan.new" "$to/asaan" || { echo "Could not write in $to" >&2; exit 1; }
echo "Installed $to/asaan"

missing=
need() { # what for, the package on Ubuntu and Debian, the package on Fedora, the package of Homebrew
  echo "Not found: $1"
  case $system in debian) missing="$missing $2" ;; fedora) missing="$missing $3" ;; mac) missing="$missing $4" ;; esac
}
has() { # the name of a library
  { ldconfig -p 2>/dev/null || /sbin/ldconfig -p 2>/dev/null; } | grep -q "$1" || ls /usr/lib/"$1"* /lib/"$1"* /usr/lib/*/"$1"* >/dev/null 2>&1
}
system=other
if [ "$(uname)" = Darwin ]; then system=mac
elif command -v apt-get >/dev/null; then system=debian
elif command -v dnf >/dev/null; then system=fedora; fi

if [ $system = mac ]; then
  xcode-select -p >/dev/null 2>&1 || echo "Not found: a C compiler. Asaan cannot work without it. Install it with: xcode-select --install"
  brewed() { ls "/opt/homebrew/opt/$1" "/usr/local/opt/$1" 2>/dev/null | grep -q .; }
  brewed openssl@3 || need "OpenSSL, for asking https addresses and for emails" - - openssl@3
  brewed jpeg-turbo || need "libjpeg-turbo, for jpg pictures" - - jpeg-turbo
  brewed libpng || need "libpng, for png pictures" - - libpng
else
  command -v cc >/dev/null || command -v gcc >/dev/null || command -v clang >/dev/null ||
    need "a C compiler. Asaan cannot work without it" "gcc libc6-dev" gcc -
  has libsqlite3.so.0 || need "SQLite, for websites that keep data" libsqlite3-0 sqlite-libs -
  has libssl.so.3 || has libssl.so.1.1 || need "OpenSSL, for logins, https and emails" libssl3 openssl-libs -
  has libturbojpeg.so.0 || need "libjpeg-turbo, for jpg pictures" "$(apt-cache policy libturbojpeg 2>/dev/null | grep -q 'Candidate: [0-9]' && echo libturbojpeg || echo libturbojpeg0)" turbojpeg -
  has libpng16.so.16 || need "libpng, for png pictures" libpng16-16 libpng -
fi
if [ -n "$missing" ]; then
  case $system in
    debian) echo "This installs what is missing: sudo apt install$missing" ;;
    fedora) echo "This installs what is missing: sudo dnf install$missing" ;;
    mac) echo "This installs what is missing: brew install$missing" ;;
  esac
fi

case :$PATH: in
  *:"$to":*) echo "Try it: asaan version" ;;
  *) echo "The folder $to is not in your PATH yet. Add this line to the file ~/.profile (on macOS: ~/.zprofile), and open a new terminal:"
    echo "  export PATH=\"$to:\$PATH\"" ;;
esac
