#!/bin/sh
# Encrypted connections to a real MySQL and PostgreSQL on Linux, and `asaan db --copy-from` into them.
# Only for the test computers of GitHub: it changes the settings of both servers. The password is only for this test.
cd "$(dirname "$0")/../.." || exit 1
[ "$GITHUB_ACTIONS" = true ] || { echo "This changes the database servers of the computer, so it runs only on GitHub"; exit 2; }
asaan=$PWD/build/asaan work=$PWD/build/databases-test bad=0
rm -rf "$work" && mkdir -p "$work" && cp tests/more/copy.an "$work" && cd "$work" || exit 1
ip=$(hostname -I | awk '{print $1}') # not 127.0.0.1: only for another address must the connection be encrypted
{
  openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Asaan test" -keyout ca.key -out ca.pem
  openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Another one" -keyout other.key -out other.pem
  openssl req -newkey rsa:2048 -nodes -subj "/CN=$ip" -keyout server.key -out server.csr
  printf 'subjectAltName=IP:%s\n' "$ip" > san.txt
  openssl x509 -req -in server.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 2 -extfile san.txt -out server.pem
} 2>/dev/null

sudo cp ca.pem server.pem server.key /var/lib/mysql/ && sudo chown mysql: /var/lib/mysql/ca.pem /var/lib/mysql/server.pem /var/lib/mysql/server.key
printf '[mysqld]\nbind-address=0.0.0.0\nssl_ca=ca.pem\nssl_cert=server.pem\nssl_key=server.key\n' | sudo tee /etc/mysql/mysql.conf.d/zz-asaan.cnf >/dev/null
sudo systemctl restart mysql || { echo "MySQL does not start"; sudo tail -n 20 /var/log/mysql/error.log; exit 1; }
mysql -uroot -proot -h127.0.0.1 2>/dev/null -e "create database shop; create user asaan identified by 'asaan-test-only' require ssl; grant all on shop.* to asaan" || { echo "MySQL has no user"; exit 1; }

sudo systemctl start postgresql
settings=$(sudo -u postgres psql -tAc 'show config_file') rules=$(sudo -u postgres psql -tAc 'show hba_file') data=$(sudo -u postgres psql -tAc 'show data_directory')
sudo cp server.pem server.key "$data/" && sudo chown postgres: "$data/server.pem" "$data/server.key" && sudo chmod 600 "$data/server.key"
printf "listen_addresses='*'\nssl=on\nssl_cert_file='%s/server.pem'\nssl_key_file='%s/server.key'\n" "$data" "$data" | sudo tee -a "$settings" >/dev/null
echo 'hostssl shop asaan 0.0.0.0/0 scram-sha-256' | sudo tee -a "$rules" >/dev/null
sudo systemctl restart postgresql
sudo -u postgres psql -qc "create user asaan password 'asaan-test-only'" -c 'create database shop owner asaan' || { echo "PostgreSQL has no user"; exit 1; }

check() { # name, wanted text, output
  case $3 in *"$2"*) echo "ok   $1" ;; *) echo "FAIL $1"; echo "$3" | head -n 20; bad=1 ;; esac
}
check 'rows in SQLite' 500 "$(DATABASE_URL=sqlite:old.db "$asaan" run copy.an 2>&1)"
export DATABASE_PASSWORD=asaan-test-only
for kind in mysql postgres; do
  check "$kind: a certificate that is not trusted" rror "$(DATABASE_URL="$kind://asaan@$ip/shop" "$asaan" run copy.an 2>&1)"
  check "$kind: the certificate of somebody else" rror "$(DATABASE_URL="$kind://asaan@$ip/shop?ca=other.pem" "$asaan" run copy.an 2>&1)"
  export DATABASE_URL="$kind://asaan@$ip/shop?ca=ca.pem"
  check "$kind: copy a SQLite file" 'Done: 503 rows' "$("$asaan" db copy.an --copy-from old.db 2>&1)"
  check "$kind: the rows are there" 'rows 500' "$("$asaan" run copy.an 2>&1)"
done
exit $bad
