# QNX Global Hackathon 2026: Research Brief, Starter Guide and Action Plan — v3 (cloud multi-agent build)

*Prepared for Chris (Jiaxing Xue). Version 3, December 10, 2026, 1 AM PT. The Devpost Updates, Discussions, Resources and Official Rules pages were re-read on Dec 10.*

## What changed in v3

**Time left:** the deadline is Tue Dec 15, 11:00 AM PT, about 5½ days from now. The internal deadline is still **Mon Dec 14, 9:00 PM PT**.

### New information from the Dec 10 re-check

| Page | What's new | Effect on the plan |
|---|---|---|
| Updates | Nothing new. The latest is still the Dec 8 "one week left" checklist. | None |
| Resources | Unchanged | None |
| Official Rules | Unchanged. The dates, criteria, prizes and the "technical assistance" clause are the same. | None |
| Discussions | **New thread, posted Dec 9: "Are AI coding assistants allowed when building a submission?"**[47] The poster asks whether an agentic coding tool may write code that the entrant reviews, tests and takes responsibility for, and whether disclosure is required. **It has no organizer answer yet.** | Directly relevant to your plan. Follow the thread ("Email me when new comments are added"). Meanwhile, keep design decisions and verification your own, and **disclose AI assistance in the Devpost write-up** (see §C.6). |
| Discussions | The headless SDP install thread is now answered: there's no offline installer. The organizer points to Discord for help.[48] The Software Center needs your myQNX password typed in interactively. | Confirms the QNX toolchain can't be installed unattended in a cloud agent. See §C.1. |

### The key design change: cloud agents build, your laptop proves it on QNX

You want parallel cloud agents that keep building while your laptop is off. That works for **most of this project, but not for the QNX build and run steps.** There are three reasons:

1. **License risk.** A participant's reading of the QNX non-commercial license says it bars cloud-computing use, allows at most 2 developer systems, and bars sharing keys or passwords.[18] This is unverified, but the cost of being wrong is disqualification or a license breach.
2. **It can't be done unattended.** The SDP installs only through the Software Center, after you sign in with your myQNX password interactively.[48] Never give an agent your myQNX password or license key.
3. **It's slow and fragile.** The SDP is a ~7 GB download plus a QEMU guest, which is a poor fit for short-lived cloud sandboxes.

**So the plan splits the work into two lanes:**

- **The cloud lane** runs 24/7 with parallel agents. It writes all the code (portable C core, QNX-specific layer, Python verifier), the Linux tests, CI, docs, the codelab and the Devpost text.
- **The laptop lane** runs in short "integration windows" with you present. You compile the code with `qcc`, run it in QEMU on your laptop, and push the logs back to the repo so the agents can fix what failed.

The architecture is designed so **about 80% of the code can be built and tested on plain Linux in the cloud**, with QNX-specific calls kept in a thin layer. Section C has the details.

---

## What changed in v2

- **Organizer confirmations from the Discussions tab:**
  - You **may publish timing and latency numbers for your own software**. You may not publish evaluations of QNX itself or comparisons with another OS. This replaces the v1 license caveat.
  - **A pull request to github.com/qnx/codelabs counts** as your Best Codelab entry.
  - **Cash prizes are OK** under the free non-commercial license.
  - **VirtualBox is a valid target**, as are QEMU and a Raspberry Pi.
- **New setup risk:** Windows 11 Smart App Control can block `qcc.exe`. QNX has no fix yet, so build inside WSL2 or Ubuntu 24.04, which the organizer confirmed works with the license.
- **From the Dec 8 "one week left" update:**
  - Start your Devpost submission form today. Drafts can be edited until the deadline.
  - Don't wait until the last day, because video uploads and checks take longer than expected.
- **Official Rules re-read:** dates, criteria and prizes are unchanged from v1. The rules don't mention AI coding tools specifically. They allow outside technical help as long as the work and ideas are yours.
- **Plan updates:** the action plan, checklist, demo script and caveats now reflect these points.

---

**Bottom line (as of Dec 10): about 5½ days left. Submissions close Tuesday, December 15, 2026 at 2:00 PM Eastern (11:00 AM Pacific).** A strong solo entry is still realistic if you:

- use QEMU instead of buying hardware;
- let cloud agents do the writing and testing, and use your laptop only for QNX build and run windows;
- build one tight project that uses QNX's own features.

*Sections A and B below are carried over from v1/v2. Section C is the v3 plan.*

**Recommendation:** build a tamper-evident, real-time audit logger and anomaly watchdog for a medical device, and enter it in **Robotics & Medical**. It plays to your compliance and analytics background. It uses the QNX features judges explicitly reward (message passing, a resource manager, real-time priorities). It also avoids the most crowded niche, which is host-side trace analyzers.

---

## TL;DR

- **The event:** QNX (a division of BlackBerry) is running its first global, online hackathon on Devpost. It lasts 6 weeks and has $50,000 in cash prizes. Projects must run on or target **QNX 8.0**. The SDK is free through QNX Everywhere, **QEMU counts as a valid target**, and solo entrants are allowed.
- **How to start today:**
  1. Register on Devpost.
  2. Request the free QNX Everywhere license. It can take up to 1 hour to appear.
  3. Join the QNX Discord.
  4. Watch the recorded "Developing on QNX 8.0 with VS Code" build session.
  5. Install SDP 8.0 in WSL2 Ubuntu or native Linux.
  6. Boot a QEMU image with `mkqnximage`.

  Expect about 90 minutes to a working VM.
- **What to build:** "SentinelLog". A QNX resource manager writes hash-chained, tamper-evident audit records from a real-time sensor watchdog. A host-side tool verifies the chain and shows a report. Also submit a companion codelab to compete for the $3,500 Best Codelab bonus.

---

## Key Findings

1. **The deadline is 7 days away and is firm.** Registration and submission run from Nov 2, 2026 (11:00 am ET) to Dec 15, 2026 (2:00 pm ET). You can save drafts, but you can't edit after the deadline.[1]
2. **No hardware is needed.** The overview says: "No target hardware required; QEMU works, and so does a Raspberry Pi 5."[2]
3. **Judging has a pass/fail gate, then four criteria weighted equally.** Ties go to Technological Implementation. Judges may use automated AI-driven analysis, and they may judge from the text, images and video alone.[1] **Your README, Devpost text and video carry the entry.**
4. **Weak "evidence of QNX use" is the #1 disqualification risk.** The repo must show the project really builds for or runs on QNX 8.0. Naming QNX in the README is not enough.[2] Point reviewers to specific files, functions or output.[1]
5. **Competition is large, and one niche is crowded.** The hackathon page listed 4,107 participants on Dec 8.[2] Public GitHub repos show at least seven host-side kernel-trace or priority-inversion analyzers being built.[3–10] Avoid that niche. *(This is an inference from public repos, not an official statistic.)*
6. **Past QNX judges rewarded completeness and real use of QNX features.** At cuHacking 6, the winners were praised for being complete end to end and having architecture docs.[11] At Hack the 6ix 2025, the QNX winner was written in C, used multithreading and thread priorities, and read data from several sensors.[12]

---

## A. Hackathon Overview

### Organizer and theme

- **Organizer:** QNX, a division of BlackBerry Limited. **Administrator:** Devpost.[1]
- **Tagline:** "The power to shape the world." **Theme tags:** IoT, Machine Learning/AI, Open Ended.[2]
- **Pitch:** QNX runs medical devices, factories, trains, robots and more than 275 million vehicles. The sponsor's framing: if it runs on QNX 8.0, or helps someone else build for it, it counts.
- **Goal:** this is QNX's first global hackathon, a 6-week virtual event. It aims to grow the QNX Everywhere developer community, from students to senior engineers.[14][15]

### Key dates

| Milestone | Eastern Time | Pacific Time |
|---|---|---|
| Registration and submissions open | Nov 2, 2026, 11:00 am | — |
| **Submission deadline** | **Dec 15, 2026, 2:00 pm** | **Dec 15, 11:00 am** |
| Judging and public Community Voting | Jan 15 – Jan 29, 2027 | — |
| Winners announced | About Feb 4, 2027 | — |

Registration and submission share one window, so you can still register today.

### Eligibility

- **Who can enter:**
  - individuals 18 or older;
  - teams;
  - organizations.

  **Solo entry is allowed.** You may submit more than one entry if they are substantially different.[1]
- **Who can't enter:** residents of OFAC-sanctioned or prohibited places, and BlackBerry or Devpost employees and judges.
- **Funding rule:** projects funded or commercially licensed by BlackBerry or Devpost are ineligible. Your free non-commercial license is fine.[1]

### Categories (pick one)

| # | Category | Scope |
|---|---|---|
| 1 | Robotics & Medical | Real-time applications where timing, safety or reliability is critical |
| 2 | Automotive & Mobility | Software-defined vehicles and other mobility applications |
| 3 | Low-level Software | Board support package (BSP) components or drivers built with the Driver Development Kit |
| 4 | Developer Tooling & Host Tools | Tools that make building for QNX easier, on the host or the target |
| 5 | Open-Source Contribution & Ports | Port an open-source project to QNX or contribute upstream. Must be a new repo, not a fork. |

A project can be either of two things:

- an app, driver, library or component that runs on QNX 8.0 on any supported target, QEMU included;
- a host tool for Windows, macOS or Linux that supports building software for QNX 8.0.[2]

The work must be new between Nov 2 and Dec 15, 2026, or "significantly updated" in that period, with an explanation.[1]

### Submission requirements

- **Public repo** on GitHub, GitLab or Bitbucket, with all source, assets and build/run instructions. It needs an **open-source license** that the repo's About section detects.
- **Build and run instructions** that state the QNX version, the target (hardware or QEMU) and the toolchain.
- **Text description** that names the files, functions and output that prove QNX use.
- **Demo video under 3 minutes**, public on YouTube, showing the project working on its target. Use no copyrighted music or third-party trademarks. Judges don't have to watch past 3:00.
- **One category**, selected on the form.
- **Category-specific fields:**
  - Ports: the upstream project URL and any PR URL.
  - Codelab bonus: the codelab URL.
- **Language:** everything in English, or with English translations.[1][2]

### Judging

**Stage 1 (pass/fail):** does the project fit the theme and use the required SDK?

**Stage 2 (four criteria, 25% each):**

| Criterion | What judges ask | How to win it solo |
|---|---|---|
| Technological Implementation | Is it well built, and does it use QNX 8.0 effectively? Is it non-trivial? | Use native message passing, a resource manager, SCHED_FIFO priorities and timers. Show it running in QEMU. |
| Design | Is it a complete, coherent product, not just a proof of concept? | A clean CLI or dashboard, a one-command build and a polished README |
| Potential Impact | Does it make a specific, credible case for a QNX market? Why does real-time matter? | Medical devices, the need for audit trails, and the timing requirement |
| Innovation & AI Creativity | Does it use QNX in a creative, non-obvious way? | Your compliance knowledge, plus a small, explainable anomaly model |

### Prizes (about $50,000 total)

| Prize | Cash | Extras |
|---|---|---|
| Grand Prize (1) | $10,000 | Podcast episode and a coffee chat with QNX CEO John Wall |
| Best of each category (5) | $4,000 each | Coffee chat with a QNX senior executive |
| Runner-up in each category (5) | $2,000 each | — |
| Honorable Mention (3) | $1,000 each | — |
| Bonus: Best Codelab / Tutorial | $3,500 | The tutorial can be on any QNX 8.0 task |
| Bonus: Best Use of QNX-specific Technologies | $3,500 | For example message passing, resource managers, the microkernel, real-time services or security policies |
| Community Choice | — | Blog and social feature, plus QNX swag |

**Stacking:** one project can win one overall prize, one bonus prize and Community Choice. Winners must file a W-9 within 10 business days.[1]

### IP and licensing

- **You keep your IP.** QNX and Devpost can use your entry for judging and for promotion for 3 years.
- Put an MIT or Apache-2.0 license in your repo.
- **QNX Everywhere license:** free, perpetual and non-commercial. A portfolio project fits.[16][17]
- **Cash prizes are confirmed OK.** In the Discussions tab, the QNX team said publishing an open-source repo under the free license is allowed and winners can accept a cash prize.[39]
- **Publishing measurements (section 4.6(i) of the license), as confirmed by QNX staff on the forum:**[40]
  - ✅ **Allowed:** timing, latency and deadline-miss figures for *your own software*. Pass/fail and fault-injection counts from your own tests. Functional demos, such as killing a process and showing it restart. App-generated reports with your app's results.
  - ❌ **Not allowed:** performance or functional evaluations of QNX-provided software (the RTOS, middleware) and comparisons of QNX with another OS.
  - In the organizer's words: if you're asking about measurements of your own software, the answer is yes.
- **Still unverified** (from a participant's reading of the license[18]): a limit of 2 developer systems and no cloud use. Develop on your own laptop to be safe.

---

## Devpost Resources Page (checked directly, Dec 8)

Source: https://qnx.devpost.com/resources

**Build session (recorded):**

- *"Developing on QNX 8.0 with VS Code"* shows how to develop on a QNX 8.0 target from Visual Studio Code with free tools. **A recording is linked on the page. Watch it during setup.**

**Tools and technologies:**

- **QNX Everywhere.** Free non-commercial access to QNX SDP 8.0, QNX Developer Desktop and the QNX Hypervisor. This is where you start.
- **QNX SDP 8.0 Quick Start Guide.** Five steps to your first QNX program.
- **QNX Everywhere documentation.** Setup, Developer Desktop and Raspberry Pi guides.
- **Full QNX 8.0 documentation.**
- **QNX Toolkit for VS Code.** Build, run and debug from VS Code.
- **Driver Development Kit guide.** For the Low-level Software category.
- **Linux Porting Guide.** For the Ports category.
- **Board Support Packages.** The supported target hardware.
- **Free QNX training courses.** Self-paced.
- **Developer Diaries YouTube playlist.**

**Inspiration:**

- **QNX Codelabs.** The page calls these a good model if you're going after Best Codelab / Tutorial.
- **QNX sample projects on GitLab.** Camera, AI services, data transfer and hardware component samples.
- **QNX sample apps.** Small, readable starting points.
- **QNX on GitHub.** Other repos, including some open-source BSPs.
- **QNX open-source ports dashboard.** What has been ported and what hasn't.
- **qnx-ports on GitHub.**
- **QNX Developer Blog.**

**Support:**

- **QNX Discord** is the main support channel. The page's advice is to *join early, not when you're stuck.*

## Updates Tab (read directly, Dec 8)

Source: https://qnx.devpost.com/updates

| Posted | Update | What it means for you |
|---|---|---|
| Dec 8 | **One week left: your submission checklist** | Covered by the v2 checklist below. Its advice: video uploads and final checks take longer than you expect, so don't wait until the last day. |
| Nov 24 | **Avoid these common submission mistakes** | The mistakes: naming QNX without showing it, a private repo or no license, no build instructions, submitting a fork for a port, not explaining an existing project, video problems, non-English materials. It also says to **start your submission form now so you can see every question early**. POSIX code, Python, ports and host tools are all eligible when the QNX connection is clear. |
| Nov 16 | **Get help, find a team, use the resources** | Discord is the place for help. Use the Participants tab or Discord to find teammates; you're going solo, so skip this. |
| Nov 9 | **Five categories, one OS: what to build** | Example for Robotics & Medical: "a robot that reacts in microseconds instead of milliseconds". This matches the SentinelLog alarm-latency demo. |

## Discussions Tab (read directly, Dec 8)

Source: https://qnx.devpost.com/forum_topics

| Thread | Organizer answer | Effect on your plan |
|---|---|---|
| Can entries publish latency measurements? (19 comments)[40] | Measurements of **your own software** are fine. No evaluations of QNX itself and no comparisons with another OS. A **PR to github.com/qnx/codelabs** counts for Best Codelab. | You can show SentinelLog's alarm latency and deadline-miss counts. Submit the codelab as a PR to qnx/codelabs. |
| Is the license compatible with a cash prize?[39] | Yes, and publishing an open-source repo is allowed | No license blocker |
| Is VirtualBox a valid target?[41] | "If it's working for you, then absolutely" | Fallback if QEMU networking in WSL gives you trouble |
| Windows blocks execution of qcc.exe[42] | Windows 11 Smart App Control can block `qcc.exe`, and QNX has no fix yet. The license works on Ubuntu 24.04. | **Build in WSL2 or Ubuntu, not native Windows** |
| Other threads | SDP install without logging in to the desktop Software Center; resource-manager drivers in Low-level Software; Vimeo for the demo video; Taiwan in the myQNX country list | Not relevant. Use YouTube anyway, since the rules require it. |

### Links to bookmark

| What | URL |
|---|---|
| Overview / rules / resources | https://qnx.devpost.com/ · https://qnx.devpost.com/rules · https://qnx.devpost.com/resources |
| Updates / discussions (check regularly) | https://qnx.devpost.com/updates · https://qnx.devpost.com/forum_topics |
| Free license | https://qnx.software/en/developers/get-started/qnx-everywhere |
| SDP 8.0 Quick Start | https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/about.html |
| QNX Everywhere docs | https://www.qnx.com/developers/docs/qnxeverywhere/index.html |
| WSL2 setup blog | https://qnx.software/en/blog/2026/using-qnx-sdp-with-wsl2-on-windows |
| VS Code Toolkit quickstart | https://qnx.com/developers/docs/8.0/com.qnx.doc.qnxtoolkit.user_guide/topic/quickstart_guide.html |
| Codelabs | https://qnx.github.io/codelabs/ |
| Samples / ports | https://gitlab.com/qnx/projects · https://github.com/qnx · https://github.com/qnx-ports · https://oss.qnx.com/ |
| Training | https://learning.qnx.com/ |
| Discord | https://discord.gg/Jj4EkkrFTT |

---

## The QNX Technology You'll Use

- **QNX SDP 8.0 / QNX OS 8.0:**
  - a microkernel real-time OS (RTOS);
  - GCC 12-based toolchain, with `qcc` for C and `q++` for C++;
  - in every new terminal, run `source ~/qnx800/qnxsdp-env.sh`.[20][21][22]
- **QNX Software Center:** installs the SDP and packages. It comes as a GUI and a command-line tool.
- **IDEs:** QNX Momentics, or **VS Code with the QNX Toolkit** (`qnx.qnx-vscode`), which can create QEMU targets.[23]
- **Targets:**
  - **QEMU (recommended):** build a small image with `mkqnximage --type=qemu`. Skip the roughly 20 GB prebuilt QEMU image.[21]
  - **Raspberry Pi 4 or 5:** has quick-start images.[24]
- **Languages:**
  - C and C++ (native);
  - Python 3 on the quick-start images;
  - Rust through the SDP;
  - ROS 2 Humble and Jazzy ports.[28][29]
- **QNX features worth showing off:**
  - native message passing (`MsgSend`/`MsgReceive`/`MsgReply`, pulses);
  - **resource managers**;
  - PPS (Persistent Publish/Subscribe);
  - `slog2` logging;
  - `tracelogger`;
  - secpol security policies.

### Setup pitfalls

| Pitfall | Fix |
|---|---|
| The license doesn't show up | Wait up to 1 hour. You must **accept and deploy** it in myQNX. |
| The Software Center hangs at "Connecting 10%" | Check your proxy or firewall, and upgrade the Software Center. |
| The license lands in `/root/.qnx` | Install and run the Software Center as your normal user. **Never use sudo.** |
| GUI won't open in WSL | Install the Java/SWT packages (below) and test WSLg with `xeyes`. |
| QEMU under WSL gets a 169.254.x.x IP and no SSH | Use QEMU user-mode networking with port 2222 forwarded, as in Adedayo's dev.to WSL2 guide.[21] |
| "Script is being run, should be sourced" | Use `source`, not `./`. |
| `mkqnximage` refuses the folder | Use a fresh, empty folder. |
| You're on a Mac | Only community workarounds exist. Use a Windows or Linux machine. |
| **Windows 11 Smart App Control blocks `qcc.exe`** (Code Integrity events 3077/3033) | QNX has no fix yet.[42] Build in **WSL2 Ubuntu or native Ubuntu 24.04**. Don't use native Windows. |

---

## B. How to Start

### Use QEMU, don't buy a Pi

| Option | Verdict |
|---|---|
| **QEMU in WSL2 or Linux** | **Use this.** It's free, explicitly accepted, reproducible, and needs no shipping. Simulate the sensors. |
| Raspberry Pi 5 | Optional, and only if you can buy one locally today. Treat it as polish on day 5. |
| VMware or VirtualBox | Fallback only. The organizer confirmed VirtualBox is a valid target.[41] |

### Environment setup (one command per line)

In Windows PowerShell:

```
wsl --install -d Ubuntu-24.04
```

In Ubuntu (first download the QNX Software Center for Linux from myQNX):

```
sudo apt update
sudo apt install -y qemu-system-x86 bridge-utils net-tools default-jre libswt-gtk-4-java
sudo usermod -aG kvm $USER
cp /mnt/c/Users/<you>/Downloads/qnx-setup-*-linux.run ~/
chmod +x ~/qnx-setup-*-linux.run
~/qnx-setup-*-linux.run
~/qnx/qnxsoftwarecenter/qnxsoftwarecenter
```

In the Software Center, install **QNX SDP 8.0** (`com.qnx.qnx800`) into `~/qnx800`. Then verify:

```
source ~/qnx800/qnxsdp-env.sh
qcc
```

Expected output: `cc: no files to process`.

Build and boot a QEMU target:

```
ssh-keygen -t ed25519 -f ~/.ssh/id_ed25519
mkdir ~/qnxvm
cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 --ssh-ident=$HOME/.ssh/id_ed25519.pub --build
mkqnximage --run
```

In a second terminal, from the same folder and after sourcing the environment:

```
mkqnximage --getip
qcc -Vgcc_ntox86_64 -Wall -o hello hello.c
scp hello root@<IP>:/tmp/
ssh root@<IP> /tmp/hello
```

VS Code (run from inside WSL):

```
code --install-extension ms-vscode.cpptools
code --install-extension eclipse-cdt.vscode-trace-extension
code --install-extension qnx.qnx-vscode
```

Set `qnx.sdpPath` to `$HOME/qnx800`. To stop QEMU, press `Ctrl+A` then `x`, or run `mkqnximage --stop`.

### Learning plan (about 6 hours)

1. Watch the **"Developing on QNX 8.0 with VS Code"** recording on the Resources page.
2. Work through the **SDP 8.0 Quick Start Guide**: hello world on QEMU.
3. Take the free course **"Realtime Programming for the QNX OS"**. Only do the modules on threads, **message passing**, timers and **resource managers**.
4. Do one codelab about resource managers or IPC.
5. Skim the PPS and `slog2` docs.

AI coding assistants are useful for the long resource-manager boilerplate. Make sure you can explain every QNX call in your video. The rules and Discussions don't address AI tools specifically. The rules do allow outside technical help as long as the submission is your own work and ideas, and you own all rights to it.

### Scoping rules for a solo week

- **One story, three components:** a real-time sensor sampler, then a QNX-native service, then a host-side verifier or dashboard.
- **Simulate the sensors:** replay a CSV, or generate a signal with injected faults.
- **Measure only your own app:** deadline misses and alarm latency. The organizer confirmed timing figures for your own software may be published. Never benchmark QNX itself or compare it with Linux.[40]
- **Freeze features Saturday night.** Sunday and Monday are for the README, video and Devpost text.

### Project ideas (rated)

| # | Idea | Category | QNX-native features | Difficulty | Fit |
|---|---|---|---|---|---|
| 1 | **SentinelLog:** a `/dev/auditlog` resource manager that writes SHA-256 hash-chained audit records for a medical-device controller, plus a host-side verifier | Robotics & Medical | Resource manager, message passing, SCHED_FIFO, `slog2` | Medium | ★★★★★ |
| 2 | **Real-time anomaly watchdog:** a 100 Hz sampler with EWMA/z-score alarms and deadline-miss accounting under CPU load | Robotics & Medical | Priorities, timers, pulses | Medium | ★★★★☆ (merge into #1) |
| 3 | **Vehicle "black box":** replay CAN-style telemetry, publish to PPS, freeze the window around a crash, export a signed report | Automotive & Mobility | PPS, priorities | Medium | ★★★★☆ |
| 4 | **Safety-interlock compliance monitor:** a rule engine (for example, "door open → motor stops within 50 ms") with an evidence report for auditors | Robotics & Medical | Message passing, timers | Medium-High | ★★★★☆ |
| 5 | **Edge analytics dashboard:** KPIs on QNX shown in a host-side Streamlit app | Robotics or Automotive | PPS or sockets | Low-Medium | ★★★☆☆ (risk: "not QNX enough") |
| 6 | **Codelab:** "Build a hash-chained audit-log resource manager on QNX 8.0 in QEMU" | Best Codelab bonus | Teaches resource managers | Low once #1 exists | ★★★★★ add-on |
| 7 | **Port a small statistics or time-series C library** | Open-Source & Ports | qcc cross-build | Medium | ★★★☆☆ (check oss.qnx.com first) |
| 8 | **Process health monitor** | Developer Tooling | `pidin` | Low | ★★☆☆☆ (crowded) |

### Recommended build: SentinelLog (ideas 1 + 2 + 6)

**The pitch (Potential Impact):**

- Medical devices must keep trustworthy, time-stamped records of alarms and settings changes.
- On QNX, the alarm path runs at a higher priority than the logger.
- The logger is an isolated resource manager, so if it crashes, it can't take down the controller.

**Components:**

1. **`sensor_sim`:** a SCHED_FIFO periodic thread that replays a signal with injected faults.
2. **`watchdog`:** an EWMA/z-score detector. It raises alarms with a pulse and records alarm latency.
3. **`auditlogd`:** a resource manager at `/dev/auditlog`. It appends JSON records containing `prev_hash` and `hash`, logs to `slog2` and publishes status to PPS.
4. **`verify.py`** (host side): checks the hash chain, finds tampering and gaps, and renders a compliance report with charts.

**Demo moments:**

- The alarm fires within its deadline while a CPU-hog process runs.
- You edit one log line, and the verifier pinpoints it.
- You kill `auditlogd`, the controller keeps running, and the restart gets logged.

**Honesty note:** describe the design as "aligned with audit-trail principles". Don't claim regulatory certification.

---

> **Update (Dec 10):** this project runs through a **coordinator agent**, which creates and directs the subagents. See `docs/COORDINATOR.md` for the operating model and the kickoff prompt. Where §C.3–C.7 below say to start sessions or paste briefs by hand, the coordinator does that now. The roles, rules and schedule are unchanged.

## C. Action Plan v3: Cloud Multi-Agent Build (Dec 10 → Tue Dec 15, 11:00 AM PT)

**Internal deadline: submit Monday, Dec 14, by 9:00 PM PT.**

### C.1 The two-lane model

| | Cloud lane (agents, runs 24/7) | Laptop lane (you, short windows) |
|---|---|---|
| **Runs where** | Cloud Claude sessions working on the GitHub repo | Your laptop: WSL2/Ubuntu + QNX SDP 8.0 + QEMU |
| **Does** | Writes all code, Linux unit and integration tests, CI, the Python verifier and report, docs, codelab, Devpost text, video script, and code review | Builds with `qcc`, runs in QEMU, captures `uname`/`pidin`/logs/metrics, records the video, submits |
| **Never touches** | The QNX SDP, license keys, myQNX credentials, QNX system images | — |
| **Communicates through** | The GitHub repo: PRs, issues and the `results/` folder | `git push` of `results/` after each window |

**The core rule:** nothing reaches `main` that hasn't passed Linux CI. Nothing goes in the submission unless you've seen it build and run on QNX during a laptop window.

### C.2 Repo layout (designed so agents can work in parallel without conflicts)

```
sentinellog/
  LICENSE                      # MIT, created on day 1
  docs/SPEC.md                 # interface contract: record format, message types, plat.h API (lead agent owns)
  core/                        # portable C99, no OS calls: sha256, hash chain, JSON record, EWMA/z-score
  core/tests/                  # gcc + plain asserts, runs on Linux CI
  platform/plat.h              # thin OS layer: channel, send/receive, periodic timer, set priority, log
  platform/plat_qnx.c          # QNX: name_attach/MsgSend/MsgReceive, pulses, timer_create(SIGEV_PULSE), SCHED_FIFO, slog2
  platform/plat_posix.c        # Linux stand-in (pthreads + UNIX sockets) so agents can run end to end; dev-only
  qnx/auditlogd/               # resource manager (/dev/auditlog): resmgr_attach, iofunc, io_write; QNX-only
  apps/sensor_sim/ apps/watchdog/ apps/cpu_hog/
  host/verify.py host/report/  # chain verifier, tamper detection, HTML report and charts (pytest)
  scripts/build-qnx.sh scripts/run-qemu-demo.sh scripts/collect-results.sh scripts/build-linux.sh
  results/YYYY-MM-DD-wN/       # laptop pushes: build.log, run.log, uname.txt, pidin.txt, metrics.csv
  codelab/                     # Best Codelab draft
  .github/workflows/ci.yml     # Linux only: gcc -Wall -Werror, core tests, posix end-to-end, pytest
  .gitignore                   # excludes *.ifs, images/, qnx800/, any SDP files or keys
```

**Why `plat_posix.c` exists:** cloud agents can run the whole pipeline on Linux (sensor → watchdog → audit log → verifier) and catch logic bugs around the clock. **It's for development only.** The submission, README, evidence table and video must show the QNX build (`plat_qnx.c` + `qnx/auditlogd`) running in QEMU. State this clearly in the README so judges don't mistake it for a Linux project.

### C.3 Agent roster (5 parallel agents plus you as product owner)

Each agent owns specific folders and works on its own branch. It opens PRs and never pushes to `main`.

| Agent | Owns | First tasks | Done when |
|---|---|---|---|
| **0. Lead / integrator** | `docs/SPEC.md`, `platform/plat.h`, CI, `scripts/`, merging | Write SPEC and plat.h, CI, build scripts and `.gitignore`. Triage every new `results/` folder into issues labeled `qnx-build-fail` / `qnx-run-fail`. | CI green. Every results folder triaged within 1 hour of a push. |
| **A. Core** | `core/` | SHA-256 (your own implementation, or a vendored public-domain/MIT one with attribution), hash chain, JSON record, EWMA/z-score, with unit tests including the known SHA-256 test vectors | 100% of core functions tested on Linux |
| **B. QNX layer** | `platform/plat_qnx.c`, `qnx/auditlogd/`, `apps/*` QNX paths | Resource manager, pulses, periodic timer, SCHED_FIFO, slog2, optional PPS. **Use only documented QNX 8.0 APIs and cite the doc page in a comment above each call**, since this agent can't compile. | Compiles cleanly with `qcc` in a laptop window and runs in QEMU |
| **C. Host analytics** | `host/` | `verify.py` (chain check, gap and tamper location), metrics parser, HTML report with latency and deadline charts, pytest fixtures including deliberately tampered logs | `pytest` green, and the report renders from a real `results/` folder |
| **D. Docs and story** | `README.md`, `docs/`, `codelab/`, `submission/` | README skeleton with the **Evidence of QNX use** table, architecture diagram, codelab draft, Devpost text, video script, all built from the rules checklist | Every checklist item maps to a file |
| **E. Independent reviewer** | Review comments only; never writes feature code | Review every PR against SPEC, the Official Rules checklist and QNX docs. Flag claims not backed by `results/`, and any benchmark of QNX itself or comparison with another OS. | No PR merges without reviewer approval |

**Your role:** decide, review and verify. Approve SPEC changes, run the laptop windows, check every QNX claim with your own eyes, and own the submission.

### C.4 Handoff protocol (how agents keep working while you sleep)

1. **Before you go to sleep or offline**, post a short "overnight queue" in a pinned GitHub issue: 3–6 tasks per agent, ordered by priority, each with a "done when" line.
2. Agents pull tasks from the queue, work on branches and open PRs. The reviewer agent reviews them, and the lead merges once CI and the review pass.
3. Anything that needs QNX gets labeled **`needs-laptop`** and goes into the next window's checklist, which the lead keeps as `docs/NEXT_WINDOW.md`.
4. **In each laptop window** (one command per line):

```
cd ~/sentinellog
git pull
source ~/qnx800/qnxsdp-env.sh
./scripts/build-qnx.sh 2>&1 | tee build.log
./scripts/run-qemu-demo.sh
./scripts/collect-results.sh
git add results
git commit -m "results: window N"
git push
```

5. The lead agent turns the new `results/` folder into issues. Agent B fixes compile and run failures, and the loop repeats.

**Agents must never:**

- push to `main` directly;
- commit SDP files, system images, license keys or credentials;
- open PRs or post on other people's repos (qnx/codelabs, Devpost, Discord), since that's publishing on your behalf;
- claim QNX results that aren't in `results/`.

### C.5 Schedule (Pacific time)

| When | Cloud lane | Laptop lane (you) | Gate |
|---|---|---|---|
| **Thu Dec 10, now → bed** (~20 min) | — | Create the public repo `jiaxingxue/sentinellog` with an MIT license. Paste the kickoff brief (§C.7) into the lead session. Start the 5 agent sessions. Post the overnight queue. | Repo exists, agents running |
| **Thu overnight** | Lead: SPEC, plat.h, CI, scripts. A: core and tests. C: verifier and fixtures. D: README skeleton and evidence-table template. B: first draft of `auditlogd` and `plat_qnx.c`. | Asleep | CI green on `main` by morning |
| **Thu W1** (morning, 2–3 h) | Agents continue | **Setup if not done yet:** license deployed, SDP in WSL2/Ubuntu, QEMU image, hello world over SSH. Watch the VS Code recording. Start the Devpost draft. | **Hello world runs on QNX by Thu 6 PM**, or post the error on Discord and try VirtualBox |
| **Thu W2** (evening, 1–2 h) | — | First `build-qnx.sh` and push `results/` | First qcc build log in the repo |
| **Thu overnight** | B fixes the compile errors. A and C harden. D drafts the codelab. E reviews everything. | Asleep | — |
| **Fri W3** (morning, 1 h) | — | Build and run in QEMU, push results | **`auditlogd` serving `/dev/auditlog` by Fri noon**, or fall back to a `name_attach`/`MsgReceive` server |
| **Fri W4** (evening, 1–2 h) | — | Full end-to-end run in QEMU: sensor → watchdog → auditlogd → verifier on the host | Full pipeline works on QNX |
| **Fri overnight** | C: report from real results. D: README filled from results. B: CPU-hog test and latency capture. | Asleep | — |
| **Sat W5** (morning, 2 h) | — | Run the CPU-hog, tamper and kill-logger scenarios. Capture metrics and screenshots. | Metrics.csv from QNX in the repo |
| **Sat W6** (evening, 1–2 h) | — | Full demo dry run with a timer. **Feature freeze at 10 PM.** | Demo under 2:50 |
| **Sat overnight** | Docs, codelab and Devpost text finalized from results. E runs a full review against the rules. | Asleep | — |
| **Sun Dec 13** | Polish only. No new features. | Record the video and **upload it to YouTube Sunday night.** Review the codelab, then **open the PR to github.com/qnx/codelabs yourself.** | Video public, codelab PR open |
| **Mon Dec 14** | Final consistency pass (README ↔ Devpost text ↔ video) | **Fresh-clone build on your laptop.** Fill in the Devpost form. **Submit by 9 PM.** | "Submitted" |
| **Tue Dec 15, before 11 AM** | — | Typo fixes only | — |

**Each laptop window needs you awake and at the keyboard.** Six windows of 1–3 hours over 4 days is the minimum. Everything else runs in the cloud.

### C.6 Rules, AI use and safety guardrails

- **AI coding tools:** the rules neither allow nor forbid them explicitly. They do allow outside technical help if the submission's components are your work product and the result of your ideas and creativity, and you own all rights. The forum question from Dec 9 is still unanswered.[47] Until there's an answer:
  - you write SPEC.md's design decisions, and you approve every interface change;
  - you verify every QNX behavior yourself in a laptop window;
  - add a short, honest line under "How we built it" in the Devpost text, for example: *"Designed, verified and demoed by me; I used AI coding agents to help write and test code, and reviewed every change."*
  - If the organizer answers with conditions, follow them. If the answer is "no", you'll need to decide whether to continue, so check the thread each day.
- **Secrets:** never paste myQNX credentials, license keys or tokens into any agent session or into the repo.
- **License:** keep the SDP, `qcc` and QEMU images on your own laptop only (the 2-system and no-cloud clauses are unverified). If you want certainty, ask in the QNX Discord: *"Can cloud-hosted AI agents write source code that I compile locally? No SDP in the cloud."* That's very likely fine, because no QNX software runs in the cloud.
- **Published numbers:** only your own app's metrics (allowed[40]). No benchmarks of QNX itself and no comparisons with Linux, even though `plat_posix.c` would make that tempting.
- **Usage:** five parallel agents use your plan's usage quickly. If you hit limits, drop to three: lead, B (QNX layer) and C+D merged.

### C.7 Kickoff brief to paste into the lead session

> You are the lead integrator for **SentinelLog**, a QNX Global Hackathon entry (Robotics & Medical, deadline Dec 15 2026 11:00 AM PT, internal deadline Dec 14 9 PM PT). SentinelLog is a tamper-evident, hash-chained audit log resource manager (`/dev/auditlog`) plus a real-time anomaly watchdog and a host-side verifier, for a simulated medical device. Target: QNX SDP 8.0 on QEMU x86_64, toolchain `qcc -Vgcc_ntox86_64`. **No QNX SDK exists in this environment.** QNX code must use only documented QNX 8.0 APIs and is compiled by the human in laptop windows, and results arrive in `results/`. Create `docs/SPEC.md`, `platform/plat.h`, CI (Linux only), `scripts/`, `.gitignore` and the folder layout in the plan. Work on branches and open PRs, and never push to main. Never commit SDK files, images or secrets. Never publish anything outside this repo. Label QNX-dependent work `needs-laptop` and keep `docs/NEXT_WINDOW.md` current. Rules to enforce: public repo with MIT license; README states the QNX version, target and toolchain; the README "Evidence of QNX use" table maps files to QNX APIs; publish only metrics of our own software, never QNX benchmarks or OS comparisons.

Give each other agent the same first paragraph plus its row from the roster in §C.3.

### C.8 Fallback triggers

- **QEMU isn't booting by Thu 6 PM:** post the exact error on Discord, then try the VS Code Toolkit's "Create QNX Virtual Target", or VirtualBox (confirmed valid[41]).
- **Agent B's code still won't compile after 2 windows:** you and the lead agent pair live in the next window. You paste compiler errors in, and fixes come back in the same session.
- **The resource manager isn't working by Fri noon:** fall back to a `name_attach`/`MsgReceive` server with file storage. It's still QNX-native.
- **Merge conflicts are piling up:** pause all agents except the lead for one cycle, rebase, then resume. Ownership boundaries (§C.3) should prevent most conflicts.
- **The AI-use thread comes back negative:** stop the agents, and decide with a clear head whether to continue manually or withdraw. Don't hide the AI use.

### Submission checklist

- [ ] Joined the hackathon on qnx.devpost.com
- [ ] Joined the QNX Discord
- [ ] Watched the VS Code build session recording
- [ ] Public repo created after Nov 2, with an MIT or Apache-2.0 LICENSE detected in About
- [ ] README with the overview, architecture diagram, an **"Evidence of QNX use" table** (file → QNX API) and build/run steps
- [ ] Instructions state **QNX SDP 8.0, QEMU x86_64 (`mkqnximage`), `qcc -Vgcc_ntox86_64`**
- [ ] One build script plus sample data
- [ ] Screenshots of `uname -a` showing QNX 8.0 and the app running
- [ ] Demo video under 3:00, public on YouTube, with no copyrighted music or logos
- [ ] Devpost description covering features, QNX usage, impact and what was built in the period
- [ ] Category selected: Robotics & Medical
- [ ] Codelab written during the period and opened as a PR to github.com/qnx/codelabs, with its URL in the bonus field
- [ ] Published metrics cover only SentinelLog's own behavior; no QNX benchmarks or OS comparisons
- [ ] All materials in English
- [ ] Not applicable to you: teammate invitations (solo), fork/upstream URLs (not a port), existing-project explanation (new project)
- [ ] Devpost draft started early; final **Submit** clicked (a saved draft doesn't count)

### Risks for a solo builder

| Risk | Mitigation |
|---|---|
| Setup eats the week | Hard gate at Wed 6 PM. Ask on Discord early. |
| Scope creep | One story, three components. Everything else goes under "Future work". |
| Weak QNX evidence | An evidence table, `uname`/`pidin` output in the README, and QNX APIs visible in the video |
| Deadline upload failure | Submit Monday night. Devpost allows edits until the deadline. |
| License or benchmark concerns | Resolved by the organizer: your own app's metrics are fine. Never benchmark QNX or compare it with another OS. Develop locally. |
| Windows blocks `qcc.exe` | Use WSL2 or Ubuntu from day 1 |
| You're new to C | Use C for the real-time parts and Python for the host analytics. Start from the samples and codelabs. |
| QNX code written without a compiler fails a lot | Keep the QNX layer thin. Require doc citations on QNX calls. Schedule 2 laptop windows a day so the fix loop is short. |
| Agents drift from the spec, or code "works on Linux only" | SPEC.md has a single owner. The reviewer agent blocks PRs that change interfaces. Nothing counts until it shows up in `results/`. |
| You can't explain code the agents wrote | Read every QNX-layer PR before merging. Write the video narration yourself. Do the codelab steps by hand once. |
| An agent publishes or leaks something | Agents may only touch the repo. You open the codelab PR and submit on Devpost yourself. No secrets in any session. |
| The AI-use ruling is unknown | Disclose AI use honestly and watch the forum thread daily (§C.6) |

### Demo video outline (under 3:00)

- **0:00–0:20 Problem:** a missed alarm or an altered log in a medical device is both a safety failure and a compliance failure.
- **0:20–0:45 Why QNX:** isolated processes, priority-driven real-time behavior and resource managers.
- **0:45–2:15 Live demo in QEMU:**
  - run `uname` to show QNX 8.0;
  - inject a fault, and show the alarm firing and its latency;
  - run the CPU-hog test;
  - tamper with the log, and show the verifier flagging it;
  - kill the logger, and show the controller surviving.
- **2:15–2:45:** architecture slide and the evidence files.
- **2:45–2:55:** impact and what's next.

Record at 1080p with large terminal fonts and captions. Narrate it yourself and don't use music.

### Devpost write-up tips

- Use Devpost's standard headings: Inspiration, What it does, How we built it, Challenges, Accomplishments, What we learned, What's next.
- Add a **"How it uses QNX 8.0"** section that lists files and functions. Clear, scannable evidence helps with AI-assisted judging.
- Say plainly: "Built solo Dec 8–15, 2026; runs on QNX SDP 8.0 in QEMU x86_64."
- Under "How we built it", describe the two-lane workflow honestly. AI agents wrote and tested code in the cloud. You designed it, reviewed every change, and built and verified it on QNX yourself. The workflow is a good story in its own right.
- Explain that `plat_posix.c` is a development-only stand-in, and that all demo results come from QNX 8.0.
- Lead with one number from your app, such as alarm latency under load.
- **Portfolio angle:** describe it as a "real-time data-integrity and anomaly-detection pipeline".

---

## Caveats

- **Pages read directly on Dec 8 and again on Dec 10, 2026:** Resources, Updates, Discussions and the Official Rules. Turn on "Email me when new discussions are added", and check the AI-assistant thread[47] daily until it's answered.
- **The cloud-lane design is a recommendation.** No organizer statement covers cloud agents or AI tools yet. The "no cloud use" license clause is unverified, which is why the QNX SDK stays on your laptop.
- **Organizer forum answers** are informal staff replies, not rule amendments. If the Official Rules and other materials ever conflict, the rules win.
- **The 2-system limit and no-cloud license clauses** come from a participant's summary. Read the license text in the installer yourself.
- **Supported host OS versions** differ between QNX pages (Ubuntu 20.04/22.04 on one, 22.04/24.04 on another).
- **The "crowded niche" call** is based on public GitHub repos, not on Devpost submission data.
- **Setup-time estimates** come from QNX (5 + 45 minutes) and a community tutorial (about 90 minutes).

---

## Sources

1. QNX Global Hackathon Official Rules: https://qnx.devpost.com/rules
2. QNX Global Hackathon overview: https://qnx.devpost.com/
3. kevscope: https://github.com/YamaTro/kevscope
4. qnx-trace-studio: https://github.com/nitnx/qnx-trace-studio
5. qnx-lens-devtools: https://github.com/hpower2/qnx-lens-devtools
6. qnxlens-8: https://github.com/oppo2357/qnxlens-8
7. chronoscope: https://github.com/anshuraj669/chronoscope
8. https://github.com/Lightofwang/CloudAgentCluster/issues/9
9. qnx-pulse-studio: https://github.com/wenizmohamed/qnx-pulse-studio
10. https://github.com/sheikh2583/QNX-Global-Hackathon
11. QNX at cuHacking 6: https://devblog.qnx.com/qnx-at-cuhacking-6/
12. Hack the 6ix 2025 recap: https://devblog.qnx.com/hack-the-6ix-2025-recap/
13. https://www.leadersoftoday.com/opportunities/qnx-global-hackathon-2026
14. https://www.stocktitan.net/news/BB/qnx-launches-global-developer-hackathon-with-50-000-in-prizes-to-44onsemmrwrr.html
15. QNX press release: https://qnx.software/en/press-release/2026/qnx-launches-global-developer-hackathon
16. https://news.ycombinator.com/item?id=42079460
17. QNX Everywhere: https://qnx.software/en/developers/get-started/qnx-everywhere
18. https://github.com/JannetEkka/DSProjects/issues/87
19. https://devblog.qnx.com/cuhacking/
20. QNX (Wikipedia): https://en.wikipedia.org/wiki/QNX
21. Run QNX 8.0 on Windows with WSL2: https://dev.to/adedayoke/run-qnx-80-on-windows-with-wsl2-and-capture-your-first-kernel-trace-5ekg
22. Using QNX SDP with WSL2: https://qnx.software/en/blog/2026/using-qnx-sdp-with-wsl2-on-windows
23. QNX Toolkit quickstart: https://qnx.com/developers/docs/8.0/com.qnx.doc.qnxtoolkit.user_guide/topic/quickstart_guide.html
24. QSTI install: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/install.html
25. QSTI intro: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/intro.html
26. https://devblog.qnx.com/refreshed-quick-start-custom-image-builds-and-more-samples/
27. https://gitlab.com/qnx/custom-target-image-builds/repo
28. https://github.com/neric-joel/qnx-rustify
29. https://github.com/qnx-ports/build-files
30. https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples
31. https://github.com/Qnx
32. PPS docs: https://www.qnx.com/developers/docs/7.1/com.qnx.doc.neutrino.sys_arch/topic/pps.html
33. https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/qnxos_on_rpi.html
34. https://get.qnx.com/developers/articles/article_6590_1.html
35. https://archive.org/download/black-berry-info-utilities/QNX_Software_Center_Technotes.pdf
36. https://github.com/sawi57003-ops/qnxrun
37. https://github.com/EricHayter/qnx-rpm
38. Devpost Resources page (read Dec 8, 2026): https://qnx.devpost.com/resources
39. Forum: Is the QNX Everywhere license compatible with a cash prize?: https://qnx.devpost.com/forum_topics/45845-is-the-qnx-everywhere-non-commercial-license-compatible-with-receiving-a-hackathon-cash-prize
40. Forum: Can entries publish latency measurements made on QNX 8.0?: https://qnx.devpost.com/forum_topics/45882-can-hackathon-entries-publish-latency-measurements-made-on-qnx-8-0
41. Forum: Is VirtualBox a valid target?: https://qnx.devpost.com/forum_topics/45859-does-a-qnx-8-0-x86_64-image-running-in-virtualbox-count-as-a-valid-target-for-submission
42. Forum: Windows blocks execution of qcc.exe: https://qnx.devpost.com/forum_topics/46095-windows-blocks-execution-of-qcc-exe
43. Update: One week left, your submission checklist: https://qnx.devpost.com/updates/47609-one-week-left-your-submission-checklist
44. Update: Avoid these common submission mistakes: https://qnx.devpost.com/updates/47608-avoid-these-common-submission-mistakes
45. Updates tab: https://qnx.devpost.com/updates
46. Discussions tab: https://qnx.devpost.com/forum_topics
47. Forum (Dec 9, unanswered as of Dec 10): Are AI coding assistants allowed when building a submission?: https://qnx.devpost.com/forum_topics/46141-are-ai-coding-assistants-allowed-when-building-a-submission
48. Forum: SDP 8.0 install without desktop QSC login?: https://qnx.devpost.com/forum_topics/46005-sdp-8-0-install-without-desktop-qsc-login
