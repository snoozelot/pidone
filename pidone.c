#!/usr/bin/env -S ccraft
// pidone — run a program as process 1 in a container
//
// WHAT IT DOES
//   Runs your program and forwards signals (like SIGTERM) to its entire
//   process group — so when the container stops, all child processes get
//   the signal and can shut down gracefully. Also cleans up dead processes
//   and exits with your program's exit code.
//
//   Without arguments, just sleeps and cleans up dead processes.
//
// WHY YOU NEED THIS
//   In containers, process 1 is special. The kernel expects it to clean up
//   dead processes. If you run your app directly as process 1, it probably
//   doesn't do this, so dead processes pile up. pidone handles it for you.
//
// USAGE
//   pidone myapp --flag     # run, forward signals, reap, return exit code
//   pidone                  # just sleep and clean up dead processes
//
// SYSTEM CALLS REFERENCE
//
//   fork()
//     returns: 0 in child, child's PID in parent, -1 on error
//     note: child inherits parent's signal mask and handlers
//
//   execvp(program, arguments)
//     program: command to run (searched in PATH)
//     arguments: NULL-terminated array, argv[0] = program name
//     note: replaces current process, never returns on success
//
//   _exit(code)
//     code: exit status (0-255); 127 = "command not found" by convention
//     note: exits immediately, no cleanup (use after fork, before exec fails)
//
//   Signal sets:
//     sigemptyset(set)      — clear all signals from set
//     sigfillset(set)       — add all signals to set
//     sigaddset(set, sig)   — add one signal to set
//     sigdelset(set, sig)   — remove one signal from set
//
//   sigprocmask(operation, signals, previous_mask)
//     operation: SIG_BLOCK = add to blocked, SIG_SETMASK = replace blocked set
//     signals: which signals to affect
//     previous_mask: where to save old mask, or NULL to discard
//
//   sigaction(signal, new_handler, previous_handler)
//     signal: which signal to configure
//     new_handler: struct with .sa_handler (SIG_DFL = default behavior)
//     previous_handler: where to save old handler, or NULL to discard
//
//   signal(signal, handler)
//     simple version of sigaction; handler = SIG_DFL to restore default
//
//   sigwaitinfo(signals, details)
//     signals: which signals to wait for
//     details: where to store signal info, or NULL if you just need which signal
//     returns: the signal number that arrived
//
//   raise(signal)
//     sends signal to the calling process itself
//
//   kill(target, signal)
//     target: PID, or negative to send to entire process group
//     signal: which signal to send
//
//   waitpid(which_child, exit_status, options)
//     which_child: PID to wait for, or -1 for any child
//     exit_status: where to store how it exited, or NULL to ignore
//     options: WNOHANG = return immediately (0) if no child ready
//     returns: PID of reaped child, 0 if none ready, -1 on error
//
//   setpgid(process, group)
//     process: PID to move, or 0 for "myself"
//     group: group to join, or 0 for "create new group with my PID"
//
//   Exit status macros (for value from waitpid):
//     WIFEXITED(s)   — true if child called exit()
//     WEXITSTATUS(s) — the exit code (0-255)
//     WIFSIGNALED(s) — true if child was killed by signal
//     WTERMSIG(s)    — which signal killed it
//
//   _NSIG — total number of signals in the system (~65 on Linux)

#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

// ============================================================================
// Predicates
// ============================================================================

static int has_command(int argc) { return argc >= 2; }

// ============================================================================
// Signal operations
// ============================================================================

// Block all signals so they queue instead of interrupting us. We check
// for them explicitly with sigwaitinfo() — avoids race conditions.
static void
block_all_signals(sigset_t *set) {
    sigfillset(set);
    sigdelset(set, SIGKILL);  // kernel won't let us block these
    sigdelset(set, SIGSTOP);
    sigprocmask(SIG_BLOCK, set, NULL);
}

// Child inherits our signal mask and handlers — reset to clean slate.
static void
reset_signals(void) {
    struct sigaction dfl = {.sa_handler = SIG_DFL};
    sigset_t empty;

    sigemptyset(&dfl.sa_mask);
    for (int i = 1; i < _NSIG; i++) { sigaction(i, &dfl, NULL); }

    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, NULL);
}

// ============================================================================
// Child operations
// ============================================================================

static void
exec_child(char **argv) {
    setpgid(0, 0);  // own process group, so kill(-pid) hits all descendants
    reset_signals();
    execvp(argv[1], argv + 1);
    _exit(127);  // convention: 127 = command not found
}

// Reap zombies. As PID 1, we inherit all orphaned processes.
static void
reap_children(pid_t main_child, int *status, int *done) {
    pid_t p;
    int st;

    while ((p = waitpid(-1, &st, WNOHANG)) > 0) {
        if (p == main_child) {
            *status = st;
            *done = 1;
        }
    }
}

// Exit the same way our child did.
static void
propagate_exit(int status) {
    if (WIFEXITED(status)) { exit(WEXITSTATUS(status)); }
    if (WIFSIGNALED(status)) {
        signal(WTERMSIG(status), SIG_DFL);
        raise(WTERMSIG(status));  // send signal to self
    }
    exit(1);
}

// ============================================================================
// Modes
// ============================================================================

static void
sleep_mode(sigset_t *set) {
    for (;;) {
        sigwaitinfo(set, NULL);
        while (waitpid(-1, NULL, WNOHANG) > 0) {}
    }
}

static void
supervise(char **argv, sigset_t *set) {
    pid_t child;
    int status = 0;
    int done = 0;

    child = fork();
    if (child < 0) { exit(1); }
    if (child == 0) { exec_child(argv); }

    // Both parent and child call setpgid because after fork we don't know
    // which runs first. If parent sends kill(-child) before child has called
    // setpgid(0,0), the signal goes nowhere. So we set it from both sides.
    setpgid(child, child);

    while (!done) {
        int sig = sigwaitinfo(set, NULL);
        if (sig == SIGCHLD) {
            reap_children(child, &status, &done);
        } else {
            kill(-child, sig);
        }
    }

    propagate_exit(status);
}

// ============================================================================
// Main
// ============================================================================

int
main(int argc, char **argv) {
    sigset_t set;

    block_all_signals(&set);

    if (has_command(argc)) {
        supervise(argv, &set);
    } else {
        sleep_mode(&set);
    }

    return 1;
}
