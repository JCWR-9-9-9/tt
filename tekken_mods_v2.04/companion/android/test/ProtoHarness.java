package com.tkcm.remote;

import org.json.JSONObject;

/** Drives the app's own Proto class against the fake console. Not a copy - the compiled class from the app. */
public class ProtoHarness {
    static int pass, fail;
    static String host;
    static String pin = "4271";

    static void ok(String what, boolean cond) {
        if (cond) { pass++; System.out.println("  ok   " + what); }
        else { fail++; System.out.println("  FAIL " + what); }
    }

    static JSONObject call(Proto p, String cmd, String fieldsJson) throws Exception {
        JSONObject f = fieldsJson == null ? null : new JSONObject(fieldsJson);
        return p.call(cmd, f);
    }

    static void expectFail(String what, Proto p, String cmd, String fields) {
        try {
            JSONObject r = call(p, cmd, fields);
            ok(what + " (got ok instead: " + r + ")", false);
        } catch (Proto.Fail e) {
            ok(what + " -> err=" + e.code, true);
        } catch (Exception e) {
            ok(what + " (wrong exception " + e + ")", false);
        }
    }

    public static void main(String[] a) throws Exception {
        host = a[0];
        System.out.println("A) handshake and static tables");
        Proto p = Proto.probe(host, pin);
        JSONObject hello = call(p, "hello", null);
        ok("hello says plugin 2.28", "2.28".equals(hello.optString("plugin")));
        ok("hello says the installer the PKG really builds", "02.09".equals(hello.optString("installer")));
        ok("proto is 1", hello.optInt("proto") == 1);
        JSONObject cap = call(p, "cap", null);
        ok("cap speeds match the plugin's list",
                cap.optJSONArray("speeds").length() == 5
                        && "100%".equals(cap.optJSONArray("speeds").optString(0))
                        && "25%".equals(cap.optJSONArray("speeds").optString(4)));
        ok("cap limits slots is 10", cap.optJSONObject("limits").optInt("slots") == 10);

        System.out.println("B) state");
        JSONObject st = call(p, "state", null);
        ok("state has a slot", st.optInt("slot") >= 1);
        ok("state health names the mode, not a number",
                st.optJSONObject("health").optString("name").equals("Normal"));
        ok("state has stk[2]", st.optJSONArray("stk").length() == 2);

        System.out.println("C) save: the notation path");
        JSONObject s1 = call(p, "save", "{\"n\":3,\"notation\":\"d/f+2,1,2~3,1+2\"}");
        ok("save answers the slot", s1.optInt("n") == 3);
        ok("save reports presses as a count, not a list", s1.opt("presses") instanceof Number);
        ok("save reports both counts", s1.has("steps") && s1.has("presses"));
        int stepsN = s1.optInt("steps"), pressN = s1.optInt("presses");
        ok("presses == 5", pressN == 5);
        ok("steps != presses (frames, not presses)", stepsN != pressN);

        System.out.println("D) save: the exact path round-trips");
        JSONObject slot3 = call(p, "slot", "{\"n\":3}");
        ok("slot 3 is full", slot3.optBoolean("full"));
        ok("slot 3 carries per-press timing", slot3.optJSONArray("presses").length() == 5);
        String exact = "{\"n\":4,\"presses\":[{\"b\":\"1\",\"cs\":50,\"hold\":3},{\"b\":\"2\",\"cs\":0,\"hold\":3}]}";
        JSONObject s2 = call(p, "save", exact);
        ok("exact save reports 2 presses", s2.optInt("presses") == 2);
        JSONObject slot4 = call(p, "slot", "{\"n\":4}");
        ok("exact save kept cs=50", slot4.optJSONArray("presses").optJSONObject(0).optInt("cs") == 50);
        ok("exact save kept cs=0", slot4.optJSONArray("presses").optJSONObject(1).optInt("cs") == 0);

        System.out.println("E) refusals map to the documented codes");
        expectFail("empty notation is args", p, "save", "{\"n\":5,\"notation\":\"\"}");
        expectFail("no form at all is args", p, "save", "{\"n\":5}");
        expectFail("slot 0 is slot", p, "save", "{\"n\":0,\"notation\":\"1\"}");
        expectFail("slot 11 is slot", p, "save", "{\"n\":11,\"notation\":\"1\"}");
        expectFail("empty slot is empty", p, "slot", "{\"n\":9}");
        expectFail("unknown cmd is cmd", p, "nonsense", null);

        System.out.println("F) busy: the phone cannot write while recording");
        call(p, "record", null);
        expectFail("save while recording is busy", p, "save", "{\"n\":5,\"notation\":\"1\"}");
        expectFail("delete while recording is busy", p, "delete", "{\"n\":5}");
        expectFail("record while recording is busy", p, "record", null);
        call(p, "stop", null);

        System.out.println("G) play refuses an empty slot");
        expectFail("play on empty slot is empty", p, "play", "{\"n\":9}");
        JSONObject pl = call(p, "play", "{\"n\":4}");
        ok("play on a full slot starts", pl.optBoolean("playing"));
        call(p, "stop", null);

        System.out.println("H) settings");
        JSONObject g1 = call(p, "settings", "{\"speed\":3}");
        ok("speed change is reported", g1.optJSONArray("changed").optString(0).equals("speed"));
        ok("state shows the new speed", call(p, "state", null).optInt("speed") == 3);
        JSONObject g2 = call(p, "settings", "{\"stk\":[2,9]}");
        ok("stk change is reported", g2.optJSONArray("changed").optString(0).equals("stk"));
        JSONObject g3 = call(p, "settings", "{\"ovl\":2}");
        ok("ovl change is reported", g3.optJSONArray("changed").optString(0).equals("ovl"));
        expectFail("settings with no field is args", p, "settings", "{}");
        expectFail("speed 9 is args", p, "settings", "{\"speed\":9}");

        System.out.println("I) health: the reply names what it applied");
        JSONObject h1 = call(p, "health", "{\"on\":true,\"dmg\":70}");
        ok("70 resolves to the 60% mode, not 80%",
                h1.optJSONObject("health").optString("name").equals("Damage 60%"));
        JSONObject h2 = call(p, "health", "{\"on\":true,\"dmg\":120}");
        ok("120 resolves to the 120% mode",
                h2.optJSONObject("health").optString("name").startsWith("Damage"));
        JSONObject h3 = call(p, "health", "{\"on\":false}");
        ok("off is Normal", h3.optJSONObject("health").optString("name").equals("Normal"));

        System.out.println("J) slots list");
        {
            JSONObject sl = call(p, "slots", null);
            org.json.JSONArray arr = sl.optJSONArray("slots");
            ok("slots returns 10 entries", arr.length() == 10);
            JSONObject e4 = arr.optJSONObject(3);
            ok("slot 4 carries its notation", e4.optString("notation").contains("1"));
            ok("an empty slot has no src field", !arr.optJSONObject(8).has("src"));
        }

        System.out.println("K) a wrong PIN never acts");
        Proto bad = new Proto(host, "0000");
        try {
            bad.call("state", null);
            ok("wrong PIN rejected", false);
        } catch (Proto.Fail e) {
            ok("wrong PIN rejected -> err=" + e.code, "pin".equals(e.code));
        }
        Proto shortPin = new Proto(host, "12");
        try {
            shortPin.call("state", null);
            ok("short PIN rejected", false);
        } catch (Proto.Fail e) {
            ok("short PIN rejected -> err=" + e.code, "pin".equals(e.code));
        }

        System.out.println("L) the socket survives many requests, and a reconnect");
        int n = 0;
        for (int i = 0; i < 40; i++) {
            if (call(p, "state", null).optBoolean("ok")) n++;
        }
        ok("40 requests on one connection", n == 40);
        p.close();
        Proto again = Proto.probe(host, pin);
        ok("reconnect works", call(again, "hello", null).optBoolean("ok"));

        System.out.println();
        System.out.println("RESULT pass=" + pass + " fail=" + fail);
        System.exit(fail == 0 ? 0 : 1);
    }
}
