package com.tkcm.remote;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;

/**
 * The failures a real Wi-Fi produces, which a well-behaved fake plugin cannot: nothing listening, a router
 * answering instead of the console, a reply that never ends, a drop mid-reply, and the idle close.
 */
public class EdgeHarness {
    static int pass, fail;

    static void ok(String what, boolean cond) {
        if (cond) {
            pass++;
            System.out.println("  ok   " + what);
        } else {
            fail++;
            System.out.println("  FAIL " + what);
        }
    }

    static ServerSocket listen() throws IOException {
        return new ServerSocket(0, 4, InetAddress.getByName("127.0.0.1"));
    }

    interface Handler {
        void run(Socket c) throws IOException;
    }

    /** Starts a daemon thread that accepts one socket and is then free to misbehave with it. */
    static void oneShot(ServerSocket ss, Handler h) {
        Thread t = new Thread(() -> {
            try (Socket c = ss.accept()) {
                h.run(c);
            } catch (IOException ignored) {
            }
        });
        t.setDaemon(true);
        t.start();
    }

    /** A server that answers every connection once and closes it, like the 60 s idle close. */
    static void repeat(ServerSocket ss, int times, String reply) {
        Thread t = new Thread(() -> {
            for (int i = 0; i < times; i++) {
                try (Socket c = ss.accept()) {
                    BufferedReader r = new BufferedReader(new InputStreamReader(c.getInputStream()));
                    r.readLine();
                    c.getOutputStream().write(reply.getBytes());
                    c.getOutputStream().flush();
                } catch (IOException ignored) {
                }
            }
        });
        t.setDaemon(true);
        t.start();
    }

    static String failCode(Proto p, String cmd) {
        try {
            p.call(cmd, null);
            return "(no failure)";
        } catch (Proto.Fail e) {
            return e.code;
        }
    }

    public static void main(String[] a) {
        System.out.println("M) nothing listening is a fast connect failure, not a hang");
        int deadPort;
        try (ServerSocket ss = listen()) {
            deadPort = ss.getLocalPort();
        } catch (IOException e) {
            System.out.println("  FAIL setup: " + e);
            System.exit(1);
            return;
        }
        long t0 = System.currentTimeMillis();
        String code = failCode(new Proto("127.0.0.1", deadPort, "1234"), "state");
        long ms = System.currentTimeMillis() - t0;
        ok("closed port -> connect", "connect".equals(code));
        ok("refused in " + ms + "ms, not the 5s timeout", ms < 3000);

        System.out.println("N) something else on the port is named, not shown as blank state");
        try (ServerSocket ss = listen()) {
            oneShot(ss, c -> {
                c.getOutputStream().write("<html>router login</html>\n".getBytes());
                c.getOutputStream().flush();
            });
            ok("html reply -> proto",
                    "proto".equals(failCode(new Proto("127.0.0.1", ss.getLocalPort(), "1234"), "state")));
        } catch (IOException e) {
            ok("N setup: " + e, false);
        }

        System.out.println("O) a reply with no ok is a protocol error, not a silent pass");
        try (ServerSocket ss = listen()) {
            oneShot(ss, c -> {
                c.getOutputStream().write("{\"slot\":1}\n".getBytes());
                c.getOutputStream().flush();
            });
            ok("reply without ok -> proto",
                    "proto".equals(failCode(new Proto("127.0.0.1", ss.getLocalPort(), "1234"), "state")));
        } catch (IOException e) {
            ok("O setup: " + e, false);
        }

        System.out.println("P) an endless reply is cut at the line limit, not buffered forever");
        try (ServerSocket ss = listen()) {
            oneShot(ss, c -> {
                OutputStream o = c.getOutputStream();
                for (int i = 0; i < 9000; i++) o.write('x');
                o.flush();
            });
            ok("oversized reply -> io",
                    "io".equals(failCode(new Proto("127.0.0.1", ss.getLocalPort(), "1234"), "state")));
        } catch (IOException e) {
            ok("P setup: " + e, false);
        }

        System.out.println("Q) a drop mid-reply is a failure, never a half-parsed answer");
        try (ServerSocket ss = listen()) {
            oneShot(ss, c -> {
                c.getOutputStream().write("{\"ok\":tru".getBytes());
                c.getOutputStream().flush();
            });
            ok("truncated reply -> io",
                    "io".equals(failCode(new Proto("127.0.0.1", ss.getLocalPort(), "1234"), "state")));
        } catch (IOException e) {
            ok("Q setup: " + e, false);
        }

        System.out.println("R) a server that closes after each reply still serves the next request");
        try (ServerSocket ss = listen()) {
            repeat(ss, 2, "{\"ok\":true,\"slot\":1}\n");
            Proto p = new Proto("127.0.0.1", ss.getLocalPort(), "1234");
            try {
                ok("first request", p.call("state", null).optBoolean("ok"));
                ok("second request reconnected transparently", p.call("state", null).optBoolean("ok"));
            } catch (Proto.Fail e) {
                ok("reconnect: " + e.code + " / " + e.msg, false);
            }
        } catch (IOException e) {
            ok("R setup: " + e, false);
        }

        System.out.println("S) close() twice is safe, and a call after close reconnects");
        try (ServerSocket ss = listen()) {
            repeat(ss, 2, "{\"ok\":true}\n");
            Proto p = new Proto("127.0.0.1", ss.getLocalPort(), "1234");
            try {
                p.call("ping", null);
                p.close();
                p.close();
                ok("close twice is safe", true);
                ok("call after close reconnects", p.call("ping", null).optBoolean("ok"));
            } catch (Proto.Fail e) {
                ok("close/reconnect: " + e.code, false);
            }
        } catch (IOException e) {
            ok("S setup: " + e, false);
        }

        System.out.println();
        System.out.println("RESULT pass=" + pass + " fail=" + fail);
        System.exit(fail == 0 ? 0 : 1);
    }
}
