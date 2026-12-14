# Opt-in Linux document trial

Separate from Lilt and the managed preview. No regular browser build can activate this
experiment. The shipping GUI remains unchanged. The test broker uses ordinary anonymous
TLS GETs at the two literal public non-account endpoints in targets.h. No account, proxy,
private profile, redirect following, external scripts, navigation, streaming or device
capture. Nothing derived from script execution influences a request.

The page is held only in memory. The interpreter and parser run inside a fresh bubblewrap
user, PID, IPC, UTS, mount and disconnected network namespace with a read-only executable
and system library tree. The launcher verifies the executable, namespaces, file
descriptors, empty environment, rlimits and seccomp before sending any page bytes.
No host home, devices, display, DNS or other sockets. The worker has only two pipes,
RLIMIT_AS 256 MiB, RLIMIT_CPU 2s, a 3 s alarm and a separate launcher deadline.
The only response is a validated fixed-size group of counts and phase flags. The result
is diagnostic evidence, not a GUI, site support, or a playback milestone.

The first program handles only static inline classic scripts. Every eligible source
must carry an explicit matching nonce and pass each applicable policy, not just the
first or most permissive directive. Unsupported string sinks are denied. No callback
can fetch a resource. Each launch first requires its full synthetic suite, including
the same fixed authority with a conflicting second policy. Preserve CSP exactly, even
on failure. These checks establish the stated boundaries, not complete CSP, Trusted
Types support or a reviewed production sandbox.

Build from the repository root. Linux x86_64 requires bubblewrap, unprivileged namespaces,
a readable /proc on the host and the normal Lilt build dependencies.

```sh
/usr/bin/python3 tests/monitor.py entry-build make -s -j30 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk isolated-page
/usr/bin/python3 tests/monitor.py entry-controls /usr/bin/python3 -B -O tests/isolated/probe.py
```

A separately authorized `--live` adds one public watch/search pair, not global browser
settings. Inspect the numeric-only result in tmp/isolated-page.json. A completed realm
can still have errors, lack its dependencies or fail validated mutation commit.
