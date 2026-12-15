/* Loader lock with an owner record.
 *
 * /data/leonida/loader.lock stays what the Leonida ecosystem expects: a file whose flock() says "a loader is resident" (leonida-watch
 * only ever asks flock/fcntl, the v0.6 loader only ever takes it). On top of that this loader writes a fixed 64-byte record into the
 * same file, once a second while it lives:
 *
 *     OLK1 pid=<pid> start=<wall-clock start, epoch s> stage=<n> beat=<CLOCK_MONOTONIC seconds>
 *
 * A second loader that finds the flock taken reads the record and decides, instead of just giving up:
 *   - no record (a v0.6 loader, an older build, or a watcher's flock probe that holds the lock for a moment): look again a few times
 *     (a probe lets go within milliseconds), then stop: it is somebody else's lock and nothing here may kill it;
 *   - fresh heartbeat, stage wait-game or bridge: that loader serves, stop ("healthy");
 *   - fresh heartbeat, any earlier stage: it is installing; wait until it reaches the bridge (stop), or dies (the flock is free: take over);
 *   - heartbeat older than LOCK_WEDGED_S: the holder is alive (it holds the flock) but not doing anything. If its pid is a loader process
 *     that was started at the time the record says, it is killed (pid + start time identify a process even when pids are reused), and the
 *     lock is taken once the kernel has released it. Anything that cannot be identified is left alone.
 * Fail closed: when the lock file cannot be opened or flock fails for another reason, the loader does not run unlocked. An unlocked
 * loader is invisible to the watcher, which then keeps sending new ones.
 *
 * Everything that touches the system besides the file (time, kill, process identity, sleeping, logging) goes through struct lock_ops so
 * the whole decision loop runs on the host against real flock() and real processes (LeonidaMenu/tests/test_lock_owner.py). */
#ifndef OL_LOCK_OWNER_H
#define OL_LOCK_OWNER_H
#include <stddef.h>
#include <stdint.h>

#define LOCK_REC_LEN 64
#define LOCK_WEDGED_S 45     /* heartbeat older than this: the holder is wedged (the slowest legitimate gap is one ps5debug timeout, 30 s) */
#define LOCK_WAIT_S 240      /* how long a second loader waits for an installing holder (HUD wait 180 s + install) */
#define LOCK_NOOWN_POLLS 15  /* looks at a lock without a record, 200 ms apart, before it counts as somebody else's */
#define LOCK_KILL_WAIT_MS 15000
#define LOCK_START_SLACK_S 5 /* the record's start (taken when the loader began) against the kernel's start time of that pid */

enum { LOCK_ST_START, LOCK_ST_WAIT_GAME, LOCK_ST_INSTALL, LOCK_ST_HUD, LOCK_ST_BRIDGE, LOCK_ST_COUNT };
const char *lock_stage_name(int stage);

struct lock_rec {
	int ok;                  /* the record is whole and parses */
	int pid;
	long start;
	int stage;
	unsigned long beat_s;
};
/* Writes the fixed-width record into out (LOCK_REC_LEN bytes, last byte '\n'). Returns LOCK_REC_LEN, or 0 when it does not fit. */
int lock_rec_format(char out[LOCK_REC_LEN], int pid, long start, int stage, unsigned long beat_s);
/* Parses n bytes read from the lock file. o->ok is 0 for anything that is not a whole, sane record. */
void lock_rec_parse(const char *buf, size_t n, struct lock_rec *o);

struct lock_ops {
	uint64_t (*mono_ms)(void);                          /* CLOCK_MONOTONIC in ms: system wide, so heartbeats compare across processes */
	long (*wall_s)(void);                               /* wall clock, epoch seconds: the process start time in the record */
	int (*self_pid)(void);
	/* 1 when pid is a live loader process; its start time (epoch seconds) goes into *start_s. 0 for anything else. */
	int (*proc_is_loader)(int pid, long *start_s);
	int (*kill_pid)(int pid);                           /* SIGKILL; 0 on success */
	void (*sleep_ms)(unsigned ms);
	void (*log)(const char *msg);
};
struct lock_cfg {            /* 0 = default */
	unsigned wedged_s, wait_s, noown_polls, kill_wait_ms;
};
struct lock_state {
	int fd;                  /* -1 until the lock is ours */
	int stage;
	long start;
	uint64_t last_beat_ms;
	int write_failed;
	const struct lock_ops *ops;
};

/* 1 when the lock is ours (record written, stage START), 0 when the loader must not run: the reason has been logged. dir is created first
 * when not NULL. Reasons that stop a loader keep the words "another loader holds the lock" where somebody else has the lock, so tools that
 * look for a duplicate loader keep working. */
int lock_take(struct lock_state *ls, const struct lock_ops *ops, const struct lock_cfg *cfg, const char *path, const char *dir);
/* Refresh the record: a new stage is written at once, stage < 0 keeps the stage and writes at most once a second. */
void lock_beat(struct lock_state *ls, int stage);
#endif
