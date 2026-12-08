# Geobot Pathfinding Macro (GBPATH), schema 1

Extension: `.gbpath`. Encoding: UTF-8 JSON. Not an ordinary GDR file.
The required envelope fields are `format: "geobot-path"`, `schemaVersion: 1`,
`macro`, and `measurements`. The replay records exact 240-TPS frame numbers
without the legacy GDR import offset. Its native action fields are frame, btn
(1 = jump, 2 = left, 3 = right), 2p (Geobot's existing stored control bit),
and down (press/release). No position-fix commands are loaded.

| Field | Meaning |
| --- | --- |
| planner | Planner algorithm identifier |
| outcome | Attempt termination reason, or edited_unmeasured |
| startFrame, lastFrame | Observed attempt bounds; null after input edits |
| macro | Replay metadata, level identity and native actions |
| measurements | Jump press/release/end frames, start X/Y, peak and minimum Y, height, hold duration and suspectedFake/interrupted flags |
| inputEvents | Native inputs with observed X/Y |
| routeSamples | Sampled positions at simulation frames |
| sampleIntervalTicks | Nominal sampling interval |
| fakeInputMethod | Heuristic identifier |
| analysisValid | Optional false flag when measurement provenance has been invalidated |

Height is measured in level-coordinate units. Frame duration is 1/240 simulation
second, not necessarily wall-clock time when speed changes are used.
A suspectedFake flag means no meaningful response was observed; it is not proof
that removing the input is safe. Interrupted measurements are not classified as fake.
The loader accepts the replay actions and does not apply the sampled coordinates.

Re-saving a loaded GBPATH retains its envelope. Edits to actions, level identity,
seed or framerate clear measured data and mark the file edited_unmeasured.
Normal manual recordings retain the original GDR formats.
