// The parts that only a phone has: slider, chips, ring, chart and others. One class for all of them, because the program
// sends them in one way, see an_pane_more in window_android.h. A part of Main.java.
package asaan.app;

import android.animation.ValueAnimator;
import android.app.Dialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.InputType;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.inputmethod.EditorInfo;
import android.widget.AbsListView;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Build;
import java.text.NumberFormat;
import java.util.Arrays;

class More extends LinearLayout {
  static final int WRAP = ViewGroup.LayoutParams.WRAP_CONTENT, FULL = ViewGroup.LayoutParams.MATCH_PARENT;
  final Main app;
  int turn;
  boolean fresh = true, off, on;
  String name = "", text = "", label = "", kind = "", image = "", key = "";
  double value, min, max, step;
  String[] texts = {}, chosen = {};
  double[] numbers = {};
  // what stays while a finger is on it
  SeekBar bar;
  TextView head, count;
  EditText field;
  Slide slide;
  double shown; // of a counter or ring: where the movement is
  ValueAnimator moves;
  java.time.YearMonth month; // of a calendar: what it shows, and for which day it was chosen
  String monthOf;

  More(Main app) {
    super(app);
    this.app = app;
    setOrientation(VERTICAL);
  }

  // id, disabled, turn, on, name, text, label, kind, picture, value, min, max, step, three counts, and the three lists
  void show(String[] f) {
    int said = Main.number(f, 3);
    if (fresh) turn = said;
    if (said != turn) return; // older than what the person did
    String now = TextUtils.join("\u001f", Arrays.copyOfRange(f, 4, f.length)) + f[2];
    if (now.equals(key)) return;
    key = now;
    off = !f[2].equals("0");
    on = f[4].equals("1");
    name = f[5];
    text = f[6];
    label = f[7];
    kind = f[8];
    image = f[9];
    value = Double.parseDouble(f[10]);
    min = Double.parseDouble(f[11]);
    max = Double.parseDouble(f[12]);
    step = Math.max(1, Double.parseDouble(f[13]));
    int a = 17, b = a + (int)Double.parseDouble(f[14]), c = b + (int)Double.parseDouble(f[15]);
    texts = Arrays.copyOfRange(f, a, b);
    numbers = new double[c - b];
    for (int i = b; i < c; i++) numbers[i - b] = Double.parseDouble(f[i]);
    chosen = Arrays.copyOfRange(f, c, f.length);
    setAlpha(off ? 0.5f : 1);
    draw();
    fresh = false;
  }

  void draw() {
    switch (name) {
      case "slider": slider(); return;
      case "tags": tags(); return;
      case "slideTo": slideTo(); return;
      case "refresh": app.refresh = this; refresh(); return;
      case "sensor":
        setVisibility(GONE);
        if (sense == null) sense = new Sense(this);
        sense.told();
        return;
      case "counter": counter(); return;
      case "ring": case "progress": ring(); return;
      case "ticker": ticker(); return;
      case "player": Extra.player(this); return;
      case "countdown": Extra.countdown(this); return;
      case "range": Extra.range(this); return;
      case "compare": Extra.compare(this); return;
      case "cover": Extra.cover(this); return;
      default:
    }
    removeAllViews();
    switch (name) {
      case "stepper": stepper(); break;
      case "rating": rating(); break;
      case "choice": choice(); break;
      case "radio": radio(); break;
      case "chips": chips(); break;
      case "like": like(); break;
      case "done": done(); break;
      case "loading": loading(); break;
      case "badge": case "alert": mood(); break;
      case "spark": case "heat": case "chart": add(new Chart(this), name.equals("chart") ? 180 : name.equals("spark") ? 56 : 0); break;
      case "qr": add(new Code(this), 0); break;
      case "avatar": case "avatars": faces(); break;
      case "bubble": bubble(); break;
      case "steps": steps(); break;
      case "banner": Extra.banner(this); break;
      case "calendar": Extra.calendar(this); break;
      case "timeline": Extra.timeline(this); break;
      case "gallery": Extra.gallery(this); break;
      default:
    }
  }

  Sense sense; // sensor(...)
  @Override protected void onWindowVisibilityChanged(int now) { // a sensor works only while its screen can be seen
    super.onWindowVisibilityChanged(now);
    if (sense != null) sense.go(now == VISIBLE);
  }

  // ---------- Small helpers ----------

  int dp(float n) { return app.dp(n); }
  float sp(float n) { return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, n, getResources().getDisplayMetrics()); }
  void send(long number, String text) { Main.act(getId(), 'V', ++turn, (int)Math.max(-2147483648L, Math.min(2147483647L, number)), text == null ? null : Main.bytes(text)); }

  void add(View v, int high) { addView(v, new LayoutParams(FULL, high == 0 ? WRAP : dp(high))); }

  TextView say(String words, int size, int color, boolean strong) {
    TextView t = app.plain(words, size, color, strong);
    t.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
    return t;
  }

  TextView name(ViewGroup to) { // the small words above a part
    TextView t = say(label, 13, app.soft(), false);
    t.setPadding(0, 0, 0, dp(6));
    if (label.isEmpty()) t.setVisibility(GONE);
    to.addView(t, new LayoutParams(FULL, WRAP));
    return t;
  }

  boolean wide() { return !(name.equals("badge") || name.equals("avatar") || name.equals("avatars") || name.equals("like")); } // beside others: takes the space that is left

  static String number(double n) {
    NumberFormat f = NumberFormat.getInstance();
    f.setMaximumFractionDigits(2);
    return f.format(n);
  }

  boolean has(String one) { return Arrays.asList(chosen).contains(one); }

  Drawable pressed(int face, int corner, int line) {
    GradientDrawable d = app.round(face, corner);
    if (line != 0) d.setStroke(Math.max(1, dp(1)), line);
    return new RippleDrawable(ColorStateList.valueOf(app.touch()), d, app.round(0xFFFFFFFF, corner));
  }

  // ---------- What a person can change ----------

  void slider() {
    if (bar == null) {
      LinearLayout top = app.box(true);
      head = say("", 13, app.soft(), false);
      count = say("", 16, app.ink(), true);
      top.addView(head, new LayoutParams(0, WRAP, 1));
      top.addView(count, WRAP, WRAP);
      addView(top, new LayoutParams(FULL, WRAP));
      bar = new SeekBar(app);
      bar.setMinimumHeight(dp(48));
      bar.setProgressTintList(ColorStateList.valueOf(app.main()));
      bar.setThumbTintList(ColorStateList.valueOf(app.main()));
      bar.setProgressBackgroundTintList(ColorStateList.valueOf(app.soft()));
      bar.setSplitTrack(false);
      bar.setSaveEnabled(false);
      addView(bar, new LayoutParams(FULL, WRAP));
      bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
        public void onProgressChanged(SeekBar s, int at, boolean person) {
          if (!person) return;
          long now = (long)Math.min(max, min + at * step);
          count.setText(number(now));
          send(now, null);
        }
        public void onStartTrackingTouch(SeekBar s) { s.getParent().requestDisallowInterceptTouchEvent(true); }
        public void onStopTrackingTouch(SeekBar s) {}
      });
    }
    head.setText(label);
    count.setText(number(value));
    bar.setContentDescription(label);
    bar.setEnabled(!off);
    int most = (int)Math.min(1000000, Math.max(0, Math.ceil((max - min) / step)));
    if (bar.getMax() != most) bar.setMax(most);
    int at = (int)Math.round((value - min) / step);
    if (bar.getProgress() != at) bar.setProgress(at);
  }

  void stepper() {
    LinearLayout row = app.box(true);
    TextView l = say(label, 16, app.ink(), false), n = app.plain(number(value), 18, app.ink(), true);
    row.addView(l, new LayoutParams(0, WRAP, 1));
    row.addView(sign("minus", label + ", less", value > min, Math.max(min, value - step)));
    n.setMinWidth(dp(48));
    row.addView(n);
    row.addView(sign("plus", label + ", more", value < max, Math.min(max, value + step)));
    addView(row, new LayoutParams(FULL, WRAP));
  }

  View sign(String icon, String says, boolean can, double to) {
    ImageView v = new ImageView(app);
    v.setScaleType(ImageView.ScaleType.CENTER);
    v.setImageDrawable(app.icon(icon, 20, can ? app.main() : app.soft()));
    v.setBackground(pressed(app.tint(), 24, 0));
    v.setContentDescription(says);
    v.setEnabled(can && !off);
    v.setAlpha(can ? 1 : 0.5f);
    v.setOnClickListener(x -> now(to));
    v.setLayoutParams(new LayoutParams(dp(48), dp(48)));
    return v;
  }

  // Shows the new number at once, before the program answers.
  void now(double to) {
    value = to;
    key = "";
    send((long)to, null);
    draw();
  }

  void rating() {
    TextView l = name(this);
    l.setPadding(0, 0, 0, 0);
    LinearLayout row = app.box(true);
    int most = (int)Math.max(1, Math.min(10, max));
    for (int i = 1; i <= most; i++) {
      final int at = i;
      Star s = new Star(app, i <= value ? app.main() : app.soft(), i <= value);
      s.setContentDescription(label + ", " + i + " of " + most);
      s.setSelected(i <= value);
      s.setEnabled(!off);
      s.setOnClickListener(v -> {
        now(at);
        if (Main.moving() && getChildAt(1) instanceof ViewGroup) pop(((ViewGroup)getChildAt(1)).getChildAt(at - 1));
      });
      row.addView(s, new LayoutParams(dp(most > 5 ? 34 : 48), dp(48)));
    }
    addView(row, new LayoutParams(FULL, WRAP));
  }

  static void pop(View v) {
    if (v == null) return;
    v.setScaleX(0.7f);
    v.setScaleY(0.7f);
    v.animate().scaleX(1).scaleY(1).setDuration(180).start();
  }

  static class Star extends View {
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    final Path path = new Path();
    Star(Main app, int color, boolean full) {
      super(app);
      paint.setColor(color);
      paint.setStyle(full ? Paint.Style.FILL_AND_STROKE : Paint.Style.STROKE);
      paint.setStrokeWidth(app.dp(1.8f));
      paint.setStrokeJoin(Paint.Join.ROUND);
    }
    @Override protected void onDraw(Canvas c) {
      float r = Math.min(getWidth(), getHeight()) * 0.32f, x = getWidth() / 2f, y = getHeight() / 2f;
      path.reset();
      for (int i = 0; i < 10; i++) {
        double turn = Math.PI * (i / 5.0 - 0.5);
        float far = i % 2 == 0 ? r : r * 0.45f, px = x + (float)Math.cos(turn) * far, py = y + (float)Math.sin(turn) * far;
        if (i == 0) path.moveTo(px, py); else path.lineTo(px, py);
      }
      path.close();
      c.drawPath(path, paint);
    }
  }

  // The options side by side in one frame, the chosen one has the color.
  void choice() {
    name(this);
    LinearLayout row = app.box(texts.length <= 4);
    GradientDrawable d = app.round(app.quiet(), 14);
    row.setBackground(d);
    row.setPadding(dp(4), dp(4), dp(4), dp(4));
    for (final String one : texts) {
      boolean open = one.equals(kind);
      TextView t = app.plain(one, 15, open ? Main.on(app.main()) : app.ink(), true);
      t.setMinHeight(dp(44));
      t.setPadding(dp(6), dp(4), dp(6), dp(4));
      t.setBackground(pressed(open ? app.main() : 0, 11, 0));
      choose(t, open, "android.widget.RadioButton");
      t.setOnClickListener(v -> pick(one));
      row.addView(t, texts.length <= 4 ? new LayoutParams(0, FULL, 1) : new LayoutParams(FULL, WRAP));
    }
    addView(row, new LayoutParams(FULL, WRAP));
  }

  void pick(String one) {
    if (one.equals(kind)) return;
    kind = one;
    key = "";
    send(0, one);
    draw();
  }

  // Says to TalkBack that this can be chosen, and whether it is.
  void choose(View v, boolean open, String as) {
    v.setEnabled(!off);
    v.setClickable(true);
    v.setFocusable(true);
    v.setAccessibilityDelegate(new AccessibilityDelegate() {
      @Override public void onInitializeAccessibilityNodeInfo(View of, AccessibilityNodeInfo i) {
        super.onInitializeAccessibilityNodeInfo(of, i);
        i.setClassName(as);
        i.setCheckable(true);
        i.setChecked(open);
      }
    });
  }

  void radio() {
    name(this);
    for (final String one : texts) {
      RadioButton b = new RadioButton(app);
      b.setSaveEnabled(false);
      b.setText(one);
      b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      b.setTextColor(app.ink());
      b.setMinHeight(dp(48));
      b.setPadding(dp(8), 0, 0, 0);
      b.setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_checked}, {}}, new int[]{app.main(), app.soft()}));
      b.setChecked(one.equals(kind));
      b.setEnabled(!off);
      b.setOnClickListener(v -> pick(one));
      addView(b, new LayoutParams(FULL, WRAP));
    }
  }

  void chips() {
    name(this);
    Flow flow = new Flow(app);
    for (final String one : texts) {
      boolean open = has(one);
      TextView t = app.plain(one, 15, open ? app.main() : app.ink(), open);
      t.setMinHeight(dp(44));
      t.setPadding(dp(16), dp(6), dp(16), dp(6));
      t.setBackground(pressed(open ? app.tint() : app.paper(), 22, open ? app.main() : app.lines()));
      choose(t, open, "android.widget.CheckBox");
      t.setOnClickListener(v -> toggle(one));
      flow.addView(t);
    }
    addView(flow, new LayoutParams(FULL, WRAP));
  }

  void toggle(String one) {
    java.util.ArrayList<String> all = new java.util.ArrayList<>(Arrays.asList(chosen));
    if (!all.remove(one)) all.add(one);
    chosen = all.toArray(new String[0]);
    key = "";
    send(0, one);
    draw();
  }

  // The person writes words. Each one becomes a chip, and a tap on a chip takes it away.
  void tags() {
    if (field == null) {
      head = name(this);
      addView(new Flow(app), new LayoutParams(FULL, WRAP));
      field = new EditText(app);
      field.setId(View.generateViewId());
      field.setSaveEnabled(false);
      field.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      field.setTextColor(app.ink());
      field.setHint("Write one, then Enter");
      field.setHintTextColor(app.soft());
      field.setInputType(InputType.TYPE_CLASS_TEXT);
      field.setImeOptions(EditorInfo.IME_ACTION_DONE);
      field.setMinHeight(dp(48));
      field.setPadding(dp(14), dp(10), dp(14), dp(10));
      GradientDrawable d = app.round(app.paper(), 12);
      d.setStroke(dp(1), Main.mix(app.soft(), app.paper(), 0.45f));
      field.setBackground(d);
      field.setOnEditorActionListener((v, what, e) -> {
        if (e != null && e.getAction() != android.view.KeyEvent.ACTION_DOWN) return true;
        String one = field.getText().toString().trim();
        field.setText("");
        if (!one.isEmpty() && !has(one)) toggle(one);
        return true;
      });
      head.setLabelFor(field.getId());
      addView(field, new LayoutParams(FULL, WRAP));
    }
    head.setText(label);
    field.setEnabled(!off);
    Flow flow = (Flow)getChildAt(1);
    flow.removeAllViews();
    flow.setPadding(0, 0, 0, chosen.length > 0 ? dp(8) : 0);
    for (final String one : chosen) {
      TextView t = app.plain(one + "  \u00d7", 15, app.main(), true);
      t.setMinHeight(dp(44));
      t.setPadding(dp(14), dp(6), dp(14), dp(6));
      t.setBackground(pressed(app.tint(), 22, 0));
      t.setContentDescription(one + ", take away");
      t.setEnabled(!off);
      t.setOnClickListener(v -> toggle(one));
      flow.addView(t);
    }
  }

  void like() {
    LinearLayout row = app.box(true);
    row.setMinimumHeight(dp(48));
    row.setPadding(dp(4), 0, dp(12), 0);
    Drawable d = app.icon("heart", 26, on ? app.bad() : app.soft());
    if (d != null && on) ((Main.Icon)d).paint.setStyle(Paint.Style.FILL_AND_STROKE);
    ImageView heart = new ImageView(app);
    heart.setScaleType(ImageView.ScaleType.CENTER);
    heart.setImageDrawable(d);
    row.addView(heart, dp(44), dp(48));
    row.addView(say(label, 16, app.ink(), false));
    row.setBackground(pressed(0, 24, 0));
    row.setContentDescription(label);
    choose(row, on, "android.widget.CheckBox");
    row.setOnClickListener(v -> {
      on = !on;
      key = "";
      send(on ? 1 : 0, null);
      draw();
      if (on && Main.moving()) pop(((ViewGroup)getChildAt(0)).getChildAt(0));
    });
    addView(row, new LayoutParams(WRAP, WRAP));
  }

  void slideTo() {
    if (slide == null) add(slide = new Slide(this), 56);
    slide.setContentDescription(text);
    slide.setEnabled(!off);
    if (!on && slide.sent) slide.home();
    slide.invalidate();
  }

  // A knob that the person moves to the other end. So nobody pays by accident.
  static class Slide extends View {
    final More of;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    float at, from;
    boolean held, sent;
    Slide(More of) {
      super(of.app);
      this.of = of;
      setClickable(true);
      setFocusable(true);
    }
    boolean left() { return getLayoutDirection() == LAYOUT_DIRECTION_RTL; }
    float way() { return Math.max(1, getWidth() - getHeight()); }
    void home() {
      sent = false;
      if (!Main.moving()) at = 0;
      else {
        ValueAnimator back = ValueAnimator.ofFloat(at, 0).setDuration(200);
        back.addUpdateListener(a -> { at = (float)a.getAnimatedValue(); invalidate(); });
        back.start();
      }
      invalidate();
    }
    void go() {
      if (sent) return;
      sent = true;
      at = way();
      Main.tap(of.getId());
      invalidate();
      postDelayed(() -> { if (sent && !of.on) home(); }, 700);
    }
    @Override public boolean performClick() { // the keyboard and TalkBack
      super.performClick();
      go();
      return true;
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
      if (!isEnabled() || sent) return true;
      float x = left() ? getWidth() - e.getX() : e.getX();
      int what = e.getActionMasked();
      if (what == MotionEvent.ACTION_DOWN && x < getHeight() + of.dp(16)) {
        held = true;
        from = x - at;
        getParent().requestDisallowInterceptTouchEvent(true);
      } else if (what == MotionEvent.ACTION_MOVE && held) at = Math.max(0, Math.min(way(), x - from));
      else if ((what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL) && held) {
        held = false;
        if (what == MotionEvent.ACTION_UP && at > way() * 0.9f) go(); else home();
      }
      invalidate();
      return true;
    }
    @Override protected void onDraw(Canvas c) {
      float h = getHeight(), w = getWidth(), edge = of.dp(4);
      paint.setStyle(Paint.Style.FILL);
      paint.setColor(of.app.tint());
      c.drawRoundRect(0, 0, w, h, h / 2, h / 2, paint);
      paint.setColor(of.app.main());
      paint.setTextSize(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 16, getResources().getDisplayMetrics()));
      paint.setTypeface(Main.medium());
      paint.setTextAlign(Paint.Align.CENTER);
      paint.setAlpha(Math.round(255 * (1 - at / way())));
      CharSequence words = TextUtils.ellipsize(of.text, new android.text.TextPaint(paint), Math.max(0, w - 2.2f * h), TextUtils.TruncateAt.END);
      c.drawText(words.toString(), w / 2, h / 2 - (paint.ascent() + paint.descent()) / 2, paint);
      paint.setAlpha(255);
      float x = left() ? w - h / 2 - at : h / 2 + at;
      c.drawCircle(x, h / 2, h / 2 - edge, paint);
      Drawable i = sent ? new Main.Ring(of.dp(22), Main.on(of.app.main())) : of.app.icon(left() ? "back" : "arrow", 22, Main.on(of.app.main()));
      if (i == null) return;
      int half = of.dp(11);
      c.save();
      c.translate(x - half, h / 2 - half);
      i.setBounds(0, 0, half * 2, half * 2);
      i.draw(c);
      c.restore();
      if (sent && Main.moving()) postInvalidateOnAnimation();
    }
  }

  // Pulling the screen down loads again, see Pull. With TalkBack there is a button.
  void refresh() {
    if (getChildCount() == 0) {
      ImageView ring = new ImageView(app);
      ring.setScaleType(ImageView.ScaleType.CENTER);
      addView(ring, new LayoutParams(FULL, 0));
      if (((AccessibilityManager)app.getSystemService(Context.ACCESSIBILITY_SERVICE)).isTouchExplorationEnabled()) {
        Main.Pill b = app.pill();
        app.dress(b, 3, false, -1, -1, "");
        b.setText("Load again");
        b.setOnClickListener(v -> Main.tap(getId()));
        addView(b, new LayoutParams(WRAP, WRAP));
      }
    }
    pull(on ? dp(56) : 0);
  }

  void pull(int high) {
    ImageView ring = (ImageView)getChildAt(0);
    if (ring.getDrawable() == null) ring.setImageDrawable(new Main.Ring(dp(26), app.main()) {
      @Override public void draw(Canvas c) {
        c.save();
        c.translate(getBounds().left, getBounds().top);
        super.draw(c);
        c.restore();
        if (high() > 0 && Main.moving()) postInvalidateOnAnimation();
      }
      @Override public int getIntrinsicWidth() { return size; }
      @Override public int getIntrinsicHeight() { return size; }
    });
    ViewGroup.LayoutParams p = ring.getLayoutParams();
    if (p.height == high) return;
    p.height = high;
    ring.setLayoutParams(p);
    ring.invalidate();
  }

  int high() { return getChildAt(0).getLayoutParams().height; }

  // ---------- What a person only looks at ----------

  // Moves the shown number to the real one.
  void move(java.util.function.DoubleConsumer to) {
    if (moves != null) moves.cancel();
    if (!Main.moving() || !(isAttachedToWindow() || fresh)) {
      shown = value;
      to.accept(value);
      return;
    }
    final double from = shown, until = value;
    moves = ValueAnimator.ofFloat(0, 1).setDuration(600);
    moves.addUpdateListener(a -> {
      float part = (float)a.getAnimatedValue();
      shown = part >= 1 ? until : from + (until - from) * part;
      to.accept(shown);
    });
    moves.start();
  }

  void counter() {
    if (count == null) {
      head = name(this);
      addView(count = say("", 34, app.ink(), true), new LayoutParams(FULL, WRAP));
    }
    head.setText(label);
    count.setContentDescription(number(value));
    move(n -> count.setText(number(Math.round(n))));
  }

  void ring() {
    if (getChildCount() == 0) add(new Gauge(this), 0);
    View g = getChildAt(0);
    g.setContentDescription(label + ", " + percent() + " percent");
    g.requestLayout();
    move(n -> g.invalidate());
  }

  int percent() { return max > 0 ? (int)Math.round(100 * Math.max(0, Math.min(1, value / max))) : 0; }

  static class Gauge extends View {
    final More of;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    final RectF box = new RectF();
    Gauge(More of) {
      super(of.app);
      this.of = of;
    }
    float sp(float n) { return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, n, getResources().getDisplayMetrics()); }
    @Override protected void onMeasure(int w, int h) { setMeasuredDimension(getDefaultSize(of.dp(140), w), of.name.equals("ring") ? of.dp(120) + (int)sp(26) : (int)sp(22) + of.dp(14)); }
    @Override protected void onDraw(Canvas c) {
      float part = of.max > 0 ? (float)Math.max(0, Math.min(1, of.shown / of.max)) : 0;
      boolean right = getLayoutDirection() == LAYOUT_DIRECTION_RTL;
      paint.setStrokeCap(Paint.Cap.ROUND);
      paint.setTypeface(null);
      if (of.name.equals("ring")) {
        float size = of.dp(108), thick = of.dp(12), x = getWidth() / 2f;
        box.set(x - size / 2 + thick / 2, thick, x + size / 2 - thick / 2, size);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(thick);
        paint.setColor(of.app.quiet());
        c.drawArc(box, 0, 360, false, paint);
        paint.setColor(of.app.main());
        if (part > 0) c.drawArc(box, -90, 360 * part, false, paint);
        words(c, of.percent() + "%", x, box.centerY(), 24, of.app.ink(), Paint.Align.CENTER, true);
        words(c, of.label, x, getHeight() - sp(11), 14, of.app.soft(), Paint.Align.CENTER, false);
        return;
      }
      float thick = of.dp(8), y = getHeight() - thick / 2, w = getWidth();
      words(c, of.label, right ? w : 0, sp(9), 14, of.app.soft(), right ? Paint.Align.RIGHT : Paint.Align.LEFT, false);
      words(c, of.percent() + "%", right ? 0 : w, sp(9), 14, of.app.ink(), right ? Paint.Align.LEFT : Paint.Align.RIGHT, true);
      paint.setStyle(Paint.Style.STROKE);
      paint.setStrokeWidth(thick);
      paint.setColor(of.app.lines());
      c.drawLine(thick / 2, y, w - thick / 2, y, paint);
      paint.setColor(of.app.main());
      float far = (w - thick) * part;
      if (part > 0) c.drawLine(right ? w - thick / 2 : thick / 2, y, right ? w - thick / 2 - far : thick / 2 + far, y, paint);
    }
    void words(Canvas c, String text, float x, float middle, float size, int color, Paint.Align side, boolean strong) {
      paint.setStyle(Paint.Style.FILL);
      paint.setTextSize(sp(size));
      paint.setTypeface(strong ? Main.medium() : null);
      paint.setColor(color);
      paint.setTextAlign(side);
      String fits = TextUtils.ellipsize(text, new android.text.TextPaint(paint), getWidth() * 0.75f, TextUtils.TruncateAt.END).toString();
      c.drawText(fits, x, middle - (paint.ascent() + paint.descent()) / 2, paint);
    }
  }

  void done() {
    LinearLayout both = app.box(false);
    both.setGravity(Gravity.CENTER_HORIZONTAL);
    ImageView i = new ImageView(app);
    i.setScaleType(ImageView.ScaleType.CENTER);
    i.setImageDrawable(app.icon("check", 40, Main.on(app.good())));
    i.setBackground(app.round(app.good(), 40));
    both.addView(i, dp(80), dp(80));
    TextView t = app.plain(text, 20, app.ink(), true);
    t.setPadding(0, dp(14), 0, 0);
    both.addView(t);
    addView(both, new LayoutParams(FULL, WRAP));
    if (Main.moving() && fresh) {
      i.setScaleX(0.3f);
      i.setScaleY(0.3f);
      i.animate().scaleX(1).scaleY(1).setDuration(350).setInterpolator(new android.view.animation.OvershootInterpolator()).start();
    }
    announce(text);
  }

  void announce(String words) { if (fresh) post(() -> announceForAccessibility(words)); }

  void ticker() {
    if (count == null) addView(count = say("", 15, app.ink(), true), new LayoutParams(FULL, WRAP));
    count.setText(text);
    count.setPadding(dp(14), dp(10), dp(14), dp(10));
    count.setBackground(app.round(app.tint(), 12));
    boolean goes = Main.moving();
    count.setSingleLine(goes);
    count.setEllipsize(goes ? TextUtils.TruncateAt.MARQUEE : null);
    count.setMarqueeRepeatLimit(-1);
    count.setHorizontalFadingEdgeEnabled(goes);
    count.setSelected(goes);
  }

  void loading() {
    LinearLayout row = app.box(true);
    ImageView i = new ImageView(app);
    i.setScaleType(ImageView.ScaleType.CENTER);
    i.setImageDrawable(new Main.Ring(dp(22), app.main()) {
      @Override public void draw(Canvas c) {
        c.save();
        c.translate(getBounds().left, getBounds().top);
        super.draw(c);
        c.restore();
        if (Main.moving()) i.postInvalidateOnAnimation();
      }
      @Override public int getIntrinsicWidth() { return size; }
      @Override public int getIntrinsicHeight() { return size; }
    });
    row.addView(i, dp(28), dp(28));
    TextView t = say(text, 16, app.soft(), false);
    t.setPadding(dp(12), 0, dp(12), 0);
    row.addView(t);
    addView(row, new LayoutParams(FULL, WRAP));
  }

  void mood() { // badge and alert
    boolean small = name.equals("badge");
    int color = kind.equals("good") ? app.good() : kind.equals("bad") ? app.bad() : kind.startsWith("warn") ? app.dark ? 0xFFF0C674 : 0xFF7A5200 : app.main();
    TextView t = say(text, small ? 13 : 15, small ? color : app.ink(), small);
    t.setPadding(dp(small ? 10 : 14), dp(small ? 4 : 12), dp(small ? 10 : 14), dp(small ? 4 : 12));
    t.setBackground(app.round(Main.mix(color, app.paper(), 0.14f), small ? 14 : 12));
    if (!small) {
      t.setCompoundDrawablesRelativeWithIntrinsicBounds(app.icon(kind.equals("good") ? "check" : kind.equals("bad") || kind.startsWith("warn") ? "warning" : "info", 22, color), null, null, null);
      t.setCompoundDrawablePadding(dp(12));
      announce(text);
    }
    addView(t, new LayoutParams(small ? WRAP : FULL, WRAP));
  }

  static String first(String name) { // Sara Khan gives SK
    StringBuilder b = new StringBuilder();
    for (String w : name.trim().split("\\s+")) if (!w.isEmpty() && b.length() < 4) b.appendCodePoint(w.codePointAt(0));
    String all = b.toString().toUpperCase();
    return all.codePointCount(0, all.length()) > 2 ? all.substring(0, all.offsetByCodePoints(0, 2)) : all;
  }

  View face(String of, int size) {
    TextView t = app.plain(first(of), size / 3, app.main(), true);
    GradientDrawable d = app.round(app.tint(), size);
    d.setStroke(dp(2), app.paper());
    t.setBackground(d);
    t.setIncludeFontPadding(false);
    t.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    return t;
  }

  void faces() {
    LinearLayout row = app.box(true);
    if (name.equals("avatar")) {
      FrameLayout f = new FrameLayout(app);
      f.addView(face(text, 56));
      if (!image.isEmpty()) {
        ImageView i = new ImageView(app);
        i.setScaleType(ImageView.ScaleType.CENTER_CROP);
        i.setBackground(app.round(0, 28));
        i.setClipToOutline(true);
        f.addView(i);
        app.picture(image, dp(56), b -> { if (b != null) i.setImageBitmap(b); });
      }
      row.addView(f, dp(56), dp(56));
      row.setContentDescription(text);
    } else {
      int most = Math.min(5, texts.length);
      for (int i = 0; i < most; i++) {
        LayoutParams p = new LayoutParams(dp(42), dp(42));
        if (i > 0) p.setMarginStart(dp(-10));
        row.addView(face(texts[i], 42), p);
      }
      if (texts.length > most) {
        TextView more = say("+" + (texts.length - most), 15, app.soft(), true);
        more.setPadding(dp(8), 0, dp(8), 0);
        row.addView(more);
      }
      row.setContentDescription(TextUtils.join(", ", texts));
    }
    row.setFocusable(true);
    addView(row, new LayoutParams(WRAP, WRAP));
  }

  void bubble() { // a message of a chat. `on`: my own
    TextView t = say(text, 16, on ? Main.on(app.main()) : app.ink(), false);
    t.setPadding(dp(14), dp(10), dp(14), dp(10));
    float big = dp(18), small = dp(5);
    GradientDrawable d = app.round(on ? app.main() : app.quiet(), 18);
    boolean right = on != (getResources().getConfiguration().getLayoutDirection() == LAYOUT_DIRECTION_RTL);
    d.setCornerRadii(new float[]{big, big, big, big, right ? small : big, right ? small : big, right ? big : small, right ? big : small});
    t.setBackground(d);
    t.setMaxWidth(dp(280));
    t.setTextIsSelectable(true);
    LayoutParams p = new LayoutParams(WRAP, WRAP);
    p.gravity = on ? Gravity.END : Gravity.START;
    addView(t, p);
  }

  void steps() {
    LinearLayout row = app.box(true);
    row.setGravity(Gravity.TOP);
    for (int i = 0; i < texts.length; i++) {
      boolean ready = i < value, open = i == (int)value;
      LinearLayout one = app.box(false);
      one.setGravity(Gravity.CENTER_HORIZONTAL);
      TextView dot = app.plain(ready ? "\u2713" : "" + (i + 1), 14, ready || open ? Main.on(app.main()) : app.soft(), true);
      dot.setBackground(app.round(ready || open ? app.main() : app.quiet(), 15));
      one.addView(dot, dp(30), dp(30));
      TextView t = app.plain(texts[i], 13, open ? app.ink() : app.soft(), open);
      t.setPadding(dp(2), dp(6), dp(2), 0);
      one.addView(t);
      one.setContentDescription(texts[i] + ", step " + (i + 1) + " of " + texts.length + (ready ? ", done" : open ? ", now" : ""));
      one.setFocusable(true);
      row.addView(one, new LayoutParams(0, WRAP, 1));
    }
    addView(row, new LayoutParams(FULL, WRAP));
  }

  // ---------- Drawings ----------

  // spark: a small line. heat: a square for each day, seven below each other. chart: bars or a line, with names.
  static class Chart extends View {
    final More of;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    final Path path = new Path();
    final double most, least;
    Chart(More of) {
      super(of.app);
      this.of = of;
      double high = 0, low = 0;
      for (double n : of.numbers) {
        high = Math.max(high, n);
        low = Math.min(low, n);
      }
      if (of.name.equals("spark") && of.numbers.length > 0) {
        low = high = of.numbers[0];
        for (double n : of.numbers) {
          high = Math.max(high, n);
          low = Math.min(low, n);
        }
      }
      most = high == low ? low + 1 : high;
      least = low;
      StringBuilder says = new StringBuilder(of.label);
      for (int i = 0; i < of.numbers.length && i < 30; i++) says.append(", ").append(i < of.texts.length ? of.texts[i] + " " : "").append(number(of.numbers[i]));
      setContentDescription(says);
      setFocusable(true);
    }
    float sp(float n) { return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, n, getResources().getDisplayMetrics()); }
    int columns() { return Math.max(1, (of.numbers.length + 6) / 7); }
    @Override protected void onMeasure(int w, int h) {
      int wide = getDefaultSize(of.dp(240), w);
      setMeasuredDimension(wide, of.name.equals("heat") ? Math.round(sp(22) + 7 * cell(wide)) : getDefaultSize(of.dp(100), h));
    }
    float cell(int wide) { return Math.min(of.dp(24), (float)wide / columns()); }
    void words(Canvas c, String text, float x, float y, Paint.Align side, float room) {
      paint.setStyle(Paint.Style.FILL);
      paint.setColor(of.app.soft());
      paint.setTextSize(sp(12));
      paint.setTextAlign(side);
      c.drawText(TextUtils.ellipsize(text, new android.text.TextPaint(paint), room, TextUtils.TruncateAt.END).toString(), x, y, paint);
    }
    @Override protected void onDraw(Canvas c) {
      int n = of.numbers.length, w = getWidth(), h = getHeight(), main = of.app.main();
      boolean spark = of.name.equals("spark");
      words(c, of.label, 0, sp(12), Paint.Align.LEFT, w * 0.7f);
      if (n == 0) return;
      float top = sp(20);
      if (of.name.equals("heat")) {
        float size = cell(w), gap = Math.max(1, size * 0.12f);
        for (int i = 0; i < n; i++) {
          float part = (float)(Math.max(0, of.numbers[i]) / most), x = i / 7 * size, y = top + i % 7 * size;
          paint.setColor(part <= 0 ? of.app.quiet() : Main.mix(main, of.app.paper(), 0.25f + 0.75f * part));
          c.drawRoundRect(x, y, x + size - gap, y + size - gap, of.dp(4), of.dp(4), paint);
        }
        return;
      }
      if (!spark) words(c, number(most), w, sp(12), Paint.Align.RIGHT, w * 0.28f);
      float low = h - (spark ? of.dp(4) : sp(20)), zero = low - (float)((0 - least) / (most - least)) * (low - top), room = (float)w / n;
      if (of.kind.equals("line") || spark) {
        path.reset();
        float edge = of.dp(4);
        for (int i = 0; i < n; i++) {
          float x = !spark ? room * (i + 0.5f) : n == 1 ? w / 2f : edge + (w - 2 * edge) * i / (n - 1), y = low - (float)((of.numbers[i] - least) / (most - least)) * (low - top);
          if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
          if (i == n - 1) {
            paint.setColor(main);
            c.drawCircle(x, y, edge, paint);
          }
        }
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(of.dp(2.5f));
        paint.setStrokeJoin(Paint.Join.ROUND);
        paint.setColor(main);
        c.drawPath(path, paint);
      } else {
        paint.setColor(main);
        float gap = Math.min(of.dp(10), room * 0.25f);
        for (int i = 0; i < n; i++) {
          float y = low - (float)((of.numbers[i] - least) / (most - least)) * (low - top), r = Math.min(of.dp(5), (room - gap) / 2);
          c.drawRoundRect(i * room + gap / 2, Math.min(y, zero), (i + 1) * room - gap / 2, Math.max(y, zero), r, r, paint);
        }
      }
      if (spark) return;
      paint.setStyle(Paint.Style.FILL);
      paint.setColor(of.app.lines());
      c.drawRect(0, zero, w, zero + Math.max(1, of.dp(1)), paint);
      int each = Math.max(1, (int)Math.ceil(sp(34) / room));
      for (int i = 0; i < n && i < of.texts.length; i += each) words(c, of.texts[i], (i + 0.5f) * room, h - sp(4), Paint.Align.CENTER, room * each);
    }
  }

  // Always dark on white, also at night: a camera needs it.
  static class Code extends View {
    final More of;
    final Paint paint = new Paint();
    Code(More of) {
      super(of.app);
      this.of = of;
      setContentDescription(of.label + ", QR code");
      setFocusable(true);
    }
    @Override protected void onMeasure(int w, int h) {
      int size = Math.min(getDefaultSize(of.dp(240), w), of.dp(240));
      setMeasuredDimension(getDefaultSize(size, w), size);
    }
    @Override protected void onDraw(Canvas c) {
      int n = (int)of.value;
      if (n < 1 || of.text.length() < n * n) return;
      int each = Math.max(1, Math.min(getWidth(), getHeight()) / (n + 8)), size = each * (n + 8), left = (getWidth() - size) / 2;
      paint.setColor(0xFFFFFFFF);
      c.drawRect(left, 0, left + size, size, paint);
      paint.setColor(0xFF000000);
      for (int y = 0; y < n; y++) for (int x = 0; x < n; x++)
        if (of.text.charAt(y * n + x) == '1') c.drawRect(left + (x + 4) * each, (y + 4) * each, left + (x + 5) * each, (y + 5) * each, paint);
    }
  }

  // ---------- Places for parts ----------

  // Parts beside each other, that go on in the next line.
  static class Flow extends ViewGroup {
    final int gap;
    Flow(Main app) {
      super(app);
      gap = app.dp(8);
    }
    int place(int wide, boolean set) {
      int x = 0, y = getPaddingTop(), line = 0;
      boolean right = getLayoutDirection() == LAYOUT_DIRECTION_RTL;
      for (int i = 0; i < getChildCount(); i++) {
        View v = getChildAt(i);
        int w = v.getMeasuredWidth(), h = v.getMeasuredHeight();
        if (x > 0 && x + w > wide) {
          x = 0;
          y += line + gap;
          line = 0;
        }
        if (set) v.layout(right ? wide - x - w : x, y, right ? wide - x : x + w, y + h);
        x += w + gap;
        line = Math.max(line, h);
      }
      return y + line + getPaddingBottom();
    }
    @Override protected void onMeasure(int w, int h) {
      int wide = MeasureSpec.getMode(w) == MeasureSpec.UNSPECIFIED ? 10000 : MeasureSpec.getSize(w);
      for (int i = 0; i < getChildCount(); i++) getChildAt(i).measure(MeasureSpec.makeMeasureSpec(wide, MeasureSpec.AT_MOST), MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED));
      setMeasuredDimension(wide, place(wide, false));
    }
    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) { place(r - l, true); }
  }

  // grid(columns: 2) { }. All parts of a line are equally high.
  static class Cells extends LinearLayout {
    final int gap;
    int columns = 2;
    Cells(Main app) {
      super(app);
      setOrientation(VERTICAL);
      gap = app.dp(12);
    }
    int high(int at) {
      int high = 0;
      for (int i = at; i < at + columns && i < getChildCount(); i++) high = Math.max(high, getChildAt(i).getMeasuredHeight());
      return high;
    }
    @Override protected void onMeasure(int w, int h) {
      int wide = MeasureSpec.getMode(w) == MeasureSpec.UNSPECIFIED ? gap * 30 : MeasureSpec.getSize(w), each = Math.max(0, (wide - gap * (columns - 1)) / columns), all = 0;
      for (int i = 0; i < getChildCount(); i++) getChildAt(i).measure(MeasureSpec.makeMeasureSpec(each, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED));
      for (int i = 0; i < getChildCount(); i += columns) all += high(i) + (i > 0 ? gap : 0);
      setMeasuredDimension(wide, all);
    }
    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
      int wide = r - l, each = Math.max(0, (wide - gap * (columns - 1)) / columns), y = 0;
      boolean right = getLayoutDirection() == LAYOUT_DIRECTION_RTL;
      for (int i = 0; i < getChildCount(); i += columns) {
        int high = high(i);
        for (int k = 0; k < columns && i + k < getChildCount(); k++) {
          View v = getChildAt(i + k);
          int x = k * (each + gap);
          if (v.getMeasuredHeight() != high && v instanceof LinearLayout) v.measure(MeasureSpec.makeMeasureSpec(each, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(high, MeasureSpec.EXACTLY));
          v.layout(right ? wide - x - each : x, y, right ? wide - x : x + each, y + v.getMeasuredHeight());
        }
        y += high + gap;
      }
    }
  }

  // shelf { }: a row that the finger moves sideways
  static class Shelf extends HorizontalScrollView {
    final LinearLayout inside;
    Shelf(Main app) {
      super(app);
      inside = app.box(true);
      inside.setGravity(Gravity.TOP);
      setHorizontalScrollBarEnabled(false);
      addView(inside);
    }
  }

  // sheet("Filter", bind: open) { }: comes up from below, over the screen
  static class Sheet extends View {
    final Main app;
    final LinearLayout inside;
    final TextView title;
    Dialog box;
    int turn;
    Sheet(Main app) {
      super(app);
      this.app = app;
      inside = app.box(false);
      title = app.plain("", 20, app.ink(), true);
      title.setGravity(Gravity.START);
      title.setPadding(0, 0, 0, app.dp(14));
      title.setAccessibilityHeading(true);
    }
    void show(String name) {
      title.setText(name);
      title.setVisibility(name.isEmpty() ? GONE : VISIBLE);
      if (box != null || app.isFinishing()) return;
      box = new Dialog(app);
      box.requestWindowFeature(Window.FEATURE_NO_TITLE);
      LinearLayout all = app.box(false);
      all.setPadding(app.dp(20), app.dp(10), app.dp(20), app.dp(20));
      GradientDrawable d = app.round(app.paper(), 0);
      float r = app.dp(20);
      d.setCornerRadii(new float[]{r, r, r, r, 0, 0, 0, 0});
      all.setBackground(d);
      View line = new View(app); // shows that it can go away
      line.setBackground(app.round(app.lines(), 2));
      LayoutParams p = new LayoutParams(app.dp(40), app.dp(4));
      p.gravity = Gravity.CENTER_HORIZONTAL;
      p.bottomMargin = app.dp(14);
      all.addView(line, p);
      if (title.getParent() != null) ((ViewGroup)title.getParent()).removeView(title);
      if (inside.getParent() != null) ((ViewGroup)inside.getParent()).removeView(inside);
      all.addView(title, new LayoutParams(FULL, WRAP));
      ScrollView s = new ScrollView(app);
      s.addView(inside);
      all.addView(s, new LayoutParams(FULL, WRAP));
      box.setContentView(all, new ViewGroup.LayoutParams(FULL, WRAP));
      Window w = box.getWindow();
      w.setBackgroundDrawable(new ColorDrawable(0));
      w.setGravity(Gravity.BOTTOM);
      w.setLayout(Math.min(app.getResources().getDisplayMetrics().widthPixels, app.dp(640)), WRAP);
      w.setDimAmount(0.5f);
      w.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
      if (Main.moving()) w.setWindowAnimations(android.R.style.Animation_InputMethod);
      box.setOnCancelListener(x -> { // the person sent it away
        box = null;
        Main.act(getId(), 'V', ++turn, 0, null);
      });
      box.show();
      app.coverAgain();
    }
    void close() {
      if (box != null) box.dismiss(); // does not call the listener above
      box = null;
    }
  }

  // drawer("My shop") { }: this view has the parts of the open tab. The menu is over the whole screen while it is open.
  static class Drawer extends LinearLayout {
    final Main app;
    final LinearLayout inside, all;
    final TextView title, text;
    FrameLayout over; // null: it is closed
    ScrollView side;
    View dark;

    Drawer(Main app) {
      super(app);
      this.app = app;
      setOrientation(VERTICAL);
      all = app.box(false);
      title = app.plain("", 20, app.ink(), true);
      title.setAccessibilityHeading(true);
      text = app.plain("", 14, app.soft(), false);
      for (TextView t : new TextView[]{title, text}) {
        t.setGravity(Gravity.START);
        t.setPadding(app.dp(14), 0, app.dp(14), app.dp(2));
        all.addView(t, new LayoutParams(FULL, WRAP));
      }
      inside = app.box(false);
      LayoutParams p = new LayoutParams(FULL, WRAP);
      p.topMargin = app.dp(14);
      all.addView(inside, p);
    }

    void head(String name, String second) {
      Main.words(title, name);
      Main.words(text, second);
      text.setVisibility(second.isEmpty() ? GONE : VISIBLE);
    }

    static TextView row(Main app) {
      TextView t = new Button(app, null, 0);
      t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      t.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
      t.setMinHeight(app.dp(52));
      t.setPadding(app.dp(14), app.dp(8), app.dp(14), app.dp(8));
      t.setCompoundDrawablePadding(app.dp(14));
      t.setClickable(true);
      t.setFocusable(true);
      t.setOnClickListener(v -> {
        if (!v.isSelected()) app.top.scrollTo(0, 0);
        Main.tap(v.getId());
      });
      return t;
    }

    static void show(TextView t, String name, String icon, boolean open) {
      Main app = (Main)t.getContext();
      Main.words(t, name);
      int color = open ? app.main() : app.ink();
      t.setTextColor(color);
      t.setTypeface(open ? Main.medium() : null);
      t.setCompoundDrawablesRelativeWithIntrinsicBounds(app.icon(icon, 22, color), null, null, null);
      if (t.getBackground() == null || t.isSelected() != open) t.setBackground(new RippleDrawable(ColorStateList.valueOf(app.touch()), open ? app.round(app.tint(), 12) : null, app.round(-1, 12)));
      t.setSelected(open);
    }

    float away() { return side.getLayoutParams().width * (app.getResources().getConfiguration().getLayoutDirection() == LAYOUT_DIRECTION_RTL ? 1 : -1); }

    void open() {
      if (over != null) return;
      app.hideKeyboard();
      LinearLayout page = app.all;
      over = new FrameLayout(app);
      dark = new View(app);
      dark.setBackgroundColor(0x80000000);
      dark.setContentDescription("Close the menu");
      dark.setOnClickListener(v -> close());
      over.addView(dark, new FrameLayout.LayoutParams(FULL, FULL));
      side = new ScrollView(app);
      side.setFillViewport(true);
      side.setClickable(true); // a tap between the rows does not close it
      side.setBackgroundColor(app.paper());
      side.setDefaultFocusHighlightEnabled(false);
      boolean right = app.getResources().getConfiguration().getLayoutDirection() == LAYOUT_DIRECTION_RTL;
      int edge = right ? page.getPaddingRight() : page.getPaddingLeft(), gap = app.dp(12); // the camera can be at this side
      all.setPadding(gap + (right ? 0 : edge), page.getPaddingTop() + app.dp(16), gap + (right ? edge : 0), page.getPaddingBottom() + app.under + gap);
      if (all.getParent() != null) ((ViewGroup)all.getParent()).removeView(all);
      side.addView(all);
      over.addView(side, new FrameLayout.LayoutParams(Math.min(app.dp(300) + edge, page.getWidth() - app.dp(56)), FULL, Gravity.START));
      app.addContentView(over, new ViewGroup.LayoutParams(FULL, FULL));
      page.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS); // nothing behind it can be chosen
      page.setDescendantFocusability(FOCUS_BLOCK_DESCENDANTS);
      if (Build.VERSION.SDK_INT >= 28) side.setAccessibilityPaneTitle(title.getText());
      if (Main.moving()) {
        side.setTranslationX(away());
        side.animate().translationX(0).setDuration(200);
        dark.setAlpha(0);
        dark.animate().alpha(1).setDuration(200);
      }
      if (!side.isInTouchMode()) inside.requestFocus();
    }

    void close() {
      if (over == null) return;
      FrameLayout gone = over;
      over = null;
      app.all.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_AUTO);
      app.all.setDescendantFocusability(FOCUS_BEFORE_DESCENDANTS);
      Runnable end = () -> { if (gone.getParent() != null) ((ViewGroup)gone.getParent()).removeView(gone); };
      if (!Main.moving()) {
        end.run();
        return;
      }
      dark.setOnClickListener(null);
      dark.setClickable(false);
      dark.animate().alpha(0).setDuration(160);
      side.animate().translationX(away()).setDuration(160).withEndAction(end);
    }

    // A button or row in the menu: the person has chosen.
    void tapped(int id) {
      if (over == null) return;
      View v = inside.findViewById(id);
      if (v instanceof Main.Pill || v instanceof Main.Entry || v != null && v.getParent() == inside && v instanceof Button && !(v instanceof android.widget.CompoundButton)) close();
    }
  }

  // accordion("More") { }
  static class Opens extends LinearLayout {
    final Main app;
    final TextView title;
    final LinearLayout inside;
    Opens(Main app) {
      super(app);
      this.app = app;
      setOrientation(VERTICAL);
      title = new Button(app, null, 0);
      title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
      title.setTypeface(Main.medium());
      title.setTextColor(app.ink());
      title.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
      title.setMinHeight(app.dp(48));
      title.setClickable(true);
      title.setFocusable(true);
      title.setBackground(new RippleDrawable(ColorStateList.valueOf(app.touch()), null, new ColorDrawable(-1)));
      title.setOnClickListener(v -> Main.tap(getId()));
      addView(title, new LayoutParams(FULL, WRAP));
      inside = app.box(false);
      inside.setPadding(0, app.dp(4), 0, app.dp(12));
      addView(inside, new LayoutParams(FULL, WRAP));
      View line = new View(app);
      line.setBackgroundColor(app.lines());
      addView(line, new LayoutParams(FULL, Math.max(1, app.dp(1))));
    }
    void show(String name, boolean open) {
      Main.words(title, name);
      Drawable a = new Main.Arrow(app) {
        @Override public void draw(Canvas c) {
          c.save();
          if (open) c.rotate(180, getBounds().exactCenterX(), getBounds().exactCenterY());
          super.draw(c);
          c.restore();
        }
      };
      title.setCompoundDrawablesRelativeWithIntrinsicBounds(null, null, a, null);
      title.setContentDescription(name + (open ? ", open" : ", closed"));
      inside.setVisibility(open ? VISIBLE : GONE);
    }
  }

  // The screen itself: scrolls, and when it is at the top and there is refresh(...), pulling down loads again.
  static class Pull extends ScrollView {
    final Main app;
    final int slop;
    float x, y;
    boolean may, pulls;
    Pull(Main app) {
      super(app);
      this.app = app;
      slop = ViewConfiguration.get(app).getScaledTouchSlop();
    }
    static boolean canGoUp(ViewGroup of, float x, float y) { // a list below the finger that is not at its top
      for (int i = of.getChildCount() - 1; i >= 0; i--) {
        View v = of.getChildAt(i);
        float px = x + of.getScrollX() - v.getLeft(), py = y + of.getScrollY() - v.getTop();
        if (v.getVisibility() != VISIBLE || px < 0 || py < 0 || px >= v.getWidth() || py >= v.getHeight()) continue;
        return v instanceof AbsListView ? v.canScrollVertically(-1) : v instanceof ViewGroup && canGoUp((ViewGroup)v, px, py);
      }
      return false;
    }
    @Override public boolean dispatchTouchEvent(MotionEvent e) {
      More of = app.refresh;
      int what = e.getActionMasked();
      if (what == MotionEvent.ACTION_DOWN) {
        x = e.getX();
        y = e.getY();
        pulls = false;
        may = of != null && of.isAttachedToWindow() && !of.on && getScrollY() == 0 && !canGoUp(this, x, y);
      }
      if (!may) return super.dispatchTouchEvent(e);
      float far = e.getY() - y;
      if (!pulls && what == MotionEvent.ACTION_MOVE) {
        if (far < -slop || Math.abs(e.getX() - x) > slop) may = false;
        else if (far > slop * 1.5f) {
          pulls = true;
          MotionEvent stop = MotionEvent.obtain(e);
          stop.setAction(MotionEvent.ACTION_CANCEL);
          super.dispatchTouchEvent(stop);
          stop.recycle();
        }
      }
      if (!pulls) return super.dispatchTouchEvent(e);
      if (what == MotionEvent.ACTION_MOVE) of.pull(Math.max(0, Math.min(app.dp(72), Math.round((far - slop) / 2))));
      else if (what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL) {
        may = pulls = false;
        if (what == MotionEvent.ACTION_UP && of.high() >= app.dp(52)) {
          of.pull(app.dp(56));
          Main.tap(of.getId());
          postDelayed(() -> { if (!of.on) of.pull(0); }, 700);
        } else of.pull(0);
      }
      return true;
    }
  }

  // celebrate(): colored paper that falls once
  static class Paper extends View {
    static final int[] COLORS = {0xFFE8833A, 0xFF3A7DE8, 0xFFE84C6A, 0xFFF2C037, 0xFF35B37E};
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    final long since = android.os.SystemClock.uptimeMillis();
    final float[] all = new float[80 * 5];
    final float dp;
    Paper(Main app) {
      super(app);
      dp = app.dp(1);
      java.util.Random r = new java.util.Random();
      for (int i = 0; i < all.length; i++) all[i] = r.nextFloat();
      setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }
    @Override public boolean onTouchEvent(MotionEvent e) { return false; }
    @Override protected void onDraw(Canvas c) {
      float t = (android.os.SystemClock.uptimeMillis() - since) / 2200f;
      if (t >= 1) {
        post(() -> { if (getParent() != null) ((ViewGroup)getParent()).removeView(this); });
        return;
      }
      for (int i = 0; i < all.length; i += 5) {
        float px = (all[i] + (all[i + 1] - 0.5f) * 0.3f * t) * getWidth(), py = (t * (0.9f + all[i + 2] * 0.6f) - all[i + 3] * 0.35f) * getHeight(), size = (5 + 5 * all[i + 4]) * dp;
        paint.setColor(COLORS[i / 5 % COLORS.length]);
        paint.setAlpha(Math.round(255 * Math.min(1, (1 - t) * 3)));
        c.save();
        c.translate(px, py);
        c.rotate(360 * (all[i + 4] + t * 2));
        c.drawRect(-size / 2, -size / 4, size / 2, size / 4, paint);
        c.restore();
      }
      postInvalidateOnAnimation();
    }
  }
}

// sensor("steps", bind: steps): puts a whole number into the state. -1: the phone does not have it, or it is not allowed.
final class Sense implements SensorEventListener {
  static Sense waits; // for the person, who is asked about the steps
  static boolean asked;
  final More of;
  final SensorManager all;
  Sensor sensor;
  boolean runs, late;
  double wanted, sent;
  final float[] pull = new float[3]; // where down is, without the small shaking of a hand
  long shaken, wrote;

  Sense(More of) {
    this.of = of;
    all = (SensorManager)of.app.getSystemService(Context.SENSOR_SERVICE);
  }

  void told() { // the program has this number now
    if (!late) wanted = of.value;
    sent = of.value;
    if (of.getWindowVisibility() == View.VISIBLE) go(true);
  }

  static void allowed(boolean yes) {
    Sense s = waits;
    waits = null;
    if (s == null) return;
    if (yes) s.go(s.of.getWindowVisibility() == View.VISIBLE);
    else s.put(-1);
  }

  void go(boolean on) {
    if (on == runs) return;
    if (!on) {
      runs = false;
      all.unregisterListener(this);
      return;
    }
    if (of.kind.equals("steps") && Build.VERSION.SDK_INT >= 29 && of.app.checkSelfPermission("android.permission.ACTIVITY_RECOGNITION") != 0) {
      if (asked) {
        if (waits == null) put(-1);
        return;
      }
      asked = true;
      waits = this;
      of.app.requestPermissions(new String[]{"android.permission.ACTIVITY_RECOGNITION"}, Phone.STEPS);
      return;
    }
    int type = of.kind.equals("steps") ? Sensor.TYPE_STEP_DETECTOR : of.kind.equals("light") ? Sensor.TYPE_LIGHT : of.kind.equals("near") ? Sensor.TYPE_PROXIMITY : of.kind.equals("compass") ? Sensor.TYPE_ROTATION_VECTOR : Sensor.TYPE_ACCELEROMETER;
    boolean compass = type == Sensor.TYPE_ROTATION_VECTOR;
    if (sensor == null && (!compass || all.getDefaultSensor(Sensor.TYPE_MAGNETIC_FIELD) != null)) sensor = all.getDefaultSensor(type);
    if (sensor == null || !all.registerListener(this, sensor, SensorManager.SENSOR_DELAY_UI)) {
      put(-1);
      return;
    }
    if (wanted < 0 && of.kind.equals("steps")) wanted = 0; // it was not allowed before
    pull[0] = pull[1] = pull[2] = 0;
    runs = true;
  }

  @Override public void onAccuracyChanged(Sensor s, int now) { }
  @Override public void onSensorChanged(SensorEvent e) {
    float[] v = e.values;
    switch (of.kind) {
      case "steps": put(wanted + 1); break;
      case "light": if (Math.abs(v[0] - wanted) > wanted * 0.05) put(v[0]); break;
      case "near": put(v[0] < Math.min(5, e.sensor.getMaximumRange()) ? 1 : 0); break;
      case "shake":
        double strong = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) / SensorManager.GRAVITY_EARTH;
        long now = System.currentTimeMillis();
        if (strong > 2.2 && now - shaken > 1000) {
          shaken = now;
          put(wanted + 1);
        }
        break;
      case "compass":
        float[] r = new float[9], turned = new float[3];
        SensorManager.getRotationMatrixFromVector(r, v);
        SensorManager.getOrientation(r, turned);
        angle((Math.toDegrees(turned[0]) + 360) % 360);
        break;
      default:
        boolean first = pull[0] == 0 && pull[1] == 0 && pull[2] == 0;
        for (int i = 0; i < 3; i++) pull[i] = first ? v[i] : pull[i] + (v[i] - pull[i]) * 0.3f;
        int way = of.app.getWindowManager().getDefaultDisplay().getRotation(); // the screen can be on its side
        float x = way == 1 ? -pull[1] : way == 2 ? -pull[0] : way == 3 ? pull[1] : pull[0], y = way == 1 ? pull[0] : way == 2 ? -pull[1] : way == 3 ? -pull[0] : pull[1], z = pull[2];
        angle(Math.toDegrees(of.kind.equals("tilt") ? Math.atan2(y, Math.hypot(x, z)) : Math.atan2(-x, Math.hypot(y, z))));
    }
  }

  void angle(double now) { if (Math.abs(now - wanted) >= 2) put(now); } // a hand is never quite still

  // At most ten times in a second. The last number always arrives.
  void put(double now) {
    wanted = Math.rint(now);
    if (late || wanted == sent) return;
    late = true;
    of.app.screen.postDelayed(() -> {
      late = false;
      if (wanted == sent) return;
      sent = wanted;
      wrote = System.currentTimeMillis();
      of.value = sent;
      of.send((long)sent, null);
    }, Math.max(0, 100 - (System.currentTimeMillis() - wrote)));
  }
}
