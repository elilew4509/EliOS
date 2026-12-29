/* SPDX-License-Identifier: GPL-2.0-or-later
 * What a restart needs from the kernel; for /usr/libexec/elios/restart and /etc/init.d/elios-end, as root.
 *
 *   kernel load IMAGE INITRD CMDLINE   puts the next kernel into memory; it reuses the running device tree
 *   kernel unload                      takes it out again
 *   kernel again                       jumps into it: Linux to Linux, without the iPad's own start
 *   kernel reboot|poweroff [PID]       ends for good; first the disk that program PID serves is let go
 *
 * The last two must not need the disk any more: everything is in memory before they begin. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/kexec.h>
#include <linux/reboot.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

static int failed(const char *what) {
	fprintf(stderr, "%s: %s\n", what, strerror(errno));
	return 1;
}

static int end(unsigned command) {
	syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, command, NULL);
	return failed("reboot");
}

int main(int argc, char **argv) {
	const char *what = argc > 1 ? argv[1] : "";
	if (argc == 5 && strcmp(what, "load") == 0) {
		int image = open(argv[2], O_RDONLY | O_CLOEXEC);
		if (image < 0) {
			return failed(argv[2]);
		}
		int initrd = open(argv[3], O_RDONLY | O_CLOEXEC);
		if (initrd < 0) {
			return failed(argv[3]);
		}
		return syscall(SYS_kexec_file_load, image, initrd, strlen(argv[4]) + 1, argv[4], 0UL) ? failed("load") : 0;
	}
	if (argc == 2 && strcmp(what, "unload") == 0) {
		return syscall(SYS_kexec_file_load, -1, -1, 0UL, NULL, (unsigned long)KEXEC_FILE_UNLOAD) ? failed("unload") : 0;
	}
	if (mlockall(MCL_CURRENT | MCL_FUTURE)) {
		return failed("mlockall");
	}
	if (argc == 2 && strcmp(what, "again") == 0) {
		sync();
		return end(LINUX_REBOOT_CMD_KEXEC);
	}
	bool off = strcmp(what, "poweroff") == 0;
	if (argc > 3 || (!off && strcmp(what, "reboot") != 0)) {
		fputs("usage: kernel load IMAGE INITRD CMDLINE | unload | again | reboot [PID] | poweroff [PID]\n", stderr);
		return 2;
	}
	sync();
	if (argc == 3 && atoi(argv[2]) > 1 && kill(atoi(argv[2]), SIGUSR1) == 0) {
		sleep(2); /* until the computer knows */
	}
	return end(off ? LINUX_REBOOT_CMD_POWER_OFF : LINUX_REBOOT_CMD_RESTART);
}
