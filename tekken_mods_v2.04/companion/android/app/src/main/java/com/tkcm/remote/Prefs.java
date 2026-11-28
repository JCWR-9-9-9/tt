package com.tkcm.remote;

import android.content.Context;
import android.content.SharedPreferences;

/**
 * Where the console's address and PIN are remembered between launches.
 *
 * <p>The PIN changes whenever the console reloads the plugin, so this is a convenience, not a credential:
 * a stale PIN costs one failed request and the pairing screen is shown again. Nothing here is encrypted
 * because nothing here is secret - the PIN is printed on the TV in front of the player.
 */
final class Prefs {
    private static final String FILE = "tkcm";
    private static final String K_HOST = "host";
    private static final String K_PIN = "pin";

    private final SharedPreferences sp;

    Prefs(Context c) {
        sp = c.getApplicationContext().getSharedPreferences(FILE, Context.MODE_PRIVATE);
    }

    String host() {
        return sp.getString(K_HOST, "");
    }

    String pin() {
        return sp.getString(K_PIN, "");
    }

    void save(String host, String pin) {
        sp.edit().putString(K_HOST, host).putString(K_PIN, pin).apply();
    }

    void clear() {
        sp.edit().clear().apply();
    }
}
