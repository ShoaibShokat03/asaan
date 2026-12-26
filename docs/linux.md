# Asaan on Linux and macOS

**This is new.** On Windows, Asaan has been tested much more. Try your program well before you put it on a real server.

<!-- TEST STATE: write here which systems passed all tests, and on which day. -->
State on 26 December 2026, for version 0.8.7. All tests of `test.sh` ran on test computers of GitHub:

- **Linux with Intel, AMD or ARM, and Macs with Apple's own processor:** all tests passed. That is also whole websites, logins, `https`, packages, pictures,
  `parallel`, `app.cores()`, C libraries, other programs, tools for AI, the debugger and the page of `asaan db`.
- **Macs with Intel:** the same, but one very long program (2500 times `else if` in a row) cannot be built there.
- **Encrypted connections to MySQL and PostgreSQL:** tried on Linux with both real servers. On a Mac, not yet.
- **Versions 0.6.0 to 0.8.5 cannot build a website on Linux or macOS.** Version 0.8.6 can, but it does not have the new parts above.
- **Not tested:** older Linux systems, and a real website with many visitors for a long time. For that, put Caddy or nginx in front, as below.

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
