/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "buf.h"
#include "menu.h"
#include "utils.h"

enum { RD = 0, WR = 1 };
enum { TO_CHILD = 0, FROM_CHILD = 1 };

static char *run_menu(const char *input, char *const argv[]);

static char *
run_menu(const char *input, char *const argv[])
{
	int p[2][2];
	pid_t pid;
	int status;
	size_t off, len;
	char *out;
	void (*old)(int);

	if (pipe(p[TO_CHILD]) < 0 || pipe(p[FROM_CHILD]) < 0)
		die("pipe:");

	if ((pid = fork()) < 0)
		die("fork:");

	if (pid == 0) {
		if (dup2(p[TO_CHILD][RD], STDIN_FILENO) < 0 ||
		    dup2(p[FROM_CHILD][WR], STDOUT_FILENO) < 0)
			_exit(127);

		close(p[TO_CHILD][RD]);
		close(p[TO_CHILD][WR]);
		close(p[FROM_CHILD][RD]);
		close(p[FROM_CHILD][WR]);

		execvp(argv[0], argv);
		_exit(127);
	}

	close(p[TO_CHILD][RD]);
	close(p[FROM_CHILD][WR]);

	/* a menu that exits before reading everything must not kill loom */
	old = signal(SIGPIPE, SIG_IGN);
	for (off = 0, len = strlen(input); off < len; ) {
		ssize_t w = write(p[TO_CHILD][WR], input + off, len - off);

		if (w < 0)
			break;
		off += (size_t)w;
	}
	close(p[TO_CHILD][WR]);
	signal(SIGPIPE, old);

	out = slurp_fd(p[FROM_CHILD][RD]);
	close(p[FROM_CHILD][RD]);
	waitpid(pid, &status, 0);

	if (WIFEXITED(status) && WEXITSTATUS(status) == 127) {
		warn("could not run the menu '%s'; set menu in config.ini", argv[0]);
		free(out);
		return nullptr;
	}

	out[strcspn(out, "\r\n")] = '\0';
	if (!*out) {
		free(out);
		return nullptr;
	}

	return out;
}

char *
menu_pick(const char *cmd, char *const *items, size_t n, const char *prompt)
{
	char **words, **argv;
	size_t nwords, ai = 0;
	char *choice;
	Buf input;

	words = split_words(cmd, &nwords);
	if (!nwords)
		die("the menu command is empty");

	argv = emalloc((nwords + 3) * sizeof(*argv));
	for (size_t i = 0; i < nwords; i++)
		argv[ai++] = words[i];
	argv[ai++] = (char *)"-p";
	argv[ai++] = (char *)prompt;
	argv[ai] = nullptr;

	buf_init(&input);
	for (size_t i = 0; i < n; i++) {
		buf_append(&input, items[i], strlen(items[i]));
		buf_append(&input, "\n", 1);
	}
	buf_append(&input, "\0", 1);

	choice = run_menu(input.data, argv);

	free(input.data);
	free(argv);
	free_words(words, nwords);

	return choice;
}
