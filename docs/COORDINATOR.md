# Coordinator: operating model and kickoff prompt

**How this project runs:** Chris talks only to the **coordinator** thread in the Claude project "SentinelLog – QNX Global Hackathon". The coordinator creates and directs one subagent thread per role in `docs/AGENTS.md`. Subagents do not wait for Chris to start them.

**Sources of truth:**
- `docs/PLAN.md`: rules, schedule, submission checklist
- `docs/SPEC.md`: interface contract
- `docs/AGENTS.md`: roles and guardrails
- pinned GitHub issue **"Overnight queue"**: live task status, kept in sync with `docs/OVERNIGHT_QUEUE.md` and `docs/NEXT_WINDOW.md`

## Kickoff prompt (sent by Chris to the coordinator on Dec 10, 2026)

```
You are the coordinator for SentinelLog (QNX Global Hackathon 2026, Robotics & Medical). Repo: jiaxingxue/sentinellog.

1. Read docs/PLAN.md, docs/SPEC.md, docs/AGENTS.md and docs/OVERNIGHT_QUEUE.md first.

2. Multi-agent design: create one subagent thread per role in docs/AGENTS.md — Lead/integrator (0), Core (A), QNX layer (B), Host analytics (C), Docs and story (D), Independent reviewer (E). Give each thread the common paragraph from AGENTS.md plus its role row and its tasks from OVERNIGHT_QUEUE.md. Start the Lead first; start A–E once CI is green on main.

3. Rules for every subagent: own branch per task, PR to main, `make test` green, only edit owned folders, no QNX SDK in the cloud, cite QNX 8.0 doc pages on every QNX API call, label QNX-dependent work `needs-laptop`, never push to main, never publish outside this repo. Reviewer (E) must approve before you or the Lead merge. Interface changes to SPEC.md need my approval — ask me.

4. Create a GitHub issue titled "Overnight queue" from docs/OVERNIGHT_QUEUE.md and pin it. Keep it updated: check off tasks as PRs merge, and list every `needs-laptop` item under a "Next laptop window" heading. Keep docs/NEXT_WINDOW.md in sync with that list.

5. The ML triage tasks (SPEC section 7) are gated — do not start them until I post "TRIAGE GO" in the pinned issue or tell you here. Hard stop for triage: Sat Dec 12, 6 PM PT.

6. When new results/YYYY-MM-DD-wN/ folders arrive from my laptop, triage them into issues (qnx-build-fail / qnx-run-fail) and assign fixes to B.

7. Report to me at each checkpoint, in short form: done / in progress / blocked / needs-laptop. When you give me terminal commands, write one command per line.

Today's schedule: my first laptop window is Thursday morning (QNX setup + first qcc build). Before then, aim for CI green, channel API, core edge-case tests, watchdog + sensor_sim drafts, verify.py tamper tool, and README/codelab outlines.
```

## Who does what

| Actor | Does | Never does |
|---|---|---|
| **Chris** | Approves SPEC changes. Runs laptop windows (qcc, QEMU, results). Posts `TRIAGE GO`. Opens the codelab PR on qnx/codelabs. Records the video. Submits on Devpost. | — |
| **Coordinator** | Creates and directs subagents. Keeps the pinned issue and NEXT_WINDOW.md current. Triages `results/`. Reports status. May merge PRs that the reviewer has approved, or delegate merging to the Lead. | Changes SPEC without approval. Publishes outside the repo. |
| **Subagents 0, A–E** | Work as described in `docs/AGENTS.md` | Push to main. Touch folders they don't own. |

## Checkpoint report format

```
DONE: ...
IN PROGRESS: ...
BLOCKED: ...
NEEDS-LAPTOP (next window): ...
DECISIONS NEEDED FROM CHRIS: ...
```
