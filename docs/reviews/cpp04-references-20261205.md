# CPP-04 — references and value categories

10 new cards, six in core.value_categories and four in references.fundamentals. No change to existing card revisions. Author self-review only. Checklist: technical contract (N4950 sections in each card), unambiguous output, difficulty L3–6, distractor rationale for choice tasks, causal explanation, targeted pre-answer help, separate example, expanded theory, sources, exact executable regression tests. Local verification: 20/20 SHA-256 hashes matched committed card and help source. GCC 14.2.0 and Clang 17.0.0, C++23 with -Wall -Wextra -pedantic-errors, 40/40 successful compile-and-run cases. Clang warnings on unevaluated increments (CR-000314 help), GCC warning on intentionally unused dangling reference (CR-000322 card) are expected. Full catalog validation and integration tests remain pending CI. Registry has 322 unique public IDs; ten new references and theory bindings use contiguous append-only orders.

| Card | Level | Task / distractor rationale |
|---|---:|---|
| CR-000313 | 4 | Варианты проверяют ошибочную модель двух ссылок, неверный выбор ветви и чтение невыбранного операнда. |
| CR-000314 | 3 | Неверные варианты отражают путаницу postfix с prefix, трактовку ссылки как копии и пропуск одного из изменений. |
| CR-000315 | 3 | Дистракторы моделируют запись в левый операнд, пропуск побочного эффекта и ошибочное предположение о недопустимости присваивания. |
| CR-000316 | 5 | LR меняет правила местами, RR переносит категорию на любой член, LL считает всякий доступ через точку lvalue. |
| CR-000317 | 6 | Свободный ответ; надо вывести две категории. |
| CR-000318 | 4 | Свободный ответ; требуется определить три перегрузки. |
| CR-000319 | 4 | Неверные варианты различают две копии, две прямые ссылки и перепутанные способы привязки. |
| CR-000320 | 5 | Дистракторы проверяют ошибочную прямую привязку, запрет записи в поле и смешение const-ссылки с неконстантной. |
| CR-000321 | 4 | Свободный ответ; нужно проследить привязки двух оболочек. |
| CR-000322 | 6 | Варианты проверяют отсутствие продления, ошибочное продление обоих временных объектов и перепутанный объект. |

The last example observes destruction without reading a dangling reference. No invalid dereference is executed. Next CPP-05 (containers and STL); review feedback incrementally.
