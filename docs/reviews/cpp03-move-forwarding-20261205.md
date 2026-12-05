# CPP-03 — move semantics and perfect forwarding

Base: cff2dc5d567e43752e967b2f8784693adc9ea267. Scope: 12 new cards CR-000301–CR-000312, one independently targeted reference and family theory per card; existing cards and skills unchanged. Theory and reference share the independent example rather than reproducing the card. Local exact-source verification: GCC 14.2.0 and Clang 17.0.0, 12 card programs plus 12 independent examples per compiler, 48/48 successful. Card code and examples matched the committed bytes by SHA-256. Full catalog and integration checks remain required in CI; author self-review is not an independent review.

- CR-000301: std::move и фактическая операция (L3).
- CR-000302: Допустимое, но неуказанное состояние (L3).
- CR-000303: Состояние оболочки и вложенного объекта (L5).
- CR-000304: Перенаправление категории аргумента (L4).
- CR-000305: cv-квалификация при forwarding (L5).
- CR-000306: Когда T&& не forwarding reference (L5).
- CR-000307: Ограничение const T&& (L5).
- CR-000308: Схлопывание ссылок через псевдонимы (L4).
- CR-000309: Вывод auto&& в локальном объявлении (L4).
- CR-000310: Неусловное перемещение в обёртке (L5).
- CR-000311: Повторное перемещение пользовательского типа (L4).
- CR-000312: NRVO и явное преобразование return (L6).

Existing forwarding deduction CR-000035 and named rvalue reference CR-000232 are not replaced. New cases cover forwarding at the actual call boundary and contexts where deduction does not apply. Ongoing owner feedback and missing help are handled alongside expansion. Next: CPP-04, references and value categories.
