# Session Start Procedure

Mandatory before writing any code. Takes ~5 minutes; skipping it is how stale assumptions ship.

## 1. Read (in this order)
1. `handover_session.md` - last entry first: what changed, what is blocked, what is next.
2. `todo.md` - current milestone and open items.
3. `project_context.md` - goal, constraints, success metrics (skim if unchanged).
4. `architecture.md` + `mindmap.md` - only the modules your task touches.
5. `agent_profile.md`, `philosophy.md`, `instruction.md`, `test.md` - on first session, or when they changed.
6. `design.md` - if the task touches CLI/MCP/integration UX.

## 2. Reconcile with live state (docs are point-in-time; the repo is truth)
```sh
git status && git log --oneline -10          # once the repo is under git
cmake -S . -B build && cmake --build build    # builds clean, no warnings
ctest --test-dir build -j 6 --output-on-failure    # all green before you start
./build/mimea --version                       # "fbx: yes" if the SDK is linked
```
If a doc contradicts the code, trust the code, fix the doc, and note it in the handover.

## 3. Understanding check (answer in one sentence each, in your head or the handover)
- What does the code do now in the area I am changing?
- What should it do after my change?
- Where exactly does the difference live (file:function)?
- Which tests and validators prove it?

## 4. Operating mindset
- Zero hallucination: verify APIs in headers/docs/`--help`; verify formats with validators (Khronos glTF validator, FBX SDK readback, Blender import).
- Smallest correct change; no speculative features.
- Token efficiency: read only what the task touches; batch tool calls; delegate broad independent reads.
- Never commit `datasets/`, `out/`, `build/`, or anything from the Autodesk FBX SDK.

## 5. Before ending the session
- `ctest` green; validators pass for any touched format; perf within `test.md` budgets.
- Update `todo.md` (check off / strike through with reason), append a timestamped `handover_session.md` entry, refresh any doc you invalidated.
