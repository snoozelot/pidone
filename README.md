# pidone

Minimal PID 1 for containers. Two tools, each does one thing.

## The problem

In containers, process 1 has two responsibilities:

1. **Reap zombies** — when any process dies, PID 1 must call `wait()` to clean it up, otherwise it stays in the process table forever
2. **Forward signals** — when Docker sends SIGTERM to stop a container, PID 1 should pass it to child processes so they can shut down gracefully

`sleep infinity` does neither. Your app probably doesn't either.

## The tools

### zzz — sleep and reap

```dockerfile
CMD ["zzz"]
```

Sleeps forever, cleans up dead processes. That's it. Use when your container runs background processes that manage themselves (e.g., started via `docker exec`).

### pidone — run, forward, reap

```dockerfile
CMD ["pidone", "myapp", "--flag"]
```

Runs your program, forwards signals to its entire process group, cleans up dead processes, exits with your program's exit code. Use when you want graceful shutdown.

## Comparison

| Tool | Lines | Reap | Signal forward | Exit propagation | Extras |
|------|-------|------|----------------|------------------|--------|
| zzz | 60 (20 code) | ✓ | — | — | — |
| pidone | 215 (85 code) | ✓ | ✓ (to pgid) | ✓ | — |
| [dumb-init](https://github.com/Yelp/dumb-init) | 340 | ✓ | ✓ | ✓ | signal rewriting, setsid toggle |
| [catatonit](https://github.com/openSUSE/catatonit) | 590 | ✓ | ✓ | ✓ | pause mode |
| [tini](https://github.com/krallin/tini) | 688 | ✓ | ✓ | ✓ | subreaper, verbosity, status codes |

## See also

**Background:**
- [Docker and the PID 1 zombie reaping problem](https://blog.phusion.nl/2015/01/20/docker-and-the-pid-1-zombie-reaping-problem/)
- [Docker init, zombies - why does it matter?](https://stackoverflow.com/questions/49162358/docker-init-zombies-why-does-it-matter)
- [Run multiple services in a container](https://docs.docker.com/config/containers/multi-service_container/)

**Other init tools:**
- [tini](https://github.com/krallin/tini) — most popular, 688 LOC
- [dumb-init](https://github.com/Yelp/dumb-init) — Yelp, 340 LOC
- [catatonit](https://github.com/openSUSE/catatonit) — openSUSE, 590 LOC

**Reactive cleanup:**
- [zps](https://github.com/orhun/zps) — lists zombies and kills their parents (reparents to init, which then reaps)

**Process supervisors** (auto-restart, health checks, config files):
- [supervisor](https://github.com/Supervisor/supervisor) — Python, web UI
- [monit](https://mmonit.com/monit/) / [gonit](https://github.com/bitnami/gonit) — C / Go
- [s6](https://skarnet.org/software/s6/), [runit](http://smarden.org/runit/), [daemontools](http://cr.yp.to/daemontools.html)

## License

Public domain.
