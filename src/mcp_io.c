/* The stdio parent owns framing and never runs a compiler operation on its
 * protocol descriptors. One worker at a time bounds proof memory. A short
 * FIFO keeps accepting cancellation and discovery during long calls. */
#define _POSIX_C_SOURCE 200809L
#include "cli.h"
#include "mcp.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_JOBS 16
#define OUTPUT_CAP (4 * 1024 * 1024)

static Call *jobs[MAX_JOBS];
static unsigned count;
static volatile sig_atomic_t stopping;
static struct {
  pid_t pid;
  int fd;
  size_t used;
  char text[OUTPUT_CAP+1];
} worker;

/* With a full reply pipe, even a second stdio write after EINTR can
 * block. Close the parent's protocol descriptor once on forced shutdown.
 * The main loop remains responsible for reaping the worker. */
static void stop(int signo) {
  int saved = errno;
  if (!stopping) {
    stopping = signo;
    close(STDOUT_FILENO);
  }
  errno = saved;
}

static unsigned locate(const Request *r) {
  unsigned i;
  for (i = 0; i < count; i++) {
    Request *q = &jobs[i]->request;
    if (q->string == r->string && !strcmp(q->id, r->id)) break;
  }
  return i;
}

int mcp_pending(const Request *r) { return locate(r) < count; }

static void drop(unsigned i) {
  free(jobs[i]);
  count--;
  memmove(jobs+i, jobs+i+1, (count-i) * sizeof jobs[0]);
}

static int reap(int cancel) {
  int status;
  pid_t pid;
  if (cancel) kill(worker.pid, SIGKILL);
  close(worker.fd);
  do pid = waitpid(worker.pid, &status, 0); while (pid < 0 && errno == EINTR);
  worker.pid = 0;
  if (pid < 0 || !WIFEXITED(status)) return -1;
  return WEXITSTATUS(status);
}

void mcp_cancel(const Request *r) {
  unsigned i = locate(r);
  if (i == count) return;
  if (!i && worker.pid) reap(1);
  drop(i);
}

static int launch(const Invocation *run) {
  sigset_t mask, old;
  int output[2];
  pid_t child;
  if (sigemptyset(&mask) || sigaddset(&mask, SIGINT) ||
      sigaddset(&mask, SIGTERM) || sigaddset(&mask, SIGHUP) ||
      sigprocmask(SIG_BLOCK, &mask, &old)) return 0;
  if (stopping) {
    sigprocmask(SIG_SETMASK, &old, NULL);
    return 0;
  }
  if (pipe(output)) {
    sigprocmask(SIG_SETMASK, &old, NULL);
    return 0;
  }
  child = fork();
  if (!child) {
    int status;
    signal(SIGINT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    signal(SIGHUP, SIG_DFL);
    /* Turn a file-size limit into a short write or EFBIG. The existing
     * atomic writer can then unlink its own scratch file and report IO. */
    signal(SIGXFSZ, SIG_IGN);
    sigprocmask(SIG_SETMASK, &old, NULL);
    close(output[0]);
    if (!freopen("/dev/null", "r", stdin) || dup2(output[1], STDOUT_FILENO) < 0 ||
        (run->plain && dup2(output[1], STDERR_FILENO) < 0)) _exit(125);
    close(output[1]);
    status = tiller_cli(run->argc, (char **)run->argv);
    if (fflush(stderr) && run->plain) _exit(125);
    _exit(status);
  }
  close(output[1]);
  if (child < 0) {
    close(output[0]);
    sigprocmask(SIG_SETMASK, &old, NULL);
    return 0;
  }
  worker.pid = child;
  worker.fd = output[0];
  worker.used = 0;
  sigprocmask(SIG_SETMASK, &old, NULL);
  return 1;
}

static void collect(void) {
  ssize_t n = read(worker.fd, worker.text + worker.used, sizeof worker.text - worker.used);
  if (n < 0 && errno == EINTR) return;
  if (n > 0) {
    worker.used += (size_t)n;
    if (worker.used <= OUTPUT_CAP) return;
    reap(1);
    mcp_failure(&jobs[0]->request, "MCP_OUTPUT", "Compiler output exceeds 4 MiB.");
  } else {
    int status = reap(n < 0);
    if (n < 0 || status < 0 || status > 2)
      mcp_failure(&jobs[0]->request, "MCP_INTERRUPTED", "The compiler process did not finish.");
    else mcp_complete(jobs[0], status, worker.text, worker.used);
  }
  drop(0);
}

static int input(char *database) {
  static char frame[MCP_FRAME];
  static size_t length;
  char chunk[8192];
  ssize_t i, n = read(STDIN_FILENO, chunk, sizeof chunk);
  if (n < 0) return errno == EINTR ? 1 : -1;
  if (!n) {
    /* A disconnect cannot turn a partial last line into a write request. */
    if (length) return -1;
    return 0;
  }
  for (i = 0; i < n && !stopping; i++) {
    if (chunk[i] != '\n') {
      if (length < MCP_FRAME) frame[length++] = chunk[i];
      else length = MCP_FRAME+1; /* Drain until the next delimiter. */
    } else {
      if (length > MCP_FRAME) mcp_too_large();
      else {
        Call *call = malloc(sizeof *call);
        if (!call) return -1;
        memcpy(call->frame, frame, length);
        if (mcp_dispatch(call, length, database)) {
          if (count < MAX_JOBS) jobs[count++] = call;
          else {
            mcp_failure(&call->request, "MCP_BUSY", "Wait for a pending call to finish.");
            free(call);
          }
        } else free(call);
      }
      length = 0;
    }
  }
  return 1;
}

int mcp_serve(char *database) {
  int open_input = 1, rc = 0;
  struct sigaction action = {0};
  action.sa_handler = stop;
  if (sigfillset(&action.sa_mask) || signal(SIGPIPE, SIG_IGN) == SIG_ERR ||
      sigaction(SIGINT, &action, NULL) || sigaction(SIGTERM, &action, NULL) ||
      sigaction(SIGHUP, &action, NULL)) return 2;
  while (!stopping && (open_input || count)) {
    struct pollfd fds[2];
    int result;
    if (fflush(stdout) || ferror(stdout)) { rc = 2; break; }
    if (stopping) break;
    if (count && !worker.pid && !launch(&jobs[0]->run)) {
      if (stopping) break;
      mcp_failure(&jobs[0]->request, "MCP_START", "Cannot start a compiler process.");
      drop(0);
      continue;
    }
    if (stopping) break;
    fds[0].fd = open_input ? STDIN_FILENO : -1;
    fds[1].fd = worker.pid ? worker.fd : -1;
    fds[0].events = fds[1].events = POLLIN;
    /* A finite timeout also covers a termination signal just before poll. */
    result = poll(fds, 2, 250);
    if (result < 0 && errno == EINTR) continue;
    if (result < 0) { rc = 2; break; }
    if (stopping) break;
    if (fds[0].revents) {
      open_input = input(database);
      if (open_input < 0) { rc = 2; break; }
      if (stopping) break;
    }
    if (worker.pid && fds[1].revents) collect();
  }
  if (worker.pid) reap(1);
  while (count) drop(0);
  if (stopping) return 128 + stopping;
  return fflush(stdout) || ferror(stdout) ? 2 : rc;
}
