/* Host harness for the loader lock owner record (LeonidaLoader/source/lock_owner.c). Two roles:
 *
 *   holder <path> <stage> <beat_age_s> [keep|nobeat|norecord|probe]
 *       takes the lock for real (flock) and writes an owner record with the given stage and a heartbeat that is beat_age_s old, then
 *       sleeps until killed. 'nobeat': no further heartbeats (a wedged holder), 'keep': refreshes the heartbeat every 200 ms and
 *       advances to stage 4 after 1.5 s (an installing loader that reaches the bridge), 'norecord': locks without any record (a v0.6
 *       loader), 'probe': holds the flock for 400 ms and exits (a watcher's flock probe).
 *   second <path> <wedged_s> <wait_s> <noown_polls> [kill_ok]
 *       runs lock_take() as a second loader with a fake clock that follows real time, a log that prints to stdout, and a process
 *       identity check that accepts every pid whose command line is "olholder"; prints "RESULT <0|1>" at the end.
 *   record <pid> <start> <stage> <beat> | parse <text>   formatting and parsing of the record only. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>
#include "lock_owner.h"

static uint64_t mono_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u; }
static long wall_s(void) { return (long)time(0); }
static int self_pid(void) { return (int)getpid(); }
static int g_kill_ok = 1;
static int g_holder_start_delta;     /* the start time the fake identity check reports, relative to the record's */
static long g_rec_start;
static int proc_is_loader(int pid, long *start_s)
{
	if (kill(pid, 0) != 0) return 0;
	*start_s = g_rec_start + g_holder_start_delta;
	return g_kill_ok;
}
static int kill_pid(int pid) { return kill(pid, SIGKILL); }
static void sleep_ms(unsigned ms) { usleep(ms * 1000u); }
static void logf_(const char *m) { printf("LOG %s\n", m); fflush(stdout); }

static int holder(int argc, char **argv)
{
	if (argc < 5) return 9;
	int fd = open(argv[2], O_RDWR | O_CREAT, 0644);
	if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB) != 0) return 8;
	int stage = atoi(argv[3]);
	long age = atol(argv[4]);
	const char *mode = argc > 5 ? argv[5] : "nobeat";
	char r[LOCK_REC_LEN];
	long start = (long)time(0);
	if (strcmp(mode, "norecord") && strcmp(mode, "probe")) {   /* a probe (the watcher's flock check) never writes a record */
		lock_rec_format(r, (int)getpid(), start, stage, (unsigned long)(mono_ms() / 1000u) - (unsigned long)age);
		pwrite(fd, r, LOCK_REC_LEN, 0);
	}
	printf("HOLDER %d %ld\n", (int)getpid(), start); fflush(stdout);
	if (!strcmp(mode, "probe")) { usleep(400000); return 0; }
	for (unsigned i = 0;; ++i) {
		usleep(200000);
		if (!strcmp(mode, "keep")) {
			if (i == 7) stage = LOCK_ST_BRIDGE;
			lock_rec_format(r, (int)getpid(), start, stage, (unsigned long)(mono_ms() / 1000u));
			pwrite(fd, r, LOCK_REC_LEN, 0);
		}
	}
}

int main(int argc, char **argv)
{
	if (argc < 2) return 9;
	if (!strcmp(argv[1], "holder")) return holder(argc, argv);
	if (!strcmp(argv[1], "second")) {
		if (argc < 6) return 9;
		struct lock_ops ops = {mono_ms, wall_s, self_pid, proc_is_loader, kill_pid, sleep_ms, logf_};
		struct lock_cfg cfg = {(unsigned)atoi(argv[3]), (unsigned)atoi(argv[4]), (unsigned)atoi(argv[5]), 4000};
		struct lock_state ls;
		g_kill_ok = argc > 6 ? atoi(argv[6]) : 1;
		g_holder_start_delta = argc > 7 ? atoi(argv[7]) : 0;
		g_rec_start = argc > 8 ? atol(argv[8]) : (long)time(0);
		int ok = lock_take(&ls, &ops, &cfg, argv[2], 0);
		printf("RESULT %d\n", ok);
		if (ok) { lock_beat(&ls, LOCK_ST_BRIDGE); char r[LOCK_REC_LEN + 1] = {0}; int fd = open(argv[2], O_RDONLY); pread(fd, r, LOCK_REC_LEN, 0); close(fd); printf("REC %s", r); }
		fflush(stdout);
		return ok ? 0 : 3;
	}
	if (!strcmp(argv[1], "record") && argc >= 6) {
		char r[LOCK_REC_LEN + 1] = {0};
		int n = lock_rec_format(r, atoi(argv[2]), atol(argv[3]), atoi(argv[4]), (unsigned long)atol(argv[5]));
		printf("%d %zu |%s|", n, strlen(r), r);
		return 0;
	}
	if (!strcmp(argv[1], "parse") && argc >= 3) {
		struct lock_rec o;
		lock_rec_parse(argv[2], strlen(argv[2]), &o);
		printf("%d %d %ld %d %lu\n", o.ok, o.pid, o.start, o.stage, o.beat_s);
		return 0;
	}
	return 9;
}
