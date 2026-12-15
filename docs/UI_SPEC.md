# UI specification — the shared part

**Status: PROPOSED 2026-12-10. Nothing here is built.** This is the plan
before the code, as the owner's rule requires. It has four files:

| File | Covers |
|---|---|
| `UI_SPEC.md` (this one) | what every shell shares: the habit loop, progress, notifications, what is never done |
| `UI_SPEC_DESKTOP.md` | the desktop shell |
| `UI_SPEC_IOS.md` | the iPhone shell, and why it lags today |
| `UI_SPEC_ANDROID.md` | the Android shell |

**The request, in the owner's words:** *"I want to have a ui specification
build."* The findings it rests on are two research docs the owner
commissioned: the *TickTimer UI guide* and the *Calendar app retention
research* (both 2026-12-10). Their numbers are quoted here as they were
reported; none was re-measured.

**How it connects to the shells.** `design-addendum-shells.md` splits the app
into three shells over one core. This spec says what each shell should look
like and do. A rule that appears in this file belongs in the **core**, so it
is written once. A rule in a shell file belongs to that shell alone.

**Reading a requirement.** Each has an id, and a phase:

| Phase | Means |
|---|---|
| **P1** | Qt only. Can be built inside the shell today |
| **P2** | needs a small piece of platform code (Kotlin, JavaScript, Win32) |
| **P3** | needs something the project does not have yet (a Mac, a store account) |

---

## 1. The habit loop

![The habit loop](../diagrams/ui_habit_loop.svg)

*Source: `diagrams/ui_habit_loop.puml`.*

| Id | Step | The rule | Exists today? |
|---|---|---|---|
| **C1** | Cue | The next block is visible without opening a page | partly: the Now card (UX-4) |
| **C2** | Start | One press starts tracking the block under the clock | yes: Now card, `TrackerService::canTrackNow()` |
| **C3** | Stay | A running timer is visible from every screen | yes in the app: tracking pill. Not outside the app |
| **C4** | Finish | A finished block gets one quiet signal and a one-line summary | partly: the "finished" toast |
| **C5** | Progress | Progress is shown as a weekly focus goal | no |

*Why this loop.* The research's strongest pattern: people come back when the
plan and the running timer are visible **without opening the app**, and when
the day has one short ritual with a clear end.

*Where it lives.* The loop's facts (what is next, is something tracking, how
much focus this week) come from the core through `CorePort`. A shell only
decides where each step is drawn.

---

## 2. Progress that forgives

| Id | Rule |
|---|---|
| **C6** | Progress counts **focus minutes and finished work**. Never app opens |
| **C7** | The unit is a **weekly focus goal** (default 5 hours), not a daily streak |
| **C8** | A "days planned" count sits beside it. It never resets to zero |
| **C9** | Rest days are chosen once (default Saturday, Sunday) and never count against the week |
| **C10** | Vacation mode pauses the goal. Nothing is lost when it ends |
| **C11** | A missed day changes nothing but that day. No message is sent about it |

*Why.* The research reports that a broken streak lowered repeat behaviour from
about 66% to 58%, and that freezes and repairs brought more people back.

*Where it lives.* One pure header, `Progress.h`, in the family of
`Affordability.h`: segments and rest days in, a small struct out. No shell
computes any of it.

---

## 3. The two rituals

| Id | Ritual | What happens | Length |
|---|---|---|---|
| **C12** | Morning plan | Today's unplanned tasks are offered; drag or tap them onto the day; a warning if the day is over-full | about 2 minutes |
| **C13** | Evening shutdown | Focus time done today, what is left, one tap to roll the rest forward, then "day closed" | about 1 minute |

Both are **offered, never forced**. Each can be turned off in Features (UX-1).
They reuse what exists: the needs-a-block card feeds C12, the catch-up card
and `Reschedule.h` feed C13, `Affordability` gives the over-full warning.

---

## 4. Notifications

| Id | Rule |
|---|---|
| **C14** | The app asks for notification permission **only** when the person first sets a reminder or starts a timer. Never at first launch |
| **C15** | The ask is one sentence that says what will be sent |
| **C16** | One reminder per event. If it is ignored, it is not sent again |
| **C17** | Every reminder carries its actions: **Start**, **Snooze**, **Done** |
| **C18** | Kinds are separate (block start, block end, daily plan, shutdown), so one can be muted alone |
| **C19** | No notification ever carries news, a feature tip or an upsell |

This agrees with the existing rule in `FeatureRegistry.h`: a feature that
interrupts starts **off**.

---

## 5. Never done, on any shell

| Never | Instead |
|---|---|
| Guilt copy ("You broke your streak!") | say nothing |
| Wiping progress after a missed day | C6 to C11 |
| Permission prompts at first launch | C14 |
| Marketing in notifications, widgets or the live timer | C19 |
| A tray icon, mini window or timer that cannot be hidden | every always-on surface has an off switch |
| Private task titles on a lock screen with no way to hide them | a "hide titles" switch wherever a lock-screen surface exists |

---

## 6. What this asks of the core

Each row becomes functions on `CorePort` (shells addendum, SH-4), added when
its phase is built. `CorePort` only grows.

| Need | Used by |
|---|---|
| the block under the clock, and the next one | C1, C2 |
| tracking state and time left | C3 |
| today's focus minutes, this week's, the goal | C5, C7, C13 |
| unplanned tasks for today | C12 |
| what is left today, and "roll it forward" | C13 |

---

## 7. Not decided here

- **Sharing and booking links** (research idea 5). It needs the server to
  serve public pages. It gets its own addendum.
- **Sign-up at first run.** The research says no sign-up before first use.
  The app has a login gate today (`design-addendum-login.md`). Changing that
  is an accounts decision, not a UI one.
- **Prices and paid tiers.** Out of scope.

---

## 8. Reserved time and linked tasks (added 2026-12-14)

**Status: BUILT 2026-12-14 except C29 and the desktop extras, and not yet
seen on a phone** (`design-addendum-reserved-time.md` section 6). The rules of the feature are in
`design-addendum-reserved-time.md` (RT-1 to RT-8). This section says what it
looks like. What other apps do is in `UX_RESEARCH.md` section 9; the "Seen
in" column points there.

The owner's two cases: "the user works, from 6:15 to 13:30", and "the user
gets a call to come in, creates a quick task, and later links it to the
shift."

| Id | Rule | Seen in | Phase |
|---|---|---|---|
| **C20** | Reserved time is made **where the day is drawn**. The empty-slot gesture opens the picker; at its top is a two-way switch, **Block** and **Reserved** | Google's type switch, Akiflow, Morgen | P1 |
| **C21** | The Reserved form asks four things, in this order: name, from and to, repeats (with weekday boxes), until. It opens on the tapped slot, one hour, "Does not repeat" | Morgen | P1 |
| **C22** | **Reuse.** Under the name field there is one chip for each reserved time the app already knows ("Work 06:15 to 13:30"). One tap fills the name and the hours. The chips are read from the existing reserved times; nothing new is stored | shift apps' templates | P1 |
| **C23** | Reserved time is drawn as **shading behind the blocks**, across the whole column, with its name at the top. It is never drawn as a block and never takes one of the three block columns | Outlook, Morgen | P1 |
| **C24** | Tap the shading: one surface with the name, the hours, the linked tasks, and five actions: **Plan a block here**, **Link a task**, **Edit**, **Free this day**, **Delete**. A tap on the shading never plans a block by itself | Akiflow | P1 |
| **C25** | **Free this day** and **Delete** ask no question. Each is answered by the corner Undo bar | the app's own rule | P1 |
| **C26** | Linked tasks are a list with a checkbox each. Ticking one is the person's act; the app never ticks one because the hours passed. On the shading itself there is a count: "2 of 3" | Akiflow | P1 |
| **C27** | When the linked tasks have estimates and their total is more than the reserved hours, the surface says so in one plain line ("9h of tasks in 7h15"). No colour, no refusal | Akiflow's open complaint | P1 |
| **C28** | **The person's hand is never refused.** A block planned, dragged or typed into reserved time lands. The dialog that made it carries one plain line, "Inside Work, 06:15 to 13:30": no colour, no question. The app's own suggestions (the "+" hint, free runs, reschedule offers, the assistant) never appear there | Google working hours, Reclaim, Motion | P1 |
| **C29** | Every reserved time is listed in one place: Settings, **Reserved times**: name, one summary line, Edit. It is the list, not the door (C20 is the door) | Google, Reclaim, Motion | P1 |
| **C30** | One word in the UI: **Reserved**. Not "busy", "shift" or "unavailable" | | P1 |
| **C31** | Reserved time sends no reminder and takes no part in the weekly focus goal (C7) | RT-1 | P1 |

*The two cases, as taps.*

| Case | Taps |
|---|---|
| Regular hours | hold 06:00 on Monday; Reserved; type "Work"; set 06:15 and 13:30; Weekly; tick Mon to Fri; Save |
| Called in on Saturday | hold any slot on Saturday; Reserved; tap the chip "Work 06:15 to 13:30"; Save |
| Link the quick task, later | tap Saturday's shading; Link a task; pick it |
| A dentist at 09:00 during work | tap the shading at 09:00; Plan a block here; Save. The block sits on the shading |

*Why a chip and not a stored template.* A template is a second thing to
name, edit and delete. The reserved times that exist already say what the
person's shifts look like.

*C28 is the owner's ruling of 2026-12-14* (addendum RT-3): "let the user's
own hand through inside reserved hours; only the app's own suggestions are
kept out." It is also what the apps read do: the hours bind the app, and
the person may overrule them.

*What this asks of the core.* Added to `CorePort`, each with a do-nothing
default body:

| Need | Used by |
|---|---|
| the reserved spans on a date, with name and linked-task count | C23, C26 |
| the distinct reserved times known (name, hours) | C22, C29 |
| the tasks linked to one day; link; unlink | C24, C26 |
| free one day; delete; undo for both | C25 |
| which reserved time covers a span, if any | C24, C28 |

*A diagram is owed when this is built:* `diagrams/ui_reserved_time.puml`
(the picker with its switch, the shading, the surface).
