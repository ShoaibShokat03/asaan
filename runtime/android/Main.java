// The part of an Asaan app that shows real Android views. The program itself is in libapp.so, see window_android.h.
package asaan.app;

import android.animation.Animator;
import android.animation.AnimatorListenerAdapter;
import android.animation.ValueAnimator;
import android.app.Activity;
import android.app.AlarmManager;
import android.app.AlertDialog;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.RemoteInput;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.InsetDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.media.ExifInterface;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.Settings;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.LruCache;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewTreeObserver;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.AbsListView;
import android.widget.BaseAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ListPopupWindow;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Calendar;
import java.util.HashMap;
import java.util.HashSet;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class Main extends Activity {
  static native void start(String folder, boolean hidden); // hidden: only for the work of `every ... on phone`
  static native void act(int id, char what, int a, int b, byte[] text); // see an_pane_tap
  static void tap(int id) { // 0: back
    act(id, 'T', 0, 0, null);
    if (now != null && now.menu != null) now.menu.tapped(id);
  }
  static byte[] bytes(String s) { return s.getBytes(StandardCharsets.UTF_8); }

  static final Handler screen = new Handler(Looper.getMainLooper());
  static Main now;       // the activity that can be seen
  static String last;    // the last message. A new activity starts with it
  static boolean started;

  // Called by the program, on its own thread. The first letter says what it is.
  static void tell(byte[] bytes) {
    final String all = new String(bytes, StandardCharsets.UTF_8), rest = all.substring(1);
    screen.post(() -> {
      char kind = all.charAt(0);
      if (kind == 'I') learn(rest);
      else if (kind == 'H') Server.call(Later.app, rest);
      else if (kind == 'D') Phone.ask(rest);
      else if (kind == 'P') Phone.play(rest.substring(1));
      else if (kind == 'G') Phone.told(rest.split("\u001f", -1));
      else if (kind == 'N' || kind == 'R' || kind == 'C') Later.told(kind, rest.split("\u001f", -1));
      else if (kind == 'T') {
        String[] f = rest.split("\u001f", -1);
        if (f.length > 2 && now != null) now.undo(f[1], f[2]);
        else android.widget.Toast.makeText(Later.app, f[1], android.widget.Toast.LENGTH_SHORT).show();
      }
      else if (kind == 'F') {
        if (now != null && moving()) now.addContentView(new More.Paper(now), new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
      } else if (kind == 'S') {
        last = rest;
        if (now != null) now.show(rest);
      } else if (kind == 'Q') {
        if (now != null) now.finishAndRemoveTask();
        System.exit(0);
      } else if (now != null && !now.isFinishing()) {
        AlertDialog.Builder box = new AlertDialog.Builder(now).setMessage(rest);
        if (kind == 'X') box.setTitle("The app has to stop").setCancelable(false).setPositiveButton("OK", (d, w) -> { now.finishAndRemoveTask(); System.exit(1); });
        else box.setPositiveButton("OK", null);
        box.show();
        now.coverAgain();
      } else if (kind == 'X') System.exit(1);
    });
  }

  // ---------- every 15 minutes on phone { } ----------
  // The phone chooses the moment, saves battery with it, and starts the app without a screen when it is closed.
  static boolean hidden;

  public static class Work extends android.app.job.JobService {
    static final HashMap<Integer, Work> services = new HashMap<>();
    static final HashMap<Integer, android.app.job.JobParameters> running = new HashMap<>();

    @Override public boolean onStartJob(android.app.job.JobParameters p) {
      int which = p.getJobId() - 100;
      Later.app = getApplicationContext();
      services.put(which, this);
      running.put(which, p);
      if (!started) {
        started = hidden = true;
        System.loadLibrary("app");
        start(getFilesDir().getPath(), true);
      }
      act(0, 'J', which, 0, null);
      return true;
    }

    @Override public boolean onStopJob(android.app.job.JobParameters p) { // it took too long. It comes again at the next time
      services.remove(p.getJobId() - 100);
      running.remove(p.getJobId() - 100);
      return false;
    }

    static void worked(int which) {
      Work service = services.remove(which);
      android.app.job.JobParameters p = running.remove(which);
      if (service != null && p != null) service.jobFinished(p, false);
    }

    static void plan(String[] f) { // the seconds of each. One that is planned already keeps its time
      android.app.job.JobScheduler to = Later.app.getSystemService(android.app.job.JobScheduler.class);
      for (android.app.job.JobInfo old : to.getAllPendingJobs()) if (old.getId() >= 100 + f.length - 1) to.cancel(old.getId());
      for (int i = 1; i < f.length; i++) {
        long every = Long.parseLong(f[i]) * 1000;
        android.app.job.JobInfo old = to.getPendingJob(99 + i);
        if (old != null && old.getIntervalMillis() == every) continue;
        to.schedule(new android.app.job.JobInfo.Builder(99 + i, new android.content.ComponentName(Later.app, Work.class)).setPeriodic(every).setPersisted(true).build());
      }
    }
  }

  // ---------- Notifications ----------
  // The phone itself keeps the time, without Google and without internet. All reminders are in one small file of the app, and
  // one alarm of the phone is set for the first of them. So there can be many, and this also works when the app is closed.

  public static class Later extends BroadcastReceiver {
    static Context app;
    static boolean asked, complained;
    static final ArrayList<Runnable> waiting = new ArrayList<>(); // for the answer of the person
    static final Runnable look = () -> check(app);

    static SharedPreferences all(Context c) { return c.getSharedPreferences("reminders", Context.MODE_PRIVATE); }

    @Override public void onReceive(Context c, Intent i) { check(c); }

    static void told(char kind, String[] f) {
      if (kind == 'N') {
        final String[] more = Arrays.copyOfRange(f, 2, f.length);
        if (may()) show(app, f[1], more);
        else if (asked) waiting.add(() -> show(app, f[1], more));
      } else if (kind == 'C') {
        all(app).edit().remove(f[1]).apply();
        app.getSystemService(NotificationManager.class).cancel(f[1], 1);
        check(app);
      } else { // when, every, name, and what show() wants
        long when = Long.parseLong(f[0]), at = when, now = System.currentTimeMillis();
        if (at <= now && !f[1].equals("-")) at = next(when, f[1].charAt(0), now);
        all(app).edit().putString(f[2], at + "\u001f" + when + "\u001f" + f[1] + "\u001f" + String.join("\u001f", Arrays.copyOfRange(f, 3, f.length))).apply();
        if (may()) check(app);
        else {
          if (asked) waiting.add(look);
          arm(app);
        }
      }
    }

    // Has the person allowed it? Asks once. After a no, one message says where to change it.
    static boolean may() {
      if (app.getSystemService(NotificationManager.class).areNotificationsEnabled()) return true;
      if (now == null || asked) return false;
      SharedPreferences own = app.getSharedPreferences("asaan", Context.MODE_PRIVATE);
      if (Build.VERSION.SDK_INT >= 33 && (!own.getBoolean("asked", false) || now.shouldShowRequestPermissionRationale("android.permission.POST_NOTIFICATIONS"))) {
        asked = true;
        own.edit().putBoolean("asked", true).apply();
        now.requestPermissions(new String[]{"android.permission.POST_NOTIFICATIONS"}, 1);
      } else if (!complained) {
        complained = true;
        new AlertDialog.Builder(now).setMessage("Notifications are off for this app.").setNegativeButton("Not now", null)
          .setPositiveButton("Settings", (d, w) -> { if (now != null) now.startActivity(new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, app.getPackageName())); }).show();
      }
      return false;
    }

    static void answered(boolean yes) {
      asked = false;
      complained = !yes; // not a second question at once
      if (yes) for (Runnable r : waiting) r.run();
      waiting.clear();
    }

    // Shows what is due, and sets the alarm for the next one.
    static void check(Context c) {
      long now = System.currentTimeMillis();
      SharedPreferences all = all(c);
      SharedPreferences.Editor change = all.edit();
      for (java.util.Map.Entry<String, ?> one : all.getAll().entrySet()) {
        String[] f = ((String)one.getValue()).split("\u001f", -1);
        if (Long.parseLong(f[0]) > now) continue;
        show(c, one.getKey(), Arrays.copyOfRange(f, 3, f.length));
        if (f[2].equals("-")) change.remove(one.getKey());
        else {
          f[0] = "" + next(Long.parseLong(f[1]), f[2].charAt(0), now);
          change.putString(one.getKey(), String.join("\u001f", f));
        }
      }
      change.commit();
      arm(c);
    }

    static void arm(Context c) {
      long first = Long.MAX_VALUE;
      for (Object one : all(c).getAll().values()) first = Math.min(first, Long.parseLong(((String)one).substring(0, ((String)one).indexOf('\u001f'))));
      AlarmManager clock = c.getSystemService(AlarmManager.class);
      PendingIntent me = PendingIntent.getBroadcast(c, 0, new Intent(c, Later.class), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
      screen.removeCallbacks(look);
      if (first == Long.MAX_VALUE) {
        clock.cancel(me);
        return;
      }
      if (Build.VERSION.SDK_INT < 31 || clock.canScheduleExactAlarms()) clock.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, first, me);
      else clock.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, first, me); // can be some minutes late
      long wait = first - System.currentTimeMillis();
      if (app != null && wait < 86400000) screen.postDelayed(look, Math.max(0, wait) + 20); // exact while the app is open
    }

    // Counted from the first time, so the 31st comes back after a shorter month.
    static long next(long first, char every, long now) {
      if (every == 'h') return first + (Math.max(0, now - first) / 3600000 + 1) * 3600000;
      int unit = every == 'd' ? Calendar.DAY_OF_YEAR : every == 'w' ? Calendar.WEEK_OF_YEAR : every == 'm' ? Calendar.MONTH : Calendar.YEAR;
      Calendar day = Calendar.getInstance();
      for (int i = 1; ; i++) {
        day.setTimeInMillis(first);
        day.add(unit, i);
        if (day.getTimeInMillis() > now) return day.getTimeInMillis();
      }
    }

    static int count = (int)(System.currentTimeMillis() / 100 % 1000000000) + 2;

    // Another app must not be able to open a screen with its own words, so what comes from a notification has a secret of this app.
    static String secret(Context c) {
      SharedPreferences own = c.getSharedPreferences("asaan", Context.MODE_PRIVATE);
      String s = own.getString("notice", "");
      if (s.isEmpty()) own.edit().putString("notice", s = java.util.UUID.randomUUID().toString()).commit();
      return s;
    }

    static PendingIntent tap(Context c, String open, String answer, String tag, int id, boolean writes) {
      Intent i = new Intent(c, Main.class).setAction("asaan.notice." + count++).putExtra("secret", secret(c)).putExtra("open", open).putExtra("tag", tag).putExtra("id", id);
      if (answer != null) i.putExtra("answer", answer);
      return PendingIntent.getActivity(c, count, i, writes && Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : writes ? 0 : PendingIntent.FLAG_IMMUTABLE);
    }

    // app.takeShared(Save()): the text that another app shares. Only a text, and the person sees it in the screen
    static String takes, shared;
    static void share() {
      if (takes == null || shared == null) return;
      byte[] open = bytes(takes), more = bytes(shared.length() > 100000 ? shared.substring(0, 100000) : shared), all = Arrays.copyOf(open, open.length + more.length);
      System.arraycopy(more, 0, all, open.length, more.length);
      shared = null;
      act(0, 'N', open.length, 0, all);
    }

    static final ArrayList<String[]> shortcuts = new ArrayList<>();
    static void shortcuts() {
      android.content.pm.ShortcutManager to = app.getSystemService(android.content.pm.ShortcutManager.class);
      if (to == null) return;
      ArrayList<android.content.pm.ShortcutInfo> all = new ArrayList<>();
      for (String[] one : shortcuts)
        all.add(new android.content.pm.ShortcutInfo.Builder(app, "asaan" + all.size()).setShortLabel(one[1]).setIcon(android.graphics.drawable.Icon.createWithResource(app, app.getApplicationInfo().icon))
          .setIntent(new Intent(app, Main.class).setAction("asaan.shortcut." + all.size()).putExtra("secret", secret(app)).putExtra("open", one[2])).build());
      to.setDynamicShortcuts(all);
    }

    static void opened(Intent i) { // a tap on a notification, on one of its buttons, or an answer that was written there
      if (i != null && Intent.ACTION_SEND.equals(i.getAction()) && (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) == 0) {
        CharSequence text = i.getCharSequenceExtra(Intent.EXTRA_TEXT);
        shared = text == null ? null : text.toString();
        i.removeExtra(Intent.EXTRA_TEXT);
        share();
        return;
      }
      if (i == null || i.getStringExtra("open") == null || (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0 || !secret(app).equals(i.getStringExtra("secret"))) return;
      Bundle written = RemoteInput.getResultsFromIntent(i);
      CharSequence words = written == null ? null : written.getCharSequence("answer");
      String answer = words != null ? words.toString().trim() : i.getStringExtra("answer");
      byte[] open = bytes(i.getStringExtra("open")), more = bytes(answer == null ? "" : answer), all = Arrays.copyOf(open, open.length + more.length);
      System.arraycopy(more, 0, all, open.length, more.length);
      if (i.hasExtra("id")) app.getSystemService(NotificationManager.class).cancel(i.getStringExtra("tag"), i.getIntExtra("id", 0));
      i.removeExtra("open"); // only once
      act(0, 'N', open.length, 0, all);
    }

    static Bitmap photo(Context c, String name) {
      BitmapFactory.Options o = new BitmapFactory.Options();
      o.inJustDecodeBounds = true;
      try {
        for (int round = 0; ; round++)
          try (InputStream in = name.startsWith("#") ? c.getAssets().open(name.substring(1)) : new FileInputStream(name.startsWith("/") ? name : c.getFilesDir() + "/" + name)) {
            Bitmap b = BitmapFactory.decodeStream(in, null, o);
            if (round == 1 || o.outWidth <= 0) return b;
            o.inJustDecodeBounds = false;
            o.inSampleSize = 1;
            while (Math.max(o.outWidth, o.outHeight) / o.inSampleSize > 1024) o.inSampleSize *= 2;
          }
      } catch (IOException | RuntimeException | OutOfMemoryError e) { return null; }
    }

    // title, text, open, kind, "q" for quiet and the progress, image, the buttons in lines, reply. An old reminder has only the first two
    static void show(Context c, String name, String[] all) {
      String[] f = Arrays.copyOf(all, 8);
      for (int i = 0; i < f.length; i++) if (f[i] == null) f[i] = "";
      String title = f[0], text = f[1];
      boolean quiet = f[4].startsWith("q");
      int progress = f[4].length() > (quiet ? 1 : 0) ? Integer.parseInt(f[4].substring(quiet ? 1 : 0)) : -1, id = name.isEmpty() ? count++ : 1;
      String tag = name.isEmpty() ? null : name, channel = (f[3].isEmpty() ? "asaan" : "kind " + f[3]) + (quiet ? " quiet" : "");
      NotificationManager to = c.getSystemService(NotificationManager.class);
      to.createNotificationChannel(new NotificationChannel(channel, (f[3].isEmpty() ? "Notifications" : f[3]) + (quiet ? " (quiet)" : ""), quiet ? NotificationManager.IMPORTANCE_LOW : NotificationManager.IMPORTANCE_HIGH));
      Intent open = c.getPackageManager().getLaunchIntentForPackage(c.getPackageName());
      Notification.Builder n = new Notification.Builder(c, channel).setContentTitle(title).setAutoCancel(true).setShowWhen(true)
        .setSmallIcon(c.getResources().getIdentifier("bell", "drawable", c.getPackageName()))
        .setColor(c.getColor(c.getResources().getIdentifier("brand", "color", c.getPackageName())))
        .setContentIntent(!f[2].isEmpty() ? tap(c, f[2], null, tag, id, false) : PendingIntent.getActivity(c, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
      if (!text.isEmpty()) n.setContentText(text).setStyle(new Notification.BigTextStyle().bigText(text));
      if (progress >= 0) n.setProgress(100, progress, false).setOnlyAlertOnce(true);
      if (!f[2].isEmpty()) {
        for (String word : f[6].split("\n")) if (!word.isEmpty()) n.addAction(new Notification.Action.Builder(null, word, tap(c, f[2], word, tag, id, false)).build());
        if (!f[7].isEmpty()) n.addAction(new Notification.Action.Builder(null, f[7], tap(c, f[2], null, tag, id, true)).addRemoteInput(new RemoteInput.Builder("answer").setLabel(f[7]).build()).build());
      }
      Bitmap photo = f[5].isEmpty() ? null : photo(c, f[5]);
      if (photo != null) n.setLargeIcon(photo).setStyle(new Notification.BigPictureStyle().bigPicture(photo).bigLargeIcon((Bitmap)null));
      to.notify(tag, id, n.build()); // takes the place of the one with the same name
    }
  }

  static final int CUTOUT = Build.VERSION.SDK_INT >= 30 ? 3 : Build.VERSION.SDK_INT >= 28 ? 1 : 0; // use the space beside the camera: always, or on the short edges

  // ---------- The look, as approved: no shadows, thin plain lines ----------

  // toast("Deleted", undo: putBack): a line above the bottom, for as long as TalkBack or the person needs
  View undoNow;
  void undo(String text, String word) {
    if (undoNow != null && undoNow.getParent() != null) ((ViewGroup)undoNow.getParent()).removeView(undoNow);
    LinearLayout line = new LinearLayout(this);
    line.setGravity(Gravity.CENTER_VERTICAL);
    android.graphics.drawable.GradientDrawable face = new android.graphics.drawable.GradientDrawable();
    face.setColor(ink());
    face.setCornerRadius(dp(12));
    line.setBackground(face);
    line.setPadding(dp(16), 0, dp(4), 0);
    TextView words = new TextView(this);
    words.setText(text);
    words.setTextColor(paper());
    words.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
    words.setPadding(0, dp(12), 0, dp(12));
    line.addView(words, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
    TextView back = new TextView(this);
    back.setText(word);
    back.setTextColor(0xFF000000 | (dark ? light : night)); // the line has the colors of the other look
    back.setTypeface(medium());
    back.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
    back.setGravity(Gravity.CENTER);
    back.setMinHeight(dp(48));
    back.setMinWidth(dp(48));
    back.setPadding(dp(12), 0, dp(12), 0);
    back.setClickable(true);
    back.setFocusable(true);
    back.setAccessibilityDelegate(new View.AccessibilityDelegate() {
      @Override public void onInitializeAccessibilityNodeInfo(View v, android.view.accessibility.AccessibilityNodeInfo i) {
        super.onInitializeAccessibilityNodeInfo(v, i);
        i.setClassName("android.widget.Button");
      }
    });
    line.addView(back);
    FrameLayout.LayoutParams at = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
    at.setMargins(dp(16), 0, dp(16), dp(16) + all.getPaddingBottom() + (bottom.getVisibility() == View.VISIBLE ? bottom.getHeight() : 0));
    addContentView(line, at); // not in `place`, which is made again with each change
    undoNow = line;
    Runnable end = () -> {
      if (line.getParent() != null) ((ViewGroup)line.getParent()).removeView(line);
      if (undoNow == line) undoNow = null;
    };
    back.setOnClickListener(v -> {
      end.run();
      act(0, 'U', 0, 0, null);
    });
    line.announceForAccessibility(text);
    int wait = 6000;
    if (Build.VERSION.SDK_INT >= 29) wait = ((android.view.accessibility.AccessibilityManager)getSystemService(ACCESSIBILITY_SERVICE)).getRecommendedTimeoutMillis(wait, android.view.accessibility.AccessibilityManager.FLAG_CONTENT_TEXT | android.view.accessibility.AccessibilityManager.FLAG_CONTENT_CONTROLS);
    screen.postDelayed(end, wait);
  }

  // ---------- app.lock(after: ...) ----------
  // The app is covered until the finger, the face or the PIN of the phone was right. A phone without a screen lock has nothing to ask.
  static int lockAfter = -1; // seconds. -1: no lock
  static long left = -1;     // when the person left the app. -1: it has just started
  static boolean open;       // unlocked
  android.app.Dialog cover; // a window of its own, so that nothing of the app is above it

  static void locks(int seconds) {
    lockAfter = seconds;
    if (now != null) now.guard();
  }

  void guard() {
    if (lockAfter < 0 || !((android.app.KeyguardManager)getSystemService(KEYGUARD_SERVICE)).isDeviceSecure()) return;
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE); // nothing of it in the list of open apps
    if (open || cover != null) return;
    FrameLayout all = new FrameLayout(this);
    all.setBackgroundColor(paper());
    Button go = new Button(this);
    go.setText("Unlock");
    go.setOnClickListener(v -> askLock());
    all.addView(go, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
    cover = new android.app.Dialog(this, dark ? android.R.style.Theme_DeviceDefault_NoActionBar : android.R.style.Theme_DeviceDefault_Light_NoActionBar);
    cover.setContentView(all);
    cover.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    cover.setCancelable(false);
    cover.setOnKeyListener((d, key, e) -> {
      if (key != android.view.KeyEvent.KEYCODE_BACK) return false;
      if (e.getAction() == android.view.KeyEvent.ACTION_UP) moveTaskToBack(true);
      return true;
    });
    cover.show();
    askLock();
  }

  void coverAgain() { // something of the app opened a window: the cover comes above it
    if (cover == null) return;
    cover.dismiss();
    cover.show();
  }

  void askLock() {
    Intent i = ((android.app.KeyguardManager)getSystemService(KEYGUARD_SERVICE)).createConfirmDeviceCredentialIntent(null, null);
    if (i != null) startActivityForResult(i, Phone.LOCK); else unlocked();
  }

  void unlocked() {
    open = true;
    if (cover != null) cover.dismiss();
    cover = null;
  }

  @Override protected void onStart() {
    super.onStart();
    if (lockAfter >= 0 && left >= 0 && SystemClock.elapsedRealtime() - left >= lockAfter * 1000L) open = false;
    guard();
  }

  static int light = 0x0A5C4C, night = 0x6FDCC0; // the main color of the app
  int main() { return 0xFF000000 | (dark ? night : light); }
  int ink() { return dark ? 0xFFEEF2F1 : 0xFF14191A; }
  int soft() { return dark ? 0xFFAAB5B2 : 0xFF4B5654; }
  int paper() { return dark ? 0xFF101413 : 0xFFFFFFFF; }
  int quiet() { return dark ? 0xFF1B2220 : 0xFFF4F6F5; }
  int lines() { return dark ? 0xFF2C3532 : 0xFFDFE5E3; }
  int good() { return dark ? 0xFF8FDCAE : 0xFF1A6B3C; }
  int bad() { return dark ? 0xFFFFB3AA : 0xFF8F1D14; }
  int tint() { return mix(main(), paper(), 0.14f); }
  int touch() { return ink() & 0xFFFFFF | 0x1F000000; }

  static int mix(int a, int b, float part) {
    int r = 0xFF;
    for (int s = 16; s >= 0; s -= 8) r = r << 8 | Math.round((a >> s & 255) * part + (b >> s & 255) * (1 - part));
    return r;
  }

  static int on(int face) { return Color.luminance(face) > 0.179 ? face == 0xFF6FDCC0 ? 0xFF06231C : 0xFF14191A : 0xFFFFFFFF; }

  static boolean moving() { return ValueAnimator.areAnimatorsEnabled(); } // false: the person wants less movement

  static Typeface medium() { return Typeface.create("sans-serif-medium", Typeface.NORMAL); }

  // The icons, as lines in a square of 24. The program sends them once.
  static final HashMap<String, Path> icons = new HashMap<>();
  static void learn(String all) {
    for (String one : all.split("\u001e")) {
      String[] f = one.split("\u001f");
      Path p = new Path();
      boolean start = true;
      for (int i = 1; i < f.length; i++) {
        if (f[i].equals("-")) { start = true; continue; }
        float x = Integer.parseInt(f[i]) / 100f, y = Integer.parseInt(f[++i]) / 100f;
        if (start) p.moveTo(x, y); else p.lineTo(x, y);
        start = false;
      }
      if (!f[0].isEmpty()) icons.put(f[0], p);
    }
  }

  Drawable icon(String name, int size, int color) { return icons.containsKey(name) ? new Icon(icons.get(name), dp(size), color) : null; }

  static class Icon extends Drawable {
    final Path path;
    final int size;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    Icon(Path path, int size, int color) {
      this.path = path;
      this.size = size;
      paint.setColor(color);
      paint.setStyle(Paint.Style.STROKE);
      paint.setStrokeWidth(1.8f);
      paint.setStrokeCap(Paint.Cap.ROUND);
      paint.setStrokeJoin(Paint.Join.ROUND);
    }
    public void draw(Canvas c) {
      c.save();
      c.translate(getBounds().left + (getBounds().width() - size) / 2f, getBounds().top + (getBounds().height() - size) / 2f);
      c.scale(size / 24f, size / 24f);
      c.drawPath(path, paint);
      c.restore();
    }
    public int getIntrinsicWidth() { return size; }
    public int getIntrinsicHeight() { return size; }
    public void setAlpha(int a) { paint.setAlpha(a); }
    public void setColorFilter(ColorFilter f) { paint.setColorFilter(f); }
    public int getOpacity() { return PixelFormat.TRANSLUCENT; }
  }

  LinearLayout bottom; // the tabs of the whole screen
  LinearLayout all;
  FrameLayout place;
  TextView title;
  ImageView back;
  boolean dark, canGoBack;
  final HashMap<Integer, ScrollView> screens = new HashMap<>();
  final HashMap<Integer, HashMap<Integer, View>> views = new HashMap<>(); // of each screen: its parts

  int dp(float n) { return Math.round(n * getResources().getDisplayMetrics().density); }

  static boolean phoneIsDark(Configuration c) { return (c.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES; }

  @Override protected void onCreate(Bundle saved) {
    dark = phoneIsDark(getResources().getConfiguration());
    setTheme(dark ? android.R.style.Theme_DeviceDefault_NoActionBar : android.R.style.Theme_DeviceDefault_Light_NoActionBar);
    super.onCreate(saved);
    now = this;
    Later.app = getApplicationContext();
    build();
    if (last != null) show(last);
    if (hidden) {
      hidden = false;
      act(0, 'M', 0, 0, null);
    }
    if (!started) {
      started = true;
      System.loadLibrary("app");
      start(getFilesDir().getPath(), false);
      Later.check(Later.app); // a phone forgets them when the app was stopped by force
    }
    if (saved == null) Later.opened(getIntent());
  }

  @Override protected void onNewIntent(Intent i) {
    super.onNewIntent(i);
    Later.opened(i);
  }

  @Override public void onRequestPermissionsResult(int code, String[] names, int[] answers) {
    boolean yes = answers.length > 0 && answers[0] == PackageManager.PERMISSION_GRANTED;
    if (code == Phone.STEPS) Sense.allowed(yes);
    else if (code == Phone.RECORD || code == Phone.PLACE) Phone.allowed(yes);
    else if (answers.length > 0) Later.answered(yes);
  }

  @Override protected void onActivityResult(int code, int result, Intent data) {
    switch (code) { // all numbers stand here, because then two equal ones cannot be built
      case Phone.LOCK:
        if (result == RESULT_OK) unlocked();
        break;
      case Phone.CAMERA: case Phone.CHOOSE: case Phone.RECORD: case Phone.PLACE: case Phone.UNLOCK: case Phone.STEPS: case Phone.BACKUP: case Phone.RESTORE: case Phone.LISTEN:
        Phone.result(code, result, data);
    }
  }

  @Override protected void onStop() {
    super.onStop();
    if (open) left = Phone.asked != 0 ? -1 : SystemClock.elapsedRealtime(); // the camera of this app is not leaving it
    Phone.quiet(); // no sound when the person is in another app
  }

  @Override protected void onDestroy() {
    if (now == this) {
      Phone.closed();
      now = null;
    }
    for (More.Sheet s : sheets) s.close();
    if (cover != null) cover.dismiss();
    super.onDestroy();
  }

  @Override public void onConfigurationChanged(Configuration c) {
    super.onConfigurationChanged(c);
    if (menu != null) menu.close(); // the screen has another size now
    if (last != null) show(last);
  }

  @Override public void onBackPressed() {
    if (tour != null) {
      tour.end();
      return;
    }
    if (menu != null && menu.over != null) {
      menu.close();
      return;
    }
    View at = getCurrentFocus();
    if (at != null && at.getParent() instanceof Words && ((Words)at.getParent()).hide()) return;
    if (canGoBack) tap(0);
    else moveTaskToBack(true); // the app stays as it is
  }

  void arrow() { back.setImageDrawable(icon(getResources().getConfiguration().getLayoutDirection() == View.LAYOUT_DIRECTION_RTL ? "arrow" : "back", 24, ink())); }

  More.Drawer menu, menuNow; // drawer(...) of the screen that can be seen

  // At the left of the title is the way back. The first screen has none, and shows its menu there.
  void sign() {
    boolean opens = !canGoBack && menu != null;
    title.setPadding(dp(canGoBack || opens ? 0 : 16), 0, dp(16), 0);
    back.setVisibility(canGoBack || opens ? View.VISIBLE : View.GONE);
    if (opens) back.setImageDrawable(icon("menu", 24, ink())); else arrow();
    back.setContentDescription(opens ? "Menu" : "Back");
  }

  // The bar with the title and the way back, and below it the place for the screens.
  void build() {
    screens.clear();
    views.clear();
    for (More.Sheet s : sheets) s.close();
    sheets.clear();
    menu = null;
    refresh = null;
    tour = null; // it comes again for the new parts
    all = new LinearLayout(this);
    all.setOrientation(LinearLayout.VERTICAL);
    all.setBackgroundColor(paper());
    LinearLayout bar = new LinearLayout(this);
    bar.setGravity(Gravity.CENTER_VERTICAL);
    back = new ImageView(this);
    back.setScaleType(ImageView.ScaleType.CENTER);
    arrow();
    back.setBackground(new RippleDrawable(ColorStateList.valueOf(touch()), null, null));
    back.setOnClickListener(v -> { if (canGoBack || menu == null) tap(0); else menu.open(); });
    bar.addView(back, dp(56), dp(56));
    title = new TextView(this);
    title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
    title.setTypeface(medium());
    title.setTextColor(ink());
    title.setSingleLine();
    title.setEllipsize(android.text.TextUtils.TruncateAt.END);
    title.setAccessibilityHeading(true);
    bar.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
    bar.setMinimumHeight(dp(56));
    all.addView(bar, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    place = new FrameLayout(this);
    all.addOnLayoutChangeListener((v, l, t, r, b, l2, t2, r2, b2) -> { if (r - l != r2 - l2) screen.post(() -> { for (ScrollView s : screens.values()) edges(s); }); });
    all.addView(place, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
    bottom = new LinearLayout(this);
    barNow = "";
    barWanted = false;
    bottom.setVisibility(View.GONE);
    LayerDrawable edge = new LayerDrawable(new Drawable[]{new ColorDrawable(lines()), new ColorDrawable(paper())});
    edge.setLayerInset(1, 0, Math.max(1, dp(1)), 0, 0);
    bottom.setBackground(edge);
    all.addView(bottom, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    // The first picture of the app stays until the program has something to show.
    final long since = SystemClock.uptimeMillis();
    if (last == null) place.getViewTreeObserver().addOnPreDrawListener(new ViewTreeObserver.OnPreDrawListener() {
      public boolean onPreDraw() {
        if (last == null && SystemClock.uptimeMillis() - since < 3000) return false;
        place.getViewTreeObserver().removeOnPreDrawListener(this);
        return true;
      }
    });
    all.setOnApplyWindowInsetsListener((v, i) -> { safe(i); return i; });
    setContentView(all);
    all.requestApplyInsets();
    getWindow().setStatusBarColor(0);
    getWindow().setNavigationBarColor(Build.VERSION.SDK_INT >= 29 ? 0 : paper());
    getWindow().getDecorView().setBackgroundColor(paper());
    if (Build.VERSION.SDK_INT >= 28) {
      WindowManager.LayoutParams p = getWindow().getAttributes();
      p.layoutInDisplayCutoutMode = CUTOUT;
      getWindow().setAttributes(p);
    }
    if (Build.VERSION.SDK_INT >= 29) getWindow().setNavigationBarContrastEnforced(false);
    all.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
      | (dark ? 0 : View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR));
  }

  // ---------- The safe area ----------
  // The app draws on the whole screen, and keeps its parts away from the camera, the round corners, the bars of the
  // phone and the keyboard. What scrolls can be seen behind the thin line for swiping, but its end is always above it.
  // A bar with buttons stays free, because words behind them are hard to read.

  int under; // the height of the lowest bar, while no keyboard is open

  boolean typing; // the keyboard is open
  void safe(WindowInsets i) {
    int left, top, right, bottom, keys = 0, buttons;
    if (Build.VERSION.SDK_INT >= 30) {
      android.graphics.Insets bars = i.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
      left = bars.left;
      top = bars.top;
      right = bars.right;
      bottom = bars.bottom;
      buttons = i.getInsets(WindowInsets.Type.tappableElement()).bottom;
      if (i.isVisible(WindowInsets.Type.ime())) keys = i.getInsets(WindowInsets.Type.ime()).bottom;
    } else {
      left = i.getSystemWindowInsetLeft();
      top = i.getSystemWindowInsetTop();
      right = i.getSystemWindowInsetRight();
      bottom = i.getSystemWindowInsetBottom();
      buttons = bottom; // also right for the keyboard
    }
    typing = Build.VERSION.SDK_INT >= 30 ? keys > 0 : bottom > i.getStableInsetBottom() + dp(100);
    int free = Math.max(keys, buttons);
    boolean tabs = keys == 0 && barWanted;
    this.bottom.setVisibility(tabs ? View.VISIBLE : View.GONE); // no tabs above the keyboard
    if (tabs) free = Math.max(free, bottom);
    under = Math.max(0, bottom - free);
    all.setPadding(left, top, right, free);
    for (ScrollView s : screens.values()) edges(s);
  }

  // The space around the parts of a screen. On a wide screen, like a tablet, lines do not get too long to read.
  void edges(ScrollView s) {
    int wide = all.getWidth() - all.getPaddingLeft() - all.getPaddingRight(), side = Math.max(dp(16), (wide - dp(640)) / 2);
    View inside = s.getChildAt(0);
    int below = dp(s.getTag() == Boolean.TRUE ? 88 : 16) + under; // a floating button covers nothing at the end
    if (inside.getPaddingLeft() != side || inside.getPaddingBottom() != below) inside.setPadding(side, dp(16), side, below);
    for (Pill p : floats) {
      p.setTranslationY(-under);
      p.setVisibility(typing ? View.GONE : View.VISIBLE); // it would cover the field
    }
  }

  void hideKeyboard() {
    View v = getCurrentFocus();
    if (v == null) return;
    ((InputMethodManager)getSystemService(INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(v.getWindowToken(), 0);
    v.clearFocus();
  }

  // ---------- One message: all parts of the top screen ----------

  String[] parts;
  int at;
  HashMap<Integer, View> old;
  HashSet<Integer> used, coming; // coming: all parts of this message
  More refresh; // refresh(...) of the screen that can be seen
  final ArrayList<More.Sheet> sheets = new ArrayList<>(); // those that are open
  ArrayList<More.Sheet> sheetsNow = new ArrayList<>();
  ArrayList<Pill> floats = new ArrayList<>(), floatsNow = new ArrayList<>(); // button(floating: true)

  // phone.stayOn, phone.turned and phone.light of the screen that can be seen
  boolean holdsOn, holdsTurned;
  int holdsLight;
  void holds(boolean on, boolean turned, int brightness) {
    if (on != holdsOn) {
      if (on) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON); else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
      holdsOn = on;
    }
    if (turned != holdsTurned) {
      holdsTurned = turned;
      setRequestedOrientation(turned ? android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE : android.content.pm.ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED);
    }
    if (brightness != holdsLight) {
      holdsLight = brightness;
      WindowManager.LayoutParams p = getWindow().getAttributes();
      p.screenBrightness = brightness == 0 ? WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE : brightness / 100f;
      getWindow().setAttributes(p);
    }
  }

  static int number(String[] f, int i) { return Integer.parseInt(f[i]); }

  void show(String message) {
    parts = message.split("\u001e", -1);
    boolean want = phoneIsDark(getResources().getConfiguration());
    String name = "";
    String[] steps = null;
    int id = 0;
    large = false;
    boolean other = false;
    HashSet<Integer> open = new HashSet<>();
    ArrayList<String> own = new ArrayList<>();
    for (String p : parts) {
      if (p.isEmpty()) continue;
      String[] f = p.split("\u001f", -1);
      switch (p.charAt(0)) {
        case 'O': id = number(f, 1); canGoBack = number(f, 2) > 1; break;
        case 'K': open.add(number(f, 1)); break;
        case 'H':
          name = f[2];
          large = f[1].equals("1");
          break;
        case 'U': steps = f; break;
        case 'Y':
          other = light != number(f, 1);
          light = number(f, 1);
          night = number(f, 2);
          break;
        case 'Z':
          if (number(f, 1) >= 0) want = number(f, 1) == 1;
          holds(f[2].equals("1"), f[3].equals("1"), number(f, 4));
          break;
        default: own.add(p);
      }
    }
    if (want != dark || other) { // all colors are different: made again
      dark = want;
      build();
    }
    title.setText(name);
    ScrollView view = screens.get(id);
    if (view == null) {
      view = new More.Pull(this);
      view.setFillViewport(true);
      view.setDefaultFocusHighlightEnabled(false); // with a keyboard, Android makes the whole screen grey otherwise
      LinearLayout inside = box(false);
      view.addView(inside);
      edges(view);
      view.setOnScrollChangeListener((v, x, y, x2, y2) -> smallTitle());
      screens.put(id, view);
      views.put(id, new HashMap<>());
    }
    screens.keySet().retainAll(open);
    views.keySet().retainAll(open);
    if (large) own.add(0, "T\u001f" + BIG + "\u001f1\u001f0\u001f-1\u001f-1\u001f" + name);
    parts = own.toArray(new String[0]);
    at = 0;
    old = views.get(id);
    used = new HashSet<>();
    coming = new HashSet<>();
    for (String p : parts) if (p.charAt(0) != 'E' && p.charAt(0) != 'J') coming.add(number(p.split("\u001f", 3), 1));
    top = view;
    barTabs = null;
    refresh = null;
    menuNow = null;
    sheetsNow.clear();
    floatsNow = new ArrayList<>();
    fill((LinearLayout)view.getChildAt(0), 3, false);
    showBar();
    if (menu != null && (menu != menuNow || canGoBack)) menu.close();
    menu = menuNow;
    sign();
    old.keySet().retainAll(used);
    for (More.Sheet s : sheets) if (!sheetsNow.contains(s)) s.close();
    sheets.clear();
    sheets.addAll(sheetsNow);
    big = large ? (Big)old.get(BIG) : null;
    smallTitle();
    if (place.getChildAt(0) != view) { // each screen keeps how far it was scrolled
      hideKeyboard(); // it was for a field of the other screen
      ArrayList<Photo> before = new ArrayList<>();
      ArrayList<RectF> from = new ArrayList<>();
      if (place.getChildCount() > 0 && moving()) movers(place.getChildAt(0), before);
      for (Photo p : before) from.add(where(p));
      place.removeAllViews();
      place.addView(view);
      setTitle(name);
      if (!before.isEmpty()) fly(view, before, from);
    }
    if (!floatsNow.equals(floats) || place.getChildCount() != floatsNow.size() + 1) {
      while (place.getChildCount() > 1) place.removeViewAt(1);
      floats = floatsNow;
      for (Pill p : floats) {
        if (p.getParent() != null) ((ViewGroup)p.getParent()).removeView(p);
        FrameLayout.LayoutParams l = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(56), Gravity.BOTTOM | Gravity.END);
        l.setMarginEnd(dp(16));
        l.bottomMargin = dp(16) + dp(64) * (place.getChildCount() - 1);
        place.addView(p, l);
      }
      view.setTag(!floats.isEmpty());
      edges(view);
    }
    if (steps != null) startTour(steps, id);
    else if (tour != null) tour.leave();
  }

  LinearLayout box(boolean row) {
    LinearLayout b = new LinearLayout(this);
    b.setOrientation(row ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
    if (row) b.setGravity(Gravity.CENTER_VERTICAL);
    b.setBaselineAligned(false);
    return b;
  }

  // Puts the next parts into a column or row, until its end. What was there and did not change stays.
  void fill(LinearLayout into, int gap, boolean row) {
    int count = 0;
    while (at < parts.length) {
      String[] f = parts[at++].split("\u001f", -1);
      char kind = f[0].charAt(0);
      if (kind == 'E') break;
      if (kind == 'J') { // a tab, and maybe its parts after it
        tabs.add(f);
        continue;
      }
      if (kind == 'x') { // the open tab of a drawer: the screen itself
        fill(menuNow, 3, false);
        continue;
      }
      int id = number(f, 1), width = 0;
      View v = old.get(id);
      boolean fresh = v == null;
      used.add(id);
      if (kind == 'R' || kind == 'C') {
        LinearLayout b = fresh ? box(kind == 'R') : (LinearLayout)v;
        int pad = dp(number(f, 3) * 4), color = number(f, 5);
        width = number(f, 4);
        b.setPadding(pad, pad, pad, pad);
        b.setBackground(color < 0 ? null : round(color | 0xFF000000, 12));
        v = b;
        fill(b, number(f, 2), kind == 'R');
      } else if (kind == 'F') {
        LinearLayout b = fresh ? box(false) : (LinearLayout)v;
        if (fresh) {
          GradientDrawable d = round(paper(), 16);
          d.setStroke(Math.max(1, dp(1)), lines());
          b.setBackground(d);
          b.setPadding(dp(16), dp(14), dp(16), dp(16));
        }
        v = b;
        fill(b, number(f, 2), false);
      } else if (kind == 'g') {
        if (number(f, 2) == 0) {
          More.Shelf s = fresh ? new More.Shelf(this) : (More.Shelf)v;
          v = s;
          fill(s.inside, 3, true);
        } else {
          More.Cells c = fresh ? new More.Cells(this) : (More.Cells)v;
          c.columns = number(f, 2);
          v = c;
          fill(c, 0, false);
        }
      } else if (kind == 'e') {
        More.Sheet s = fresh ? new More.Sheet(this) : (More.Sheet)v;
        s.setId(id);
        sheetsNow.add(s);
        v = s;
        fill(s.inside, 3, false);
        s.show(f[2]);
      } else if (kind == 'y') {
        More.Drawer d = fresh ? new More.Drawer(this) : (More.Drawer)v;
        menuNow = d;
        v = d;
        d.head(f[2], f[3]);
        fill(d.inside, 1, false);
      } else if (kind == 'j') {
        TextView t = fresh ? More.Drawer.row(this) : (TextView)v;
        More.Drawer.show(t, f[3], f[4], f[2].equals("1"));
        v = t;
      } else if (kind == 'a') {
        More.Opens o = fresh ? new More.Opens(this) : (More.Opens)v;
        o.show(f[3], f[2].equals("1"));
        v = o;
        fill(o.inside, 3, false);
      } else if (kind == 'w') {
        More m = fresh ? new More(this) : (More)v;
        m.setId(id);
        m.show(f);
        v = m;
      } else if (kind == 's') {
        Grey b = fresh ? new Grey(this) : (Grey)v;
        v = b;
        fill(b, 3, false);
      } else if (kind == 'Q') {
        LinearLayout b = fresh ? box(false) : (LinearLayout)v;
        ArrayList<String[]> outer = tabs, own = tabs = new ArrayList<>();
        boolean atBottom = f[2].equals("1");
        if (!atBottom && fresh) b.addView(new Strip(this)); // its titles, above the open one
        LinearLayout inside = fresh ? box(false) : (LinearLayout)b.getChildAt(b.getChildCount() - 1);
        if (fresh) b.addView(inside, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        fill(inside, 3, false);
        boolean high = fills(inside);
        LinearLayout.LayoutParams size = (LinearLayout.LayoutParams)inside.getLayoutParams();
        if (high != size.weight > 0) inside.setLayoutParams(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, high ? 0 : ViewGroup.LayoutParams.WRAP_CONTENT, high ? 1 : 0));
        tabs = outer;
        if (atBottom) {
          barTabs = own;
          barId = id;
          barChosen = number(f, 3);
        } else ((Strip)b.getChildAt(0)).show(own, id, number(f, 3));
        v = b;
      } else if (kind == 'G') {
        ImageView i = fresh ? new ImageView(this) : (ImageView)v;
        int color = number(f, 2);
        i.setImageDrawable(icon(f[3], 24, color < 0 ? ink() : color | 0xFF000000));
        i.setScaleType(ImageView.ScaleType.FIT_START);
        i.setContentDescription(f[4].isEmpty() ? null : f[4]);
        i.setImportantForAccessibility(f[4].isEmpty() ? View.IMPORTANT_FOR_ACCESSIBILITY_NO : View.IMPORTANT_FOR_ACCESSIBILITY_YES);
        v = i;
      } else if (kind == 'M') {
        Photo m = fresh ? new Photo(this) : (Photo)v;
        width = number(f, 2);
        m.moves = f[5];
        m.show(f[4], f[3]);
        v = m;
      } else if (kind == 'N') {
        Entry e = fresh ? new Entry(this) : (Entry)v;
        if (fresh) e.setOnClickListener(x -> tap(id));
        e.show(f[3], f[4], f[5], f[6], f[2].equals("1"));
        v = e;
      } else if (kind == 'V') {
        LinearLayout b = fresh ? box(false) : (LinearLayout)v;
        b.removeAllViews();
        b.setGravity(Gravity.CENTER_HORIZONTAL);
        b.setPadding(0, dp(f[2].equals("1") ? 120 : 0), 0, 0);
        if (f[2].equals("1")) {
          b.addView(plain("This could not open", 18, ink(), true));
          TextView why = plain(f[3], 15, soft(), false);
          why.setPadding(0, dp(8), 0, dp(20));
          b.addView(why);
          Pill again = pill();
          dress(again, 1, false, -1, -1, "");
          again.setText("Try again");
          again.setOnClickListener(x -> tap(-1));
          b.addView(again, ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        } else {
          Grey g = new Grey(this);
          TextView first = plain("Loading here", 24, ink(), true);
          first.setGravity(Gravity.START);
          first.setPadding(0, 0, 0, dp(12));
          g.addView(first);
          for (int i = 0; i < 6; i++) {
            Entry e = new Entry(this);
            e.show(i % 2 == 0 ? "One moment please" : "One moment", i % 3 == 0 ? "It is loading now" : "It is loading, please wait", "check", "", false);
            g.addView(e);
          }
          b.addView(g, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        }
        v = b;
      } else if (kind == 'T') {
        TextView t = fresh ? id == BIG ? new Big(this) : new TextView(this) : (TextView)v;
        int level = number(f, 2), color = number(f, 4), behind = number(f, 5);
        width = number(f, 3);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, level == 0 ? 16 : level == 1 ? 28 : level == 2 ? 22 : level < 7 ? 17 : 13); // 7 to 9: see stat
        if (level > 0 && level != 7) t.setTypeface(medium());
        t.setAccessibilityHeading(level > 0 && level < 7);
        t.setTextColor(color < 0 ? level == 7 ? soft() : level == 8 ? good() : level == 9 ? bad() : ink() : color | 0xFF000000);
        if (behind >= 0) t.setBackgroundColor(behind | 0xFF000000);
        words(t, f[6]);
        v = t;
      } else if (kind == 'B') {
        Pill b = fresh ? pill() : (Pill)v;
        if (fresh) b.setOnClickListener(x -> tap(id));
        width = number(f, 4);
        dress(b, number(f, 2), f[3].equals("1"), number(f, 5), number(f, 6), f[9]);
        words(b, f[8]);
        b.work(f[7].equals("1"));
        v = b;
        if (f[10].equals("1")) { // it stays over the parts, at the bottom
          floatsNow.add(b);
          if (fresh) old.put(id, v);
          v.setId(id);
          continue;
        }
      } else if (kind == 'I' || kind == 'A') {
        Words w = fresh ? new Words(this, kind == 'A') : (Words)v;
        width = number(f, 3);
        w.show(f);
        v = w;
      } else if (kind == 'W') {
        Flip s = fresh ? new Flip(this) : (Flip)v;
        s.show(f);
        v = s;
      } else if (kind == 'X') {
        Check c = fresh ? new Check(this) : (Check)v;
        c.show(f);
        v = c;
      } else if (kind == 'P') {
        Pick p = fresh ? new Pick(this) : (Pick)v;
        width = number(f, 3);
        p.show(f);
        v = p;
      } else if (kind == 'L') {
        Rows r = fresh ? new Rows(this) : (Rows)v;
        width = number(f, 2);
        r.show(f);
        v = r;
      } else {
        if (fresh) v = new View(this);
        v.setBackgroundColor(lines());
      }
      if (fresh) old.put(id, v);
      v.setId(id);
      // What is gone is taken away first, so that a field where a person writes is not moved.
      while (into.getChildAt(count) != null && !coming.contains(into.getChildAt(count).getId())) into.removeViewAt(count);
      if (into.getChildAt(count) != v) {
        if (v.getParent() != null) ((ViewGroup)v.getParent()).removeView(v);
        into.addView(v, count);
      }
      lay(v, kind, width, row, count == 0 ? 0 : dp(gap * 4));
      count++;
    }
    if (into.getChildCount() > count) into.removeViews(count, into.getChildCount() - count);
  }

  // ---------- Buttons, pictures, ready rows and tabs ----------

  TextView plain(String text, int size, int color, boolean strong) {
    TextView t = new TextView(this);
    t.setTextSize(TypedValue.COMPLEX_UNIT_SP, size);
    t.setTextColor(color);
    if (strong) t.setTypeface(medium());
    t.setGravity(Gravity.CENTER);
    t.setText(text);
    return t;
  }

  // A button. While its function waits, a ring turns in it.
  static class Pill extends Button {
    boolean works, shows;
    Ring ring;
    final Runnable start = () -> {
      shows = works;
      if (!shows) return;
      ring = new Ring(((Main)getContext()).dp(20), getCurrentTextColor());
      ring.setCallback(this);
      setContentDescription(getText() + ", one moment");
      invalidate();
    };
    Pill(Main app) { super(app, null, 0); }

    void work(boolean now) {
      if (now == works) return;
      works = now;
      if (now) postDelayed(start, 150); // what is ready at once does not flicker
      else {
        removeCallbacks(start);
        if (shows) setContentDescription(null);
        shows = false;
        ring = null;
        invalidate();
      }
    }

    @Override protected boolean verifyDrawable(Drawable d) { return d == ring || super.verifyDrawable(d); }

    @Override protected void onDraw(Canvas c) { // the button keeps its size
      if (!shows) {
        super.onDraw(c);
        return;
      }
      c.save();
      c.translate(getScrollX() + (getWidth() - ring.size) / 2f, getScrollY() + (getHeight() - ring.size) / 2f);
      ring.setBounds(0, 0, ring.size, ring.size);
      ring.draw(c);
      c.restore();
      if (moving()) postInvalidateOnAnimation();
    }
  }

  static class Ring extends Drawable {
    final int size;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    Ring(int size, int color) {
      this.size = size;
      paint.setColor(color);
      paint.setStyle(Paint.Style.STROKE);
      paint.setStrokeWidth(size / 9f);
      paint.setStrokeCap(Paint.Cap.ROUND);
    }
    public void draw(Canvas c) {
      float edge = size / 8f, turn = moving() ? SystemClock.uptimeMillis() % 900 * 0.4f : 0;
      c.drawArc(edge, edge, size - edge, size - edge, turn - 90, 270, false, paint);
    }
    public void setAlpha(int a) { paint.setAlpha(a); }
    public void setColorFilter(ColorFilter f) { paint.setColorFilter(f); }
    public int getOpacity() { return PixelFormat.TRANSLUCENT; }
  }

  // The parts inside as grey shapes, with a quiet light that goes over them.
  static class Grey extends LinearLayout {
    final Main app;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    final Matrix place = new Matrix();
    LinearGradient light;

    Grey(Main app) {
      super(app);
      this.app = app;
      setOrientation(VERTICAL);
      setWillNotDraw(false);
      setContentDescription("Loading");
      setFocusable(true);
      setDescendantFocusability(FOCUS_BLOCK_DESCENDANTS);
      paint.setColor(app.dark ? 0xFF242C2A : 0xFFE9EDEC);
    }

    @Override public boolean onInterceptTouchEvent(MotionEvent e) { return true; }
    @Override public void addChildrenForAccessibility(ArrayList<View> to) {}

    @Override protected void dispatchDraw(Canvas c) {
      if (moving() && getWidth() > 0) {
        int wide = app.dp(180), base = paint.getColor(), over = app.dark ? 0xFF303A37 : 0xFFF5F7F6;
        if (light == null) light = new LinearGradient(0, 0, wide, 0, new int[]{base, over, base}, null, Shader.TileMode.CLAMP);
        place.setTranslate(SystemClock.uptimeMillis() % 1500 / 1100f * (getWidth() + wide) - wide, 0);
        light.setLocalMatrix(place);
        paint.setShader(light);
        postInvalidateOnAnimation();
      } else paint.setShader(null);
      shapes(c, this, 0, 0);
    }

    void shapes(Canvas c, ViewGroup of, int left, int top) {
      for (int i = 0; i < of.getChildCount(); i++) {
        View v = of.getChildAt(i);
        int x = left + v.getLeft() - of.getScrollX(), y = top + v.getTop() - of.getScrollY(), w = v.getWidth(), h = v.getHeight(), round = app.dp(8);
        if (v.getVisibility() != VISIBLE || w == 0 || h == 0) continue;
        if (v instanceof ViewGroup && !(v instanceof ListView)) {
          if (v.getBackground() instanceof GradientDrawable) { // the thin line of a card
            c.save();
            c.translate(x, y);
            v.getBackground().setBounds(0, 0, w, h);
            v.getBackground().draw(c);
            c.restore();
          }
          shapes(c, (ViewGroup)v, x, y);
          continue;
        }
        if (v instanceof Pill) round = h / 2;
        else if (v instanceof TextView && !(v instanceof EditText) && !(v instanceof Button)) { // one bar for each line
          android.text.Layout l = ((TextView)v).getLayout();
          for (int k = 0; l != null && k < l.getLineCount(); k++) {
            float size = ((TextView)v).getTextSize() * 0.72f, middle = y + v.getPaddingTop() + (l.getLineTop(k) + l.getLineBottom(k)) / 2f, start = x + v.getPaddingLeft() + l.getLineLeft(k);
            c.drawRoundRect(start, middle - size / 2, start + Math.max(app.dp(24), l.getLineWidth(k)), middle + size / 2, app.dp(5), app.dp(5), paint);
          }
          continue;
        } else if (v instanceof ImageView && w == h) round = h / 2;
        c.drawRoundRect(x, y, x + w, y + h, round, round, paint);
      }
    }
  }

  // ---------- A large title ----------
  // It stands above the parts. When it is scrolled away, the small one comes into the bar.

  static final int BIG = -5;
  boolean large, small = true;
  Big big;

  static class Big extends TextView {
    float part = 1; // of its height. A list that fills the screen scrolls by itself, so the title gets smaller above it
    int whole;
    ValueAnimator way;
    Big(Main app) { super(app); }
    @Override protected void onMeasure(int w, int h) {
      super.onMeasure(w, h);
      whole = getMeasuredHeight();
      setMeasuredDimension(getMeasuredWidth(), Math.round(whole * part));
    }
    void fold(boolean away) {
      float to = away ? 0 : 1;
      if (way != null) way.cancel();
      way = ValueAnimator.ofFloat(part, to).setDuration(160);
      way.addUpdateListener(a -> {
        part = (float)a.getAnimatedValue();
        setAlpha(part);
        requestLayout();
      });
      way.start();
    }
  }

  void smallTitle() {
    boolean want = !large || big == null || folded(big) || top.getScrollY() > big.getBottom() - dp(10) && big.getHeight() > 0;
    if (want == small) return;
    small = want;
    title.setImportantForAccessibility(want ? View.IMPORTANT_FOR_ACCESSIBILITY_YES : View.IMPORTANT_FOR_ACCESSIBILITY_NO);
    title.animate().alpha(want ? 1 : 0).setDuration(large ? 150 : 0).start();
  }

  static boolean folded(Big b) { return b.way != null && b.getTag() == Boolean.TRUE; }

  void listMoved(Rows r) {
    if (big == null || !r.fills || !(r.getParent() instanceof View) || big.getParent() != r.getParent() || r.list.getChildCount() == 0) return;
    View one = r.list.getChildAt(0);
    int over = r.list.getFirstVisiblePosition() > 0 ? 9999 : r.list.getPaddingTop() - one.getTop();
    boolean away = folded(big);
    if (!away && over > dp(24) && (long)r.count * one.getHeight() > r.list.getHeight() + 2L * big.whole || away && over <= 0) {
      big.setTag(away ? null : Boolean.TRUE);
      big.fold(!away);
      smallTitle();
    }
  }

  // ---------- A picture that grows into the next screen ----------

  void movers(View v, ArrayList<Photo> to) {
    if (v instanceof Photo && !((Photo)v).moves.isEmpty() && ((Photo)v).shown != null && v.isShown()) to.add((Photo)v);
    if (v instanceof ViewGroup) for (int i = 0; i < ((ViewGroup)v).getChildCount(); i++) movers(((ViewGroup)v).getChildAt(i), to);
  }

  RectF where(View v) {
    int[] a = new int[2], b = new int[2];
    v.getLocationInWindow(a);
    place.getLocationInWindow(b);
    return new RectF(a[0] - b[0], a[1] - b[1], a[0] - b[0] + v.getWidth(), a[1] - b[1] + v.getHeight());
  }

  void fly(View to, ArrayList<Photo> before, ArrayList<RectF> from) {
    to.getViewTreeObserver().addOnPreDrawListener(new ViewTreeObserver.OnPreDrawListener() {
      public boolean onPreDraw() {
        to.getViewTreeObserver().removeOnPreDrawListener(this);
        ArrayList<Photo> after = new ArrayList<>();
        movers(to, after);
        for (Photo p : after)
          for (int i = 0; i < before.size(); i++) {
            if (!before.get(i).moves.equals(p.moves)) continue;
            Fly f = new Fly(p.shown, from.get(i), where(p), dp(16));
            f.setBounds(0, 0, place.getWidth(), place.getHeight());
            place.getOverlay().add(f);
            p.setAlpha(0f); // a picture also has one with whole numbers, up to 255
            ValueAnimator way = ValueAnimator.ofFloat(0, 1).setDuration(280);
            way.setInterpolator(new android.view.animation.PathInterpolator(0.2f, 0, 0, 1));
            way.addUpdateListener(a -> {
              f.part = (float)a.getAnimatedValue();
              f.invalidateSelf();
            });
            way.addListener(new AnimatorListenerAdapter() {
              @Override public void onAnimationEnd(Animator a) {
                p.setAlpha(1f);
                place.getOverlay().remove(f);
              }
            });
            way.start();
            break;
          }
        return true;
      }
    });
  }

  static class Fly extends Drawable {
    final Bitmap picture;
    final RectF from, to, now = new RectF();
    final Path edge = new Path();
    final Rect piece = new Rect();
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    final int round;
    float part;
    Fly(Bitmap picture, RectF from, RectF to, int round) {
      this.picture = picture;
      this.from = from;
      this.to = to;
      this.round = round;
    }
    public void draw(Canvas c) {
      now.set(from.left + (to.left - from.left) * part, from.top + (to.top - from.top) * part, from.right + (to.right - from.right) * part, from.bottom + (to.bottom - from.bottom) * part);
      if (now.width() < 1 || now.height() < 1) return;
      float w = picture.getWidth(), h = picture.getHeight(), size = Math.min(w / now.width(), h / now.height()), cutW = now.width() * size, cutH = now.height() * size;
      piece.set(Math.round((w - cutW) / 2), Math.round((h - cutH) / 2), Math.round((w + cutW) / 2), Math.round((h + cutH) / 2));
      edge.rewind();
      edge.addRoundRect(now, round, round, Path.Direction.CW);
      c.save();
      c.clipPath(edge);
      c.drawBitmap(picture, piece, now, paint);
      c.restore();
    }
    public void setAlpha(int a) { paint.setAlpha(a); }
    public void setColorFilter(ColorFilter f) { paint.setColorFilter(f); }
    public int getOpacity() { return PixelFormat.TRANSLUCENT; }
  }

  // ---------- The tour ----------
  // Shown once on each phone. A step whose title is the text of a part gets a frame around that part.

  Tour tour;

  void startTour(String[] f, int id) {
    String key = "tour " + Arrays.toString(Arrays.copyOfRange(f, 2, f.length)).hashCode();
    if (tour != null && (tour.id != id || !tour.key.equals(key))) tour.leave();
    if (tour != null || getSharedPreferences("asaan", MODE_PRIVATE).getBoolean(key, false)) return;
    hideKeyboard();
    tour = new Tour(this, f, id, key);
    addContentView(tour, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    all.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
    final Tour mine = tour;
    screen.post(() -> { if (tour == mine) mine.step(0); });
  }

  View partWith(View v, String words) {
    if (!v.isShown() || v == title && !small) return null;
    if (v instanceof TextView && words.contentEquals(((TextView)v).getText()) || words.contentEquals(v.getContentDescription() == null ? "" : v.getContentDescription())) return v.getParent() instanceof Field ? (View)v.getParent() : v;
    if (v instanceof ViewGroup) for (int i = 0; i < ((ViewGroup)v).getChildCount(); i++) {
      View found = partWith(((ViewGroup)v).getChildAt(i), words);
      if (found != null) return found;
    }
    return null;
  }

  static class Tour extends FrameLayout {
    final Main app;
    final String[] f;
    final String key;
    final int id;
    final LinearLayout card;
    final TextView name, text, count;
    final Pill skip, next;
    final Paint grey = new Paint(), line = new Paint(Paint.ANTI_ALIAS_FLAG);
    final Path path = new Path();
    final RectF hole = new RectF();
    View part;
    int at;

    Tour(Main app, String[] f, int id, String key) {
      super(app);
      this.app = app;
      this.f = f;
      this.id = id;
      this.key = key;
      setWillNotDraw(false);
      setClickable(true); // nothing below it can be touched
      grey.setColor(0xA6000000);
      line.setColor(app.main());
      line.setStyle(Paint.Style.STROKE);
      line.setStrokeWidth(app.dp(2));
      card = app.box(false);
      card.setBackground(app.round(app.paper(), 16));
      card.setPadding(app.dp(20), app.dp(18), app.dp(20), app.dp(14));
      name = app.plain("", 18, app.ink(), true);
      text = app.plain("", 15, app.soft(), false);
      count = app.plain("", 13, app.soft(), false);
      name.setGravity(Gravity.START);
      text.setGravity(Gravity.START);
      text.setPadding(0, app.dp(6), 0, app.dp(12));
      name.setAccessibilityHeading(true);
      card.addView(name);
      card.addView(text);
      LinearLayout row = app.box(true);
      count.setGravity(Gravity.START);
      row.addView(count, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
      skip = app.pill();
      skip.setText("Skip");
      app.dress(skip, 3, false, -1, -1, "");
      skip.setOnClickListener(v -> end());
      row.addView(skip);
      next = app.pill();
      app.dress(next, 1, false, -1, -1, "");
      next.setOnClickListener(v -> { if (at + 1 < steps()) step(at + 1); else end(); });
      row.addView(next);
      card.addView(row, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
      card.setVisibility(INVISIBLE);
      addView(card, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM));
    }

    int steps() { return (f.length - 2) / 2; }

    void step(int to) {
      at = to;
      name.setText(f[2 + at * 2]);
      text.setText(f[3 + at * 2]);
      text.setVisibility(text.length() == 0 ? GONE : VISIBLE);
      count.setText(steps() > 1 ? at + 1 + " of " + steps() : "");
      boolean last = at + 1 == steps();
      skip.setVisibility(last ? GONE : VISIBLE);
      next.setText(last ? "Done" : "Next");
      part = f[2 + at * 2].isEmpty() ? null : app.partWith(app.all, f[2 + at * 2]);
      if (part != null) part.requestRectangleOnScreen(new Rect(0, 0, part.getWidth(), part.getHeight()), true);
      app.screen.post(this::find);
      name.sendAccessibilityEvent(android.view.accessibility.AccessibilityEvent.TYPE_VIEW_FOCUSED);
    }

    // The place of the part. It can move, for example when the phone is turned.
    RectF place() {
      RectF r = new RectF();
      if (part == null || !part.isShown()) return r;
      int[] a = new int[2], b = new int[2];
      part.getLocationInWindow(a);
      getLocationInWindow(b);
      r.set(a[0] - b[0], a[1] - b[1], a[0] - b[0] + part.getWidth(), a[1] - b[1] + part.getHeight());
      r.inset(-app.dp(6), -app.dp(6));
      return r;
    }

    final ViewTreeObserver.OnPreDrawListener watch = this::look;
    boolean look() {
      if (card.getVisibility() == VISIBLE && !place().equals(hole)) find();
      return true;
    }
    @Override protected void onAttachedToWindow() {
      super.onAttachedToWindow();
      getViewTreeObserver().addOnPreDrawListener(watch);
    }
    @Override protected void onDetachedFromWindow() {
      getViewTreeObserver().removeOnPreDrawListener(watch);
      super.onDetachedFromWindow();
    }

    void find() {
      hole.set(place());
      boolean below = hole.isEmpty() || hole.centerY() < getHeight() / 2f;
      LayoutParams p = new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, below ? Gravity.BOTTOM : Gravity.TOP);
      int side = Math.max(app.dp(16), (getWidth() - app.dp(520)) / 2);
      p.setMargins(app.all.getPaddingLeft() + side, app.all.getPaddingTop() + app.dp(16), app.all.getPaddingRight() + side, app.all.getPaddingBottom() + app.under + app.dp(16));
      card.setLayoutParams(p);
      card.setVisibility(VISIBLE);
      invalidate();
    }

    @Override protected void onSizeChanged(int w, int h, int w2, int h2) {
      super.onSizeChanged(w, h, w2, h2);
      if (w2 != 0) app.screen.postDelayed(() -> { // the parts have their new places now
        if (part != null) part.requestRectangleOnScreen(new Rect(0, 0, part.getWidth(), part.getHeight()), true);
        find();
      }, 60);
    }

    @Override protected void onDraw(Canvas c) {
      path.rewind();
      path.setFillType(Path.FillType.EVEN_ODD);
      path.addRect(0, 0, getWidth(), getHeight(), Path.Direction.CW);
      if (!hole.isEmpty()) path.addRoundRect(hole, app.dp(14), app.dp(14), Path.Direction.CW);
      c.drawPath(path, grey);
      if (!hole.isEmpty()) c.drawRoundRect(hole, app.dp(14), app.dp(14), line);
    }

    void leave() {
      if (getParent() != null) ((ViewGroup)getParent()).removeView(this);
      app.all.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_AUTO);
      if (app.tour == this) app.tour = null;
    }

    void end() {
      app.getSharedPreferences("asaan", MODE_PRIVATE).edit().putBoolean(key, true).apply();
      leave();
    }
  }

  Pill pill() {
    Pill b = new Pill(this);
    b.setGravity(Gravity.CENTER);
    b.setClickable(true);
    b.setFocusable(true);
    b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
    b.setTypeface(medium());
    b.setMinHeight(dp(48));
    b.setPadding(dp(20), dp(8), dp(20), dp(8));
    return b;
  }

  // look: 1 main, 2 danger, 3 plain. color and behind: of the program, or -1
  void dress(Button b, int look, boolean off, int color, int behind, String icon) {
    int face = behind >= 0 ? behind | 0xFF000000 : look == 1 ? main() : paper(), words = color >= 0 ? color | 0xFF000000 : look == 2 ? bad() : behind >= 0 || look == 1 ? on(face) : ink();
    if (off) {
      face = quiet();
      words = soft() & 0xFFFFFF | 0x99000000;
    }
    b.setEnabled(!off);
    String key = face + " " + words + " " + icon + " " + look;
    if (key.equals(b.getTag())) return;
    b.setTag(key);
    b.setTextColor(words);
    GradientDrawable d = round(face, 100);
    if (behind < 0 && look != 1 && look != 3 && !off) d.setStroke(Math.max(1, dp(1)), lines());
    b.setBackground(new RippleDrawable(ColorStateList.valueOf(words & 0xFFFFFF | 0x33000000), d, null));
    b.setForegroundGravity(Gravity.CENTER);
    Drawable i = icon(icon, 20, words);
    if (i == null) {
      b.setCompoundDrawables(null, null, null, null);
      return;
    }
    // The icon stands directly before the words, also in a wide button.
    b.setCompoundDrawablePadding(dp(8));
    b.setCompoundDrawablesRelativeWithIntrinsicBounds(new Beside(b, i), null, null, null);
  }

  // Moves an icon to the words of its button, that stand in the middle.
  static class Beside extends InsetDrawable {
    final Button of;
    Beside(Button of, Drawable d) {
      super(d, 0);
      this.of = of;
    }
    @Override public void draw(Canvas c) {
      float words = of.getLayout() == null ? 0 : of.getLayout().getLineWidth(0), free = of.getWidth() - of.getPaddingLeft() - of.getPaddingRight() - getIntrinsicWidth() - of.getCompoundDrawablePadding() - words;
      boolean right = of.getLayoutDirection() == LAYOUT_RTL;
      c.save();
      c.translate(Math.max(0, free / 2) * (right ? -1 : 1), 0);
      super.draw(c);
      c.restore();
    }
  }
  static final int LAYOUT_RTL = View.LAYOUT_DIRECTION_RTL;

  // Pictures are read away from the screen, in the size that is needed, and the last ones are kept.
  static final LruCache<String, Bitmap> pictures = new LruCache<String, Bitmap>(24 << 20) {
    @Override protected int sizeOf(String key, Bitmap b) { return b.getByteCount(); }
  };
  static final ExecutorService reader = Executors.newFixedThreadPool(2);

  interface Got { void got(Bitmap b); }
  interface First { void got(Bitmap b, int width, int height); } // a very small one, and the size of the real one

  InputStream open(String name) throws IOException { return name.startsWith("#") ? getAssets().open(name.substring(1)) : new FileInputStream(name.startsWith("/") ? name : getFilesDir() + "/" + name); }

  void picture(String name, int most, Got then) { picture(name, most, null, then); }

  static Bitmap turned(Bitmap b, int turn) {
    if (b == null || turn == 0) return b;
    Matrix m = new Matrix();
    m.postRotate(turn);
    return Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true);
  }

  void picture(String name, int most, First first, Got then) {
    String key = name.startsWith("#") ? name + " " + most : name + " " + most + " " + new File(name.startsWith("/") ? name : getFilesDir() + "/" + name).lastModified();
    Bitmap kept = pictures.get(key);
    if (kept != null) {
      then.got(kept);
      return;
    }
    reader.execute(() -> {
      Bitmap b = null;
      try {
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inJustDecodeBounds = true;
        try (InputStream in = open(name)) { BitmapFactory.decodeStream(in, null, o); }
        o.inSampleSize = 1;
        while (Math.max(o.outWidth, o.outHeight) / (o.inSampleSize * 2) >= most) o.inSampleSize *= 2;
        o.inJustDecodeBounds = false;
        int turn = 0;
        try (InputStream in = open(name)) {
          int way = new ExifInterface(in).getAttributeInt(ExifInterface.TAG_ORIENTATION, 1);
          turn = way == 3 ? 180 : way == 6 ? 90 : way == 8 ? 270 : 0;
        } catch (Exception e) { }
        int own = o.inSampleSize, w = o.outWidth / own, h = o.outHeight / own;
        if (first != null && w * h > 200000) { // a large one takes a moment
          while (Math.max(o.outWidth, o.outHeight) / (o.inSampleSize * 2) >= 24) o.inSampleSize *= 2;
          Bitmap little;
          try (InputStream in = open(name)) { little = turned(BitmapFactory.decodeStream(in, null, o), turn); }
          boolean lies = turn % 180 != 0;
          if (little != null) screen.post(() -> first.got(little, lies ? h : w, lies ? w : h));
          o.inSampleSize = own;
        }
        try (InputStream in = open(name)) { b = turned(BitmapFactory.decodeStream(in, null, o), turn); }
      } catch (IOException | RuntimeException | OutOfMemoryError e) { }
      final Bitmap done = b;
      if (done != null) pictures.put(key, done);
      screen.post(() -> then.got(done));
    });
  }

  static class Photo extends ImageView {
    final Main app;
    String now, moves = "";
    Bitmap shown;
    Photo(Main app) {
      super(app);
      this.app = app;
      setAdjustViewBounds(true);
      setScaleType(ScaleType.CENTER_CROP);
      setBackground(app.round(app.quiet(), 16));
      setClipToOutline(true);
      setMinimumHeight(app.dp(48));
    }
    Bitmap blurry;
    final Paint over = new Paint(Paint.FILTER_BITMAP_FLAG);

    @Override protected void onDraw(Canvas c) {
      super.onDraw(c);
      if (blurry != null && shown != null) c.drawBitmap(blurry, null, new Rect(0, 0, getWidth(), getHeight()), over);
    }

    void show(String name, String label) {
      setContentDescription(label);
      setImportantForAccessibility(label.isEmpty() ? IMPORTANT_FOR_ACCESSIBILITY_NO : IMPORTANT_FOR_ACCESSIBILITY_YES);
      if (name.equals(now)) return;
      now = name;
      shown = blurry = null;
      if (name.isEmpty()) setImageDrawable(null);
      else app.picture(name, app.getResources().getDisplayMetrics().widthPixels, (b, w, h) -> { // first a blurry one
        if (name.equals(now)) setImageDrawable(new BitmapDrawable(app.getResources(), b) {
          @Override public int getIntrinsicWidth() { return w; }
          @Override public int getIntrinsicHeight() { return h; }
        });
        if (name.equals(now)) blurry = b;
      }, b -> {
        if (!name.equals(now)) return;
        shown = b;
        setImageBitmap(b);
        if (b == null || blurry == null || !moving()) blurry = null;
        if (blurry == null) return;
        ValueAnimator way = ValueAnimator.ofInt(255, 0).setDuration(250); // the blurry one goes away over the sharp one
        way.addUpdateListener(a -> {
          over.setAlpha((int)a.getAnimatedValue());
          if (over.getAlpha() == 0) blurry = null;
          invalidate();
        });
        way.start();
      });
    }
  }

  // One row with a title, a second text, and an icon or a picture at its start.
  static class Entry extends LinearLayout {
    final Main app;
    final TextView title, text;
    final ImageView sign;
    String shown = "";

    Entry(Main app) {
      super(app);
      this.app = app;
      setGravity(Gravity.CENTER_VERTICAL);
      setMinimumHeight(app.dp(56));
      sign = new ImageView(app);
      sign.setScaleType(ImageView.ScaleType.CENTER);
      LayoutParams p = new LayoutParams(app.dp(42), app.dp(42));
      p.setMarginEnd(app.dp(12));
      addView(sign, p);
      LinearLayout both = app.box(false);
      title = app.plain("", 16, app.ink(), false);
      text = app.plain("", 14, app.soft(), false);
      title.setGravity(Gravity.START);
      text.setGravity(Gravity.START);
      both.addView(title, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
      both.addView(text, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
      addView(both, new LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
    }

    void show(String name, String second, String icon, String image, boolean opens) {
      words(title, name);
      words(text, second);
      text.setVisibility(second.isEmpty() ? GONE : VISIBLE);
      setPadding(0, app.dp(6), 0, app.dp(6));
      if (isClickable() != opens || getBackground() == null && opens) {
        setClickable(opens);
        setFocusable(opens);
        setBackground(opens ? new RippleDrawable(ColorStateList.valueOf(app.touch()), null, app.round(0xFFFFFFFF, 12)) : null);
      }
      sign(icon, image);
    }

    void sign(String icon, String image) {
      String want = icon + "|" + image;
      if (want.equals(shown)) return;
      shown = want;
      sign.setVisibility(want.equals("|") ? GONE : VISIBLE);
      sign.setBackground(app.round(app.tint(), 21));
      sign.setClipToOutline(true);
      sign.setScaleType(ImageView.ScaleType.CENTER);
      sign.setImageDrawable(app.icon(icon, 22, app.main()));
      if (!image.isEmpty()) app.picture(image, app.dp(42), b -> {
        if (b == null || !want.equals(shown)) return;
        sign.setScaleType(ImageView.ScaleType.CENTER_CROP);
        sign.setImageBitmap(b);
      });
    }
  }

  // Tabs. Those of the whole screen are below it, with icons. Others are above their parts.
  ArrayList<String[]> tabs = new ArrayList<>(), barTabs;
  int barId, barChosen;
  boolean barWanted;
  String barNow = "";
  ScrollView top;

  void showBar() {
    barWanted = barTabs != null;
    StringBuilder key = new StringBuilder();
    if (barWanted) for (String[] t : barTabs) key.append(t[3]).append('|').append(t[4]).append('|');
    key.append(barId).append(' ').append(barChosen);
    if (barWanted && !key.toString().equals(barNow)) {
      if (!barNow.isEmpty() && !barNow.endsWith(" " + barChosen)) top.scrollTo(0, 0);
      barNow = key.toString();
      bottom.removeAllViews();
      for (int i = 0; i < barTabs.size(); i++) {
        final int at = i, of = barId;
        String[] t = barTabs.get(i);
        boolean open = i == barChosen;
        TextView v = plain(t[3], 12, open ? main() : soft(), open);
        v.setMaxLines(1);
        v.setEllipsize(android.text.TextUtils.TruncateAt.END);
        v.setCompoundDrawablePadding(dp(2));
        v.setCompoundDrawablesWithIntrinsicBounds(null, icon(t[4], 24, open ? main() : soft()), null, null);
        v.setMinHeight(dp(56));
        v.setPadding(dp(2), dp(8), dp(2), dp(6));
        v.setSelected(open);
        v.setBackground(new RippleDrawable(ColorStateList.valueOf(touch()), null, null));
        v.setOnClickListener(x -> { if (!x.isSelected()) act(of, 'P', 0, at, null); });
        bottom.addView(v, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
      }
    }
    if (!barWanted) barNow = "";
    if ((bottom.getVisibility() == View.VISIBLE) != barWanted) all.requestApplyInsets();
  }

  static class Strip extends HorizontalScrollView {
    final Main app;
    final LinearLayout row;
    String now = "";
    Strip(Main app) {
      super(app);
      this.app = app;
      row = app.box(true);
      setHorizontalScrollBarEnabled(false);
      addView(row);
    }
    void show(ArrayList<String[]> tabs, int id, int chosen) {
      StringBuilder key = new StringBuilder(chosen + "|");
      for (String[] t : tabs) key.append(t[3]).append('|').append(t[4]).append('|');
      if (key.toString().equals(now)) return;
      now = key.toString();
      row.removeAllViews();
      for (int i = 0; i < tabs.size(); i++) {
        final int at = i;
        boolean open = i == chosen;
        TextView v = app.plain(tabs.get(i)[3], 15, open ? app.main() : app.soft(), open);
        v.setMinHeight(app.dp(48));
        v.setPadding(app.dp(14), 0, app.dp(14), 0);
        v.setSelected(open);
        LayerDrawable under = new LayerDrawable(new Drawable[]{new ColorDrawable(open ? app.main() : app.lines()), new ColorDrawable(app.paper())});
        under.setLayerInset(1, 0, 0, 0, app.dp(open ? 2 : 1));
        v.setBackground(new RippleDrawable(ColorStateList.valueOf(app.touch()), under, null));
        v.setOnClickListener(x -> act(id, 'P', 0, at, null));
        row.addView(v);
      }
    }
  }

  // A list without a height, also when it is in a tab or in a column
  static boolean fills(View v) {
    if (v instanceof Rows) return ((Rows)v).fills;
    if (v.getClass() != LinearLayout.class || ((LinearLayout)v).getOrientation() != LinearLayout.VERTICAL || v.getBackground() != null) return false;
    for (int i = 0; i < ((LinearLayout)v).getChildCount(); i++) if (fills(((LinearLayout)v).getChildAt(i))) return true;
    return false;
  }

  void lay(View v, char kind, int width, boolean row, int before) {
    int wrap = ViewGroup.LayoutParams.WRAP_CONTENT, wide = row ? wrap : ViewGroup.LayoutParams.MATCH_PARENT, high = wrap;
    float share = 0;
    if (kind == 'D') {
      high = row ? ViewGroup.LayoutParams.MATCH_PARENT : Math.max(1, dp(1));
      if (row) wide = Math.max(1, dp(1));
    } else if (kind == 'e') { // it is over the screen
      high = wide = 0;
      before = 0;
    } else if (width > 0) wide = dp(width * 4);
    else if (row && (kind == 'C' || kind == 'F' || kind == 's' || kind == 'N' || kind == 'Q' || kind == 'W' || kind == 'I' || kind == 'A' || kind == 'P' || kind == 'L' || kind == 'g' || kind == 'a' || kind == 'w' && ((More)v).wide() || kind == 'T' && ((TextView)v).getPaint().measureText(((TextView)v).getText().toString()) > dp(160))) { // a long text leaves space for the others
      wide = 0;
      share = 1;
    }
    if (share > 0 && v.getParent() != null && v.getParent().getParent() instanceof More.Shelf) {
      wide = dp(240);
      share = 0;
    }
    if (kind == 'F' && row) high = ViewGroup.LayoutParams.MATCH_PARENT; // cards beside each other are equally high
    if ((kind == 'L' || kind == 'C' || kind == 'Q') && !row && width == 0 && fills(v)) { // the space that is left on the screen
      high = 0;
      share = 1;
    }
    LinearLayout.LayoutParams p = (LinearLayout.LayoutParams)v.getLayoutParams();
    if (p.width == wide && p.height == high && p.weight == share && (row ? p.getMarginStart() : p.topMargin) == before) return;
    p = new LinearLayout.LayoutParams(wide, high, share);
    if (row) p.setMarginStart(before); else p.topMargin = before;
    v.setLayoutParams(p);
  }

  // ---------- Fields and lists ----------
  // A person can write faster than the program answers. Each change has a number, and the program says which one it has
  // seen last. Until that is the newest one, its answer does not touch the field.

  static class Field extends LinearLayout {
    final Main app;
    final TextView label;
    int turn;
    boolean fresh = true; // it was just made, and takes the number of the program
    boolean quiet; // we change it now, not the person

    Field(Main app) {
      super(app);
      this.app = app;
      setOrientation(VERTICAL);
      label = new TextView(app);
      label.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
      label.setTextColor(app.soft());
      label.setPadding(0, 0, 0, app.dp(6));
      addView(label, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    void name(String text, View of) {
      words(label, text);
      label.setVisibility(text.isEmpty() ? GONE : VISIBLE);
      label.setLabelFor(of.getId());
    }

    Drawable frame(boolean focus) {
      GradientDrawable d = app.round(app.paper(), 12);
      d.setStroke(app.dp(focus ? 2 : 1), focus ? app.main() : mix(app.soft(), app.paper(), 0.45f)); // clear enough to see where a field is
      return d;
    }
  }

  static class Words extends Field {
    final EditText field;
    String type = "";
    ListPopupWindow words; // that go with what was written
    String[] offered = {};

    final BaseAdapter adapter = new BaseAdapter() {
      public int getCount() { return offered.length; }
      public Object getItem(int i) { return offered[i]; }
      public long getItemId(int i) { return i; }
      public View getView(int i, View old, ViewGroup parent) {
        TextView t = old != null ? (TextView)old : app.plain("", 16, app.ink(), false);
        t.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
        t.setMinHeight(app.dp(48));
        t.setPadding(app.dp(14), app.dp(8), app.dp(14), app.dp(8));
        t.setText(offered[i]);
        return t;
      }
    };

    // The choice of Android itself. The text is as in a page: 2026-12-31 and 09:30
    void ask() {
      Calendar c = Calendar.getInstance();
      String[] had = field.getText().toString().split("[-:]");
      try {
        if (type.equals("date") && had.length == 3) c.set(Integer.parseInt(had[0]), Integer.parseInt(had[1]) - 1, Integer.parseInt(had[2]));
        else if (type.equals("time") && had.length >= 2) {
          c.set(Calendar.HOUR_OF_DAY, Integer.parseInt(had[0]));
          c.set(Calendar.MINUTE, Integer.parseInt(had[1]));
        }
      } catch (NumberFormatException e) { }
      if (type.equals("date")) new android.app.DatePickerDialog(app, (v, y, m, d) -> field.setText(String.format(java.util.Locale.ROOT, "%04d-%02d-%02d", y, m + 1, d)), c.get(Calendar.YEAR), c.get(Calendar.MONTH), c.get(Calendar.DAY_OF_MONTH)).show();
      else new android.app.TimePickerDialog(app, (v, h, m) -> field.setText(String.format(java.util.Locale.ROOT, "%02d:%02d", h, m)), c.get(Calendar.HOUR_OF_DAY), c.get(Calendar.MINUTE), android.text.format.DateFormat.is24HourFormat(app)).show();
    }

    boolean hide() {
      if (words == null || !words.isShowing()) return false;
      words.dismiss();
      return true;
    }

    void offer(String[] now) {
      if (now.length == 0 || !field.hasFocus() || !isAttachedToWindow()) {
        hide();
        return;
      }
      if (words != null && words.isShowing() && Arrays.equals(now, offered)) return;
      offered = now;
      if (words == null) {
        words = new ListPopupWindow(app, null, 0, 0); // without the shadow of Android
        words.setAnchorView(field);
        words.setInputMethodMode(ListPopupWindow.INPUT_METHOD_NEEDED);
        words.setBackgroundDrawable(frame(false));
        words.setVerticalOffset(app.dp(4));
        words.setOnItemClickListener((l, v, i, x) -> {
          field.setText(offered[i]);
          field.setSelection(field.length());
          words.dismiss();
        });
      }
      words.setAdapter(adapter);
      words.setHeight(Math.min(now.length, 4) * app.dp(48) + app.dp(2));
      words.show();
      ListView l = words.getListView();
      if (l == null) return;
      l.setDivider(null);
      l.setSelector(new RippleDrawable(ColorStateList.valueOf(app.touch()), null, new ColorDrawable(-1)));
      l.setClipToOutline(true);
    }

    @Override protected void onDetachedFromWindow() {
      hide();
      super.onDetachedFromWindow();
    }

    Words(Main app, boolean lines) {
      super(app);
      field = new EditText(app);
      field.setId(View.generateViewId());
      field.setSaveEnabled(false); // the program knows the text
      field.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      field.setTextColor(app.ink());
      field.setHintTextColor(mix(app.soft(), app.paper(), 0.85f));
      field.setPadding(app.dp(14), app.dp(12), app.dp(14), app.dp(12));
      field.setMinHeight(app.dp(48));
      field.setBackground(frame(false));
      field.setOnFocusChangeListener((v, on) -> v.setBackground(frame(on)));
      if (lines) {
        field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        field.setGravity(Gravity.TOP | Gravity.START);
      } else field.setInputType(InputType.TYPE_CLASS_TEXT);
      field.addTextChangedListener(new TextWatcher() {
        public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
        public void onTextChanged(CharSequence s, int a, int b, int c) {}
        public void afterTextChanged(Editable s) { if (!quiet) act(Words.this.getId(), 'W', ++turn, 0, bytes(s.toString())); }
      });
      addView(field, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    void show(String[] f) { // id, disabled, width, turn, rows, label, type, hint, text, suggestions...
      if (!f[7].equals(type)) {
        type = f[7];
        int as = InputType.TYPE_CLASS_TEXT;
        if (type.equals("password")) as |= InputType.TYPE_TEXT_VARIATION_PASSWORD;
        else if (type.equals("email")) as |= InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS;
        else if (type.equals("url")) as |= InputType.TYPE_TEXT_VARIATION_URI;
        else if (type.equals("tel")) as = InputType.TYPE_CLASS_PHONE;
        else if (type.equals("number")) as = InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_SIGNED | InputType.TYPE_NUMBER_FLAG_DECIMAL;
        field.setInputType(as);
        boolean ask = type.equals("date") || type.equals("time");
        if (ask) {
          field.setInputType(InputType.TYPE_NULL);
          field.setFocusable(false);
          field.setOnClickListener(v -> ask());
        }
        Drawable sign = app.icon(type.equals("date") ? "calendar" : type.equals("time") ? "clock" : type.equals("search") ? "search" : "", 20, app.soft());
        field.setCompoundDrawablePadding(app.dp(10));
        field.setCompoundDrawablesRelativeWithIntrinsicBounds(ask ? null : sign, null, ask ? sign : null, null);
        if (type.equals("search")) field.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_SEARCH);
        field.setTypeface(Typeface.DEFAULT); // a password has other letters otherwise
      }
      if (f[0].charAt(0) == 'A') field.setLines(number(f, 5));
      if (fresh) turn = number(f, 4);
      fresh = false;
      name(f[6], field);
      field.setHint(f[8]);
      field.setEnabled(f[2].equals("0"));
      field.setAlpha(f[2].equals("0") ? 1 : 0.5f);
      if (number(f, 4) == turn) offer(Arrays.copyOfRange(f, 10, f.length));
      if (number(f, 4) != turn || f[9].contentEquals(field.getText())) return;
      quiet = true;
      field.setText(f[9]);
      field.setSelection(field.length());
      quiet = false;
    }
  }

  static class Check extends CheckBox {
    int turn;
    boolean quiet, fresh = true;

    Check(Main app) {
      super(app);
      setSaveEnabled(false);
      setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      setTextColor(app.ink());
      setMinHeight(app.dp(48));
      setPadding(app.dp(8), 0, 0, 0);
      setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_checked}, {}}, new int[]{app.main(), app.soft()}));
      setOnCheckedChangeListener((v, on) -> { if (!quiet) act(getId(), 'C', ++turn, on ? 1 : 0, null); });
    }

    void show(String[] f) { // id, disabled, turn, checked, label
      words(this, f[5]);
      setEnabled(f[2].equals("0"));
      setAlpha(f[2].equals("0") ? 1 : 0.5f);
      if (fresh) turn = number(f, 3);
      fresh = false;
      if (number(f, 3) != turn) return;
      quiet = true;
      setChecked(f[4].equals("1"));
      quiet = false;
    }
  }

  // switch(label: "News", bind: news)
  static class Flip extends Switch {
    int turn;
    boolean quiet, fresh = true;

    Flip(Main app) {
      super(app);
      setSaveEnabled(false);
      setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      setTextColor(app.ink());
      setMinHeight(app.dp(48));
      setShowText(false);
      setSplitTrack(false);
      GradientDrawable off = app.round(app.dark ? app.lines() : 0xFFC3CDCA, 15), on = app.round(app.main(), 15), knob = app.round(0xFFFFFFFF, 12), open = app.round(on(app.main()), 12);
      StateListDrawable track = new StateListDrawable(), thumb = new StateListDrawable();
      for (GradientDrawable d : new GradientDrawable[]{off, on}) d.setSize(app.dp(50), app.dp(30));
      for (GradientDrawable d : new GradientDrawable[]{knob, open}) d.setSize(app.dp(24), app.dp(24));
      int[] checked = {android.R.attr.state_checked};
      track.addState(checked, on);
      track.addState(new int[0], off);
      thumb.addState(checked, open);
      thumb.addState(new int[0], knob);
      setTrackTintList(null);
      setThumbTintList(null);
      setTrackDrawable(track);
      LayerDrawable small = new LayerDrawable(new Drawable[]{thumb}); // an InsetDrawable would also make the track smaller
      small.setLayerInset(0, app.dp(3), app.dp(3), app.dp(3), app.dp(3));
      setThumbDrawable(small);
      setSwitchMinWidth(app.dp(50));
      setBackground(null);
      setOnCheckedChangeListener((v, now) -> { if (!quiet) act(getId(), 'C', ++turn, now ? 1 : 0, null); });
    }

    void show(String[] f) { // id, disabled, turn, checked, label
      words(this, f[5]);
      setEnabled(f[2].equals("0"));
      setAlpha(f[2].equals("0") ? 1 : 0.5f);
      if (fresh) turn = number(f, 3);
      if (number(f, 3) == turn) {
        quiet = true;
        setChecked(f[4].equals("1"));
        if (fresh) jumpDrawablesToCurrentState();
        quiet = false;
      }
      fresh = false;
    }
  }

  // One of several: a field that opens the choice list of Android.
  static class Pick extends Field {
    final TextView field;
    String[] options = {};
    int at = -1;

    Pick(Main app) {
      super(app);
      field = new Button(app, null, 0);
      field.setId(View.generateViewId());
      field.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      field.setTextColor(app.ink());
      field.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
      field.setPadding(app.dp(14), app.dp(12), app.dp(14), app.dp(12));
      field.setMinHeight(app.dp(48));
      field.setBackground(new RippleDrawable(ColorStateList.valueOf(app.touch()), frame(false), null));
      field.setCompoundDrawablesRelativeWithIntrinsicBounds(null, null, new Arrow(app), null);
      field.setClickable(true);
      field.setFocusable(true);
      field.setOnClickListener(v -> new AlertDialog.Builder(app).setTitle(label.length() > 0 ? label.getText() : null).setSingleChoiceItems(options, at, (d, i) -> {
        at = i;
        field.setText(options[i]);
        act(getId(), 'P', ++turn, i, null);
        d.dismiss();
      }).show());
      addView(field, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    void show(String[] f) { // id, disabled, width, turn, at, label, options...
      if (fresh) turn = number(f, 4);
      fresh = false;
      name(f[6], field);
      field.setEnabled(f[2].equals("0"));
      field.setAlpha(f[2].equals("0") ? 1 : 0.5f);
      options = Arrays.copyOfRange(f, 7, f.length);
      if (number(f, 4) != turn) return;
      at = number(f, 5);
      words(field, at < 0 ? "" : options[at]);
      field.setContentDescription(label.getText() + " " + field.getText());
    }
  }

  // The small arrow of a choice.
  static class Arrow extends Drawable {
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    final int size;
    Arrow(Main app) {
      size = app.dp(20);
      paint.setColor(app.ink());
      paint.setStyle(Paint.Style.STROKE);
      paint.setStrokeWidth(app.dp(2));
      paint.setStrokeCap(Paint.Cap.ROUND);
    }
    public void draw(Canvas c) {
      float x = getBounds().left, y = getBounds().top, n = size / 20f;
      c.drawLine(x + 5 * n, y + 8 * n, x + 10 * n, y + 13 * n, paint);
      c.drawLine(x + 10 * n, y + 13 * n, x + 15 * n, y + 8 * n, paint);
    }
    public int getIntrinsicWidth() { return size; }
    public int getIntrinsicHeight() { return size; }
    public void setAlpha(int a) { paint.setAlpha(a); }
    public void setColorFilter(ColorFilter f) { paint.setColorFilter(f); }
    public int getOpacity() { return PixelFormat.TRANSLUCENT; }
  }

  // A row of a list, with the title of its group above it when a new group starts.
  static class Line extends LinearLayout {
    final TextView group;
    final Entry entry;
    Line(Main app) {
      super(app);
      setOrientation(VERTICAL);
      group = groupTitle(app);
      group.setClickable(true); // it opens nothing
      group.setAccessibilityHeading(true);
      entry = new Entry(app);
      addView(group, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
      addView(entry, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }
  }

  static TextView groupTitle(Main app) {
    TextView t = app.plain("", 13, app.soft(), true);
    t.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
    t.setBackgroundColor(app.quiet());
    t.setPadding(app.dp(14), app.dp(8), app.dp(14), app.dp(8));
    t.setSingleLine();
    t.setEllipsize(android.text.TextUtils.TruncateAt.END);
    return t;
  }

  // The title of the first group stays at the top, and the next one pushes it away.
  static class Groups extends ListView {
    final Rows of;
    final TextView top;
    Groups(Main app, Rows of) {
      super(app);
      this.of = of;
      top = groupTitle(app);
    }
    // letters: true. The letters stand at the end of the rows, and a finger on them jumps.
    final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
    boolean right() { return getLayoutDirection() != LAYOUT_RTL; }
    boolean onLetters(float x) { return of.letters.length > 1 && (right() ? x > getWidth() - of.app.dp(32) : x < of.app.dp(32)); }
    float high() { return Math.min(getHeight() / (float)of.letters.length, of.app.dp(28)); } // of one letter. A few of them stay together at the top
    void jump(float y) {
      int at = Math.max(0, Math.min(of.letters.length - 1, (int)(y / Math.max(1, high()))));
      setSelection(of.starts[at]);
      if (at != of.letter) performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK);
      of.letter = at;
      invalidate();
    }
    void letters(Canvas c) {
      int n = of.letters.length, each = Math.max(1, (int)Math.ceil(n * of.app.dp(15) / (float)Math.max(1, getHeight()))); // a low list shows each second or third one
      float high = high(), x = right() ? getWidth() - of.app.dp(13) : of.app.dp(13);
      ink.setTextAlign(Paint.Align.CENTER);
      ink.setTextSize(of.app.dp(11));
      ink.setTypeface(medium());
      for (int i = 0; i < n; i += each) {
        ink.setColor(i == of.letter ? of.app.main() : of.app.soft());
        c.drawText(of.letters[i], x, high * (i + 0.5f * each) - (ink.ascent() + ink.descent()) / 2, ink);
      }
    }
    @Override protected void dispatchDraw(Canvas c) {
      super.dispatchDraw(c);
      if (of.letters.length > 1) letters(c);
      if ((of.looks & 4) == 0 || getChildCount() == 0) return;
      int wide = getWidth() - getPaddingLeft() - getPaddingRight(), y = getPaddingTop();
      if (getChildAt(0).getTop() >= y) return; // it stands there itself
      words(top, of.groupOf(getFirstVisiblePosition()));
      top.measure(MeasureSpec.makeMeasureSpec(wide, MeasureSpec.EXACTLY), MeasureSpec.UNSPECIFIED);
      top.setLayoutDirection(getLayoutDirection());
      top.layout(0, 0, wide, top.getMeasuredHeight());
      for (int i = 1; i < getChildCount(); i++) {
        View v = getChildAt(i);
        if (!(v instanceof Line) || ((Line)v).group.getVisibility() != VISIBLE) continue;
        y = Math.min(y, v.getTop() - top.getHeight());
        break;
      }
      c.save();
      c.clipRect(getPaddingLeft(), getPaddingTop(), getWidth() - getPaddingRight(), getHeight());
      c.translate(getPaddingLeft(), y);
      top.draw(c);
      c.restore();
    }
  }

  // The program sends only the rows around those that can be seen, so a list can be very long.
  static class Rows extends Field {
    final ListView list;
    String[] rows = {}, letters = {};
    int[] starts = {}; // the first row of each letter
    int letter = -1; // under the finger
    boolean jumps;
    int each = 1, looks; // each: texts of one row
    final TextView nothing;
    int count, from, chosen = -1, first, last = 40;
    boolean fills = true, opens;

    final BaseAdapter adapter = new BaseAdapter() {
      public int getCount() { return count; }
      public Object getItem(int i) { return null; }
      public long getItemId(int i) { return i; }
      public View getView(int i, View old, ViewGroup parent) {
        Line l = old == null ? new Line(app) : (Line)old;
        Entry t = l.entry;
        l.animate().cancel();
        l.setAlpha(1);
        l.setTranslationX(0);
        l.setTranslationY(0);
        int k = (i - from) * each;
        boolean here = i >= from && k >= 0 && k + each <= rows.length;
        t.show(here ? rows[k] : "", here && (looks & 1) != 0 ? rows[k + 1] : "", here && (looks & 2) != 0 ? rows[k + 1 + (looks & 1)] : "", "", false);
        boolean starts = here && (looks & 4) != 0 && (i == 0 || i > from && !groupOf(i).equals(groupOf(i - 1)));
        l.group.setVisibility(starts ? VISIBLE : GONE);
        if (starts) words(l.group, groupOf(i));
        t.setMinimumHeight(app.dp((looks & 1) != 0 ? 64 : 52));
        t.setPaddingRelative(app.dp(14), app.dp(6), app.dp(letters.length > 1 ? 30 : 14), app.dp(6));
        t.setActivated(i == chosen);
        t.setBackgroundColor(i == chosen ? app.tint() : 0);
        if ((looks & 8) != 0) l.setAccessibilityDelegate(new View.AccessibilityDelegate() { // for who cannot swipe
          @Override public void onInitializeAccessibilityNodeInfo(View of, android.view.accessibility.AccessibilityNodeInfo info) {
            super.onInitializeAccessibilityNodeInfo(of, info);
            info.addAction(android.view.accessibility.AccessibilityNodeInfo.AccessibilityAction.ACTION_DISMISS);
          }
          @Override public boolean performAccessibilityAction(View of, int what, Bundle more) {
            if (what != android.view.accessibility.AccessibilityNodeInfo.ACTION_DISMISS) return super.performAccessibilityAction(of, what, more);
            swiped(l, i);
            return true;
          }
        });
        return l;
      }
    };

    String[] lettersOf = {};
    void swiped(Line l, int i) { act(getId(), 'D', i, 0, bytes(l.entry.title.getText().toString())); }

    // onSwipe: a finger moves a row to the side. Beyond a third of it, the program is told.
    Line held;
    int heldAt;
    float startX, startY;
    boolean slides;
    boolean swipe(MotionEvent e) {
      int what = e.getActionMasked();
      if (what == MotionEvent.ACTION_DOWN) {
        startX = e.getX();
        startY = e.getY();
        slides = false;
        heldAt = list.pointToPosition((int)startX, (int)startY);
        View v = heldAt < 0 ? null : list.getChildAt(heldAt - list.getFirstVisiblePosition());
        held = v instanceof Line ? (Line)v : null;
        return false;
      }
      if (held == null) return false;
      float far = e.getX() - startX, slop = android.view.ViewConfiguration.get(app).getScaledTouchSlop();
      if (what == MotionEvent.ACTION_MOVE && !slides) {
        if (Math.abs(e.getY() - startY) > slop) held = null;
        else if (Math.abs(far) > slop) {
          slides = true;
          list.getParent().requestDisallowInterceptTouchEvent(true);
          MotionEvent stop = MotionEvent.obtain(e);
          stop.setAction(MotionEvent.ACTION_CANCEL);
          list.onTouchEvent(stop); // it is no tap any more
          stop.recycle();
        }
      }
      if (!slides) return false;
      Line l = held;
      if (what == MotionEvent.ACTION_MOVE) {
        l.setTranslationX(far);
        l.setAlpha(1 - Math.min(0.7f, Math.abs(far) / Math.max(1, l.getWidth())));
      } else if (what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL) {
        held = null;
        if (what == MotionEvent.ACTION_UP && Math.abs(far) > l.getWidth() / 3f) swiped(l, heldAt);
        l.animate().translationX(0).alpha(1).setStartDelay(what == MotionEvent.ACTION_UP ? 150 : 0).setDuration(180).start();
      }
      return true;
    }

    String groupOf(int i) {
      int k = (i - from + 1) * each - 1;
      return i >= from && (looks & 4) != 0 && k < rows.length ? rows[k] : "";
    }

    // The rows that can be seen, by their text. A second one with the same text gets a number.
    HashMap<String, View> seen() {
      HashMap<String, View> all = new HashMap<>();
      for (int i = 0; i < list.getChildCount(); i++) {
        String text = ((Line)list.getChildAt(i)).entry.title.getText().toString(), key = text;
        for (int n = 2; all.containsKey(key); n++) key = text + "\u001f" + n;
        all.put(key, list.getChildAt(i));
      }
      return all;
    }

    // Rows that stay move to their new place, new ones come in from the side, and what is gone goes out.
    void slide(HashMap<String, View> before) {
      HashMap<String, Integer> tops = new HashMap<>();
      HashMap<String, Bitmap> gone = new HashMap<>();
      HashSet<String> will = new HashSet<>();
      for (int i = 0; i + each <= rows.length; i += each) {
        String key = rows[i];
        for (int n = 2; !will.add(key); n++) key = rows[i] + "\u001f" + n;
      }
      for (String key : before.keySet()) {
        View v = before.get(key);
        tops.put(key, v.getTop());
        if (will.contains(key) || v.getWidth() == 0) continue;
        Bitmap b = Bitmap.createBitmap(v.getWidth(), v.getHeight(), Bitmap.Config.ARGB_8888);
        v.draw(new Canvas(b));
        gone.put(key, b);
      }
      if (gone.size() == before.size()) return; // another list
      int left = list.getPaddingLeft();
      for (String key : gone.keySet()) {
        BitmapDrawable d = new BitmapDrawable(getResources(), gone.get(key));
        int y = tops.get(key), w = gone.get(key).getWidth(), h = gone.get(key).getHeight(), way = getLayoutDirection() == LAYOUT_RTL ? w : -w;
        d.setBounds(left, y, left + w, y + h);
        list.getOverlay().add(d);
        ValueAnimator out = ValueAnimator.ofFloat(0, 1).setDuration(180);
        out.addUpdateListener(a -> {
          float part = (float)a.getAnimatedValue();
          int x = left + Math.round(way * part * 0.4f);
          d.setBounds(x, y, x + w, y + h);
          d.setAlpha(Math.round(255 * (1 - part)));
        });
        out.addListener(new AnimatorListenerAdapter() { @Override public void onAnimationEnd(Animator a) { list.getOverlay().remove(d); } });
        out.start();
      }
      list.getViewTreeObserver().addOnPreDrawListener(new ViewTreeObserver.OnPreDrawListener() {
        public boolean onPreDraw() {
          list.getViewTreeObserver().removeOnPreDrawListener(this);
          HashMap<String, View> after = seen();
          for (String key : after.keySet()) {
            View v = after.get(key);
            Integer from = tops.get(key);
            if (from != null && from == v.getTop()) continue;
            if (from != null) v.setTranslationY(from - v.getTop());
            else {
              v.setAlpha(0);
              v.setTranslationX((getLayoutDirection() == LAYOUT_RTL ? -1 : 1) * app.dp(40));
            }
            v.animate().translationX(0).translationY(0).alpha(1).setDuration(220).start();
          }
          return true;
        }
      });
    }

    Rows(Main app) {
      super(app);
      list = new Groups(app, this);
      list.setId(View.generateViewId());
      list.setSaveEnabled(false);
      list.setBackground(frame(false));
      list.setClipToOutline(true);
      int edge = app.dp(1);
      list.setPadding(edge, edge, edge, edge);
      list.setDivider(new ColorDrawable(app.lines()));
      list.setDividerHeight(Math.max(1, app.dp(1)));
      list.setAdapter(adapter);
      list.setOnItemClickListener((l, v, i, x) -> { if (opens) act(getId(), 'R', i, 0, bytes(((Line)v).entry.title.getText().toString())); });
      list.setOnTouchListener((v, e) -> { // the finger moves the list and not the whole screen, when the list has more rows
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN && (list.canScrollVertically(1) || list.canScrollVertically(-1))) list.getParent().requestDisallowInterceptTouchEvent(true);
        int what = e.getActionMasked();
        if (what == MotionEvent.ACTION_DOWN) jumps = ((Groups)list).onLetters(e.getX());
        if (jumps) {
          list.getParent().requestDisallowInterceptTouchEvent(true);
          if (what == MotionEvent.ACTION_DOWN || what == MotionEvent.ACTION_MOVE) ((Groups)list).jump(e.getY());
          else {
            letter = -1;
            list.invalidate();
          }
          return true;
        }
        return (looks & 8) != 0 && swipe(e);
      });
      list.setOnScrollListener(new AbsListView.OnScrollListener() {
        public void onScrollStateChanged(AbsListView l, int state) {}
        public void onScroll(AbsListView l, int top, int seen, int all) {
          app.listMoved(Rows.this);
          if (seen == 0 || Math.abs(top - first) < 15 && Math.abs(top + seen - last) < 15) return;
          first = top;
          last = top + seen;
          act(getId(), 'S', first, last, null);
        }
      });
      nothing = app.plain("", 15, app.soft(), false);
      nothing.setBackground(frame(false));
      nothing.setPadding(app.dp(24), app.dp(24), app.dp(24), app.dp(24));
      addView(list, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
      addView(nothing, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
    }

    void show(String[] f) { // id, width, height, opens, count, chosen, from, looks, label, empty, letters, rows...
      int height = number(f, 3), before = count, was = chosen;
      fills = height == 0;
      setMinimumHeight(app.dp(fills ? 220 : height * 4));
      opens = f[4].equals("1");
      count = number(f, 5);
      chosen = number(f, 6);
      from = number(f, 7);
      looks = number(f, 8);
      each = 1 + (looks & 1) + (looks >> 1 & 1) + (looks >> 2 & 1);
      name(f[9], list);
      words(nothing, f[10].isEmpty() ? "Nothing here yet" : f[10]);
      nothing.setVisibility(count == 0 ? VISIBLE : GONE);
      list.setVisibility(count == 0 ? GONE : VISIBLE);
      if (!opens) list.setSelector(android.R.color.transparent);
      String[] now = Arrays.copyOfRange(f, 12, f.length), all = f[11].isEmpty() ? new String[0] : f[11].split("\n"); // "A12": the first row with A is the one with number 12
      boolean same = Arrays.equals(all, lettersOf);
      if (!same) {
        lettersOf = all;
        ArrayList<String> names = new ArrayList<>();
        ArrayList<Integer> places = new ArrayList<>();
        for (String one : all) {
          int end = one.offsetByCodePoints(0, 1);
          String name = one.substring(0, end).toUpperCase();
          if (!names.isEmpty() && names.get(names.size() - 1).equals(name)) continue; // a and A
          names.add(name);
          places.add(Integer.parseInt(one.substring(end)));
        }
        letters = names.toArray(new String[0]);
        starts = new int[places.size()];
        for (int i = 0; i < starts.length; i++) starts[i] = places.get(i);
      }
      if (same && count == before && chosen == was && Arrays.equals(now, rows)) return;
      HashMap<String, View> shown = count != before && count > 0 && before > 0 && list.isShown() && moving() ? seen() : null;
      rows = now;
      if (shown != null) slide(shown);
      adapter.notifyDataSetChanged();
    }
  }

  static void words(TextView v, String text) { if (!text.contentEquals(v.getText())) v.setText(text); }

  GradientDrawable round(int color, int corner) {
    GradientDrawable d = new GradientDrawable();
    d.setColor(color);
    d.setCornerRadius(dp(corner));
    return d;
  }
}
