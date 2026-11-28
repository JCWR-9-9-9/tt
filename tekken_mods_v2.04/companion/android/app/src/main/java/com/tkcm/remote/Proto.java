package com.tkcm.remote;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;

/**
 * The wire half of the companion: one JSON object per line over TCP 9876.
 *
 * <p>The plugin is a single-threaded server that answers one request at a time on a connection, and closes
 * it after 60 s idle. So the connection is opened lazily, kept while the screen is open, and the PIN is
 * re-sent with every request - the server has no session, and a reconnect after the console reloads (which
 * draws a new PIN) fails on the first reply rather than silently acting on a stale one.
 */
final class Proto {
    static final int PORT = 9876;
    /** The server drops a line longer than this rather than reading part of it. */
    static final int LINE_MAX = 4096;
    /** A read this long means the console is gone; shorter than the server's own 60 s idle close. */
    static final int TIMEOUT_MS = 5000;

    private final String host;
    private final int port;
    private final String pin;
    private Socket sock;
    private BufferedInputStream in;
    private BufferedOutputStream out;

    Proto(String host, String pin) {
        this(host, PORT, pin);
    }

    Proto(String host, int port, String pin) {
        this.host = host;
        this.port = port;
        this.pin = pin;
    }

    /** A failure the UI can show. {@code code} is the protocol's own {@code err}, or one we invented. */
    static final class Fail extends Exception {
        final String code;
        final String msg;

        Fail(String code, String msg) {
            super(msg == null ? code : msg);
            this.code = code;
            this.msg = msg;
        }
    }

    private void connect() throws Fail {
        close();
        try {
            sock = new Socket();
            sock.connect(new InetSocketAddress(host, port), TIMEOUT_MS);
            sock.setSoTimeout(TIMEOUT_MS);
            sock.setTcpNoDelay(true);   // answers are tiny and the UI polls; Nagle only adds latency
            in = new BufferedInputStream(sock.getInputStream(), LINE_MAX);
            out = new BufferedOutputStream(sock.getOutputStream(), LINE_MAX);
        } catch (IOException e) {
            close();
            throw new Fail("connect", "Cannot reach " + host + ":" + port + " - " + reason(e));
        }
    }

    /**
     * Sends one command and returns the parsed reply.
     *
     * <p>A reply that is not a JSON object, or that is missing {@code ok}, is reported as a protocol error
     * rather than being guessed at: the console never sends anything else, so seeing it means the
     * connection is not talking to the plugin (a captive portal, another server on 9876) and the caller
     * must say so instead of showing blank fields.
     */
    JSONObject call(String cmd, JSONObject fields) throws Fail {
        for (int attempt = 0; ; attempt++) {
            try {
                if (sock == null || sock.isClosed() || !sock.isConnected()) connect();
                JSONObject req = new JSONObject();
                req.put("pin", pin);
                req.put("cmd", cmd);
                if (fields != null) {
                    java.util.Iterator<String> it = fields.keys();
                    while (it.hasNext()) {
                        String k = it.next();
                        req.put(k, fields.get(k));
                    }
                }
                String line = req.toString() + "\n";
                if (line.length() > LINE_MAX) throw new Fail("args", "request too long");
                out.write(line.getBytes("UTF-8"));
                out.flush();

                String reply = readLine();
                JSONObject o;
                try {
                    o = new JSONObject(reply);
                } catch (JSONException e) {
                    close();    // not the plugin: do not reuse this socket
                    throw new Fail("proto", "Not a JSON reply: " + clip(reply));
                }
                if (!o.has("ok")) {
                    close();
                    throw new Fail("proto", "Reply has no ok: " + clip(reply));
                }
                if (!o.optBoolean("ok", false)) {
                    throw new Fail(o.optString("err", "unknown"), o.optString("msg", null));
                }
                return o;
            } catch (IOException e) {
                close();
                // One silent retry: the common case is the server having closed the idle connection.
                if (attempt == 0) continue;
                throw new Fail("io", reason(e));
            } catch (JSONException e) {
                throw new Fail("args", "could not build request: " + e.getMessage());
            }
        }
    }

    /** Reads up to one {@code \n}. The server terminates every reply, so EOF mid-line is a failure. */
    private String readLine() throws IOException {
        ByteArrayOutputStream buf = new ByteArrayOutputStream(256);
        for (;;) {
            int c = in.read();
            if (c == -1) throw new IOException("console closed the connection");
            if (c == '\n') break;
            if (c == '\r') continue;            // tolerate a peer that sends CRLF
            if (buf.size() >= LINE_MAX) throw new IOException("reply over " + LINE_MAX + " bytes");
            buf.write(c);
        }
        return buf.toString("UTF-8");
    }

    static Proto probe(String host, String pin) throws Fail {
        Proto p = new Proto(host, pin);
        p.call("ping", null);                   // proves the address and the PIN together
        return p;
    }

    /** A short, human reason for a socket error, since Android's own text is often empty. */
    static String reason(Exception e) {
        String m = e.getMessage();
        if (m == null || m.isEmpty()) return e.getClass().getSimpleName();
        return m;
    }

    private static String clip(String s) {
        return s.length() <= 60 ? s : s.substring(0, 57) + "...";
    }

    void close() {
        try {
            if (in != null) in.close();
        } catch (IOException ignored) {
        }
        try {
            if (out != null) out.close();
        } catch (IOException ignored) {
        }
        try {
            if (sock != null) sock.close();
        } catch (IOException ignored) {
        }
        in = null;
        out = null;
        sock = null;
    }
}
