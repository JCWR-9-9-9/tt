package com.tkcm.remote;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * The companion screen: pair, watch the console, and drive it.
 *
 * <p>Two rules shape the code. The socket never touches the UI thread, because a console that dropped off
 * the Wi-Fi would otherwise freeze the app for the whole timeout. And every control is redrawn from the
 * console's own reply, never from what the phone just asked for - the plugin is allowed to refuse, to
 * clamp a percentage to the nearest mode it can write, or to be busy recording, and the screen must show
 * what actually happened.
 */
public class MainActivity extends Activity {
    private static final int POLL_MS = 1000;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService net = Executors.newSingleThreadExecutor();

    private Prefs prefs;
    private Proto proto;
    private Caps caps = new Caps();
    private boolean busy;                 // one request in flight; the UI dims while it is
    private volatile boolean polling;

    private EditText hostIn, pinIn;
    private TextView statusView, stateView;
    private LinearLayout slotsBox, editorBox;
    private Spinner speedSpin, ovlSpin;
    private Switch healthOn;
    private SeekBar healthDmg;
    private TextView healthLabel;
    private Spinner healthWho;
    private Button connectBtn, recBtn, playBtn, stopBtn;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = new Prefs(this);
        setContentView(buildUi());
        String h = prefs.host(), p = prefs.pin();
        hostIn.setText(h);
        pinIn.setText(p);
        if (!h.isEmpty() && !p.isEmpty()) connect(h, p);
    }

    @Override
    protected void onDestroy() {
        polling = false;
        net.shutdownNow();
        if (proto != null) proto.close();
        super.onDestroy();
    }

    // ---------------------------------------------------------------- layout

    private View buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(12);
        root.setPadding(pad, pad, pad, pad);

        root.addView(sectionLabel("Console"));
        hostIn = field("192.168.1.50", InputType.TYPE_CLASS_TEXT);
        pinIn = field("4-digit PIN", InputType.TYPE_CLASS_NUMBER);
        pinIn.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(4)});
        root.addView(hostIn);
        root.addView(pinIn);

        connectBtn = button("Connect", v -> {
            String h = hostIn.getText().toString().trim();
            String p = pinIn.getText().toString().trim();
            if (h.isEmpty() || p.length() != 4) {
                toast("Enter the address and the 4-digit PIN from the console notification");
                return;
            }
            prefs.save(h, p);
            connect(h, p);
        });
        root.addView(connectBtn);

        statusView = text("");
        statusView.setTextSize(13);
        root.addView(statusView);

        root.addView(sectionLabel("State"));
        stateView = text("not connected");
        stateView.setTextSize(13);
        stateView.setPadding(0, 0, 0, dp(8));
        root.addView(stateView);

        root.addView(sectionLabel("Controls"));
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        recBtn = button("Record", v -> send("record", null, r -> stateView.setText("recording")));
        playBtn = button("Play", v -> {
            JSONObject f = new JSONObject();
            try {
                f.put("n", currentSlot());
            } catch (Exception ignored) {
            }
            send("play", f, r -> stateView.setText("playing"));
        });
        stopBtn = button("Stop", v -> send("stop", null, r -> stateView.setText("stopped")));
        row.addView(recBtn, weight());
        row.addView(playBtn, weight());
        row.addView(stopBtn, weight());
        root.addView(row);

        root.addView(sectionLabel("Slots"));
        slotsBox = new LinearLayout(this);
        slotsBox.setOrientation(LinearLayout.VERTICAL);
        root.addView(slotsBox);

        root.addView(sectionLabel("Settings"));
        root.addView(text("Speed"));
        speedSpin = new Spinner(this);
        root.addView(speedSpin);
        root.addView(text("Overlay layout"));
        ovlSpin = new Spinner(this);
        root.addView(ovlSpin);

        root.addView(sectionLabel("Damage %"));
        healthOn = new Switch(this);
        healthOn.setText("Apply a damage percentage");
        root.addView(healthOn);
        // The plugin cannot tell which player a phone means from the console's menu cursor, so the phone
        // says it. Without this the request lands on whichever row the console's menu happens to be on.
        healthWho = new Spinner(this);
        ArrayAdapter<String> who = new ArrayAdapter<>(this,
                android.R.layout.simple_spinner_dropdown_item, new String[]{"Player 1", "Player 2"});
        healthWho.setAdapter(who);
        root.addView(healthWho);
        healthWho.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> a, View v, int pos, long id) {
                if (busy) return;
                if (healthOn.isChecked()) pushHealth();
            }

            public void onNothingSelected(AdapterView<?> a) {
            }
        });
        healthLabel = text("Normal");
        healthLabel.setTextSize(13);
        root.addView(healthLabel);
        healthDmg = new SeekBar(this);
        healthDmg.setMax(200);
        healthDmg.setProgress(100);
        root.addView(healthDmg);
        healthDmg.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar s, int v, boolean fromUser) {
                healthLabel.setText("asking for " + v + "% (the reply names what it applied)");
            }

            public void onStartTrackingTouch(SeekBar s) {
            }

            public void onStopTrackingTouch(SeekBar s) {
                pushHealth();
            }
        });
        healthOn.setOnCheckedChangeListener((v, checked) -> {
            healthDmg.setEnabled(checked);
            pushHealth();
        });

        root.addView(sectionLabel("Combo editor"));
        editorBox = new LinearLayout(this);
        editorBox.setOrientation(LinearLayout.VERTICAL);
        buildEditor();
        root.addView(editorBox);

        ScrollView sc = new ScrollView(this);
        sc.addView(root);
        return sc;
    }

    private EditText slotIn, notationIn;
    private int editorSlot = 1;

    private void buildEditor() {
        editorBox.removeAllViews();
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.addView(text("Slot"));
        slotIn = field("1", InputType.TYPE_CLASS_NUMBER);
        slotIn.setText(String.valueOf(editorSlot));
        row.addView(slotIn, weight());
        editorBox.addView(row);

        notationIn = field("d/f+2,1,2~3,1+2", InputType.TYPE_CLASS_TEXT);
        editorBox.addView(notationIn);
        editorBox.addView(text("',' is a 0.20 s gap, '~' is back to back, '+' joins a press"));

        LinearLayout btns = new LinearLayout(this);
        btns.setOrientation(LinearLayout.HORIZONTAL);
        btns.addView(button("Save", v -> {
            int n = parseSlot();
            if (n < 0) return;
            JSONObject f = new JSONObject();
            try {
                f.put("n", n);
                f.put("notation", notationIn.getText().toString().trim());
            } catch (Exception ignored) {
            }
            send("save", f, r -> {
                toast("saved slot " + n + " (" + r.optInt("presses") + " presses, "
                        + r.optInt("steps") + " frames)");
                refreshSlots();
            });
        }), weight());
        btns.addView(button("Load", v -> {
            int n = parseSlot();
            if (n < 0) return;
            JSONObject f = new JSONObject();
            try {
                f.put("n", n);
            } catch (Exception ignored) {
            }
            send("slot", f, r -> notationIn.setText(r.optString("notation", "")));
        }), weight());
        btns.addView(button("Delete", v -> {
            int n = parseSlot();
            if (n < 0) return;
            JSONObject f = new JSONObject();
            try {
                f.put("n", n);
            } catch (Exception ignored) {
            }
            send("delete", f, r -> {
                toast("slot " + n + " cleared");
                refreshSlots();
            });
        }), weight());
        editorBox.addView(btns);
    }

    private int parseSlot() {
        try {
            int n = Integer.parseInt(slotIn.getText().toString().trim());
            if (!caps.slotValid(n)) {
                toast("slot must be 1.." + caps.maxSlots);
                return -1;
            }
            editorSlot = n;
            return n;
        } catch (NumberFormatException e) {
            toast("slot must be a number");
            return -1;
        }
    }

    private int currentSlot() {
        try {
            return Integer.parseInt(slotIn.getText().toString().trim());
        } catch (Exception e) {
            return 1;
        }
    }

    // ---------------------------------------------------------------- work

    private void connect(String host, String pin) {
        setBusy(true, "connecting to " + host + "...");
        net.execute(() -> {
            try {
                if (proto != null) proto.close();
                Proto p = Proto.probe(host, pin);
                JSONObject hello = p.call("hello", null);
                JSONObject cap = p.call("cap", null);
                Caps c = Caps.parse(cap);
                ui.post(() -> {
                    proto = p;
                    caps = c;
                    wireSpinners();
                    String ver = hello.optString("plugin", "?");
                    String inst = hello.optString("installer", "?");
                    boolean game = hello.optBoolean("game", false);
                    statusView.setText("connected to plugin " + ver + " (installer " + inst + ")"
                            + (game ? "" : " - Tekken is not the running title"));
                    setBusy(false, null);
                    startPolling();
                    refreshSlots();
                });
            } catch (Proto.Fail f) {
                ui.post(() -> {
                    setBusy(false, null);
                    statusView.setText(explain(f));
                });
            }
        });
    }

    private void startPolling() {
        if (polling) return;
        polling = true;
        net.execute(() -> {
            while (polling) {
                try {
                    JSONObject s = proto.call("state", null);
                    ui.post(() -> renderState(s));
                } catch (Proto.Fail f) {
                    ui.post(() -> {
                        polling = false;
                        statusView.setText(explain(f));
                    });
                    return;
                }
                try {
                    Thread.sleep(POLL_MS);
                } catch (InterruptedException e) {
                    return;
                }
            }
        });
    }

    private interface Done {
        void run(JSONObject r);
    }

    /** Runs one command off the UI thread and hands the reply back to it. */
    private void send(String cmd, JSONObject fields, Done done) {
        if (proto == null) {
            toast("not connected");
            return;
        }
        setBusy(true, null);
        net.execute(() -> {
            try {
                JSONObject r = proto.call(cmd, fields);
                ui.post(() -> {
                    setBusy(false, null);
                    done.run(r);
                });
            } catch (Proto.Fail f) {
                ui.post(() -> {
                    setBusy(false, null);
                    statusView.setText(explain(f));
                    toast(explain(f));
                });
            }
        });
    }

    private void refreshSlots() {
        if (proto == null) return;
        net.execute(() -> {
            try {
                JSONObject r = proto.call("slots", null);
                ui.post(() -> renderSlots(r.optJSONArray("slots")));
            } catch (Proto.Fail f) {
                ui.post(() -> statusView.setText(explain(f)));
            }
        });
    }

    // ---------------------------------------------------------------- render

    private void renderState(JSONObject s) {
        StringBuilder sb = new StringBuilder();
        sb.append("slot ").append(s.optInt("slot")).append("  |  ");
        sb.append("speed ").append(caps.speedLabel(s.optInt("speed", -1))).append("  |  ");
        sb.append("overlay ").append(caps.ovlLabel(s.optInt("ovl", -1))).append('\n');
        JSONArray stk = s.optJSONArray("stk");
        if (stk != null && stk.length() == 2) {
            sb.append("stick slots ").append(stk.optInt(0)).append(",").append(stk.optInt(1)).append("  |  ");
        }
        sb.append(s.optBoolean("recording") ? "RECORDING" : "idle");
        if (s.optBoolean("playing")) sb.append("  |  PLAYING");
        if (s.optBoolean("menu_open")) sb.append("  |  menu open");
        if (s.optBoolean("cfg_dirty")) sb.append("  |  unsaved changes");
        JSONObject h = s.optJSONObject("health");
        if (h != null) {
            // The reply carries both players; show the one this screen is pointed at, so a P2 write is not
            // reported with P1's mode.
            JSONObject hp = h.optJSONObject("p2");
            boolean p2 = healthWho != null && healthWho.getSelectedItemPosition() == 1;
            String shown = (p2 && hp != null) ? hp.optString("name", "?") : h.optString("name", "?");
            int shownMode = (p2 && hp != null) ? hp.optInt("mode", 0) : h.optInt("mode", 0);
            sb.append("\nhealth P").append(p2 ? 2 : 1).append(": ").append(shown);
            if (!h.optBoolean("ok", true)) sb.append("  (a percentage cannot be applied here)");
            healthLabel.setText(shown);
            healthOn.setChecked(shownMode != 0);
        }
        stateView.setText(sb.toString());

        JSONArray full = s.optJSONArray("slots_full");
        if (full != null) updateSlotButtons(full);
    }

    private void renderSlots(JSONArray arr) {
        slotsBox.removeAllViews();
        if (arr == null) return;
        for (int i = 0; i < arr.length(); i++) {
            JSONObject e = arr.optJSONObject(i);
            if (e == null) continue;
            int n = e.optInt("n");
            boolean fullSlot = e.optBoolean("full");
            String note = e.optString("notation", "");
            String src = e.optString("src", "");
            String line = "Slot " + n + "  " + (fullSlot ? "[" + e.optInt("presses") + " presses]" : "(empty)");
            if (!src.isEmpty()) line += "  " + src;
            if (!note.isEmpty()) line += "\n    " + note;
            TextView t = text(line);
            t.setTextSize(13);
            t.setPadding(0, dp(4), 0, dp(4));
            final int slot = n;
            t.setOnClickListener(v -> {
                editorSlot = slot;
                slotIn.setText(String.valueOf(slot));
                JSONObject f = new JSONObject();
                try {
                    f.put("n", slot);
                } catch (Exception ignored) {
                }
                send("slot", f, r -> notationIn.setText(r.optString("notation", "")));
            });
            slotsBox.addView(t);
        }
    }

    private void updateSlotButtons(JSONArray full) {
        List<String> set = new ArrayList<>();
        for (int i = 0; i < full.length(); i++) set.add(full.optString(i));
        for (int i = 0; i < slotsBox.getChildCount(); i++) {
            View v = slotsBox.getChildAt(i);
            if (!(v instanceof TextView)) continue;
            String txt = ((TextView) v).getText().toString();
            int n = slotNumber(txt);
            if (n < 0) continue;
            boolean has = set.contains(String.valueOf(n));
            v.setAlpha(has ? 1f : 0.55f);
        }
    }

    private static int slotNumber(String txt) {
        if (!txt.startsWith("Slot ")) return -1;
        int end = 5;
        while (end < txt.length() && Character.isDigit(txt.charAt(end))) end++;
        try {
            return Integer.parseInt(txt.substring(5, end));
        } catch (Exception e) {
            return -1;
        }
    }

    private void wireSpinners() {
        ArrayAdapter<String> sp = new ArrayAdapter<>(this,
                android.R.layout.simple_spinner_dropdown_item, caps.speeds);
        speedSpin.setAdapter(sp);
        speedSpin.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> a, View v, int pos, long id) {
                if (busy) return;      // the poll is repainting the list, not the user choosing
                JSONObject f = new JSONObject();
                try {
                    f.put("speed", pos);
                } catch (Exception ignored) {
                }
                send("settings", f, r -> toast("speed set"));
            }

            public void onNothingSelected(AdapterView<?> a) {
            }
        });
        ArrayAdapter<String> ov = new ArrayAdapter<>(this,
                android.R.layout.simple_spinner_dropdown_item, caps.ovls);
        ovlSpin.setAdapter(ov);
        ovlSpin.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> a, View v, int pos, long id) {
                if (busy) return;
                JSONObject f = new JSONObject();
                try {
                    f.put("ovl", pos);
                } catch (Exception ignored) {
                }
                send("settings", f, r -> toast("overlay set"));
            }

            public void onNothingSelected(AdapterView<?> a) {
            }
        });
    }

    private void pushHealth() {
        JSONObject f = new JSONObject();
        try {
            f.put("on", healthOn.isChecked());
            f.put("p", healthWho.getSelectedItemPosition() + 1);   // 1 or 2: the plugin has no cursor to read
            if (healthOn.isChecked()) f.put("dmg", healthDmg.getProgress());
        } catch (Exception ignored) {
        }
        send("health", f, r -> {
            JSONObject h = r.optJSONObject("health");
            if (h != null) {
                healthLabel.setText(h.optString("name", "?"));
                if (!h.optBoolean("ok", true)) {
                    toast("the console cannot apply a percentage right now");
                }
            }
        });
    }

    private void setBusy(boolean b, String msg) {
        busy = b;
        if (msg != null) statusView.setText(msg);
        connectBtn.setEnabled(!b);
        recBtn.setEnabled(!b);
        playBtn.setEnabled(!b);
        stopBtn.setEnabled(!b);
    }

    /** Turns a protocol error into something a player can act on. */
    private String explain(Proto.Fail f) {
        switch (f.code) {
            case "pin":
                return "Wrong PIN - read the four digits in the console's load notification.";
            case "connect":
            case "io":
                return "Cannot reach the console: " + f.msg;
            case "busy":
                return "The console is recording or playing - stop it first.";
            case "empty":
                return "That slot is empty.";
            case "full":
                return "That combo is too long for the console's buffer.";
            case "notation":
                return "The combo text has a typo: " + f.msg;
            case "slot":
                return "Slot must be 1.." + caps.maxSlots + ".";
            case "proto":
                return "Something else answered on port 9876: " + f.msg;
            default:
                return f.msg != null ? f.msg : ("refused: " + f.code);
        }
    }

    // ---------------------------------------------------------------- small

    private TextView sectionLabel(String s) {
        TextView t = text(s);
        t.setTextSize(12);
        t.setPadding(0, dp(14), 0, dp(4));
        t.setAllCaps(true);
        return t;
    }

    private TextView text(String s) {
        TextView t = new TextView(this);
        t.setText(s);
        return t;
    }

    private EditText field(String hint, int type) {
        EditText e = new EditText(this);
        e.setHint(hint);
        e.setInputType(type);
        e.setSingleLine(true);
        return e;
    }

    private Button button(String label, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(label);
        b.setOnClickListener(l);
        return b;
    }

    private LinearLayout.LayoutParams weight() {
        return new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private void toast(String s) {
        Toast.makeText(this, s, Toast.LENGTH_SHORT).show();
    }
}
