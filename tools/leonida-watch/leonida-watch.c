/* leonida-watch.c
 *
 * Keeps a Leonida loader (mod menu for GTA VI) ready at every game start.
 *
 * The Leonida loader is one-shot: it waits for GTA VI, loads the menu once and
 * exits when the game closes. This payload stays resident and sends a new
 * loader to the console's own elfldr (127.0.0.1:9021) whenever no loader holds
 * the loader lock any more, so a loader is waiting before every game start.
 *
 * Build modes (see Makefile):
 *   default        the watcher
 *   -DWATCH_PROBE  reports once whether the real loader lock is held, then exits
 *   -DWATCH_TEST   test instance: own lock, sends hello_world.elf, exits by itself
 *
 * The watcher only reads files, connects to elfldr on the loopback and writes
 * its own log. It changes nothing else on the console.
 */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef WATCH_VERSION
#define WATCH_VERSION "1.0"
#endif
#ifndef ELFLDR_PORT
#define ELFLDR_PORT 9021
#endif

/* Every name and timing below can be overridden with -DNAME=value, which the
 * host test in test/ uses to play the whole cycle in a few seconds. */
#if defined(WATCH_PROBE)
#ifndef LOCK_PATH
#define LOCK_PATH "/data/leonida/loader.lock"
#endif
#ifndef LOG_PATH
#define LOG_PATH "/data/ps5_autoloader/watch-probe.log"
#endif

#elif defined(WATCH_TEST)
#ifndef LOCK_PATH
#define LOCK_PATH "/data/ps5_autoloader/watch-test.lock"
#endif
#ifndef SEND_PATH
#define SEND_PATH "/data/ps5_autoloader/hello_world.elf"
#endif
#ifndef OWN_LOCK
#define OWN_LOCK "/data/ps5_autoloader/watch-test.watch.lock"
#endif
#ifndef LOG_PATH
#define LOG_PATH "/data/ps5_autoloader/watch-test.log"
#endif

#else
#ifndef LOCK_PATH
#define LOCK_PATH "/data/leonida/loader.lock"
#endif
#ifndef SEND_PATH
#define SEND_PATH "/data/ps5_autoloader/LeonidaLoader_v0.6.elf"
#endif
#ifndef OWN_LOCK
#define OWN_LOCK "/data/ps5_autoloader/leonida-watch.lock"
#endif
#ifndef LOG_PATH
#define LOG_PATH "/data/ps5_autoloader/leonida-watch.log"
#endif
/* While this file exists the watcher sends nothing. */
#ifndef OFF_FLAG
#define OFF_FLAG "/data/ps5_autoloader/leonida-watch.off"
#endif

#ifndef POLL_MS
#define POLL_MS 3000
#endif
/* A loader gets this long to take its lock before its absence counts. */
#ifndef STARTUP_GRACE_MS
#define STARTUP_GRACE_MS 15000
#endif
/* A loader that holds its lock for less than this "died young". */
#ifndef YOUNG_MS
#define YOUNG_MS 30000
#endif
/* Minimum time between two sends; longer after young loaders. */
#ifndef MIN_GAP_MS
#define MIN_GAP_MS 20000
#endif
#ifndef GAP_AFTER_QUICK_MS
#define GAP_AFTER_QUICK_MS 120000
#endif
#ifndef GAP_AFTER_MANY_MS
#define GAP_AFTER_MANY_MS 600000
#endif
#ifndef QUICK_STRIKES
#define QUICK_STRIKES 3
#endif
#ifndef LOG_MAX_BYTES
#define LOG_MAX_BYTES 65536
#endif
#endif

static long long started_at;


static long long
now_ms(void) {
  struct timespec ts;

  if(clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
    return (long long)time(NULL) * 1000;
  }
  return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void
log_line(const char* fmt, ...) {
  char msg[768];
  char buf[1024];
  va_list ap;
  ssize_t w;
  long long len;
  int fd;

  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);

  len = (long long)snprintf(buf, sizeof buf, "%lld [%lld s] %s\n",
                            (long long)time(NULL), (now_ms() - started_at) / 1000,
                            msg);
  if(len < 0) {
    return;
  }
  if(len >= (long long)sizeof buf) {
    len = (long long)sizeof buf - 1;
  }

  fd = open(LOG_PATH, O_WRONLY | O_APPEND | O_CREAT, 0644);
  if(fd < 0) {
    return;
  }
  for(ssize_t off = 0; off < len;) {
    w = write(fd, buf + off, len - off);
    if(w <= 0) {
      break;
    }
    off += w;
  }
  close(fd);
}

/* 1 when another process holds LOCK_PATH, else 0. Both lock kinds count:
 * BSD flock() locks and POSIX fcntl() record locks. */
static int
lock_is_held(void) {
  struct flock fl;
  int fd, held, rc;

  fd = open(LOCK_PATH, O_RDWR);
  if(fd < 0) {
    return 0; /* no lock file yet: no loader ever ran */
  }

  held = 0;

  rc = flock(fd, LOCK_EX | LOCK_NB);
  if(rc != 0) {
    if(errno == EWOULDBLOCK) {
      held = 1;
    }
  } else {
    flock(fd, LOCK_UN);
  }

  memset(&fl, 0, sizeof fl);
  fl.l_type = F_WRLCK;
  fl.l_whence = SEEK_SET;
  fl.l_start = 0;
  fl.l_len = 0; /* the whole file */
  rc = fcntl(fd, F_SETLK, &fl);
  if(rc != 0) {
    if(errno == EACCES || errno == EAGAIN) {
      held = 1;
    }
  } else {
    fl.l_type = F_UNLCK;
    fcntl(fd, F_SETLK, &fl);
  }

  close(fd);
  return held;
}

#if !defined(WATCH_PROBE)

/* Sends SEND_PATH to elfldr on the loopback interface.
 * Returns a non-blocking socket still connected to the payload's output, so
 * the payload can never block on a full buffer, or -1 on failure.
 * The write side is shut down: that end-of-file is what elfldr waits for,
 * the same as the autoloader closing its socket after a send. */
static int
send_payload(long long* bytes) {
  struct sockaddr_in addr;
  char buf[65536];
  ssize_t n, off, w;
  int fd, s, flags;

  *bytes = 0;

  fd = open(SEND_PATH, O_RDONLY);
  if(fd < 0) {
    log_line("cannot open %s: %s", SEND_PATH, strerror(errno));
    return -1;
  }

  s = socket(AF_INET, SOCK_STREAM, 0);
  if(s < 0) {
    log_line("socket: %s", strerror(errno));
    close(fd);
    return -1;
  }

  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_port = htons(ELFLDR_PORT);
  addr.sin_addr.s_addr = inet_addr("127.0.0.1");

  if(connect(s, (struct sockaddr*)&addr, sizeof addr) < 0) {
    log_line("cannot reach elfldr on 127.0.0.1:%d: %s", ELFLDR_PORT, strerror(errno));
    close(s);
    close(fd);
    return -1;
  }

  for(;;) {
    n = read(fd, buf, sizeof buf);
    if(n < 0) {
      if(errno == EINTR) {
        continue;
      }
      log_line("read %s: %s", SEND_PATH, strerror(errno));
      close(s);
      close(fd);
      return -1;
    }
    if(n == 0) {
      break;
    }
    for(off = 0; off < n;) {
      w = send(s, buf + off, n - off, 0);
      if(w <= 0) {
        log_line("send to elfldr broke after %lld bytes: %s", *bytes, strerror(errno));
        close(s);
        close(fd);
        return -1;
      }
      off += w;
      *bytes += w;
    }
  }
  close(fd);

  if(shutdown(s, SHUT_WR) != 0) {
    log_line("shutdown: %s", strerror(errno));
    close(s);
    return -1;
  }

  flags = fcntl(s, F_GETFL);
  if(flags >= 0) {
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
  }

  return s;
}

/* Reads what the payload we last sent printed, so it never blocks. Closes the
 * socket once the payload is gone (end of file). */
static void
drain(int* s) {
  char buf[4096];

  for(;;) {
    ssize_t n = recv(*s, buf, sizeof buf, 0);
    if(n > 0) {
      continue;
    }
    if(n == 0) {
      log_line("payload closed its output");
      close(*s);
      *s = -1;
    } else if(errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
      log_line("payload output: %s", strerror(errno));
      close(*s);
      *s = -1;
    }
    return;
  }
}

#endif /* !WATCH_PROBE */

#if defined(WATCH_PROBE)

int
main(void) {
  started_at = now_ms();
  log_line("probe: %s is %s", LOCK_PATH,
           lock_is_held() ? "HELD (a loader is running)" : "free");
  return 0;
}

#elif defined(WATCH_TEST)

/* Sends one harmless payload (hello_world.elf) the way the watcher sends the
 * loader, follows its output until it exits, then exits itself. */
int
main(void) {
  long long bytes = 0, t0;
  int s;

  signal(SIGPIPE, SIG_IGN);
  started_at = now_ms();

  s = send_payload(&bytes);
  if(s < 0) {
    log_line("test: send FAILED");
    return 1;
  }
  log_line("test: sent %lld bytes, waiting for the payload to finish", bytes);

  t0 = now_ms();
  while(s >= 0 && now_ms() - t0 < 60000) {
    drain(&s);
    usleep(250000);
  }
  if(s >= 0) {
    log_line("test: payload output still open after 60 s, giving up");
    close(s);
  }
  log_line("test: done, lock check on %s says %s", LOCK_PATH,
           lock_is_held() ? "held" : "free");
  return 0;
}

#else

static void
log_rotate(void) {
  struct stat st;

  if(stat(LOG_PATH, &st) == 0 && st.st_size > LOG_MAX_BYTES) {
    rename(LOG_PATH, LOG_PATH ".1");
  }
}

int
main(void) {
  long long armed_at, last_send, t;
  int out, quick, paused, own;

  signal(SIGPIPE, SIG_IGN);
  started_at = now_ms();

  /* One watcher at a time. */
  own = open(OWN_LOCK, O_RDWR | O_CREAT, 0644);
  if(own >= 0 && flock(own, LOCK_EX | LOCK_NB) != 0) {
    log_line("another watcher already runs, exiting");
    close(own);
    return 0;
  }

  log_rotate();
  log_line("leonida-watch %s started (lock %s, sends %s)", WATCH_VERSION, LOCK_PATH,
           SEND_PATH);

  armed_at = -1;            /* when the current loader was first seen or sent */
  last_send = -(1LL << 40); /* never sent */
  out = -1;                 /* socket to the output of the loader we sent */
  quick = 0;                /* young loaders in a row */
  paused = 0;

  for(;;) {
    t = now_ms();

    if(out >= 0) {
      drain(&out);
    }

    if(access(OFF_FLAG, F_OK) == 0) {
      if(!paused) {
        log_line("paused: %s exists", OFF_FLAG);
        paused = 1;
      }
      armed_at = -1;
      usleep(POLL_MS * 1000);
      continue;
    }
    if(paused) {
      log_line("resumed: %s is gone", OFF_FLAG);
      paused = 0;
      quick = 0; /* start afresh after a pause */
    }

    int running = lock_is_held();

    if(running) {
      if(armed_at < 0) {
        armed_at = t; /* a loader we did not send ourselves */
      }
    } else if(armed_at >= 0 && t - armed_at > STARTUP_GRACE_MS) {
      long long life = (t - armed_at) / 1000;
      if((t - armed_at) < YOUNG_MS) {
        if(quick < QUICK_STRIKES) {
          quick++;
        }
        log_line("loader gone after %lld s, too young (strike %d)", life, quick);
      } else {
        if(quick) {
          log_line("loader gone after %lld s, back to normal", life);
        } else {
          log_line("loader gone after %lld s", life);
        }
        quick = 0;
      }
      armed_at = -1;
    }

    if(!running && armed_at < 0) {
      long long gap = quick >= QUICK_STRIKES ? GAP_AFTER_MANY_MS
                     : quick > 0              ? GAP_AFTER_QUICK_MS
                                              : MIN_GAP_MS;
      if(t - last_send >= gap) {
        long long bytes = 0;
        last_send = t;
        out = send_payload(&bytes);
        if(out < 0) {
          /* Nothing started. Count it as a young loader, so we back off. */
          if(quick < QUICK_STRIKES) {
            quick++;
          }
        } else {
          log_line("loader sent: %lld bytes to 127.0.0.1:%d", bytes, ELFLDR_PORT);
          armed_at = t;
        }
      }
    }

    usleep(POLL_MS * 1000);
  }
}

#endif
