# Lilt · disposable synthetic transcript observer

This Linux-only integration check is **not the browser executable**. It reuses
Lilt's markup scanner, DOM builder, URL and script policy logic, QuickJS
realm, and validated DOM commit path, without a user session or network.
It cannot open a URL or accept an arbitrary transcript. Its tests have no
site code, response bodies, media, credentials, window contents or secrets.

From the Lilt project root with normal build dependencies installed:

```sh
/usr/bin/python3 tests/monitor.py obs-build make -s -j30 -f Makefile -f tests/observer/build.mk observer
/usr/bin/python3 tests/monitor.py obs-check /usr/bin/python3 tests/observer/check.py
```

The build links the policy-hardened QuickJS object on purpose. The archived
QuickJS core remains unmodified. The observer has no network adapter, video
player, GTK window, script fetch broker or interactive control channel.
Host-side validation and script execution share **one** disposable process,
not a production-grade site-isolation model. It validates the ScriptPage
before applying changes; no page-defined output text is handed to the caller.

## Protocol and limits

1. The harness starts a fresh child per case, setting an empty environment,
   a root working directory and two anonymous pipes. The worker closes all
   other descriptors before readiness and applies process limits: 2 CPU
   seconds, 256 MiB virtual address space, zero file/core growth, two FDs.
   A three-second wall alarm also covers input stalls. VM heap limit: 16 MiB.
2. Before the fixed 16-byte ready record, Linux restrictions deny files,
   sockets, process creation, devices and executable memory allocations.
   The program checks denial of a directory, the null device and creation of
   local/IPv4 sockets. The launcher verifies the child's own descriptor list,
   empty environment, CPU/memory/FD limits, thread count, capabilities,
   no-new-privileges and seccomp state, along with the executable digest and
   identity, before writing a single payload byte.
3. Input uses native byte order in a local pipe, never a listening socket.
   The header has four uint32 values: magic, version, payload bytes, record
   count. At most 2 MiB and eight records. Every record carries status,
   redirect count and four byte lengths, then effective URL, MIME, CSP and
   decoded body. Only complete nonredirected 200 responses at the reserved
   synthetic origin can be staged. The full header and ordered byte stream
   must match a reviewed SHA-256 digest in pins.h. The normal build
   and check never generate or update the pins.
4. Output is one 32-byte result: magic, outcome, candidate count, staged
   count, missing catalog count, denied count, script errors, and marker
   mask. Marker bits inspect **committed C DOM state**, not JS return values:
   1 title, 2 text, 4 class, 8 appended span, 16 untouched control. A
   duplicate or detached marker cannot count as the original connected
   target. Cancellation or alarm while transferring input must leave no
   result. This does not test interruption after script dispatch. The parent reads at most one extra byte, checks exact
   expected fields plus EOF and exit status, waits for the PID to disappear
   and force-stops the one trial on a breached deadline.
5. `load-a` and `load-b` use generated strings sized to an earlier
   passive inventory: 40 inline scripts totaling 1,421,920 bytes then 7
   short externals, or 32 totaling 1,211,786 then 7. The strings test
   source transfer, order and memory; they do not exercise public player
   complexity. The largest synthetic inline bodies are 859,508 and 861,500
   bytes. The inputs check exercises synthetic denial code only.

The checks use unconditional predicates under normal and optimized Python.
See ../broker/ for the distinct loopback-only acquisition test. A
marked-up transfer there must show a committed edit, exact counters and an
unchanged inert sibling, not just the absence of a fatal status.

Output proves neither external script safety nor rendering or playback.
Missing are independently reviewed external-origin acquisition, complete
origin and policy handling, asynchronous resource delivery, a separately
isolated visual/media path, sustained stability and real-site interaction.
No user-facing flags or preview defaults are changed.
