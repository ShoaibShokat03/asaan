package asaan.app;

import android.content.Context;
import android.content.SharedPreferences;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpRetryException;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.KeyStore;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

// Calls of a `server fn`, see calls.h. The login of the person is a cookie. It is kept in a file of the app, and the key for
// that file never leaves the safe part of the phone.
final class Server {
  static final int MOST = 10 << 20; // bytes of one answer
  static final String LOGIN = "asaan-login";

  static final class Answer {
    int status;     // 0: there was none
    boolean signed; // it brought a new login
    byte[] text = {};
  }

  private static final ExecutorService work = Executors.newFixedThreadPool(4), live = Executors.newCachedThreadPool(); // live: these wait long
  private static Map<String, String> cookies; // of `home`. null: not read yet
  private static String home = "";
  static boolean changed; // they are not saved yet

  // From Main.tell. The answer goes back to the program with Main.act.
  static void call(Context app, String news) {
    String[] parts = news.split("\u001f", 3); // the number of the call, the address, the text
    (parts[1].contains("?live=") ? live : work).execute(() -> {
      Answer answer = new Answer();
      try {
        read(app, parts[1].substring(0, parts[1].indexOf("/_an/")));
        answer = send(parts[1], parts[2].getBytes(StandardCharsets.UTF_8), cookies);
        if (changed) save(app);
      } catch (RuntimeException e) {
        android.util.Log.e("asaan", "A call to the server did not work", e);
      }
      Main.act(Integer.parseInt(parts[0]), 'H', answer.status, answer.signed ? 1 : 0, answer.text);
    });
  }

  // The file of app.update("https://...").
  static void look(int id, String address) {
    work.execute(() -> {
      String text = null;
      HttpURLConnection c = null;
      try {
        c = (HttpURLConnection) new URL(address).openConnection();
        c.setConnectTimeout(15000);
        c.setReadTimeout(15000);
        c.setUseCaches(false);
        if (c.getResponseCode() == 200) try (InputStream in = c.getInputStream()) {
          ByteArrayOutputStream all = new ByteArrayOutputStream();
          byte[] part = new byte[4096];
          for (int n; (n = in.read(part)) > 0 && all.size() < 100000;) all.write(part, 0, n);
          text = new String(all.toByteArray(), StandardCharsets.UTF_8);
        }
      } catch (IOException | RuntimeException e) { } // without internet: the next time
      finally { if (c != null) c.disconnect(); }
      Phone.answer(id, text);
    });
  }

  // ---------- One question ----------

  static Answer send(String address, byte[] body, Map<String, String> cookies) {
    Answer answer = new Answer();
    HttpURLConnection c = null;
    try {
      c = (HttpURLConnection) new URL(address).openConnection();
      c.setRequestMethod("POST");
      c.setInstanceFollowRedirects(false);
      c.setConnectTimeout(15000);
      c.setReadTimeout(60000);
      c.setUseCaches(false);
      c.setDoOutput(true);
      c.setFixedLengthStreamingMode(body.length); // so that Java never sends it twice
      c.setRequestProperty("Content-Type", "application/json");
      c.setRequestProperty("X-An-Home", "app");
      StringBuilder all = new StringBuilder();
      synchronized (Server.class) {
        for (Map.Entry<String, String> one : cookies.entrySet()) all.append(all.length() > 0 ? "; " : "").append(one.getKey()).append('=').append(one.getValue());
      }
      if (all.length() > 0) c.setRequestProperty("Cookie", all.toString());
      try (OutputStream out = c.getOutputStream()) { out.write(body); }
      int status = c.getResponseCode();
      for (Map.Entry<String, List<String>> header : c.getHeaderFields().entrySet())
        if ("set-cookie".equalsIgnoreCase(header.getKey())) for (String cookie : header.getValue()) keep(cookie, cookies, answer);
      try (InputStream in = status >= 400 ? c.getErrorStream() : c.getInputStream()) {
        ByteArrayOutputStream text = new ByteArrayOutputStream();
        byte[] part = new byte[16384];
        for (int n; in != null && (n = in.read(part)) > 0;) {
          if (text.size() + n > MOST) throw new IOException("The answer is too big");
          text.write(part, 0, n);
        }
        answer.text = text.toByteArray();
      }
      answer.status = status;
    } catch (HttpRetryException e) {
      answer.status = e.responseCode(); // some versions of Java say 401 like this
    } catch (IOException e) {
      answer.status = 0;
    } finally {
      if (c != null) c.disconnect();
    }
    return answer;
  }

  // name=value; Path=/; Max-Age=100
  static void keep(String text, Map<String, String> cookies, Answer answer) {
    String[] parts = text.split(";");
    int equal = parts[0].indexOf('=');
    if (equal < 1) return;
    String name = parts[0].substring(0, equal).trim(), value = parts[0].substring(equal + 1).trim();
    boolean gone = value.isEmpty();
    for (int i = 1; i < parts.length; i++) {
      String part = parts[i].trim();
      if (part.regionMatches(true, 0, "max-age=", 0, 8)) gone |= part.substring(8).trim().matches("-\\d+|0+");
    }
    synchronized (Server.class) {
      if (gone) cookies.remove(name); else cookies.put(name, value);
      changed = true;
    }
    if (!gone && name.endsWith("asaan-session")) answer.signed = true;
  }

  // ---------- The login, kept for the next time ----------

  private static SecretKey key() throws GeneralSecurityException, IOException {
    KeyStore store = KeyStore.getInstance("AndroidKeyStore");
    store.load(null);
    if (!store.containsAlias(LOGIN)) {
      KeyGenerator maker = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
      maker.init(new KeyGenParameterSpec.Builder(LOGIN, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
          .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
      maker.generateKey();
    }
    return (SecretKey) store.getKey(LOGIN, null);
  }

  private static SharedPreferences file(Context app) { return app.getSharedPreferences(LOGIN, Context.MODE_PRIVATE); }

  // The first line is the address of the server: another server never gets this login.
  private static synchronized void read(Context app, String server) {
    if (cookies != null) return;
    cookies = new TreeMap<>();
    home = server;
    try {
      String[] kept = file(app).getString("all", "").split(" ");
      if (kept.length != 2) return;
      Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
      cipher.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(128, Base64.decode(kept[0], Base64.NO_WRAP)));
      String[] lines = new String(cipher.doFinal(Base64.decode(kept[1], Base64.NO_WRAP)), StandardCharsets.UTF_8).split("\n");
      for (int i = 1; lines[0].equals(server) && i < lines.length; i++) {
        int equal = lines[i].indexOf('=');
        if (equal > 0) cookies.put(lines[i].substring(0, equal), lines[i].substring(equal + 1));
      }
    } catch (GeneralSecurityException | IOException | RuntimeException e) { // then the person signs in again
      android.util.Log.w("asaan", "The kept login could not be read", e);
    }
  }

  private static synchronized void save(Context app) {
    changed = false;
    SharedPreferences.Editor file = file(app).edit();
    if (cookies.isEmpty()) {
      file.clear().apply();
      return;
    }
    StringBuilder all = new StringBuilder(home);
    for (Map.Entry<String, String> one : cookies.entrySet()) all.append('\n').append(one.getKey()).append('=').append(one.getValue());
    try {
      Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
      cipher.init(Cipher.ENCRYPT_MODE, key());
      byte[] hidden = cipher.doFinal(all.toString().getBytes(StandardCharsets.UTF_8));
      file.putString("all", Base64.encodeToString(cipher.getIV(), Base64.NO_WRAP) + " " + Base64.encodeToString(hidden, Base64.NO_WRAP)).apply();
    } catch (GeneralSecurityException | IOException | RuntimeException e) { // it is not written without the key, so it lasts until the app closes
      android.util.Log.w("asaan", "The login could not be kept", e);
      file.clear().apply();
    }
  }
}
