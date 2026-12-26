# Asaan on Linux and macOS

**This is new.** On Windows, Asaan has been tested much more. Try your program well before you put it on a real server.

<!-- TEST STATE: write here which systems passed all tests, and on which day. -->
State on 26 December 2026:

- **Versions 0.6.0 to 0.8.5 cannot build a website on Linux or macOS.** Version 0.8.6 can.
- **Linux with Intel or AMD:** the website of Asaan was built and visited there, and all its pages were right. The tests in `test.sh` were not run
  again since 0.6.0. Before that they passed, also a whole website with SQLite and logins, but not the tests of pictures.
- **Linux with ARM, and macOS:** not tested again. Before 0.6.0, programs ran, but some tests failed.
- **New, and not tested on these systems with this version:** `https` inside Asaan (`HTTPS_CERT`, and `asaan dev --https`). It uses OpenSSL 3.
  For a real website, put Caddy or nginx in front, as below.
- **Not possible yet:** MySQL or PostgreSQL on another computer, because that connection must be encrypted. On the same computer it needs nothing extra.
- **Not tested:** packages (`asaan add`).

## What you need

A 64-bit computer with Intel, AMD or ARM, and a C compiler. Some parts of Asaan use a library that most computers already have:

| For | Ubuntu and Debian | Fedora | macOS with Homebrew |
|---|---|---|---|
| every program | `gcc libc6-dev` | `gcc` | `xcode-select --install` |
| websites that keep data | `libsqlite3-0` | `sqlite-libs` | already there |
| logins, `https` inside Asaan | `libssl3` | `openssl-libs` | already there |
| asking `https` addresses, emails | `libssl3` | `openssl-libs` | `openssl@3` |
| pictures | `libturbojpeg libpng16-16` | `turbojpeg libpng` | `jpeg-turbo libpng` |

On Debian, the library for jpg pictures has the name `libturbojpeg0`.

## Install

Get the code of Asaan from its page on GitHub, with the button "Code". Open a terminal in its folder:

```text
./build.sh
./install.sh
```

`install.sh` copies one file to `~/.local/bin`, and says what is missing. It does not change anything else, and it does not ask for a password.

## Run a program

```text
asaan run hello.an
asaan dev site.an
asaan build site.an
```

Everything works as in the guide, with these differences:

- The finished program is `site` and not `site.exe`. Start it with `./site`.
- A setting for one try is written in front: `PORT=8081 asaan run site.an`.
- [C libraries](guide/c-libraries.md) and [`program.run`](guide/run-programs.md) do not work there yet. The compiler tells you.
- `Photo.jpg` and `photo.jpg` are two different files on Linux. Write names with the same big and small letters everywhere.
- A program that you build on Linux runs only on Linux, and only on the same kind of processor. Build it on the server itself, or on a computer
  with the same or an older Linux.

## A website on a Linux server

Read [Security](guide/security.md) and [Going online](guide/online.md) first. That page is about Windows, but the plan is the same.

**1. Give the website its own user and folder.** Then a mistake in the website cannot touch the rest of the server.

```text
sudo useradd --system --create-home --home-dir /srv/site --shell /usr/sbin/nologin site
sudo cp site /srv/site/
sudo cp .env /srv/site/
sudo chown -R site:site /srv/site
sudo chmod 600 /srv/site/.env
```

**2. Let the system start it.** Write this in the file `/etc/systemd/system/site.service`:

```text
[Unit]
Description=My website
After=network-online.target
Wants=network-online.target

[Service]
User=site
WorkingDirectory=/srv/site
ExecStart=/srv/site/site
Environment=TRUSTED_PROXY=127.0.0.1
Environment=TRUSTED_PROXIES=1
Restart=on-failure
RestartSec=2
LimitNOFILE=65536
NoNewPrivileges=true
PrivateTmp=true
ProtectSystem=strict
ProtectHome=true
ReadWritePaths=/srv/site

[Install]
WantedBy=multi-user.target
```

```text
sudo systemctl enable --now site
sudo systemctl status site
sudo journalctl -u site -f
```

The last command shows what the website prints, also its errors. When the server stops the website, the website first finishes the visits that are
running.

**3. Put a program for `https` in front.** [Caddy](guide/online.md#3-start-caddy) is the easiest. With nginx, it looks like this:

```text
server {
    server_name example.com;
    client_max_body_size 50m;
    location / {
        proxy_pass http://127.0.0.1:8080;
        proxy_http_version 1.1;
        proxy_set_header Host $host;
        proxy_set_header X-Forwarded-For $remote_addr;
        proxy_set_header Upgrade $http_upgrade;
        proxy_set_header Connection $connection_upgrade;
        proxy_read_timeout 1h;
        proxy_buffering off;
    }
}
```

Write this in the file `/etc/nginx/conf.d/upgrade.conf`, so that [live connections](guide/sockets.md) work:

```text
map $http_upgrade $connection_upgrade {
    default upgrade;
    ''      close;
}
```

`certbot --nginx` then gets the certificate.

**4. Change the website.** Copy the new file next to the old one, and then change the names, because a running program cannot be written over:

```text
sudo cp site /srv/site/site.new
sudo mv /srv/site/site.new /srv/site/site
sudo systemctl restart site
```

## When it does not work

| You see | Do this |
|---|---|
| `A C compiler (cc) is needed` | Install the first line of the table above |
| `The SQLite library ... was not found` | `sudo apt install libsqlite3-0` |
| `This program is not allowed to use this port` | Ports below 1024 are for the administrator. Keep 8080, and let nginx or Caddy use 80 and 443 |
| `Another program already uses this port` | `ss -ltnp` shows which one |
| It works on your computer but not on the server | Build it on the server. A newer Linux makes programs that an older one cannot start |

## For people who work on Asaan

`./test.sh` runs the tests. `./test.sh run website` runs only these groups. The file `.github/workflows/test.yml` does it on GitHub, on Linux and
macOS. The code for these systems is in the files `runtime/posix*.h` and `src/dev_posix.h`.
