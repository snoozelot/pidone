#!/usr/bin/env -S ccraft
// zzz — sleep forever, clean up dead processes
//
// WHAT IT DOES
//   Sleeps forever while cleaning up any process that dies.
//   Does one thing well: be a valid process 1 with minimal overhead.
//
// WHY YOU NEED THIS
//   Containers need something running as process 1. "sleep infinity" works
//   but has a problem: when processes die, their entries stay in the process
//   table (called "zombies") because sleep never cleans them up. zzz does.
//
// USAGE
//   CMD ["zzz"]    # in a Dockerfile
//
// SYSTEM CALLS REFERENCE
//
//   Signal sets:
//     sigemptyset(set)      — clear all signals from set
//     sigaddset(set, sig)   — add one signal to set
//
//   sigprocmask(operation, signals, previous_mask)
//     operation: SIG_BLOCK = add to blocked set
//     signals: which signals to affect
//     previous_mask: where to save old mask, or NULL to discard
//
//   sigwaitinfo(signals, details)
//     signals: which signals to wait for
//     details: where to store signal info, or NULL if you just need which signal
//     returns: the signal number that arrived
//
//   waitpid(which_child, exit_status, options)
//     which_child: PID to wait for, or -1 for any child
//     exit_status: where to store how it exited, or NULL to ignore
//     options: WNOHANG = return immediately (0) if no child ready
//     returns: PID of reaped child, 0 if none ready, -1 on error

#include <signal.h>
#include <sys/wait.h>

// Block SIGCHLD so it queues instead of interrupting us.
// We check explicitly with sigwaitinfo() — avoids race conditions.
static void
block_sigchld(sigset_t *set) {
    sigemptyset(set);
    sigaddset(set, SIGCHLD);
    sigprocmask(SIG_BLOCK, set, NULL);
}

int
main(void) {
    sigset_t set;

    block_sigchld(&set);

    for (;;) {
        sigwaitinfo(&set, NULL);
        while (waitpid(-1, NULL, WNOHANG) > 0) {}
    }
}
