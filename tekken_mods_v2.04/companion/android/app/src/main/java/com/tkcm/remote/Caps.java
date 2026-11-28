package com.tkcm.remote;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * The static tables from {@code cap}, decoded once after {@code hello}.
 *
 * <p>The console owns these lists - speed labels, overlay layouts, the button glyphs - and the phone must
 * not hardcode its own copy: a later plugin that adds a speed would otherwise be labelled wrongly instead
 * of just working. Anything missing from the reply keeps a neutral fallback so the UI still draws.
 */
final class Caps {
    String[] speeds = {"100%"};
    String[] ovls = {"Auto"};
    String[] buttons = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    int gapDef = 20;
    int gapZero = 0;
    int gapMax = 500;
    int maxSteps = 18000;
    int maxSlots = 10;
    int maxNotation = 96;

    static Caps parse(JSONObject o) {
        Caps c = new Caps();
        c.speeds = strings(o.optJSONArray("speeds"), c.speeds);
        c.ovls = strings(o.optJSONArray("ovls"), c.ovls);
        c.buttons = strings(o.optJSONArray("buttons"), c.buttons);
        JSONObject gaps = o.optJSONObject("gaps");
        if (gaps != null) {
            c.gapDef = gaps.optInt("def", c.gapDef);
            c.gapZero = gaps.optInt("zero", c.gapZero);
            c.gapMax = gaps.optInt("max", c.gapMax);
        }
        JSONObject lim = o.optJSONObject("limits");
        if (lim != null) {
            c.maxSteps = lim.optInt("steps", c.maxSteps);
            c.maxSlots = lim.optInt("slots", c.maxSlots);
            c.maxNotation = lim.optInt("notation", c.maxNotation);
        }
        return c;
    }

    private static String[] strings(JSONArray a, String[] fallback) {
        if (a == null || a.length() == 0) return fallback;
        String[] out = new String[a.length()];
        for (int i = 0; i < a.length(); i++) out[i] = a.optString(i, fallback[0]);
        return out;
    }

    /** The label for a speed index, or the number itself if the console sent a shorter list. */
    String speedLabel(int i) {
        return i >= 0 && i < speeds.length ? speeds[i] : "#" + i;
    }

    String ovlLabel(int i) {
        return i >= 0 && i < ovls.length ? ovls[i] : "#" + i;
    }

    /** A slot is 1..maxSlots; the reply uses one-based numbers throughout. */
    boolean slotValid(int n) {
        return n >= 1 && n <= maxSlots;
    }
}
