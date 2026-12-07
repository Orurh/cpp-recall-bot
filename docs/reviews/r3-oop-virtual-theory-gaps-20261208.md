# R3 — virtual functions and dispatch

Base: `ecc7d1b1f385f07d5d022c880a37338cc989b88c`. Self-review (not independent).

PR CI #1162 confirmed 301 C++ questions and 50 without effective theory.
Eight articles cover sixteen existing cards in five skills. All current
card hashes were computed from canonical source JSON before selecting
families. The compiled catalog history checks remain unchanged.

| Article | Cards |
| --- | --- |
| Pure virtual contract | CR-000057, 084 |
| Override declaration contract | CR-000067, 077, 082, 098 |
| Covariant results | CR-000062 |
| Static selection and dynamic call | CR-000071, 097 |
| Construction and destruction phase | CR-000093 |
| Default arguments | CR-000094 |
| Lookup, overload and dispatch | CR-000076, 078, 091 |
| Polymorphic destruction | CR-000085, 095 |

N4950 class.virtual, class.cdtor, class.dtor, expr.delete and
dcl.fct.default were checked against the draft text. Original card
sources are retained. The examples distinguish access and override,
static selection and dynamic implementation, qualified calls, lifetime
phases, pure virtual definitions and scalar deletion. No invalid
deletion or pure virtual dispatch is executed.

Eight examples compiled and executed locally with GCC 14.2.0 and
Clang 17.0.0, -std=c++23 -Wall -Wextra -pedantic-errors (16/16).
Both compilers initially warned about deliberate overload hiding in
the override example. A using-declaration restored the overload set;
the final exact example passed on both compilers with -Werror.
Verified SHA-256 of the final example bytes:

- `r3.pure_virtual_contract.theory`: `ba9c3aa4705d80b3949d73ff0029a6f0ccff6dd9b0a158bff562e164ef48d26c`
- `r3.override_declaration_contract.theory`: `2f8e22ea3c561677beb5b9a0792aaa4aae61b2fd323f5852f1f8420abbd7e335`
- `r3.covariant_result_contract.theory`: `72858f06b33a0d1dcc106457cb55db16518ef8d107d77a7468d4562c7805d104`
- `r3.static_selection_dynamic_call.theory`: `0a7cc3a21efa72b51e55577c125575b914e95ffbddf2adf63ca7fcdf0b342c04`
- `r3.construction_dispatch_phase.theory`: `096441a9e4bf060e6c61e48dffbb9405ad48bb1fd0eef46f285cb9444b5b62e8`
- `r3.default_argument_dispatch.theory`: `546edf057f584893abfd2469efa5e7706688be65e1c4dd815071b80c989a188d`
- `r3.lookup_overload_dispatch.theory`: `ecdab32784e03d7ae4ad31ac076ad4b6da35e72456ce8d26c63b9e85edf61cb8`
- `r3.polymorphic_destruction_contract.theory`: `1192f40fadafcdebb55009d263c4e6b5511e9fbe24c4c7c4e138a9a14438f87c`

No C++ test source edits, question edits, reference edits, scheduler,
grading, deployment policy or Linux changes. Existing core_tests
negative-family assertions concern other skills. Remaining real
no-theory/no-reference fixtures still require integration validation.
Expected remaining gaps: 34; confirm with compiled catalog CI.
Coverage is not proof of educational effect. No production activation.
