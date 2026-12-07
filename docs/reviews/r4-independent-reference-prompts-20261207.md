# R4 — reference prompts and focused semantic review

Base: `21021ec673f991c66cd07cbe1dc219bda7521dad`. Self-review (not independent).

Two remaining cases from card-answer-help-quality-20261124.md are resolved: CR-000203 and CR-000207 previously provided the rule under assessment before the code. Their earlier review explicitly kept this scaffolding. This successor chooses independent retrieval for ordinary training; the already available pre-answer reference remains optional, and the post-answer explanation is unchanged. No change to skill, family, level, evidence metadata, answer or code. The revised wording may be harder for first-time learners; actual success and delayed retention are not measured.

The previously reported map_find_without_insertion case already uses a neutral stem and needs no edit. Also reviewed selected cards on array and pointer subscript, conditional and member value categories, converted temporaries, bit-field snapshots, subobject lifetime extension, reference returns, inline thread_local, default arguments, destructor exceptions, covariant returns, default arguments of virtual functions, pure virtual destruction, constrained overloads, SFINAE, dependent template names, SOLID contracts, shared_ptr and relaxed synchronization. No additional confirmed technical defect was identified in the inspected cards; this is not full-bank certification.

Both original hashes were recomputed from canonical JSON and matched the current bindings and historical review before editing. Successor journals record the new revision and previous reference selection. Existing executable tests already cover outputs 8 5 and 10; a focused regression protects the new independent prompts. Full CI is required.
