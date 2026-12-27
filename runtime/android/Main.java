// The part of an Asaan app that shows real Android views. The program itself is in libapp.so, see window_android.h.
package asaan.app;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.AlertDialog;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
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
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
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
import android.widget.ListView;
import android.widget.ProgressBar;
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
  static native void start(String folder);
  static native void act(int id, char what, int a, int b, byte[] text); // see an_pane_tap
  static void tap(int id) { act(id, 'T', 0, 0, null); } // 0: back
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
      else if (kind == 'N' || kind == 'R' || kind == 'C') Later.told(kind, rest.split("\u001f", -1));
      else if (kind == 'S') {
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
      } else if (kind == 'X') System.exit(1);
    });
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
        if (may()) show(app, f[1], f[2], f[3]);
        else if (asked) waiting.add(() -> show(app, f[1], f[2], f[3]));
      } else if (kind == 'C') {
        all(app).edit().remove(f[1]).apply();
        app.getSystemService(NotificationManager.class).cancel(f[1], 1);
        check(app);
      } else { // when, every, name, title, text
        long when = Long.parseLong(f[0]), at = when, now = System.currentTimeMillis();
        if (at <= now && !f[1].equals("-")) at = next(when, f[1].charAt(0), now);
        all(app).edit().putString(f[2], at + "\u001f" + when + "\u001f" + f[1] + "\u001f" + f[3] + "\u001f" + f[4]).apply();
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
        show(c, one.getKey(), f[3], f[4]);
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

    static void show(Context c, String name, String title, String text) {
      NotificationManager to = c.getSystemService(NotificationManager.class);
      to.createNotificationChannel(new NotificationChannel("asaan", "Notifications", NotificationManager.IMPORTANCE_HIGH));
      Intent open = c.getPackageManager().getLaunchIntentForPackage(c.getPackageName());
      Notification.Builder n = new Notification.Builder(c, "asaan").setContentTitle(title).setAutoCancel(true).setShowWhen(true)
        .setSmallIcon(c.getResources().getIdentifier("bell", "drawable", c.getPackageName()))
        .setColor(c.getColor(c.getResources().getIdentifier("brand", "color", c.getPackageName())))
        .setContentIntent(PendingIntent.getActivity(c, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
      if (!text.isEmpty()) n.setContentText(text).setStyle(new Notification.BigTextStyle().bigText(text));
      if (name.isEmpty()) to.notify(count++, n.build());
      else to.notify(name, 1, n.build()); // takes the place of the one with the same name
    }
  }

  static final int CUTOUT = Build.VERSION.SDK_INT >= 30 ? 3 : Build.VERSION.SDK_INT >= 28 ? 1 : 0; // use the space beside the camera: always, or on the short edges

  // ---------- The look, as approved: no shadows, thin plain lines ----------

  static int light = 0x0A5C4C, night = 0x6FDCC0; // the main color of the app
  int main() { return 0xFF000000 | (dark ? night : light); }
  int ink() { return dark ? 0xFFEEF2F1 : 0xFF14191A; }
  int soft() { return dark ? 0xFFAAB5B2 : 0xFF4B5654; }
  int paper() { return dark ? 0xFF101413 : 0xFFFFFFFF; }
  int quiet() { return dark ? 0xFF1B2220 : 0xFFF4F6F5; }
  int lines() { return dark ? 0xFF2C3532 : 0xFFDFE5E3; }
  int bad() { return dark ? 0xFFFFB3AA : 0xFF8F1D14; }
  int tint() { return mix(main(), paper(), 0.14f); }
  int touch() { return ink() & 0xFFFFFF | 0x1F000000; }

  static int mix(int a, int b, float part) {
    int r = 0xFF;
    for (int s = 16; s >= 0; s -= 8) r = r << 8 | Math.round((a >> s & 255) * part + (b >> s & 255) * (1 - part));
    return r;
  }

  static int on(int face) { return Color.luminance(face) > 0.179 ? face == 0xFF6FDCC0 ? 0xFF06231C : 0xFF14191A : 0xFFFFFFFF; }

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
    if (!started) {
      started = true;
      System.loadLibrary("app");
      start(getFilesDir().getPath());
      Later.check(Later.app); // a phone forgets them when the app was stopped by force
    }
  }

  @Override public void onRequestPermissionsResult(int code, String[] names, int[] answers) {
    if (answers.length > 0) Later.answered(answers[0] == PackageManager.PERMISSION_GRANTED);
  }

  @Override protected void onDestroy() {
    if (now == this) now = null;
    super.onDestroy();
  }

  @Override public void onConfigurationChanged(Configuration c) {
    super.onConfigurationChanged(c);
    if (last != null) show(last);
  }

  @Override public void onBackPressed() {
    if (canGoBack) tap(0);
    else moveTaskToBack(true); // the app stays as it is
  }

  // The bar with the title and the way back, and below it the place for the screens.
  void build() {
    screens.clear();
    views.clear();
    all = new LinearLayout(this);
    all.setOrientation(LinearLayout.VERTICAL);
    all.setBackgroundColor(paper());
    LinearLayout bar = new LinearLayout(this);
    bar.setGravity(Gravity.CENTER_VERTICAL);
    back = new ImageView(this);
    back.setScaleType(ImageView.ScaleType.CENTER);
    back.setImageDrawable(icon(getResources().getConfiguration().getLayoutDirection() == View.LAYOUT_DIRECTION_RTL ? "arrow" : "back", 24, ink()));
    back.setBackground(new RippleDrawable(ColorStateList.valueOf(touch()), null, null));
    back.setContentDescription("Back");
    back.setOnClickListener(v -> tap(0));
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
    if (inside.getPaddingLeft() != side || inside.getPaddingBottom() != dp(16) + under) inside.setPadding(side, dp(16), side, dp(16) + under);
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

  static int number(String[] f, int i) { return Integer.parseInt(f[i]); }

  void show(String message) {
    parts = message.split("\u001e", -1);
    boolean want = phoneIsDark(getResources().getConfiguration());
    String name = "";
    int id = 0;
    boolean other = false;
    HashSet<Integer> open = new HashSet<>();
    ArrayList<String> own = new ArrayList<>();
    for (String p : parts) {
      if (p.isEmpty()) continue;
      String[] f = p.split("\u001f", -1);
      switch (p.charAt(0)) {
        case 'O': id = number(f, 1); canGoBack = number(f, 2) > 1; break;
        case 'K': open.add(number(f, 1)); break;
        case 'H': name = f[2]; break;
        case 'Y':
          other = light != number(f, 1);
          light = number(f, 1);
          night = number(f, 2);
          break;
        case 'Z': if (number(f, 1) >= 0) want = number(f, 1) == 1; break;
        default: own.add(p);
      }
    }
    if (want != dark || other) { // all colors are different: made again
      dark = want;
      build();
    }
    title.setText(name);
    title.setPadding(dp(canGoBack ? 0 : 16), 0, dp(16), 0);
    back.setVisibility(canGoBack ? View.VISIBLE : View.GONE);
    ScrollView view = screens.get(id);
    if (view == null) {
      view = new ScrollView(this);
      view.setFillViewport(true);
      view.setDefaultFocusHighlightEnabled(false); // with a keyboard, Android makes the whole screen grey otherwise
      LinearLayout inside = box(false);
      view.addView(inside);
      edges(view);
      screens.put(id, view);
      views.put(id, new HashMap<>());
    }
    screens.keySet().retainAll(open);
    views.keySet().retainAll(open);
    parts = own.toArray(new String[0]);
    at = 0;
    old = views.get(id);
    used = new HashSet<>();
    coming = new HashSet<>();
    for (String p : parts) if (p.charAt(0) != 'E' && p.charAt(0) != 'J') coming.add(number(p.split("\u001f", 3), 1));
    top = view;
    barTabs = null;
    fill((LinearLayout)view.getChildAt(0), 3, false);
    showBar();
    old.keySet().retainAll(used);
    if (place.getChildAt(0) != view) { // each screen keeps how far it was scrolled
      hideKeyboard(); // it was for a field of the other screen
      place.removeAllViews();
      place.addView(view);
      setTitle(name);
    }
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
      } else if (kind == 'Q') {
        LinearLayout b = fresh ? box(false) : (LinearLayout)v;
        ArrayList<String[]> outer = tabs, own = tabs = new ArrayList<>();
        boolean atBottom = f[2].equals("1");
        if (!atBottom && fresh) b.addView(new Strip(this)); // its titles, above the open one
        LinearLayout inside = fresh ? box(false) : (LinearLayout)b.getChildAt(b.getChildCount() - 1);
        if (fresh) b.addView(inside, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        fill(inside, 3, false);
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
        b.setPadding(0, dp(120), 0, 0);
        if (f[2].equals("1")) {
          b.addView(plain("This could not open", 18, ink(), true));
          TextView why = plain(f[3], 15, soft(), false);
          why.setPadding(0, dp(8), 0, dp(20));
          b.addView(why);
          Button again = pill();
          dress(again, 1, false, -1, -1, "");
          again.setText("Try again");
          again.setOnClickListener(x -> tap(-1));
          b.addView(again, ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        } else {
          ProgressBar p = new ProgressBar(this);
          p.setIndeterminateTintList(ColorStateList.valueOf(main()));
          p.setContentDescription("Loading");
          b.addView(p, dp(40), dp(40));
        }
        v = b;
      } else if (kind == 'T') {
        TextView t = fresh ? new TextView(this) : (TextView)v;
        int level = number(f, 2), color = number(f, 4), behind = number(f, 5);
        width = number(f, 3);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, level == 0 ? 16 : level == 1 ? 28 : level == 2 ? 22 : 17);
        if (level > 0) t.setTypeface(medium());
        t.setAccessibilityHeading(level > 0);
        t.setTextColor(color < 0 ? ink() : color | 0xFF000000);
        if (behind >= 0) t.setBackgroundColor(behind | 0xFF000000);
        words(t, f[6]);
        v = t;
      } else if (kind == 'B') {
        Button b = fresh ? pill() : (Button)v;
        if (fresh) b.setOnClickListener(x -> tap(id));
        width = number(f, 4);
        dress(b, number(f, 2), f[3].equals("1"), number(f, 5), number(f, 6), f[8]);
        words(b, f[7]);
        v = b;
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

  Button pill() {
    Button b = new Button(this, null, 0);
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

  InputStream open(String name) throws IOException { return name.startsWith("#") ? getAssets().open(name.substring(1)) : new FileInputStream(name.startsWith("/") ? name : getFilesDir() + "/" + name); }

  void picture(String name, int most, Got then) {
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
        try (InputStream in = open(name)) { b = BitmapFactory.decodeStream(in, null, o); }
        int turn = 0;
        try (InputStream in = open(name)) {
          int way = new ExifInterface(in).getAttributeInt(ExifInterface.TAG_ORIENTATION, 1);
          turn = way == 3 ? 180 : way == 6 ? 90 : way == 8 ? 270 : 0;
        } catch (Exception e) { }
        if (b != null && turn != 0) {
          Matrix m = new Matrix();
          m.postRotate(turn);
          b = Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true);
        }
      } catch (IOException | RuntimeException | OutOfMemoryError e) { }
      final Bitmap done = b;
      if (done != null) pictures.put(key, done);
      screen.post(() -> then.got(done));
    });
  }

  static class Photo extends ImageView {
    final Main app;
    String now;
    Photo(Main app) {
      super(app);
      this.app = app;
      setAdjustViewBounds(true);
      setScaleType(ScaleType.CENTER_CROP);
      setBackground(app.round(app.quiet(), 16));
      setClipToOutline(true);
      setMinimumHeight(app.dp(48));
    }
    void show(String name, String label) {
      setContentDescription(label);
      setImportantForAccessibility(label.isEmpty() ? IMPORTANT_FOR_ACCESSIBILITY_NO : IMPORTANT_FOR_ACCESSIBILITY_YES);
      if (name.equals(now)) return;
      now = name;
      if (name.isEmpty()) setImageDrawable(null);
      else app.picture(name, app.getResources().getDisplayMetrics().widthPixels, b -> { if (name.equals(now)) setImageBitmap(b); });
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

  void lay(View v, char kind, int width, boolean row, int before) {
    int wrap = ViewGroup.LayoutParams.WRAP_CONTENT, wide = row ? wrap : ViewGroup.LayoutParams.MATCH_PARENT, high = wrap;
    float share = 0;
    if (kind == 'D') {
      high = row ? ViewGroup.LayoutParams.MATCH_PARENT : Math.max(1, dp(1));
      if (row) wide = Math.max(1, dp(1));
    } else if (width > 0) wide = dp(width * 4);
    else if (row && (kind == 'C' || kind == 'F' || kind == 'N' || kind == 'Q' || kind == 'W' || kind == 'I' || kind == 'A' || kind == 'P' || kind == 'L' || kind == 'T' && ((TextView)v).getPaint().measureText(((TextView)v).getText().toString()) > dp(160))) { // a long text leaves space for the others
      wide = 0;
      share = 1;
    }
    if (kind == 'L' && !row && ((Rows)v).fills) { // the space that is left on the screen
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

    void show(String[] f) { // id, disabled, width, turn, rows, label, type, hint, text
      if (!f[7].equals(type)) {
        type = f[7];
        int as = InputType.TYPE_CLASS_TEXT;
        if (type.equals("password")) as |= InputType.TYPE_TEXT_VARIATION_PASSWORD;
        else if (type.equals("email")) as |= InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS;
        else if (type.equals("url")) as |= InputType.TYPE_TEXT_VARIATION_URI;
        else if (type.equals("tel")) as = InputType.TYPE_CLASS_PHONE;
        else if (type.equals("number")) as = InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_SIGNED | InputType.TYPE_NUMBER_FLAG_DECIMAL;
        field.setInputType(as);
        field.setTypeface(Typeface.DEFAULT); // a password has other letters otherwise
      }
      if (f[0].charAt(0) == 'A') field.setLines(number(f, 5));
      if (fresh) turn = number(f, 4);
      fresh = false;
      name(f[6], field);
      field.setHint(f[8]);
      field.setEnabled(f[2].equals("0"));
      field.setAlpha(f[2].equals("0") ? 1 : 0.5f);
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

  // The program sends only the rows around those that can be seen, so a list can be very long.
  static class Rows extends Field {
    final ListView list;
    String[] rows = {};
    int each = 1, looks; // each: texts of one row
    final TextView nothing;
    int count, from, chosen = -1, first, last = 40;
    boolean fills = true, opens;

    final BaseAdapter adapter = new BaseAdapter() {
      public int getCount() { return count; }
      public Object getItem(int i) { return null; }
      public long getItemId(int i) { return i; }
      public View getView(int i, View old, ViewGroup parent) {
        Entry t = old == null ? new Entry(app) : (Entry)old;
        int k = (i - from) * each;
        boolean here = i >= from && k + each <= rows.length;
        t.show(here ? rows[k] : "", here && (looks & 1) != 0 ? rows[k + 1] : "", here && (looks & 2) != 0 ? rows[k + each - 1] : "", "", false);
        t.setMinimumHeight(app.dp((looks & 1) != 0 ? 64 : 52));
        t.setPadding(app.dp(14), app.dp(6), app.dp(14), app.dp(6));
        t.setActivated(i == chosen);
        t.setBackgroundColor(i == chosen ? app.tint() : 0);
        return t;
      }
    };

    Rows(Main app) {
      super(app);
      list = new ListView(app);
      list.setId(View.generateViewId());
      list.setSaveEnabled(false);
      list.setBackground(frame(false));
      list.setClipToOutline(true);
      int edge = app.dp(1);
      list.setPadding(edge, edge, edge, edge);
      list.setDivider(new ColorDrawable(app.lines()));
      list.setDividerHeight(Math.max(1, app.dp(1)));
      list.setAdapter(adapter);
      list.setOnItemClickListener((l, v, i, x) -> { if (opens) act(getId(), 'R', i, 0, bytes(((Entry)v).title.getText().toString())); });
      list.setOnTouchListener((v, e) -> { // the finger moves the list and not the whole screen, when the list has more rows
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN && (list.canScrollVertically(1) || list.canScrollVertically(-1))) list.getParent().requestDisallowInterceptTouchEvent(true);
        return false;
      });
      list.setOnScrollListener(new AbsListView.OnScrollListener() {
        public void onScrollStateChanged(AbsListView l, int state) {}
        public void onScroll(AbsListView l, int top, int seen, int all) {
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

    void show(String[] f) { // id, width, height, opens, count, chosen, from, looks, label, empty, rows...
      int height = number(f, 3), before = count, was = chosen;
      fills = height == 0;
      setMinimumHeight(app.dp(fills ? 220 : height * 4));
      opens = f[4].equals("1");
      count = number(f, 5);
      chosen = number(f, 6);
      from = number(f, 7);
      looks = number(f, 8);
      each = 1 + (looks & 1) + (looks >> 1);
      name(f[9], list);
      words(nothing, f[10].isEmpty() ? "Nothing here yet" : f[10]);
      nothing.setVisibility(count == 0 ? VISIBLE : GONE);
      list.setVisibility(count == 0 ? GONE : VISIBLE);
      if (!opens) list.setSelector(android.R.color.transparent);
      String[] now = Arrays.copyOfRange(f, 11, f.length);
      if (count == before && chosen == was && Arrays.equals(now, rows)) return;
      rows = now;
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
