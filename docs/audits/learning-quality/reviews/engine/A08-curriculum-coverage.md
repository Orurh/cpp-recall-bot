# A08: Curriculum coverage and prerequisites
Baseline be6632f1aa69e2b5a9ee3596e8cb9fa721f2dea7. Static source review plus successful scan run 47674165730, job 146159954886.
- 63 C++ skills, 3 Linux skills, 20 C++ and 3 Linux mastery pilot skills. 13 single-family skills, all outside pilot.
- Seven pilot skills lack two families or one application family at L1–L3. This is a bounded initial-level coverage result, not proof of overall deadlock.
- C++ local promotion prerequisite fails in 38/81 topic-level cells L1–L9; 27 empty and 11 nonempty. References L3: 1 card/family. Linux L4–L9 empty in pilot.
- PrerequisitesReady in training_recommendation.cc: pilot prerequisites require demonstrated/retained; nonpilot prerequisites require non-unassessed/non-recovery. Thus single-family nonpilot skill does not automatically block recommendation.
- learning_route_catalog.cc defines six C++ routes: five require retention, one practice-only. Validator ensures distinct IDs/families and independent transfer/application preceded by practice for same skill. PlanLearningRoute marks independent stages via clean family, practice via correct count, final via retained target. It enforces topic/global ceiling for current step and waits for due independent review; this is a useful safeguard, but semantic independence and reachability remain to inspect.
- Scan extracts pinned source catalog with a deliberately restricted parser; set of definitions reconciled to all observed card skills. Labels are not proof of semantic family independence or calibrated difficulty.
## Remaining
Trace global/topic progression and manual modes, route reachability; inspect each family and level semantically. Separate intended Linux pilot scope from missing production curriculum. No production changes.
