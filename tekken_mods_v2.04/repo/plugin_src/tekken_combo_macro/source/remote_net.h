// v2.28 companion API, part 3: the socket. PS4 only - the host test never compiles this file.
//
// The phone connects, sends one line, waits for one line. That is the whole protocol, so the server is a
// thread that accepts one client at a time: a second phone is told to wait rather than queued, because
// the plugin has already borrowed a thread from the game and cannot afford an accept pool.
//
// Every failure is non-fatal. Networking on a console can be unavailable (no Wi-Fi, NetCtl not up, the
// title holds the pool); the plugin must behave exactly as it did before this feature when that
// happens. net_start() therefore reports whether the thread is running and nothing above it cares why.
#ifndef TK_REMOTE_NET_H
#define TK_REMOTE_NET_H

#include <orbis/Net.h>
#include <orbis/libkernel.h>   // pthreads and the monotonic clock live here, not in a Pthread.h
#include <netinet/in.h>        // struct sockaddr_in: Orbis/Net.h only declares the opaque Sockaddr
#include <sys/socket.h>        // SOL_SOCKET, SO_REUSEADDR, SO_RCVTIMEO
#include <sys/time.h>          // struct timeval for SO_RCVTIMEO

#define RN_PORT      RJ_PORT   // the number itself lives in remote_api.h, with the rest of the protocol
#define RN_LINE_MAX  4096
#define RN_BACKLOG   4
#define RN_IDLE_MS   60000

static int rn_ready;
static OrbisNetId rn_sock = -1;
static int rn_pool = -1;
static OrbisPthread rn_thread;
static volatile int rn_running;

static uint64_t rn_now_ms(void) {
  // sceKernelGetProcessTime is microseconds and monotonic; the host test stubs nothing here because this
  // file is not part of the host build.
  return (uint64_t)(sceKernelGetProcessTime() / 1000u);
}

// Sends everything, or reports how much went out. Partial sends are the normal case for a 4 KB answer.
static int rn_send_all(int fd, const char *buf, int len) {
  int sent = 0;
  while (sent < len) {
    int r = sceNetSend(fd, buf + sent, (size_t)(len - sent), 0);
    if (r <= 0) return -1;
    sent += r;
  }
  return sent;
}

// One connection, at most one request at a time. Returns when the peer disconnects or goes idle.
static void rn_serve(int fd, RjWorld *w) {
  static char out[RN_LINE_MAX + 64];
  static char pending[RN_LINE_MAX + 1];
  int plen = 0;
  uint64_t last = rn_now_ms();

  for (;;) {
    char buf[512];
    int r = sceNetRecv(fd, buf, sizeof(buf), 0);
    if (r <= 0) {
      // -1 with SO_RCVTIMEO set is the idle timeout, so a phone that vanished without closing does not
      // hold the only server thread until the console reboots. Either way this connection is done.
      return;
    }
    last = rn_now_ms();

    for (int i = 0; i < r; i++) {
      char ch = buf[i];
      if (ch == '\r') continue;               // a phone that sends CRLF is not a protocol error
      if (ch == '\n') {
        pending[plen] = 0;
        plen = 0;
        if (pending[0]) {
          int n = rj_answer(w, pending, out, sizeof(out));
          out[n] = '\n';                        // one response, one line
          out[n + 1] = 0;
          if (rn_send_all(fd, out, n + 1) < 0) return;
        }
        continue;
      }
      if (plen < RN_LINE_MAX) pending[plen++] = ch;
      else plen = 0;                            // overlong line: drop it, the next \n resyncs
      if (rn_now_ms() - last > RN_IDLE_MS) return;   // a line that never ends must not hold the thread
    }
  }
}

static void *rn_main(void *arg) {
  RjWorld *w = (RjWorld *)arg;
  while (rn_running) {
    struct sockaddr_in peer;
    OrbisNetSocklen_t plen = sizeof(peer);
    int fd = sceNetAccept(rn_sock, (OrbisNetSockaddr *)&peer, &plen);
    if (fd < 0) {
      if (!rn_running) break;                   // unloading: do not sleep through a stop request
      sceKernelUsleep(10 * 1000);               // accept failed: back off instead of spinning
      continue;
    }
    // One client at a time keeps the request/response ordering honest and bounds the memory the plugin
    // borrows from the game. The phone retries; a second controller-shaped client is not a use case.
    struct timeval tv;
    tv.tv_sec = RN_IDLE_MS / 1000;
    tv.tv_usec = 0;
    sceNetSetsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    rn_serve(fd, w);
    sceNetSocketClose(fd);
  }
  return 0;
}

// Starts the listener. Returns 1 when the thread is up. Called once from plugin_load; a failure leaves
// the plugin exactly as it was in v2.27, so networking is never a reason the mod does not load.
static int net_start(RjWorld *w) {
  if (rn_ready) return 1;
  if (sceNetInit() < 0) return 0;
  rn_pool = sceNetPoolCreate("tkcm-net", 32 * 1024, 0);
  if (rn_pool < 0) return 0;

  rn_sock = sceNetSocket("tkcm", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_STREAM, 0);
  if (rn_sock < 0) return 0;

  int one = 1;
  sceNetSetsockopt(rn_sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));   // survive a reload
  // Without a receive timeout the single server thread never returns from recv() when a phone drops off
  // the Wi-Fi, and the plugin would never serve another client. On the LISTENING socket the same option
  // bounds accept(), which is what lets net_stop() join the thread promptly instead of holding the game
  // up for the whole idle window.
  struct timeval tv;
  tv.tv_sec = 0;
  tv.tv_usec = 200 * 1000;
  sceNetSetsockopt(rn_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_len = (uint8_t)sizeof(addr);         // FreeBSD-style length byte, or bind() rejects it
  addr.sin_family = ORBIS_NET_AF_INET;
  addr.sin_port = sceNetHtons(RN_PORT);
  addr.sin_addr.s_addr = 0;                     // any interface: the console's Wi-Fi address
  if (sceNetBind(rn_sock, (OrbisNetSockaddr *)&addr, sizeof(addr)) < 0) return 0;
  if (sceNetListen(rn_sock, RN_BACKLOG) < 0) return 0;

  rn_running = 1;
  if (scePthreadCreate(&rn_thread, NULL, rn_main, w, "tkcm-net") != 0) { rn_running = 0; return 0; }
  rn_ready = 1;
  return 1;
}

static void net_stop(void) {
  rn_running = 0;                        // rn_main sees this on the next accept timeout and returns
  if (rn_thread) { scePthreadJoin(rn_thread, NULL); rn_thread = 0; }
  if (rn_sock >= 0) { sceNetSocketClose(rn_sock); rn_sock = -1; }
  if (rn_pool >= 0) { sceNetPoolDestroy(rn_pool); rn_pool = -1; }
  rn_ready = 0;
}

#endif
