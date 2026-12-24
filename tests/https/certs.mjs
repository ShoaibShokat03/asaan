// Makes certificates for the tests, without any other program: a top one, one between, and one for the website.
import { generateKeyPairSync, sign, randomBytes } from "node:crypto";
import { writeFileSync } from "node:fs";

const der = (tag, ...parts) => {
  const body = Buffer.concat(parts.map((p) => Buffer.from(p)));
  const n = body.length, len = n < 128 ? [n] : n < 256 ? [0x81, n] : [0x82, n >> 8, n & 255];
  return Buffer.concat([Buffer.from([tag, ...len]), body]);
};
const oid = (hex) => der(6, Buffer.from(hex, "hex"));
const kinds = { rsa: der(0x30, oid("2a864886f70d01010b"), der(5)), ec: der(0x30, oid("2a8648ce3d040302")) }; // both with SHA-256
const name = (text) => der(0x30, der(0x31, der(0x30, oid("550403"), der(12, Buffer.from(text)))));
const time = (days) => der(0x17, Buffer.from(new Date(Date.now() + days * 864e5).toISOString().replace(/[-:T]/g, "").slice(2, 14) + "Z"));
const pem = (kind, data) => `-----BEGIN ${kind}-----\n${data.toString("base64").replace(/(.{64})/g, "$1\n").trim()}\n-----END ${kind}-----\n`;

export const newKey = (kind) => (kind === "rsa" ? generateKeyPairSync("rsa", { modulusLength: 2048 }) : generateKeyPairSync("ec", { namedCurve: kind === "ec" ? "P-256" : kind }));

export function certificate({ subject, issuer, key, by, ca = false, names = [], from = -2, to = 60 }) {
  const how = kinds[by.asymmetricKeyType === "rsa" ? "rsa" : "ec"];
  const more = [der(0x30, oid("551d13"), der(1, [255]), der(4, der(0x30, ...(ca ? [der(1, [255])] : []))))];
  if (names.length) more.push(der(0x30, oid("551d11"), der(4, der(0x30, ...names.map((n) => (Array.isArray(n) ? der(0x87, n) : der(0x82, Buffer.from(n))))))));
  const body = der(0x30, der(0xa0, der(2, [2])), der(2, Buffer.concat([Buffer.from([1]), randomBytes(8)])), how, name(issuer), der(0x30, time(from), time(to)), name(subject), key.export({ type: "spki", format: "der" }), der(0xa3, der(0x30, ...more)));
  return pem("CERTIFICATE", der(0x30, body, how, der(3, [0], sign("sha256", body, by))));
}

// Writes the files of the tests into a folder, and gives the top certificate.
export function makeAll(folder) {
  const names = ["localhost", "shop.test", [127, 0, 0, 1]], put = (file, ...text) => writeFileSync(`${folder}/${file}`, text.join(""));
  const top = newKey("ec"), between = newKey("ec");
  const root = certificate({ subject: "Test top", issuer: "Test top", key: top.publicKey, by: top.privateKey, ca: true });
  const middle = certificate({ subject: "Test between", issuer: "Test top", key: between.publicKey, by: top.privateKey, ca: true });
  const pkcs8 = (k) => k.privateKey.export({ type: "pkcs8", format: "pem" });
  const leaf = (k, more) => certificate({ subject: "localhost", issuer: "Test between", key: k.publicKey, by: between.privateKey, names, ...more });
  const rsa = newKey("rsa"), ec = newKey("ec"), ec384 = newKey("P-384"), next = newKey("ec");
  put("rsa.pem", leaf(rsa), middle);
  put("rsa.key", pkcs8(rsa));
  put("rsa-old.key", rsa.privateKey.export({ type: "pkcs1", format: "pem" }));
  put("ec.pem", leaf(ec), middle);
  put("ec.key", pkcs8(ec));
  put("ec-old.key", ec.privateKey.export({ type: "sec1", format: "pem" }));
  put("locked.key", ec.privateKey.export({ type: "pkcs8", format: "pem", cipher: "aes-256-cbc", passphrase: "x" }));
  put("locked-old.key", rsa.privateKey.export({ type: "pkcs1", format: "pem", cipher: "aes-256-cbc", passphrase: "x" }));
  put("ec384.pem", leaf(ec384), middle);
  put("ec384.key", pkcs8(ec384));
  put("together.pem", pkcs8(ec), middle, leaf(ec), root); // in a strange order, with the key and the top one
  put("next.pem", leaf(next), middle);
  put("next.key", pkcs8(next));
  put("ended.pem", leaf(ec, { from: -30, to: -1 }), middle);
  put("broken.pem", leaf(ec).replace(/.{64}\n/, "AAAA\n"));
  put("empty.pem", "nothing here\n");
  return root;
}
