# Codelab: Build a hash-chained audit-log resource manager on QNX 8.0 in QEMU

> **Status: FULL DRAFT (Dec 13, 2026).** The codelab itself is [`hash-chained-audit-log-resmgr.md`](hash-chained-audit-log-resmgr.md), written in the [qnx/codelabs](https://github.com/qnx/codelabs) claat format with that repo's metadata header. Its code excerpts come from `qnx/auditlogd/auditlogd.c` on `main`. Its QNX outputs come only from the W4 evidence run, `results/2026-12-12-w1`. The `cat /dev/auditlog` output after the two hand-written events has no W4 capture, so it is marked as a TODO for Chris's Sunday hand-run. The host-side commands (chaincat, verify.py, tamper.py) were run on Linux, and their output matches the draft.
>
> **Before Chris opens the PR to qnx/codelabs himself (agents never do):**
> **Deadline:** if the hand-run isn't done by **Mon Dec 14, noon PT**, skip the codelab bonus, and video scene 8 stays without the codelab mention.
>
> 1. Run every target step once by hand in QEMU, fix any output that differs, and fill in the TODO. The malformed-write step has not been run on QNX yet. The `slay`/restart step has only been run through the demo scripts.
> 2. Set `published:` and copy the file to `markdown/<folder>/hash-chained-audit-log-resmgr.md` in a fork.
> 3. Run `claat export` as that repo's README says, and check that it renders. Then open the PR and put its URL in the Devpost bonus field.
>
> The outline below was the plan for the draft. It is kept for reference.

## Metadata draft (for the qnx/codelabs header)

| Field | Draft value |
|---|---|
| `id` | `hash-chained-audit-log-resmgr` |
| `categories` | Resource managers; Real-time |
| `tags` | `intermediate` |
| `platforms` | QEMU x86_64 |
| `status` | `draft` until Chris approves |
| Duration | about 60 minutes |

## What you'll build

A small QNX 8.0 **resource manager** that registers `/dev/auditlog`. Any process can `write()` a one-line event to it, and the resource manager appends it to a log as a **SHA-256 hash-chained JSON record**. If anyone edits, deletes or reorders an earlier line afterwards, a short Python script on the host finds the exact line.

## What you'll learn

- What a resource manager is, and why QNX lets an ordinary process own a path like `/dev/auditlog`.
- The skeleton: `dispatch_create()`, `iofunc_func_init()`, `iofunc_attr_init()`, `resmgr_attach()`, and the `dispatch_block()`/`dispatch_handler()` loop.
- Writing an `io_write` handler: `iofunc_write_verify()`, reading the client's data, returning `EINVAL` or `EMSGSIZE`.
- Writing an `io_read` handler that returns a status line.
- How a hash chain makes a log tamper-evident.
- Cross-compiling with `qcc -Vgcc_ntox86_64` and running on a QEMU target built with `mkqnximage`.

## What you'll need

- QNX SDP 8.0 installed with a free QNX Everywhere licence, in Ubuntu 24.04 or WSL2.
- A QEMU x86_64 target built with `mkqnximage --type=qemu` that you can reach over SSH.
- Python 3.8 or later on the host.
- Comfort with C. No prior resource-manager experience is needed.

## Steps

Each step lists its source file in this repo and the QNX 8.0 documentation it follows.

### 1. Overview (2 min)

The problem (trustworthy audit trails for medical devices), the final architecture diagram (from `docs/ARCHITECTURE.md`), and what the reader will have at the end.

### 2. Set up the SDP and a QEMU target (10 min) [needs-laptop]

- `source ~/qnx800/qnxsdp-env.sh`, then check `qcc` works.
- Build and boot the image with `mkqnximage`, and copy a hello-world over with `scp`.
- Point to the official guide rather than repeating it: [QNX SDP 8.0 Quick Start](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/about.html).
- Tip box: build in WSL2 or Ubuntu, since Windows 11 Smart App Control can block `qcc.exe` (from the hackathon Discussions tab).

### 3. The record format and the hash chain (5 min)

- One JSON line per record: `seq, ts_ns, src, type, msg, prev, hash` (SPEC §2).
- `hash = SHA-256(body)`, and `prev` is the previous record's `hash`.
- Show the chain diagram, and explain why edits, deletions and reordering each break it, and the one thing it can't catch alone: truncating the tail. Comparing with the head from `cat /dev/auditlog` covers that, and so does rewriting every record after an edit.
- Source: `core/hashchain.c`, `core/sha256.c` (portable C99, no QNX calls).

### 4. Try the chain on your host first (5 min)

- `make test` on Linux builds the portable core and runs its tests.
- Use `build/linux/chaincat` to make a small log, then `python3 host/verify.py` to check it.
- Edit one character, re-run the verifier, and see the exact line reported.
- Purpose: the reader understands the chain before touching QNX.

### 5. The resource manager skeleton (10 min)

- Walk through `main()` in `qnx/auditlogd/auditlogd.c`: create the dispatch handle, init the function tables and attribute, attach `/dev/auditlog`, then loop on `dispatch_block()`/`dispatch_handler()`.
- Explain in plain words: the process manager now routes `open()`, `read()` and `write()` on that path to our process as messages.
- Docs: [What Is a Resource Manager?](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/overview.html), [The Bones of a Resource Manager](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/skeleton.html), [`resmgr_attach()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/r/resmgr_attach.html).

### 6. Handle `write()`: one event in, one record out (10 min)

- `io_write`: verify, reject non-plain writes, enforce the 512-byte limit (`EMSGSIZE`), read the client's data, parse `src|type|msg`, append the chained record, `fdatasync()`.
- Doc: [Handling Read and Write Messages](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/read_write.html).

### 7. Handle `read()`: a status line (5 min)

- `io_read` returns `seq=<n> head=<hash>\n`, so `cat /dev/auditlog` shows the chain head.
- Same doc page as step 6.

### 8. Build with qcc and run in QEMU (5 min) [needs-laptop]

- `qcc -Vgcc_ntox86_64` build line (from `scripts/build-qnx.sh`).
- Copy to the target, start `auditlogd -o /tmp/audit.log &`, then:
  - `echo "demo|CONFIG|hello" > /dev/auditlog`
  - `cat /dev/auditlog`
  - `ls -l /dev/auditlog`
- Expected output will be pasted from a real `results/` run, not written by hand.

### 9. Tamper with the log and catch it (5 min) [needs-laptop for the log]

- Copy `audit.log` and `run.log` back to the host, run `host/verify.py`, and see INTACT plus `head check: against run.log`.
- Edit a record in the middle (`python3 tools/tamper.py edit audit.log -o bad.log --seq 4 --set value=4.10`), run the verifier on `bad.log`, and see the line it flags.
- Delete the last record and show the head check catching what the chain alone can't.

### 10. Survive a restart (optional, 5 min) [needs-laptop]

- Kill `auditlogd`, start it again, and show the chain continuing from the last record (`sl_chain_resume()`, being added by the Core role).

### 11. Wrap-up

- What you built, and where to go next: multithreaded resource managers ([QNX 8.0 guide chapter](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/multithread.html)), publishing status, adding signatures.
- Honesty note: this is a teaching example *aligned with* audit-trail principles. It is not a certified medical component.

## Open items before the codelab can be finalized

- [ ] First successful `qcc` build of `auditlogd` in `results/` (B, laptop window).
- [ ] Real terminal output for steps 8–10 copied from `results/`.
- [ ] Confirm the client-data read call used in `io_write` against the QNX 8.0 build log.
- [ ] Chris walks through every step by hand once (PLAN §C risk table).
- [ ] Convert to the qnx/codelabs claat format. Chris opens that PR.
