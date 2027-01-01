// More parts that only a phone has: banner, calendar, timeline, gallery, player, countdown, range, compare and cover.
// Each makes the views of one More. A part of Main.java.
package asaan.app;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.media.MediaPlayer;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewTreeObserver;
import android.view.Window;
import android.view.accessibility.AccessibilityManager;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import java.io.IOException;
import java.time.DateTimeException;
import java.time.DayOfWeek;
import java.time.LocalDate;
import java.time.YearMonth;
import java.time.format.DateTimeFormatter;
import java.time.format.FormatStyle;
import java.time.format.TextStyle;
import java.time.temporal.WeekFields;
import java.util.Locale;

class Extra {
  static final int WRAP = ViewGroup.LayoutParams.WRAP_CONTENT, FULL = ViewGroup.LayoutParams.MATCH_PARENT;

  static LinearLayout.LayoutParams share() { return new LinearLayout.LayoutParams(0, WRAP, 1); }

  static View button(More m, String icon, String says, Runnable then) {
    ImageView v = new ImageView(m.app);
    v.setScaleType(ImageView.ScaleType.CENTER);
    v.setImageDrawable(m.app.icon(icon, 22, m.app.main()));
    v.setBackground(m.pressed(0, 24, 0));
    v.setContentDescription(says);
    v.setEnabled(!m.off);
    v.setOnClickListener(x -> then.run());
    v.setLayoutParams(new LinearLayout.LayoutParams(m.dp(48), m.dp(48)));
    return v;
  }

  // ---------- banner("Your trial ends", text: "3 days left", button: "Renew", onClick: renew) ----------

  static void banner(More m) { // text: the title, label: the text, kind: the button, image: the icon
    LinearLayout all = m.app.box(true), words = m.app.box(false);
    all.setGravity(Gravity.CENTER_VERTICAL);
    all.setPadding(m.dp(16), m.dp(14), m.dp(12), m.dp(14));
    all.setBackground(m.app.round(m.app.tint(), 16));
    if (!m.image.isEmpty()) {
      ImageView i = new ImageView(m.app);
      i.setImageDrawable(m.app.icon(m.image, 24, m.app.main()));
      i.setScaleType(ImageView.ScaleType.CENTER);
      LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(m.dp(24), m.dp(24));
      p.setMarginEnd(m.dp(14));
      all.addView(i, p);
    }
    words.addView(m.say(m.text, 16, m.app.ink(), true), new LinearLayout.LayoutParams(FULL, WRAP));
    if (!m.label.isEmpty()) words.addView(m.say(m.label, 14, m.app.soft(), false), new LinearLayout.LayoutParams(FULL, WRAP));
    all.addView(words, share());
    if (!m.kind.isEmpty()) {
      Main.Pill b = m.app.pill();
      m.app.dress(b, 1, m.off, -1, -1, "");
      b.setText(m.kind);
      b.setOnClickListener(v -> Main.tap(m.getId()));
      LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(WRAP, WRAP);
      p.setMarginStart(m.dp(12));
      all.addView(b, p);
    }
    m.addView(all, new LinearLayout.LayoutParams(FULL, WRAP));
  }

  // ---------- calendar(label: "Day", bind: day, marks: days) ----------

  static LocalDate day(String text) {
    try { return LocalDate.parse(text); } catch (DateTimeException e) { return null; }
  }

  static void calendar(More m) {
    LocalDate chosen = day(m.kind), today = LocalDate.now();
    if (m.month == null || !m.kind.equals(m.monthOf)) m.month = YearMonth.from(chosen == null ? today : chosen);
    m.monthOf = m.kind;
    Locale here = Locale.getDefault();
    m.name(m);
    LinearLayout box = m.app.box(false), top = m.app.box(true);
    GradientDrawable d = m.app.round(m.app.paper(), 16);
    d.setStroke(Math.max(1, m.dp(1)), m.app.lines());
    box.setBackground(d);
    box.setPadding(m.dp(8), m.dp(4), m.dp(8), m.dp(8));
    TextView name = m.app.plain(m.month.getMonth().getDisplayName(TextStyle.FULL_STANDALONE, here) + " " + m.month.getYear(), 16, m.app.ink(), true);
    name.setAccessibilityHeading(true);
    top.setGravity(Gravity.CENTER_VERTICAL);
    top.addView(button(m, "back", "Month before", () -> month(m, -1)));
    top.addView(name, share());
    top.addView(button(m, "arrow", "Next month", () -> month(m, 1)));
    box.addView(top, new LinearLayout.LayoutParams(FULL, WRAP));
    DayOfWeek first = WeekFields.of(here).getFirstDayOfWeek();
    LinearLayout week = m.app.box(true);
    for (int i = 0; i < 7; i++) week.addView(m.app.plain(first.plus(i).getDisplayName(TextStyle.NARROW_STANDALONE, here), 13, m.app.soft(), false), share());
    week.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
    box.addView(week, new LinearLayout.LayoutParams(FULL, WRAP));
    LocalDate at = m.month.atDay(1);
    at = at.minusDays((at.getDayOfWeek().getValue() - first.getValue() + 7) % 7);
    DateTimeFormatter whole = DateTimeFormatter.ofLocalizedDate(FormatStyle.FULL);
    while (!at.isAfter(m.month.atEndOfMonth())) {
      LinearLayout row = m.app.box(true);
      for (int i = 0; i < 7; i++, at = at.plusDays(1)) {
        if (!YearMonth.from(at).equals(m.month)) {
          row.addView(new View(m.app), new LinearLayout.LayoutParams(0, m.dp(44), 1));
          continue;
        }
        final String now = at.toString();
        boolean open = at.equals(chosen), marked = m.has(now);
        int color = open ? Main.on(m.app.main()) : at.equals(today) ? m.app.main() : m.app.ink();
        Day v = new Day(m, String.valueOf(at.getDayOfMonth()), color, open, marked);
        v.setContentDescription(at.format(whole) + (marked ? ", marked" : ""));
        m.choose(v, open, "android.widget.RadioButton");
        v.setOnClickListener(x -> m.pick(now));
        row.addView(v, new LinearLayout.LayoutParams(0, m.dp(44), 1));
      }
      box.addView(row, new LinearLayout.LayoutParams(FULL, WRAP));
    }
    m.addView(box, new LinearLayout.LayoutParams(FULL, WRAP));
  }

  static void month(More m, int by) {
    m.month = m.month.plusMonths(by);
    m.draw();
  }

  static class Day extends View {
    final More of;
    final String text;
    final int color;
    final boolean open, marked;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    Day(More of, String text, int color, boolean open, boolean marked) {
      super(of.app);
      this.of = of;
      this.text = text;
      this.color = color;
      this.open = open;
      this.marked = marked;
    }
    @Override protected void onDraw(Canvas c) {
      float x = getWidth() / 2f, y = getHeight() / 2f;
      if (open) {
        paint.setColor(of.app.main());
        c.drawCircle(x, y, Math.min(x, y) - of.dp(2), paint);
      }
      paint.setColor(color);
      paint.setTextAlign(Paint.Align.CENTER);
      paint.setTextSize(of.sp(16));
      paint.setTypeface(open ? Main.medium() : null);
      c.drawText(text, x, y - (paint.ascent() + paint.descent()) / 2, paint);
      if (marked) c.drawCircle(x, getHeight() - of.dp(8), of.dp(2), paint);
    }
  }

  // ---------- timeline(["Ordered", "Packed"], times: ["09:00", "10:30"]) ----------

  static void timeline(More m) {
    for (int i = 0; i < m.texts.length; i++) {
      LinearLayout row = m.app.box(true);
      row.addView(new Dot(m, i > 0, i + 1 < m.texts.length), new LinearLayout.LayoutParams(m.dp(28), FULL));
      LinearLayout words = m.app.box(false);
      words.setPadding(m.dp(8), m.dp(8), 0, m.dp(8));
      if (i < m.chosen.length && !m.chosen[i].isEmpty()) words.addView(m.say(m.chosen[i], 13, m.app.soft(), false), new LinearLayout.LayoutParams(FULL, WRAP));
      words.addView(m.say(m.texts[i], 16, m.app.ink(), false), new LinearLayout.LayoutParams(FULL, WRAP));
      row.addView(words, share());
      m.addView(row, new LinearLayout.LayoutParams(FULL, WRAP));
    }
  }

  static class Dot extends View {
    final More of;
    final boolean before, after;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    Dot(More of, boolean before, boolean after) {
      super(of.app);
      this.of = of;
      this.before = before;
      this.after = after;
    }
    @Override protected void onDraw(Canvas c) {
      float x = getWidth() / 2f, y = of.dp(20);
      paint.setStrokeWidth(of.dp(2));
      paint.setColor(of.app.lines());
      if (before) c.drawLine(x, 0, x, y, paint);
      if (after) c.drawLine(x, y, x, getHeight(), paint);
      paint.setColor(of.app.main());
      c.drawCircle(x, y, of.dp(6), paint);
    }
  }

  // ---------- gallery(photos, label: "Our trip") ----------

  static class Square extends Main.Photo {
    Square(Main app) { super(app); }
    @Override protected void onMeasure(int w, int h) { super.onMeasure(w, MeasureSpec.makeMeasureSpec(MeasureSpec.getSize(w), MeasureSpec.EXACTLY)); }
  }

  static void gallery(More m) {
    More.Cells all = new More.Cells(m.app);
    all.columns = 3;
    for (int i = 0; i < m.texts.length; i++) {
      final int at = i;
      Square p = new Square(m.app);
      p.show(m.texts[i], m.label + ", " + (i + 1) + " of " + m.texts.length);
      p.setClickable(true);
      p.setFocusable(true);
      p.setOnClickListener(v -> large(m, m.texts, at));
      all.addView(p, new LinearLayout.LayoutParams(FULL, WRAP));
    }
    m.addView(all, new LinearLayout.LayoutParams(FULL, WRAP));
  }

  // One photo over the whole screen. A finger to the side shows the next one.
  static void large(More m, String[] names, int first) {
    if (m.app.isFinishing()) return;
    Dialog box = new Dialog(m.app, android.R.style.Theme_Black_NoTitleBar);
    FrameLayout all = new FrameLayout(m.app);
    ImageView photo = new ImageView(m.app);
    photo.setScaleType(ImageView.ScaleType.FIT_CENTER);
    TextView count = m.app.plain("", 15, 0xFFFFFFFF, true);
    all.addView(photo, new FrameLayout.LayoutParams(FULL, FULL));
    FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(FULL, WRAP, Gravity.BOTTOM);
    p.bottomMargin = m.dp(40);
    all.addView(count, p);
    count.setOnApplyWindowInsetsListener((v, i) -> { // above the buttons of the phone
      if (p.bottomMargin != m.dp(40) + i.getSystemWindowInsetBottom()) {
        p.bottomMargin = m.dp(40) + i.getSystemWindowInsetBottom();
        v.setLayoutParams(p);
      }
      return i;
    });
    final int[] at = {first};
    Runnable show = () -> {
      final int now = at[0];
      count.setText((now + 1) + " / " + names.length);
      photo.setContentDescription(m.label + ", " + (now + 1) + " of " + names.length);
      photo.setTranslationX(0);
      m.app.picture(names[now], m.app.getResources().getDisplayMetrics().heightPixels, b -> { if (now == at[0]) photo.setImageBitmap(b); });
    };
    java.util.function.IntConsumer go = by -> {
      if (at[0] + by < 0 || at[0] + by >= names.length) return;
      at[0] += by;
      show.run();
      photo.announceForAccessibility(photo.getContentDescription());
    };
    final float[] from = {0};
    photo.setOnTouchListener((v, e) -> {
      int what = e.getActionMasked();
      boolean right = v.getLayoutDirection() == View.LAYOUT_DIRECTION_RTL;
      if (what == MotionEvent.ACTION_DOWN) from[0] = e.getRawX();
      float far = e.getRawX() - from[0];
      if (what == MotionEvent.ACTION_MOVE) v.setTranslationX(far);
      if (what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL) {
        v.setTranslationX(0);
        if (what == MotionEvent.ACTION_UP && Math.abs(far) < m.dp(10)) v.performClick();
        else if (Math.abs(far) > m.dp(60)) go.accept(far < 0 == !right ? 1 : -1);
      }
      return true;
    });
    photo.setOnClickListener(v -> { // without a finger that moves: the next one, and after the last one it closes
      if (!talks(m.app) || at[0] + 1 == names.length) box.dismiss(); else go.accept(1);
    });
    show.run();
    box.setContentView(all);
    box.show();
    m.app.coverAgain();
  }

  static boolean talks(Main app) { return ((AccessibilityManager)app.getSystemService(Context.ACCESSIBILITY_SERVICE)).isTouchExplorationEnabled(); }

  // ---------- player("song.mp3", label: "Morning song") ----------

  static class Player extends LinearLayout {
    static Player now; // only one plays
    final More of;
    final ImageView go;
    final TextView name, time;
    final SeekBar bar;
    MediaPlayer sound;
    String file = "";
    boolean coming, held;
    int turn;

    Player(More of) {
      super(of.app);
      this.of = of;
      setGravity(Gravity.CENTER_VERTICAL);
      setPadding(of.dp(12), of.dp(10), of.dp(16), of.dp(10));
      GradientDrawable d = of.app.round(of.app.paper(), 16);
      d.setStroke(Math.max(1, of.dp(1)), of.app.lines());
      setBackground(d);
      go = new ImageView(of.app);
      go.setScaleType(ImageView.ScaleType.CENTER);
      go.setBackground(of.pressed(of.app.main(), 24, 0));
      go.setOnClickListener(v -> press());
      LayoutParams p = new LayoutParams(of.dp(48), of.dp(48));
      p.setMarginEnd(of.dp(12));
      addView(go, p);
      LinearLayout right = of.app.box(false), top = of.app.box(true);
      name = of.say("", 16, of.app.ink(), true);
      time = of.say("", 13, of.app.soft(), false);
      top.addView(name, share());
      top.addView(time, new LayoutParams(WRAP, WRAP));
      right.addView(top, new LayoutParams(FULL, WRAP));
      bar = new SeekBar(of.app);
      bar.setSaveEnabled(false);
      bar.setMinimumHeight(of.dp(36));
      bar.setProgressTintList(android.content.res.ColorStateList.valueOf(of.app.main()));
      bar.setThumbTintList(android.content.res.ColorStateList.valueOf(of.app.main()));
      bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
        public void onProgressChanged(SeekBar s, int at, boolean person) { if (person && sound != null) sound.seekTo(at); }
        public void onStartTrackingTouch(SeekBar s) { held = true; }
        public void onStopTrackingTouch(SeekBar s) { held = false; }
      });
      right.addView(bar, new LayoutParams(FULL, WRAP));
      addView(right, share());
    }

    void show() {
      if (!file.equals(of.image)) end();
      file = of.image;
      name.setText(of.label);
      bar.setContentDescription(of.label);
      look();
    }

    boolean plays() { return sound != null && sound.isPlaying(); }
    static String clock(int ms) { return String.format(Locale.getDefault(), "%d:%02d", ms / 60000, ms / 1000 % 60); }

    void look() {
      boolean runs = plays();
      go.setImageDrawable(new Sign(of, runs));
      go.setContentDescription(runs ? "Pause" : "Play");
      bar.setEnabled(sound != null);
      if (sound == null) {
        bar.setProgress(0);
        time.setText("");
        return;
      }
      bar.setMax(Math.max(1, sound.getDuration()));
      if (!held) bar.setProgress(sound.getCurrentPosition());
      time.setText(clock(sound.getCurrentPosition()) + " / " + clock(sound.getDuration()));
      removeCallbacks(tick);
      if (runs) postDelayed(tick, 250);
    }
    final Runnable tick = this::look;

    void press() {
      if (coming) return;
      if (plays()) sound.pause();
      else {
        if (now != null && now != this && now.plays()) {
          now.sound.pause();
          now.look();
        }
        Phone.quiet(); // the sound of sound.play(...)
        now = this;
        if (sound != null) sound.start();
        else load();
      }
      look();
    }

    void load() {
      coming = true;
      int mine = ++turn;
      String want = file;
      Main.reader.execute(() -> {
        MediaPlayer p = Phone.open(want);
        Main.screen.post(() -> {
          if (mine != turn || !isAttachedToWindow()) {
            if (p != null) p.release();
            return;
          }
          coming = false;
          if (p == null) Phone.say("This sound cannot be played");
          else {
            sound = p;
            p.setOnCompletionListener(x -> {
              p.seekTo(0);
              look();
            });
            if (now == this) p.start();
          }
          look();
        });
      });
    }

    void end() {
      turn++;
      coming = false;
      removeCallbacks(tick);
      if (sound != null) sound.release();
      sound = null;
      if (now == this) now = null;
    }
    @Override protected void onDetachedFromWindow() {
      super.onDetachedFromWindow();
      end();
    }
    @Override protected void onAttachedToWindow() {
      super.onAttachedToWindow();
      look();
    }
  }

  static class Sign extends android.graphics.drawable.Drawable { // play and pause
    final More of;
    final boolean pause;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    Sign(More of, boolean pause) {
      this.of = of;
      this.pause = pause;
      paint.setColor(Main.on(of.app.main()));
    }
    @Override public int getIntrinsicWidth() { return of.dp(24); }
    @Override public int getIntrinsicHeight() { return of.dp(24); }
    @Override public void draw(Canvas c) {
      Rect b = getBounds();
      float u = b.width() / 24f;
      c.save();
      c.translate(b.left, b.top);
      if (pause) {
        c.drawRect(6 * u, 5 * u, 10 * u, 19 * u, paint);
        c.drawRect(14 * u, 5 * u, 18 * u, 19 * u, paint);
      } else {
        android.graphics.Path p = new android.graphics.Path();
        p.moveTo(8 * u, 5 * u);
        p.lineTo(19 * u, 12 * u);
        p.lineTo(8 * u, 19 * u);
        p.close();
        c.drawPath(p, paint);
      }
      c.restore();
    }
    @Override public void setAlpha(int a) { paint.setAlpha(a); }
    @Override public void setColorFilter(android.graphics.ColorFilter f) { paint.setColorFilter(f); }
    @Override public int getOpacity() { return android.graphics.PixelFormat.TRANSLUCENT; }
  }

  static void player(More m) {
    if (m.getChildCount() == 0) m.addView(new Player(m), new LinearLayout.LayoutParams(FULL, WRAP));
    ((Player)m.getChildAt(0)).show();
  }

  // ---------- countdown(sale.ends, label: "The sale ends in") ----------

  static class Left extends TextView {
    final More of;
    Left(More of) {
      super(of.app);
      this.of = of;
      setTextSize(34);
      setTextColor(of.app.ink());
      setTypeface(Main.medium());
      setFontFeatureSettings("tnum"); // all numbers equally wide, so that nothing moves
    }
    void look() {
      removeCallbacks(tick);
      long left = Math.max(0, ((long)of.value - System.currentTimeMillis() + 999) / 1000);
      String now = String.format(Locale.getDefault(), "%02d:%02d:%02d", left / 3600 % 24, left / 60 % 60, left % 60);
      setText(left >= 86400 ? More.number(left / 86400) + "d " + now : now);
      if (left > 0 && isAttachedToWindow()) postDelayed(tick, Math.max(50, ((long)of.value - System.currentTimeMillis()) % 1000 + 5));
    }
    final Runnable tick = this::look;
    @Override protected void onAttachedToWindow() {
      super.onAttachedToWindow();
      look();
    }
    @Override protected void onDetachedFromWindow() {
      super.onDetachedFromWindow();
      removeCallbacks(tick);
    }
  }

  static void countdown(More m) {
    if (m.getChildCount() == 0) {
      m.head = m.name(m);
      m.addView(new Left(m), new LinearLayout.LayoutParams(FULL, WRAP));
    }
    m.head.setText(m.label);
    m.head.setVisibility(m.label.isEmpty() ? View.GONE : View.VISIBLE);
    ((Left)m.getChildAt(1)).look();
  }

  // ---------- range(label: "Price", max: 500, bind: price) ----------

  static void range(More m) {
    if (m.getChildCount() == 0) {
      LinearLayout top = m.app.box(true);
      m.head = m.say("", 13, m.app.soft(), false);
      m.count = m.say("", 16, m.app.ink(), true);
      top.addView(m.head, share());
      top.addView(m.count, new LinearLayout.LayoutParams(WRAP, WRAP));
      m.addView(top, new LinearLayout.LayoutParams(FULL, WRAP));
      if (talks(m.app)) for (int i = 0; i < 2; i++) { // two normal bars, because nobody can hold two knobs with TalkBack
        final int which = i;
        SeekBar b = new SeekBar(m.app);
        b.setSaveEnabled(false);
        b.setMinimumHeight(m.dp(48));
        b.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
          public void onProgressChanged(SeekBar s, int at, boolean person) { if (person) put(m, which, m.min + at * m.step); }
          public void onStartTrackingTouch(SeekBar s) {}
          public void onStopTrackingTouch(SeekBar s) {}
        });
        m.addView(b, new LinearLayout.LayoutParams(FULL, WRAP));
      } else m.addView(new Knobs(m), new LinearLayout.LayoutParams(FULL, m.dp(48)));
    }
    if (m.numbers.length != 2) m.numbers = new double[]{m.min, m.max};
    for (int i = 0; i < 2; i++) m.numbers[i] = Math.max(m.min, Math.min(m.max, m.numbers[i]));
    m.head.setText(m.label);
    m.count.setText(More.number(m.numbers[0]) + " \u2013 " + More.number(m.numbers[1]));
    for (int i = 1; i < m.getChildCount(); i++) {
      View v = m.getChildAt(i);
      v.setEnabled(!m.off);
      if (v instanceof SeekBar) {
        v.setContentDescription(m.label + (i == 1 ? ", from" : ", to"));
        ((SeekBar)v).setMax((int)Math.min(1000000, Math.ceil((m.max - m.min) / m.step)));
        ((SeekBar)v).setProgress((int)Math.round((m.numbers[i - 1] - m.min) / m.step));
      } else v.invalidate();
    }
  }

  static void put(More m, int which, double to) { // the lower one never goes over the higher one
    to = Math.max(which == 0 ? m.min : m.numbers[0], Math.min(which == 0 ? m.numbers[1] : m.max, to));
    if (m.numbers[which] == to) return;
    m.numbers[which] = to;
    m.key = "";
    m.send(0, (long)m.numbers[0] + "," + (long)m.numbers[1]);
    range(m);
  }

  static class Knobs extends View {
    final More of;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    int held = -1;
    float startX, startY;
    Knobs(More of) {
      super(of.app);
      this.of = of;
    }
    boolean right() { return getLayoutDirection() == LAYOUT_DIRECTION_RTL; }
    float edge() { return of.dp(14); }
    float place(double n) {
      float part = of.max > of.min ? (float)((n - of.min) / (of.max - of.min)) : 0, wide = getWidth() - 2 * edge();
      return edge() + wide * (right() ? 1 - part : part);
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
      if (!isEnabled()) return true;
      int what = e.getActionMasked();
      float x = e.getX(), a = place(of.numbers[0]), b = place(of.numbers[1]);
      if (what == MotionEvent.ACTION_DOWN) {
        held = a == b ? (x < a == !right() ? 0 : 1) : Math.abs(x - a) < Math.abs(x - b) ? 0 : 1;
        getParent().requestDisallowInterceptTouchEvent(true);
      }
      if (held >= 0 && what != MotionEvent.ACTION_CANCEL) {
        float part = Math.max(0, Math.min(1, (x - edge()) / Math.max(1, getWidth() - 2 * edge())));
        if (right()) part = 1 - part;
        double to = of.min + Math.round(part * (of.max - of.min) / of.step) * of.step;
        put(of, held, Math.min(of.max, to));
      }
      if (what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL) held = -1;
      return true;
    }
    @Override protected void onDraw(Canvas c) {
      float y = getHeight() / 2f, a = place(of.numbers[0]), b = place(of.numbers[1]);
      paint.setStrokeCap(Paint.Cap.ROUND);
      paint.setStrokeWidth(of.dp(4));
      paint.setColor(of.app.lines());
      c.drawLine(edge(), y, getWidth() - edge(), y, paint);
      paint.setColor(of.app.main());
      c.drawLine(a, y, b, y, paint);
      c.drawCircle(a, y, of.dp(held == 0 ? 13 : 10), paint);
      c.drawCircle(b, y, of.dp(held == 1 ? 13 : 10), paint);
    }
  }

  // ---------- compare("before.jpg", "after.jpg", label: "Our kitchen") ----------

  static class Two extends View {
    final More of;
    final Bitmap[] both = new Bitmap[2];
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    final Rect place = new Rect(), part = new Rect();
    String names = "";
    float at = 0.5f;
    Two(More of) {
      super(of.app);
      this.of = of;
      setBackground(of.app.round(of.app.quiet(), 16));
      setClipToOutline(true);
    }
    void show() {
      setContentDescription(of.label);
      String now = of.image + "|" + of.kind;
      if (now.equals(names)) return;
      names = now;
      for (int i = 0; i < 2; i++) {
        final int which = i;
        both[i] = null;
        of.app.picture(i == 0 ? of.image : of.kind, getResources().getDisplayMetrics().widthPixels, b -> {
          if (!now.equals(names)) return;
          both[which] = b;
          requestLayout();
          invalidate();
        });
      }
    }
    @Override protected void onMeasure(int w, int h) {
      int wide = getDefaultSize(of.dp(240), w);
      Bitmap b = both[0] != null ? both[0] : both[1];
      setMeasuredDimension(wide, b == null ? wide * 2 / 3 : Math.max(of.dp(80), Math.min(wide * 3 / 2, wide * b.getHeight() / Math.max(1, b.getWidth()))));
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
      if (e.getActionMasked() == MotionEvent.ACTION_DOWN) getParent().requestDisallowInterceptTouchEvent(true);
      at = Math.max(0, Math.min(1, e.getX() / Math.max(1, getWidth())));
      invalidate();
      return true;
    }
    void draw(Canvas c, Bitmap b) { // fills the place, and cuts what is too much
      if (b == null) return;
      float by = Math.max((float)getWidth() / b.getWidth(), (float)getHeight() / b.getHeight());
      int w = Math.round(getWidth() / by), h = Math.round(getHeight() / by), x = (b.getWidth() - w) / 2, y = (b.getHeight() - h) / 2;
      part.set(x, y, x + w, y + h);
      place.set(0, 0, getWidth(), getHeight());
      c.drawBitmap(b, part, place, paint);
    }
    @Override protected void onDraw(Canvas c) {
      float x = getWidth() * at, y = getHeight() / 2f;
      draw(c, both[1]);
      c.save();
      c.clipRect(0, 0, x, getHeight());
      draw(c, both[0]);
      c.restore();
      paint.setColor(0xFFFFFFFF);
      c.drawRect(x - of.dp(1), 0, x + of.dp(1), getHeight(), paint);
      c.drawCircle(x, y, of.dp(16), paint);
      paint.setColor(of.app.main() | 0xFF000000);
      c.drawCircle(x, y, of.dp(5), paint);
    }
  }

  static void compare(More m) {
    if (m.getChildCount() == 0) m.addView(new Two(m), new LinearLayout.LayoutParams(FULL, WRAP));
    ((Two)m.getChildAt(0)).show();
  }

  // ---------- cover("tea.jpg", label: "A cup of tea", title: "Tea", text: "Fresh every day") ----------
  // The picture goes up more slowly than the screen, so it gets smaller while the person reads on.

  static class Cover extends FrameLayout {
    final More of;
    final Main.Photo photo;
    final TextView title, text;
    final LinearLayout words;
    final ViewTreeObserver.OnScrollChangedListener moved = this::move;
    Cover(More of) {
      super(of.app);
      this.of = of;
      photo = new Main.Photo(of.app);
      addView(photo, new LayoutParams(FULL, of.dp(240)));
      words = of.app.box(false);
      words.setPadding(of.dp(16), of.dp(12), of.dp(16), of.dp(12));
      words.setBackgroundColor(0x99000000);
      title = of.say("", 22, 0xFFFFFFFF, true);
      title.setAccessibilityHeading(true);
      text = of.say("", 15, 0xFFFFFFFF, false);
      words.addView(title, new LinearLayout.LayoutParams(FULL, WRAP));
      words.addView(text, new LinearLayout.LayoutParams(FULL, WRAP));
      addView(words, new LayoutParams(FULL, WRAP, Gravity.BOTTOM));
      setBackground(of.app.round(of.app.quiet(), 16));
      setClipToOutline(true);
    }
    void show() {
      photo.show(of.image, of.label);
      title.setText(of.text);
      text.setText(of.kind);
      title.setVisibility(of.text.isEmpty() ? GONE : VISIBLE);
      text.setVisibility(of.kind.isEmpty() ? GONE : VISIBLE);
      words.setVisibility(of.text.isEmpty() && of.kind.isEmpty() ? GONE : VISIBLE);
    }
    void move() {
      View v = this, up = null;
      int top = 0;
      while (v.getParent() instanceof View) {
        top += v.getTop();
        v = (View)v.getParent();
        if (v instanceof ScrollView) {
          up = v;
          break;
        }
      }
      int gone = up == null || !Main.moving() ? 0 : Math.max(0, Math.min(getHeight(), up.getScrollY() - top));
      photo.setTranslationY(gone / 2f);
    }
    @Override protected void onAttachedToWindow() {
      super.onAttachedToWindow();
      getViewTreeObserver().addOnScrollChangedListener(moved);
    }
    @Override protected void onDetachedFromWindow() {
      getViewTreeObserver().removeOnScrollChangedListener(moved);
      super.onDetachedFromWindow();
    }
  }

  static void cover(More m) {
    if (m.getChildCount() == 0) m.addView(new Cover(m), new LinearLayout.LayoutParams(FULL, WRAP));
    ((Cover)m.getChildAt(0)).show();
  }
}
