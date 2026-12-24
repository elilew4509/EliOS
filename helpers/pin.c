/* SPDX-License-Identifier: GPL-2.0-or-later
 * The screen lock's PIN. Runs as root through doas (system/overlay/etc/doas.d/elios.conf), because the
 * user's programs must neither read the hash nor reset the count of wrong tries.
 *
 *   pin check   reads the PIN from standard input
 *   pin set     reads the present PIN (an empty line if there is none), then the new one
 *   pin clear   reads the present PIN
 *
 * Answers with one line: "ok", "wrong", "wait SECONDS" or "invalid". A try is counted before it is checked,
 * so ending this program early gains nothing. After a restart a waiting time begins again. */
#define _GNU_SOURCE
#include <crypt.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MIN_DIGITS 4
#define MAX_DIGITS 12

static char pin_path[256] = "/etc/elios/pin", tries_path[256] = "/var/lib/elios/pin-tries";

static int answer(const char *text) {
	puts(text);
	return strcmp(text, "ok") != 0;
}

static bool read_line(char *out, size_t size) {
	if (!fgets(out, size, stdin)) {
		return false;
	}
	size_t len = strcspn(out, "\n");
	bool whole = out[len] == '\n';
	out[len] = 0;
	return whole;
}

static bool valid(const char *pin) {
	size_t len = strlen(pin);
	return len >= MIN_DIGITS && len <= MAX_DIGITS && strspn(pin, "0123456789") == len;
}

/* Replace a file as a whole, so that a power cut leaves the old or the new one. */
static bool write_file(const char *path, const char *text) {
	char temporary[300];
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	int fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
	size_t len = strlen(text);
	bool ok = fd >= 0 && write(fd, text, len) == (ssize_t)len && fsync(fd) == 0;
	ok = (fd < 0 || close(fd) == 0) && ok;
	return ok && rename(temporary, path) == 0;
}

static bool read_file(const char *path, char *out, size_t size) {
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t n = fd >= 0 ? read(fd, out, size - 1) : -1;
	if (fd >= 0) {
		close(fd);
	}
	out[n > 0 ? n : 0] = 0;
	return n > 0;
}

static long wait_after(int tries) {
	static const long waits[] = {30, 60, 300, 900};
	return tries < 5 ? 0 : waits[tries - 5 > 3 ? 3 : tries - 5];
}

/* Whether PIN is right: 0 yes, -1 no, more: seconds to wait first. No PIN set: always right. */
static long check(const char *pin) {
	char hash[256], text[128], boot[64] = "", seen[64] = "";
	if (!read_file(pin_path, hash, sizeof(hash))) {
		return access(pin_path, F_OK) == 0 ? -1 : 0; /* an unreadable PIN is not "no PIN" */
	}
	hash[strcspn(hash, "\n")] = 0;
	struct timespec now;
	clock_gettime(CLOCK_BOOTTIME, &now); /* the calendar can be wrong or be changed */
	read_file("/proc/sys/kernel/random/boot_id", boot, sizeof(boot));
	boot[strcspn(boot, "\n")] = 0;
	int tries = 0;
	long since = 0;
	if (read_file(tries_path, text, sizeof(text))) {
		sscanf(text, "%d %63s %ld", &tries, seen, &since);
	}
	tries = tries < 0 ? 0 : tries;
	long pause = wait_after(tries);
	if (pause && strcmp(seen, boot) != 0) { /* restarted since: the whole time again */
		since = now.tv_sec;
		snprintf(text, sizeof(text), "%d %s %ld\n", tries, boot, since);
		if (!write_file(tries_path, text)) {
			return -1;
		}
	}
	long left = since + pause - now.tv_sec;
	if (pause && left > 0) {
		return left > pause ? pause : left;
	}
	snprintf(text, sizeof(text), "%d %s %ld\n", tries + 1, boot, (long)now.tv_sec);
	if (!write_file(tries_path, text)) {
		return -1; /* what cannot be counted is not allowed */
	}
	const char *got = valid(pin) ? crypt(pin, hash) : NULL;
	if (!got || hash[0] != '$' || strcmp(got, hash) != 0) {
		long next = wait_after(tries + 1);
		return next ? next : -1;
	}
	unlink(tries_path);
	return 0;
}

static bool set(const char *pin) {
	static const char letters[] = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
	unsigned char noise[16];
	char salt[64] = "$6$rounds=60000$";
	if (getrandom(noise, sizeof(noise), 0) != sizeof(noise)) {
		return false;
	}
	size_t n = strlen(salt);
	for (size_t i = 0; i < sizeof(noise); i++) {
		salt[n++] = letters[noise[i] & 63];
	}
	salt[n] = 0;
	const char *hash = crypt(pin, salt);
	char text[256];
	if (!hash || strncmp(hash, "$6$", 3) != 0) {
		return false;
	}
	snprintf(text, sizeof(text), "%s\n", hash);
	return write_file(pin_path, text);
}

int main(int argc, char **argv) {
#ifdef ELIOS_PIN_TEST /* built for the tests only, never installed */
	snprintf(pin_path, sizeof(pin_path), "%s/pin", getenv("ELIOS_PIN_DIR"));
	snprintf(tries_path, sizeof(tries_path), "%s/pin-tries", getenv("ELIOS_PIN_DIR"));
#else
	if (geteuid() != 0) {
		fputs("pin: must run as root\n", stderr);
		return 2;
	}
	clearenv();
	mkdir("/var/lib/elios", 0700);
#endif
	umask(077);
	const char *command = argc == 2 ? argv[1] : "";
	bool setting = strcmp(command, "set") == 0, clearing = strcmp(command, "clear") == 0;
	if (!setting && !clearing && strcmp(command, "check") != 0) {
		fputs("usage: pin check | set | clear\n", stderr);
		return 2;
	}
	char present[64], next[64] = "", lock[300];
	if (!read_line(present, sizeof(present)) || (setting && !read_line(next, sizeof(next)))) {
		return answer("invalid");
	}
	snprintf(lock, sizeof(lock), "%s.lock", tries_path);
	int fd = open(lock, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0 || flock(fd, LOCK_EX) != 0) { /* one try at a time */
		return answer("invalid");
	}
	if (setting && !valid(next)) {
		return answer("invalid");
	}
	long result = check(present);
	if (result) {
		char text[32];
		snprintf(text, sizeof(text), "wait %ld", result);
		return answer(result < 0 ? "wrong" : text);
	}
	bool ok = setting ? set(next) : !clearing || unlink(pin_path) == 0 || access(pin_path, F_OK) != 0;
	return answer(ok ? "ok" : "invalid");
}
