# R4 — introductory practice without mandatory pre-answer scaffolding

Base: `4a7e47894fe767fdade3ca7f228254ef9f3336c6`. Reviewer: ChatGPT, self_review, independent=false.

Ten cards are revised after examining 25 container, lifetime and template tasks.
The older October reviews explicitly intended these questions as introductory exercises.
In ordinary training the stem was also used as a clean application attempt.
The specific assessed rule is no longer automatically displayed. Existing optional
references remain available; explanations preserve the rules, with two inaccurate
notes about the previous stem removed and the sizeof... and fold rules made explicit
in feedback. No changes to answer keys, code, levels, families, evidence or transfer.

| Card | Rule removed from compulsory prompt |
| --- | --- |
| CR-000174 | reserve vs resize |
| CR-000175 | find returns last on failure |
| CR-000176 | erase returns successor |
| CR-000181 | pointer and reference designate the same object |
| CR-000182 | make_unique and get |
| CR-000183 | reset destroys the owned object |
| CR-000169 | sizeof... counts pack elements |
| CR-000170 | pack expansion in an argument list |
| CR-000171 | logical fold |
| CR-000172 | left vs right fold grouping |

All predecessor digests checked against current bindings and the existing content
review history; append-only successor records added. Existing actual-card tests
already exercise all ten program outputs. Three regressions check the neutral stems.
The optional reference examples for some beginner tasks remain close to the assessed
rule; this change does not declare them independent or prove an educational effect.
First-time users may need to open the existing help more frequently. No scheduler
or mastery change is implied. Full CI is pending.
