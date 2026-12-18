# Documentation Standards

Documentation is part of the change. A pull request that changes behaviour and leaves a doc stale is incomplete.

## Where things are documented
| Topic | Home | Update when |
|---|---|---|
| Vision, scope, metrics | `project_context.md` | scope or metrics change |
| Modules, data flow, APIs, security | `architecture.md` | a module, API or flow changes |
| System overview | `mindmap.md` | a module, dataset or integration is added or removed |
| How to build, code, add features, CI | `instruction.md` | tooling or conventions change |
| Testing and budgets | `test.md` | a test layer, budget or validator changes |
| UX of the CLI, MCP and integrations | `design.md` | any user-facing flag, message or tool changes |
| Roadmap | `todo.md` | every session |
| Session log | `handover_session.md` | every session, append-only |
| Preset parameters | `presets/README.md` | a parameter is added or changed |
| Public C++ API | comments in `src/mimea.h` | signature or semantics change |

## Methodology
- **Document the why.** Code shows what. Docs and comments explain why, the units and the conventions (Y-up, metres, UV origin), and the trade-off chosen.
- **Ground every statement.** A doc claim about behaviour must be true of the current code, and every number must be measured, with its date and machine. Unverified material is labelled **UNVERIFIED** or **UNTESTED**.
- **Version awareness.** Name the versions that were verified, e.g. "FBX SDK 2020.3.9", "Blender 5.3", "glTF 2.0". When upgrading, re-verify and update the name.
- **Diagrams.** Use Mermaid, which GitHub renders, for flows and maps. Keep each diagram next to the text it explains, and update both together.
- **Code examples.** Use runnable commands copied from a real session. Do not use pseudo-commands.
- **Research findings.** Record the source URL, licence, date accessed and what was verified. Examples are the dataset licences in `scripts/fetch_datasets.py` and `handover_session.md`.
- **Design decisions.** Write them as short ADR-style entries in `handover_session.md`: decision, alternatives considered, reason. Promote lasting ones to `architecture.md`.
- **Debugging notes.** For each bug: symptom, root cause, fix and the check that now guards it. Record these in the handover entry.

## Style
- Markdown, sentence-case headings, short paragraphs, and lists over prose.
- Paths are relative to `codebase/` and written as `file.cpp:function`.
- Use tables for comparisons only.
- Keep it concise. If a doc grows past roughly 200 lines, split it by audience.

## Changelog
`handover_session.md` is the detailed changelog. Each release tag gets a summary section at its top: added, changed, fixed, breaking.

## Setup, deployment and debugging docs
- **Setup and build**: `README.md` (quick start) and `instruction.md` (full).
- **Deployment**: `instruction.md`, section "Deployment".
- **Debugging a plant**:
  1. `mimea preset -f glb --json`
  2. `scripts/render_preview.py ... --lods`
  3. Inspect the glb with the glTF validator.
