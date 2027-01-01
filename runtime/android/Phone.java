package asaan.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.KeyguardManager;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.pdf.PdfDocument;
import android.hardware.biometrics.BiometricManager;
import android.hardware.biometrics.BiometricPrompt;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.media.ExifInterface;
import android.media.MediaPlayer;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.CancellationSignal;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.print.PageRange;
import android.print.PrintAttributes;
import android.print.PrintDocumentAdapter;
import android.print.PrintDocumentInfo;
import android.print.PrintManager;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.text.SpannableString;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.text.style.RelativeSizeSpan;
import android.text.style.StyleSpan;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.Chronometer;
import android.widget.Toast;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashSet;
import java.util.Locale;

// camera(), choosePhoto(), record() and sound.play(...), see window_android.h. All of it runs on the thread of the screen.
// The camera is the camera app of the phone, so this app needs no permission for it.
public final class Phone {
  static final int CAMERA = 1, CHOOSE = 2, RECORD = 3, PLACE = 4, UNLOCK = 5, STEPS = 6, BACKUP = 9, RESTORE = 10, LISTEN = 11, LOCK = 20; // what a task asks. Also the numbers that Android gives back
  static final int MOST = 1600; // the longest side of a photo

  static int asked, what; // the number of the task that waits, and what it waits for. 0: none

  static Context app() { return Main.Later.app; }
  static void say(String text) { Toast.makeText(app(), text, Toast.LENGTH_LONG).show(); }

  static void answer(int id, String file) { Main.act(id, 'A', file == null ? 0 : 1, 0, Main.bytes(file == null ? "" : file)); }

  static void end(String file) { // the task goes on
    int id = asked;
    asked = what = 0;
    if (id != 0) answer(id, file);
  }

  static void ask(String all) { // the number of the task, and what it wants
    String[] f = all.split("\u001f", -1);
    int id = Integer.parseInt(f[0]);
    if (f[1].equals("8")) { // phone.savingPower()
      answer(id, ((android.os.PowerManager)app().getSystemService(Context.POWER_SERVICE)).isPowerSaveMode() ? "yes" : null);
      return;
    }
    if (f[1].equals("7")) { // phone.canNotify()
      answer(id, app().getSystemService(android.app.NotificationManager.class).areNotificationsEnabled() ? "yes" : null);
      return;
    }
    if (f[1].equals("12")) { // app.update(...)
      Server.look(id, f[2]);
      return;
    }
    if (asked != 0 || Main.now == null) { // one at a time
      answer(id, null);
      return;
    }
    asked = id;
    what = Integer.parseInt(f[1]);
    try {
      if (what == CAMERA) camera();
      else if (what == CHOOSE) choose();
      else if (what == RECORD) record();
      else if (what == PLACE) place();
      else if (what == BACKUP) Main.now.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, f[2]), BACKUP);
      else if (what == RESTORE) Main.now.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), RESTORE);
      else if (what == LISTEN) Main.now.startActivityForResult(new Intent(android.speech.RecognizerIntent.ACTION_RECOGNIZE_SPEECH).putExtra(android.speech.RecognizerIntent.EXTRA_LANGUAGE_MODEL, android.speech.RecognizerIntent.LANGUAGE_MODEL_FREE_FORM), LISTEN);
      else if (what == 13) newer(f[2], f[3], f[4]);
      else unlock(f[2]);
    } catch (ActivityNotFoundException e) {
      say(what == CAMERA ? "This phone has no camera app" : what == LISTEN ? "This phone cannot listen" : what == BACKUP || what == RESTORE ? "This phone has no app for files" : "This phone has no app for photos");
      end(null);
    } catch (RuntimeException e) {
      Log.w("asaan", e);
      say("This does not work on this phone");
      end(null);
    }
  }

  // app.update(...): there is a new version. The browser gets it, and the person installs it.
  static void newer(String title, String text, String url) {
    new AlertDialog.Builder(Main.now).setTitle(title).setMessage(text).setNegativeButton("Later", null).setPositiveButton("Get it", (d, w) -> {
      try { Main.now.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url))); } catch (ActivityNotFoundException e) { say("This phone has no browser"); }
    }).setOnDismissListener(d -> end(null)).show();
  }

  // ---------- Photos ----------

  static File taken(Context c) { return new File(c.getCacheDir(), "camera.jpg"); }

  static void camera() {
    taken(app()).delete();
    Uri to = Uri.parse("content://" + app().getPackageName() + ".photo/camera.jpg");
    Intent i = new Intent(MediaStore.ACTION_IMAGE_CAPTURE).putExtra(MediaStore.EXTRA_OUTPUT, to).addFlags(Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_READ_URI_PERMISSION);
    i.setClipData(ClipData.newRawUri("", to));
    Main.now.startActivityForResult(i, CAMERA);
  }

  static void choose() {
    if (Build.VERSION.SDK_INT >= 33)
      try {
        Main.now.startActivityForResult(new Intent("android.provider.action.PICK_IMAGES").setType("image/*"), CHOOSE);
        return;
      } catch (ActivityNotFoundException e) { }
    Main.now.startActivityForResult(new Intent(Intent.ACTION_GET_CONTENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE), CHOOSE);
  }

  static void result(int code, int result, Intent data) {
    if (code == UNLOCK && what == UNLOCK) {
      end(result == Activity.RESULT_OK ? "yes" : null);
      return;
    }
    if (asked != 0 && code == what && code == LISTEN) {
      ArrayList<String> heard = result == Activity.RESULT_OK && data != null ? data.getStringArrayListExtra(android.speech.RecognizerIntent.EXTRA_RESULTS) : null;
      end(heard == null || heard.isEmpty() || heard.get(0).isEmpty() ? null : heard.get(0));
      return;
    }
    if (asked != 0 && code == what && (code == BACKUP || code == RESTORE)) {
      Uri at = result == Activity.RESULT_OK && data != null ? data.getData() : null;
      if (at == null) end(null); else Main.reader.execute(() -> {
        boolean good = false;
        File own = new File(app().getFilesDir(), "backup.tmp");
        try (InputStream in = code == BACKUP ? new FileInputStream(own) : app().getContentResolver().openInputStream(at);
             OutputStream out = code == BACKUP ? app().getContentResolver().openOutputStream(at, "wt") : new FileOutputStream(own)) {
          byte[] part = new byte[65536];
          for (int n; (n = in.read(part)) > 0;) out.write(part, 0, n);
          out.flush();
          good = true;
        } catch (IOException | RuntimeException e) { Log.w("asaan", e); }
        boolean worked = good;
        Main.screen.post(() -> {
          if (!worked) say(code == BACKUP ? "The file could not be written" : "This file cannot be read");
          end(worked ? "yes" : null);
        });
      });
      return;
    }
    if (asked == 0 || code != what || (code != CAMERA && code != CHOOSE)) return;
    File file = taken(app());
    Uri from = code == CHOOSE && data != null ? data.getData() : null;
    Object little = code == CAMERA && data != null && data.getExtras() != null ? data.getExtras().get("data") : null; // some camera apps give only a small one
    boolean camera = code == CAMERA;
    if (result != Activity.RESULT_OK || (!camera && from == null) || (camera && file.length() == 0 && !(little instanceof Bitmap))) {
      file.delete();
      end(null);
      return;
    }
    Main.reader.execute(() -> {
      String name = null;
      try {
        Bitmap b = camera && file.length() == 0 ? (Bitmap)little : read(camera ? null : from);
        if (b != null) name = keep(b);
      } catch (IOException | RuntimeException | OutOfMemoryError e) { Log.w("asaan", e); }
      if (camera) file.delete();
      String kept = name;
      Main.screen.post(() -> {
        if (kept == null) say("This picture cannot be used");
        end(kept);
      });
    });
  }

  static InputStream open(Uri from) throws IOException {
    InputStream in = from == null ? new FileInputStream(taken(app())) : app().getContentResolver().openInputStream(from);
    if (in == null) throw new FileNotFoundException();
    return in;
  }

  // Upright, and not larger than MOST.
  static Bitmap read(Uri from) throws IOException {
    BitmapFactory.Options o = new BitmapFactory.Options();
    o.inJustDecodeBounds = true;
    try (InputStream in = open(from)) { BitmapFactory.decodeStream(in, null, o); }
    int longest = Math.max(o.outWidth, o.outHeight), turn = 0;
    if (longest <= 0) return null;
    o.inJustDecodeBounds = false;
    o.inSampleSize = 1;
    while (longest / (o.inSampleSize * 2) >= MOST) o.inSampleSize *= 2;
    try (InputStream in = open(from)) {
      int way = new ExifInterface(in).getAttributeInt(ExifInterface.TAG_ORIENTATION, 1);
      turn = way == 3 ? 180 : way == 6 ? 90 : way == 8 ? 270 : 0;
    } catch (IOException | RuntimeException e) { }
    Bitmap b;
    try (InputStream in = open(from)) { b = BitmapFactory.decodeStream(in, null, o); }
    if (b == null) return null;
    float by = Math.min(1f, (float)MOST / Math.max(b.getWidth(), b.getHeight()));
    Matrix m = new Matrix();
    m.postScale(by, by);
    m.postRotate(turn);
    return by == 1 && turn == 0 ? b : Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true);
  }

  static String name(String folder, String end) {
    new File(app().getFilesDir(), folder).mkdirs();
    return folder + "/" + new SimpleDateFormat("yyyyMMdd-HHmmss-SSS", Locale.US).format(new Date()) + end;
  }

  // A new file has only the picture, not the place where the photo was taken.
  static String keep(Bitmap b) throws IOException {
    if (b.hasAlpha()) { // a jpg has no transparency: white
      Bitmap full = Bitmap.createBitmap(b.getWidth(), b.getHeight(), Bitmap.Config.ARGB_8888);
      Canvas c = new Canvas(full);
      c.drawColor(Color.WHITE);
      c.drawBitmap(b, 0, 0, new Paint());
      b = full;
    }
    String name = name("photos", ".jpg");
    File file = new File(app().getFilesDir(), name);
    boolean ok = false;
    try (OutputStream out = new FileOutputStream(file)) { ok = b.compress(Bitmap.CompressFormat.JPEG, 80, out); }
    finally { if (!ok) file.delete(); }
    return ok ? name : null;
  }

  // The camera app writes its photo here. It may use only this one file.
  public static class Photos extends ContentProvider {
    @Override public boolean onCreate() { return true; }
    @Override public String getType(Uri u) { return "image/jpeg"; }
    @Override public ParcelFileDescriptor openFile(Uri u, String mode) throws FileNotFoundException { return ParcelFileDescriptor.open(taken(getContext()), ParcelFileDescriptor.parseMode(mode)); }
    @Override public Cursor query(Uri u, String[] columns, String where, String[] values, String sort) {
      MatrixCursor c = new MatrixCursor(new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE});
      c.addRow(new Object[]{"camera.jpg", taken(getContext()).length()});
      return c;
    }
    @Override public Uri insert(Uri u, ContentValues v) { return null; }
    @Override public int delete(Uri u, String where, String[] values) { return 0; }
    @Override public int update(Uri u, ContentValues v, String where, String[] values) { return 0; }
  }

  // ---------- The microphone ----------

  static MediaRecorder recorder;
  static AlertDialog box;
  static String sound;

  static void record() {
    if (app().checkSelfPermission("android.permission.RECORD_AUDIO") == PackageManager.PERMISSION_GRANTED) start();
    else Main.now.requestPermissions(new String[]{"android.permission.RECORD_AUDIO"}, RECORD);
  }

  static void allowed(boolean yes) {
    if (what == PLACE) {
      if (can(FINE) || can(COARSE)) find();
      else {
        say("The place is not allowed. You can change it in the settings of the phone");
        end(null);
      }
      return;
    }
    if (what != RECORD || recorder != null) return;
    if (yes && Main.now != null) start();
    else {
      say("The microphone is not allowed. You can change it in the settings of the phone");
      end(null);
    }
  }

  static void start() {
    quiet();
    sound = name("sounds", ".m4a");
    try {
      recorder = Build.VERSION.SDK_INT >= 31 ? new MediaRecorder(app()) : new MediaRecorder();
      recorder.setAudioSource(MediaRecorder.AudioSource.MIC);
      recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
      recorder.setAudioEncoder(MediaRecorder.AudioEncoder.AAC);
      recorder.setAudioChannels(1);
      recorder.setAudioSamplingRate(44100);
      recorder.setAudioEncodingBitRate(64000);
      recorder.setOutputFile(new File(app().getFilesDir(), sound).getPath());
      recorder.prepare();
      recorder.start();
    } catch (IOException | RuntimeException e) {
      Log.w("asaan", e);
      say("The microphone does not work now");
      stop(false);
      return;
    }
    Chronometer time = new Chronometer(Main.now);
    time.setTextSize(TypedValue.COMPLEX_UNIT_SP, 34);
    time.setGravity(Gravity.CENTER);
    time.setTextColor(Main.now.ink());
    time.setPadding(0, Main.now.dp(20), 0, Main.now.dp(4));
    time.setBase(SystemClock.elapsedRealtime());
    box = new AlertDialog.Builder(Main.now).setTitle("Recording").setView(time).setPositiveButton("Done", (d, w) -> stop(true)).setNegativeButton("Cancel", (d, w) -> stop(false)).setOnCancelListener(d -> stop(false)).create();
    box.setCanceledOnTouchOutside(false);
    box.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    box.show();
    Main.now.coverAgain();
    time.start();
  }

  static void stop(boolean good) {
    MediaRecorder r = recorder;
    recorder = null;
    if (r != null) {
      try { r.stop(); } catch (RuntimeException e) { good = false; } // too short: there is nothing in it
      r.release();
    }
    if (box != null) box.dismiss();
    box = null;
    if (!good) new File(app().getFilesDir(), sound).delete();
    end(good ? sound : null);
  }

  static void closed() { if (what == RECORD && recorder != null) stop(false); } // the screen goes away

  // ---------- Where the phone is ----------

  static final String FINE = "android.permission.ACCESS_FINE_LOCATION", COARSE = "android.permission.ACCESS_COARSE_LOCATION";
  static boolean can(String permission) { return app().checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED; }

  static void place() {
    if (can(FINE) || can(COARSE)) find();
    else Main.now.requestPermissions(new String[]{FINE, COARSE}, PLACE);
  }

  static void find() { new Finder().start(); }

  // Asks all that the phone has. A good answer is taken at once, else the best one after 10 seconds, or the first one until 25.
  static final class Finder implements LocationListener {
    final LocationManager from = (LocationManager)app().getSystemService(Context.LOCATION_SERVICE);
    final int task = asked;
    Location best;
    boolean ended;

    void start() {
      boolean any = false;
      for (String way : from.getAllProviders()) {
        if (way.equals("passive") || !from.isProviderEnabled(way)) continue;
        try {
          from.requestLocationUpdates(way, 500, 0, this, Looper.getMainLooper());
          any = true;
        } catch (SecurityException | IllegalArgumentException e) { } // this one is only for the exact place
      }
      if (!any) {
        say("Turn on the location in the settings of the phone");
        finish(null);
        return;
      }
      Main.screen.postDelayed(() -> { if (best != null) finish(best); }, 10000);
      Main.screen.postDelayed(() -> {
        if (ended) return;
        if (best == null) say("The phone cannot find its place now");
        finish(best);
      }, 25000);
    }

    @Override public void onLocationChanged(Location l) {
      if (ended) return;
      if (best == null || l.getAccuracy() <= best.getAccuracy()) best = l;
      if (best.getAccuracy() <= 50 || SystemClock.elapsedRealtime() - began > 10000) finish(best);
    }
    final long began = SystemClock.elapsedRealtime();
    @Override public void onStatusChanged(String way, int now, Bundle more) { }
    @Override public void onProviderEnabled(String way) { }
    @Override public void onProviderDisabled(String way) { }

    void finish(Location l) {
      if (ended) return;
      ended = true;
      from.removeUpdates(this);
      if (asked == task) end(l == null ? null : l.getLatitude() + " " + l.getLongitude() + " " + Math.round(l.getAccuracy()));
    }
  }

  // ---------- The finger, the face or the PIN ----------

  static void unlock(String why) {
    KeyguardManager lock = (KeyguardManager)app().getSystemService(Context.KEYGUARD_SERVICE);
    if (!lock.isDeviceSecure()) {
      say("Set a screen lock in the settings of the phone first");
      end(null);
    } else if (Build.VERSION.SDK_INT >= 30) Ask.show(why);
    else Main.now.startActivityForResult(lock.createConfirmDeviceCredentialIntent(why, null), UNLOCK);
  }

  static final class Ask extends BiometricPrompt.AuthenticationCallback { // in its own class: old phones do not know it
    static void show(String why) {
      new BiometricPrompt.Builder(Main.now).setTitle(why).setAllowedAuthenticators(BiometricManager.Authenticators.BIOMETRIC_WEAK | BiometricManager.Authenticators.DEVICE_CREDENTIAL).build()
        .authenticate(new CancellationSignal(), Main.now.getMainExecutor(), new Ask());
    }
    @Override public void onAuthenticationSucceeded(BiometricPrompt.AuthenticationResult r) { if (what == UNLOCK) end("yes"); }
    @Override public void onAuthenticationError(int code, CharSequence text) { if (what == UNLOCK) end(null); } // also: the person does not want it
  }

  // ---------- Without an answer: copy, share, print and buzz ----------

  // speak("..."), with the voice of the phone. The first time it takes a moment to start.
  static android.speech.tts.TextToSpeech voice;
  static boolean speaks;
  static String wanted;
  static void speak(String text) {
    wanted = text;
    if (voice == null) voice = new android.speech.tts.TextToSpeech(app(), status -> {
      speaks = status == android.speech.tts.TextToSpeech.SUCCESS;
      if (speaks && wanted != null) speak(wanted);
      else if (!speaks) {
        voice = null;
        say("This phone cannot speak");
      }
    });
    if (!speaks) return;
    wanted = null;
    int urdu = 0, letters = 0;
    for (int i = 0; i < text.length(); i++) if (Character.isLetter(text.charAt(i))) {
      letters++;
      if (Character.UnicodeScript.of(text.charAt(i)) == Character.UnicodeScript.ARABIC) urdu++;
    }
    Locale own = Locale.getDefault();
    boolean ownArabic = "ur ar fa ps sd".contains(own.getLanguage());
    voice.setLanguage(urdu * 2 > letters ? ownArabic ? own : new Locale("ur", "PK") : ownArabic ? Locale.ENGLISH : own);
    voice.speak(text.length() > 3900 ? text.substring(0, 3900) : text, android.speech.tts.TextToSpeech.QUEUE_FLUSH, null, "asaan");
  }

  static void told(String[] f) {
    try {
      if (f[0].equals("jobs")) Main.Work.plan(f);
      else if (f[0].equals("worked")) Main.Work.worked(Integer.parseInt(f[1]));
      else if (f[0].equals("copy")) ((ClipboardManager)app().getSystemService(Context.CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("", f[1]));
      else if (f[0].equals("buzz")) ((Vibrator)app().getSystemService(Context.VIBRATOR_SERVICE)).vibrate(VibrationEffect.createOneShot(120, VibrationEffect.DEFAULT_AMPLITUDE));
      else if (f[0].equals("say")) speak(f[1]);
      else if (f[0].equals("takes")) {
        Main.Later.takes = f[1];
        Main.Later.share();
      } else if (f[0].equals("shortcut")) Main.Later.shortcuts.add(f);
      else if (f[0].equals("app")) {
        Main.Later.shortcuts();
        Main.locks(Integer.parseInt(f[2]));
      } else if (Main.now == null) return;
      else if (f[0].equals("share")) Main.now.startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, f[1]), null));
      else ((PrintManager)Main.now.getSystemService(Context.PRINT_SERVICE)).print(f[1], new Pages(f[1], f[2]), null);
    } catch (RuntimeException e) {
      Log.w("asaan", e);
      say("This does not work on this phone");
    }
  }

  // A title and text on pages of the paper that the person chooses.
  static final class Pages extends PrintDocumentAdapter {
    static final int EDGE = 50; // the white border. All sizes here are 1/72 of an inch
    final String title;
    final SpannableString text;
    StaticLayout lines;
    int wide, high;
    final ArrayList<Integer> starts = new ArrayList<>(); // the first line of each page, and the end

    Pages(String title, String text) {
      this.title = title;
      this.text = new SpannableString(title + "\n\n" + text);
      this.text.setSpan(new StyleSpan(Typeface.BOLD), 0, title.length(), 0);
      this.text.setSpan(new RelativeSizeSpan(1.6f), 0, title.length(), 0);
    }

    @Override public void onLayout(PrintAttributes old, PrintAttributes now, CancellationSignal stop, LayoutResultCallback done, Bundle more) {
      PrintAttributes.MediaSize paper = now.getMediaSize() == null ? PrintAttributes.MediaSize.ISO_A4 : now.getMediaSize();
      wide = paper.getWidthMils() * 72 / 1000;
      high = paper.getHeightMils() * 72 / 1000;
      TextPaint ink = new TextPaint(Paint.ANTI_ALIAS_FLAG);
      ink.setColor(Color.BLACK);
      ink.setTextSize(12);
      lines = StaticLayout.Builder.obtain(text, 0, text.length(), ink, Math.max(50, wide - 2 * EDGE)).setLineSpacing(3, 1).build();
      starts.clear();
      starts.add(0);
      for (int i = 0; i < lines.getLineCount(); i++) {
        int first = starts.get(starts.size() - 1);
        if (i > first && lines.getLineBottom(i) - lines.getLineTop(first) > high - 2 * EDGE) starts.add(i);
      }
      starts.add(lines.getLineCount());
      if (stop.isCanceled()) done.onLayoutCancelled();
      else done.onLayoutFinished(new PrintDocumentInfo.Builder("page.pdf").setContentType(PrintDocumentInfo.CONTENT_TYPE_DOCUMENT).setPageCount(starts.size() - 1).build(), !now.equals(old));
    }

    @Override public void onWrite(PageRange[] pages, ParcelFileDescriptor to, CancellationSignal stop, WriteResultCallback done) {
      PdfDocument all = new PdfDocument();
      for (int i = 0; i + 1 < starts.size(); i++) {
        PdfDocument.Page page = all.startPage(new PdfDocument.PageInfo.Builder(wide, high, i + 1).create());
        int top = lines.getLineTop(starts.get(i)), bottom = lines.getLineTop(starts.get(i + 1));
        Canvas c = page.getCanvas();
        c.clipRect(0, EDGE, wide, EDGE + bottom - top);
        c.translate(EDGE, EDGE - top);
        lines.draw(c);
        all.finishPage(page);
      }
      try (OutputStream out = new FileOutputStream(to.getFileDescriptor())) {
        all.writeTo(out);
        done.onWriteFinished(new PageRange[]{PageRange.ALL_PAGES});
      } catch (IOException e) { done.onWriteFailed(null); }
      all.close();
    }
  }

  // ---------- Sounds ----------
  // One at a time: a new one takes the place of the old one.

  static MediaPlayer player;
  static final HashSet<String> ready = new HashSet<>(); // the sounds of the app that are files already
  static int turn;

  static void quiet() {
    if (voice != null) voice.stop();
    turn++;
    if (player != null) player.release();
    player = null;
  }

  static void play(String name) { // "#2": the third file inside the app. Empty: silence
    quiet();
    if (name.isEmpty()) return;
    int mine = turn;
    Main.reader.execute(() -> {
      MediaPlayer p = open(name);
      if (p == null) return;
      Main.screen.post(() -> {
        if (mine != turn) { // another one came, or silence
          p.release();
          return;
        }
        player = p;
        p.setOnCompletionListener(x -> { if (player == p) quiet(); });
        p.start();
      });
    });
  }

  static MediaPlayer open(String name) { // ready to play, or null. Takes a moment
      MediaPlayer p = new MediaPlayer();
      try {
        File file = name.startsWith("#") ? new File(app().getCacheDir(), "sound-" + name.substring(1)) : new File(name.startsWith("/") ? name : app().getFilesDir() + "/" + name);
        synchronized (ready) {
          if (name.startsWith("#") && !(ready.contains(name) && file.exists())) {
            byte[] part = new byte[65536];
            try (InputStream in = app().getAssets().open(name.substring(1)); OutputStream out = new FileOutputStream(file)) { for (int n; (n = in.read(part)) > 0;) out.write(part, 0, n); }
            ready.add(name);
          }
        }
        p.setDataSource(file.getPath());
        p.prepare();
      } catch (IOException | RuntimeException e) {
        Log.w("asaan", "This sound cannot be played: " + name, e);
        p.release();
        return null;
      }
      return p;
  }
}
