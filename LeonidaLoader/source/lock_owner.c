#include "lock_owner.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const stage_names[LOCK_ST_COUNT] = {"start", "wait-game", "install", "hud", "bridge"};
const char *lock_stage_name(int stage) { return stage >= 0 && stage < LOCK_ST_COUNT ? stage_names[stage] : "?"; }

int lock_rec_format(char out[LOCK_REC_LEN], int pid, long start, int stage, unsigned long beat_s)
{
	int n = snprintf(out, LOCK_REC_LEN, "OLK1 pid=%d start=%ld stage=%d beat=%lu", pid, start, stage, beat_s);
	if (n < 0 || n >= LOCK_REC_LEN - 1) return 0;
	memset(out + n, ' ', (size_t)(LOCK_REC_LEN - 1 - n));
	out[LOCK_REC_LEN - 1] = '\n';
	return LOCK_REC_LEN;
}

/* The decimal value of "key=<digits>" at a token start in s[0..n); 0 when the key is missing or the number is not a number. */
static int kv(const char *s, size_t n, const char *key, long long *v)
{
	size_t kl = strlen(key);
	for (size_t i = 0; i + kl <= n; ++i) {
		if ((i == 0 || s[i - 1] == ' ') && !memcmp(s + i, key, kl)) {
			size_t j = i + kl;
			int neg = 0, digits = 0;
			long long acc = 0;
			if (j < n && s[j] == '-') { neg = 1; ++j; }
			for (; j < n && s[j] >= '0' && s[j] <= '9'; ++j) {
				if (acc > 100000000000000000LL) return 0;
				acc = acc * 10 + (s[j] - '0');
				++digits;
			}
			if (!digits) return 0;
			*v = neg ? -acc : acc;
			return 1;
		}
	}
	return 0;
}

void lock_rec_parse(const char *buf, size_t n, struct lock_rec *o)
{
	long long pid, start, stage, beat;
	memset(o, 0, sizeof *o);
	if (n < 24 || memcmp(buf, "OLK1 ", 5)) return;
	if (!kv(buf, n, "pid=", &pid) || !kv(buf, n, "start=", &start) || !kv(buf, n, "stage=", &stage) || !kv(buf, n, "beat=", &beat)) return;
	if (pid < 1 || pid > 0x7fffffffLL || stage < 0 || stage >= LOCK_ST_COUNT || beat < 0 || start < 0) return;
	o->ok = 1; o->pid = (int)pid; o->start = (long)start; o->stage = (int)stage; o->beat_s = (unsigned long)beat;
}

static void read_rec(const char *path, struct lock_rec *o)
{
	char r[LOCK_REC_LEN + 1];
	memset(o, 0, sizeof *o);
	int fd = open(path, O_RDONLY);
	if (fd < 0) return;
	ssize_t n = pread(fd, r, LOCK_REC_LEN, 0);
	close(fd);
	if (n > 0) lock_rec_parse(r, (size_t)n, o);
}

void lock_beat(struct lock_state *ls, int stage)
{
	if (!ls || ls->fd < 0) return;
	uint64_t now = ls->ops->mono_ms();
	if (stage >= 0 && stage != ls->stage) ls->stage = stage;
	else if (ls->last_beat_ms && now - ls->last_beat_ms < 1000) return;
	char r[LOCK_REC_LEN];
	if (!lock_rec_format(r, ls->ops->self_pid(), ls->start, ls->stage, (unsigned long)(now / 1000u))) return;
	if (pwrite(ls->fd, r, LOCK_REC_LEN, 0) != LOCK_REC_LEN && !ls->write_failed) {
		ls->write_failed = 1;
		ls->ops->log("lock: warn: heartbeat write failed, other loaders cannot see how this one is doing");
	}
	ls->last_beat_ms = now;
}

int lock_take(struct lock_state *ls, const struct lock_ops *ops, const struct lock_cfg *cfg, const char *path, const char *dir)
{
	unsigned wedged_s = cfg && cfg->wedged_s ? cfg->wedged_s : LOCK_WEDGED_S;
	unsigned wait_s = cfg && cfg->wait_s ? cfg->wait_s : LOCK_WAIT_S;
	unsigned noown_max = cfg && cfg->noown_polls ? cfg->noown_polls : LOCK_NOOWN_POLLS;
	unsigned kill_wait_ms = cfg && cfg->kill_wait_ms ? cfg->kill_wait_ms : LOCK_KILL_WAIT_MS;
	unsigned noown = 0, unident = 0;   /* consecutive looks without a usable record / at a stale record whose pid is no loader of ours */
	int killed = 0;
	uint64_t t0 = ops->mono_ms(), killed_at = 0, noted_at = 0;
	char m[200];

	memset(ls, 0, sizeof *ls);
	ls->fd = -1;
	ls->ops = ops;
	ls->start = ops->wall_s();
	if (dir) mkdir(dir, 0777);
	for (;;) {
		int fd = open(path, O_RDWR | O_CREAT, 0644);
		if (fd < 0) {
			snprintf(m, sizeof m, "lock: cannot open %s (errno %d): refusing to run without the lock", path, errno);
			ops->log(m);
			return 0;
		}
		if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
			uint64_t now = ops->mono_ms();
			ls->fd = fd;
			ls->stage = LOCK_ST_START;
			lock_beat(ls, LOCK_ST_START);
			if (now - t0 >= 1000) snprintf(m, sizeof m, "lock: taken after %llu s (owner record: pid %d, started %ld)", (unsigned long long)((now - t0) / 1000u), ops->self_pid(), ls->start);
			else snprintf(m, sizeof m, "lock: taken (owner record: pid %d, started %ld)", ops->self_pid(), ls->start);
			ops->log(m);
			return 1;
		}
		int e = errno;
		close(fd);
		if (e != EWOULDBLOCK && e != EAGAIN) {
			snprintf(m, sizeof m, "lock: flock failed on %s (errno %d): refusing to run without the lock", path, e);
			ops->log(m);
			return 0;
		}

		/* The lock is somebody's. Whose, and how is it doing? */
		struct lock_rec o;
		uint64_t now = ops->mono_ms();
		read_rec(path, &o);
		if ((now - t0) / 1000u >= wait_s) {
			snprintf(m, sizeof m, "lock: gave up after %u s waiting for the holder (pid %d, %s)", wait_s, o.ok ? o.pid : 0, o.ok ? lock_stage_name(o.stage) : "no record");
			ops->log(m);
			return 0;
		}
		if (!o.ok) {
			if (++noown <= noown_max) { ops->sleep_ms(200); continue; }
			ops->log("another loader holds the lock (no owner record: a v0.6 loader or an older build), stopping");
			return 0;
		}
		long age = (long)(now / 1000u) - (long)o.beat_s;
		if (age < -2) {              /* a heartbeat from the future: the record is from before a reboot, not from the holder of this lock */
			if (++noown <= noown_max) { ops->sleep_ms(200); continue; }
			ops->log("another loader holds the lock (the owner record is from an earlier boot), stopping");
			return 0;
		}
		noown = 0;
		if (age < 0) age = 0;
		int fresh = (unsigned long)age <= wedged_s;
		if (fresh) unident = 0;
		if (fresh && (o.stage == LOCK_ST_WAIT_GAME || o.stage == LOCK_ST_BRIDGE)) {
			snprintf(m, sizeof m, "another loader holds the lock and is healthy (pid %d, %s, heartbeat %ld s ago), stopping", o.pid, lock_stage_name(o.stage), age);
			ops->log(m);
			return 0;
		}
		if (fresh) {                 /* installing: wait for it to reach the bridge, or to die */
			if (!noted_at || now - noted_at >= 10000) {
				noted_at = now;
				snprintf(m, sizeof m, "lock: held by pid %d (%s, heartbeat %ld s ago): waiting for it to finish or die", o.pid, lock_stage_name(o.stage), age);
				ops->log(m);
			}
			ops->sleep_ms(1000);
			continue;
		}
		/* A heartbeat that stopped: the holder lives (it has the flock) but does nothing. */
		if (!killed) {
			long start_s = 0;
			int alive = o.pid > 1 && o.pid != ops->self_pid() && ops->proc_is_loader(o.pid, &start_s);
			if (alive && !(start_s - o.start <= LOCK_START_SLACK_S && o.start - start_s <= LOCK_START_SLACK_S)) {
				snprintf(m, sizeof m, "lock: pid %d exists but started at %ld, the record says %ld (pid reuse, or the clocks differ): not killing it", o.pid, start_s, o.start);
				ops->log(m);
				alive = 0;
			}
			if (alive) {
				snprintf(m, sizeof m, "lock: holder pid %d is wedged (%s, heartbeat %ld s ago): SIGKILL", o.pid, lock_stage_name(o.stage), age);
				ops->log(m);
				ops->kill_pid(o.pid);
				killed = 1;
				killed_at = now;
				ops->sleep_ms(500);
				continue;
			}
			/* The record is old and its pid is no loader of ours. Either the real holder is somebody else (a v0.6 loader, which never writes
			 * a record, over the leftover record of a dead OpenLeonida loader), or nobody holds the lock for longer than the moment of a
			 * watcher's flock probe: a dead holder releases its flock, and a probe lets go within milliseconds. Look again before deciding. */
			if (++unident <= noown_max) { ops->sleep_ms(200); continue; }
			snprintf(m, sizeof m, "another loader holds the lock but its record is stale (pid %d, %s, heartbeat %ld s ago) and that is not a loader process I can identify, stopping",
			         o.pid, lock_stage_name(o.stage), age);
			ops->log(m);
			return 0;
		}
		if (now - killed_at > kill_wait_ms) {
			snprintf(m, sizeof m, "lock: pid %d still holds the lock %u ms after SIGKILL, stopping", o.pid, kill_wait_ms);
			ops->log(m);
			return 0;
		}
		ops->sleep_ms(250);
	}
}
