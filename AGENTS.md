# DMA Base agent instructions

Read README.md, docs/ARCHITECTURE.md, docs/HANDOFF.md, docs/TASKS.md and docs/VALIDATION.md first.
Keep current work, evidence, unresolved limitations and next steps in HANDOFF
and WORKLOG. Use small descriptive commits and update related GitHub issues.

Preserve the separation between acquisition, snapshots, presentation and input.
No hardware reads or physical input from the render loop. Never label fixture
entities as live or unvalidated historical offsets as current. Offset-only
porting is valid only for a compatible implemented adapter.

Preserve third-party licenses and pinned manifests. Do not silently edit vendor
files. Prefer official versioned headers to fork binaries. Keep runtime DLLs,
credentials, firmware and local configuration out of Git.

Run relevant portable behavioral tests. Cross-compiling a Windows binary is not
running it on Windows or testing a physical device. Report each separately.
The provided Windows workflow is not evidence of a successful run until checked.

Scope: reusable baseline, Windows desktop and explicit device interfaces. Do not
claim bone selection/aim control, UE5 enumeration or high-rate hardware timing
unless implemented and supported by tests appropriate to the claim.

Keep the memory interface read-only. Preserve per-range read failure semantics
and buffer lifetime until scatter clear/close. Do not put offsets into transport
or rendering. Preserve ZIP folder structure and all bundled dependency notices.
