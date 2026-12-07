"""Reproduce the reviewed contracts; compilation is not a substitute for N4950."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
COMPILER = sys.argv.pop(1) if len(sys.argv) > 1 else 'c++'


def load_card(name):
    return json.loads((ROOT / f'content/questions/containers/{name}.json').read_text(encoding='utf-8'))


class ReviewApiExamplesTest(unittest.TestCase):
    def test_mobile_bug_safe_prefix_and_repairs(self):
        card = load_card('vector/vector_reserve_bug_line')
        self.assertEqual(card['task']['correct_option_id'], 'line_6')
        self.assertEqual(card['code'].count('  v[0] = 42;'), 1)
        # The original out-of-range operation is NEVER executed.
        prefix = card['code'].replace('  v[0] = 42;',
                                     '  assert(v.empty() && v.size() == 0 && v.capacity() >= 8);')
        push = card['code'].replace('Prepare', 'PreparePush').replace('v[0] = 42;', 'v.push_back(42);')
        resize = card['code'].replace('Prepare', 'PrepareResize').replace('v[0] = 42;', 'v.resize(8); v[0] = 42;')
        self.assertNotIn('v[0] = 42;', prefix)
        self.assertNotIn('v[0] = 42;', push)
        self.assertIn('v.resize(8); v[0] = 42;', resize)
        self.check_program(prefix + '\n' + push + '\n' + resize + '''
int main() {
  for (auto v : {std::vector<int>{}, std::vector<int>{1, 2, 3}, std::vector<int>(20, 7)}) {
    Prepare(v);
    bool threw = false;
    try { (void)v.at(0); } catch (const std::out_of_range&) { threw = true; }
    assert(threw && v.empty());
    PreparePush(v);
    assert(v.size() == 1 && v[0] == 42);
    PrepareResize(v);
    assert(v.size() == 8 && v[0] == 42);
  }
}
''')

    def check_program(self, code):
        with tempfile.TemporaryDirectory(prefix='cpp-recall-review-api-') as directory:
            source = Path(directory) / 'example.cc'
            binary = Path(directory) / 'example'
            source.write_text('#include <cassert>\n#include <type_traits>\n#include <stdexcept>\n' + code,
                              encoding='utf-8')
            compiled = subprocess.run(
                [COMPILER, '-std=c++23', '-Wall', '-Wextra', '-pedantic-errors', str(source), '-o', str(binary)],
                capture_output=True, text=True, timeout=40, check=False)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5, check=False)
            self.assertEqual(executed.returncode, 0, executed.stderr)

    def test_written_method_calls(self):
        cases = {
            'map_find_iterator_completion': '''
  const Cache cache{{"a", 0}, {"z", 12}};
  const auto before = cache;
  assert(Locate(cache, "a")->second == 0);
  assert(Locate(cache, "z")->second == 12);
  assert(Locate(cache, "g") == cache.end());
  const Cache empty;
  assert(Locate(empty, "g") == empty.end());
  assert(cache == before);
  static_assert(std::is_same_v<decltype(Locate(cache, "a")), Cache::const_iterator>);
''',
            'map_contains_completion': '''
  const std::map<std::string, int> cache{{"a", 0}, {"z", -3}};
  const auto before = cache;
  assert(HasKey(cache, "a") && HasKey(cache, "z"));
  assert(!HasKey(cache, "g"));
  const std::map<std::string, int> empty;
  assert(!HasKey(empty, "a"));
  assert(cache == before);
  const std::string key = "a";
  static_assert(std::is_same_v<decltype(cache.contains(key)), bool>);
''',
            'map_try_emplace_completion': '''
  std::map<std::string, int> prices{{"zero", 0}, {"old", -3}};
  const auto before = prices;
  assert(!Register(prices, "zero", 7) && !Register(prices, "old", 9));
  assert(prices == before);
  assert(Register(prices, "new", 13));
  assert(!Register(prices, "new", 21));
  assert(prices.at("new") == 13 && prices.size() == 3);
  std::map<std::string, int> empty;
  assert(Register(empty, "first", 0) && empty.at("first") == 0);
''',
            'map_insert_or_assign_completion': '''
  std::map<std::string, int> prices{{"zero", 0}, {"old", -3}};
  assert(!Store(prices, "zero", 7) && prices.at("zero") == 7);
  assert(!Store(prices, "old", 9) && prices.at("old") == 9);
  assert(Store(prices, "new", 13));
  assert(!Store(prices, "new", 21));
  assert(!Store(prices, "new", 21));
  assert(prices.at("new") == 21 && prices.size() == 3);
  std::map<std::string, int> empty;
  assert(Store(empty, "first", 0) && empty.at("first") == 0);
''',
        }
        for question_id, checks in cases.items():
            card = load_card(question_id)
            grouped = {
                'map_find_iterator_completion': '((cache).find)((key))',
                'map_contains_completion': '((cache).contains((key)))',
                'map_try_emplace_completion': '(prices).try_emplace((key), (value))',
                'map_insert_or_assign_completion': '(prices.insert_or_assign)((key), value)',
            }
            for answer in card['task']['accepted_answers'] + [grouped[question_id]]:
                with self.subTest(question_id=question_id, answer=answer):
                    code = card['code'].replace('/* вызов метода */', answer)
                    self.check_program(code + '\nint main() {\n' + checks + '\n}\n')

    def test_review_verdicts_and_repair(self):
        bad = load_card('review_cache_read_contract')['code']
        good = load_card('review_mark_existing_contract')['code']
        repaired = bad.replace('int Read(', 'int ReadFixed(').replace(
            'return cache[key];',
            'const auto it = cache.find(key); return it == cache.end() ? 0 : it->second;')
        wrong_repair = bad.replace('int Read(', 'int ReadAt(').replace('return cache[key];', 'return cache.at(key);')
        self.check_program(bad + '\n' + good + '\n' + repaired + '\n' + wrong_repair + '''
int main() {
  std::map<std::string, int> cache{{"zero", 0}, {"old", 9}};
  const auto before = cache;
  assert(Read(cache, "zero") == 0 && Read(cache, "old") == 9);
  assert(cache == before);
  assert(Read(cache, "missing") == 0);
  assert(cache.size() == before.size() + 1 && cache.contains("missing"));
  std::map<std::string, int> empty;
  assert(Read(empty, "new") == 0 && empty.size() == 1);
  cache = before;
  assert(ReadFixed(cache, "zero") == 0 && ReadFixed(cache, "old") == 9);
  assert(ReadFixed(cache, "missing") == 0 && cache == before);
  empty.clear();
  assert(ReadFixed(empty, "missing") == 0 && empty.empty());
  bool threw = false;
  try { (void)ReadAt(empty, "missing"); }
  catch (const std::out_of_range&) { threw = true; }
  assert(threw && empty.empty());

  std::map<std::string, bool> seen{{"new", false}, {"old", true}, {"other", false}};
  const auto original = seen;
  assert(!MarkSeen(seen, "missing") && seen == original);
  assert(MarkSeen(seen, "new") && seen.at("new"));
  assert(MarkSeen(seen, "new") && MarkSeen(seen, "old"));
  assert(!seen.at("other") && seen.size() == original.size());
  std::map<std::string, bool> none;
  assert(!MarkSeen(none, "missing") && none.empty());
  const auto it = seen.find("new");
  static_assert(std::is_same_v<decltype((it->second)), bool&>);
  const auto& readonly = seen;
  const auto const_it = readonly.find("new");
  static_assert(std::is_same_v<decltype((const_it->second)), const bool&>);
}
''')

    def test_r4_interval_boundaries(self):
        original = load_card('map_interval_query_review')['code']
        self.assertIn('data.upper_bound(lo)', original)
        self.assertIn('data.upper_bound(hi)', original)
        fixed = original.replace(' Slice(', ' SliceFixed(').replace(
            'data.upper_bound(lo)', 'data.lower_bound(lo)').replace(
            'data.upper_bound(hi)', 'data.lower_bound(hi)')
        self.check_program(original + '\n' + fixed + '''
int main() {
  const std::map<int, int> data{{2, 20}, {5, 50}, {8, 80}};
  assert((Slice(data, 2, 8) == std::vector<int>{50, 80}));
  for (int lo = -1; lo <= 10; ++lo) {
    for (int hi = -1; hi <= 10; ++hi) {
      std::vector<int> expected;
      for (auto [key, value] : data)
        if (lo <= key && key < hi) expected.push_back(value);
      assert(SliceFixed(data, lo, hi) == expected);
    }
  }
  assert(SliceFixed({}, 0, 9).empty());
  // A missing lower endpoint cannot be used as an iterator to a record.
  assert(data.find(3) == data.end() && data.find(8) != data.end());
}
''')

    def test_r4_snapshot_ownership(self):
        original = load_card('snapshot_owns_projected_keys_review')['code']
        self.assertIn('std::string_view key;', original)
        fixed = original.replace('struct Record', 'struct OwnedRecord').replace(
            'struct Entry', 'struct OwnedEntry').replace(
            'std::string_view key;', 'std::string key;').replace(
            'std::vector<Record>', 'std::vector<OwnedRecord>').replace(
            'std::vector<Entry>', 'std::vector<OwnedEntry>').replace(
            ' Snapshot(', ' SnapshotFixed(').replace('&Entry::key', '&OwnedEntry::key')
        self.check_program(original + '\n' + fixed + '''
int main() {
  std::vector<Record> rows{{1, "z"}, {2, "a"}, {3, "a"}};
  auto views = Snapshot(rows);
  assert(views[0].id == 2 && views[1].id == 3 && views[2].id == 1);
  rows[1].name[0] = 'b';
  assert(views[0].key == "b"); // Still-live input; never read dangling views.
  std::vector<OwnedRecord> owned{{1, "z"}, {2, "a"}, {3, "a"}};
  auto result = SnapshotFixed(owned);
  owned[1].name[0] = 'b';
  owned.clear();
  assert(result[0].id == 2 && result[0].key == "a");
  assert(result[1].id == 3 && result[1].key == "a");
  assert(result[2].id == 1 && result[2].key == "z");
}
''')

    def test_r4_stable_multi_key_contract(self):
        original = load_card('stable_sort_multi_key_review')['code']
        first = '''  std::stable_sort(rows.begin(), rows.end(),
      [](const Row& a, const Row& b) { return a.team < b.team; });'''
        second = '''  std::stable_sort(rows.begin(), rows.end(),
      [](const Row& a, const Row& b) { return a.score > b.score; });'''
        self.assertIn(first + '\n' + second, original)
        reverse = original.replace(' Rank(', ' RankReverse(').replace(
            first + '\n' + second, second + '\n' + first)
        one = original.replace(' Rank(', ' RankOne(').replace(
            first + '\n' + second, '''  std::stable_sort(rows.begin(), rows.end(),
      [](const Row& a, const Row& b) {
        return a.team != b.team ? a.team < b.team : a.score > b.score;
      });''')
        # Reuse the exact displayed Row declaration across the three variants.
        row_decl = 'struct Row { int team; int score; char name; };'
        self.assertIn(row_decl, original)
        self.check_program(original + '\n' + reverse.replace(row_decl, '') +
                           '\n' + one.replace(row_decl, '') + '''
#include <array>
#include <string>
std::string Names(const std::vector<Row>& rows) {
  std::string result;
  for (const auto& row : rows) result += row.name;
  return result;
}
int main() {
  std::vector<Row> bad{{1, 1, 'a'}, {2, 9, 'b'}};
  Rank(bad);
  assert(Names(bad) == "ba");
  const std::array<Row, 4> pool{{{1, 1, 'a'}, {2, 9, 'b'},
                                {1, 9, 'z'}, {1, 9, 'c'}}};
  std::array<int, 4> order{0, 1, 2, 3};
  do {
    std::vector<Row> rows;
    for (int i : order) rows.push_back(pool[i]);
    std::string expected;
    for (int team : {1, 2})
      for (int score : {9, 1})
        for (const auto& row : rows)
          if (row.team == team && row.score == score) expected += row.name;
    auto other = rows;
    RankReverse(rows);
    RankOne(other);
    assert(Names(rows) == expected && Names(other) == expected);
  } while (std::next_permutation(order.begin(), order.end()));
}
''')

    def test_r4_deduplicate_first_seen_contract(self):
        original = load_card('deduplicate_first_seen_contract_review')['code']
        first = '''  std::sort(rows.begin(), rows.end(),
      [](const Row& a, const Row& b) { return a.key < b.key; });'''
        self.assertIn(first, original)
        row_decl = 'struct Row { int key; std::string payload; std::size_t order; };'
        self.assertIn(row_decl, original)
        variants = {
            'ImportStable': first.replace('std::sort', 'std::stable_sort'),
            'ImportOrdinal': first.replace('a.key < b.key',
                'std::tie(a.key, a.order) < std::tie(b.key, b.order)'),
            'ImportPayload': first.replace('a.key < b.key',
                'std::tie(a.key, a.payload) < std::tie(b.key, b.payload)'),
            'ImportNoGroup': '',
        }
        code = original
        for name, replacement in variants.items():
            code += '\n' + original.replace(row_decl, '').replace(
                ' Import(', ' ' + name + '(').replace(first, replacement)
        self.check_program(code + '''
int main() {
  const std::vector<Row> witness{{2, "z", 0}, {1, "b", 0}, {2, "a", 0}};
  auto payload = ImportPayload(witness);
  assert(payload.size() == 2 && payload[1].payload == "a");
  assert(ImportNoGroup(witness).size() == 3);
  // Do not assume a particular ordering of equivalent keys from std::sort.
  for (int a : {0, 1, 2}) for (int b : {0, 1, 2}) for (int c : {0, 1, 2}) {
    const std::vector<Row> input{{a, "z", 0}, {b, "b", 0}, {c, "a", 0}};
    std::vector<Row> expected;
    for (const auto& row : input) {
      if (std::none_of(expected.begin(), expected.end(),
          [&](const Row& prior) { return prior.key == row.key; }))
        expected.push_back(row);
    }
    for (auto result : {ImportStable(input), ImportOrdinal(input)}) {
      assert(result.size() == expected.size());
      for (std::size_t i = 0; i < result.size(); ++i)
        assert(result[i].key == expected[i].key &&
               result[i].payload == expected[i].payload);
    }
  }
  assert(ImportStable({}).empty() && ImportOrdinal({}).empty());
}
''')

    def test_r4_transactional_filter(self):
        original = load_card('vector_filter_transaction_review')['code']
        self.assertIn('values[out++] = value;', original)
        fixed = '''
template<class Pred>
void FilterFixed(std::vector<int>& values, Pred keep) {
  std::vector<int> next;
  for (int value : values) if (keep(value)) next.push_back(value);
  values.swap(next);
}
'''
        self.check_program(original + fixed + '''
int main() {
  const std::vector<int> before{1, 2, 3};
  auto values = before;
  const auto throwing = [](int v) {
    if (v == 3) throw 7;
    return v == 2;
  };
  bool threw = false;
  try { Filter(values, throwing); } catch (int) { threw = true; }
  assert(threw && values != before && values[0] == 2);
  values = before;
  threw = false;
  try { FilterFixed(values, throwing); } catch (int) { threw = true; }
  assert(threw && values == before);
  FilterFixed(values, [](int v) { return v % 2 != 0; });
  assert((values == std::vector<int>{1, 3}));
  FilterFixed(values, [](int) { return false; });
  assert(values.empty());
}
''')

    def test_r4_transactional_append(self):
        original = load_card('vector_append_selected_transaction_review')['code']
        marker = '    values.push_back(values[index]);'
        self.assertIn(marker, original)
        injected = original.replace(' AppendSelected(', ' AppendInjected(').replace(
            marker, '    if (index == 1) throw std::bad_alloc();\n' + marker)
        fixed = '''
bool AppendFixed(std::vector<int>& values, std::span<const std::size_t> indices,
                 std::size_t limit, bool inject = false) {
  if (values.size() > limit || indices.size() > limit - values.size()) return false;
  for (auto index : indices) if (index >= values.size()) return false;
  auto next = values;
  for (auto index : indices) {
    if (inject && index == 1) throw std::bad_alloc();
    next.push_back(values[index]);
  }
  values.swap(next);
  return true;
}
'''
        self.check_program('#include <new>\n' + original + '\n' + injected + fixed + '''
int main() {
  const std::vector<int> before{7};
  const std::size_t growing[]{0, 1}, invalid[]{0, 9}, repeated[]{0, 0};
  auto values = before;
  assert(AppendSelected(values, growing, 3));
  assert((values == std::vector<int>{7, 7, 7}));
  values = before;
  assert(!AppendSelected(values, invalid, 3));
  assert((values == std::vector<int>{7, 7}));
  values = before;
  assert(!AppendFixed(values, growing, 3) && values == before);
  assert(!AppendFixed(values, invalid, 3) && values == before);
  assert(!AppendFixed(values, repeated, 2) && values == before);
  assert(!AppendFixed(values, repeated, 0) && values == before);
  assert(AppendFixed(values, repeated, 3));
  assert((values == std::vector<int>{7, 7, 7}));
  const std::vector<int> two{7, 8};
  values = two;
  bool threw = false;
  try { AppendInjected(values, growing, 4); } catch (const std::bad_alloc&) { threw = true; }
  assert((threw && values == std::vector<int>{7, 8, 7}));
  values = two;
  threw = false;
  try { AppendFixed(values, growing, 4, true); } catch (const std::bad_alloc&) { threw = true; }
  assert(threw && values == two);
}
''')

    def test_r4_lru_failure_atomicity(self):
        original = load_card('lru_insert_failure_atomicity_review')['code']
        early = '''    if (items.size() == limit) {
      pos.erase(items.back().first);
      items.pop_back();
    }
'''
        self.assertIn(early, original)
        fixed = original.replace('struct Cache', 'struct FixedCache').replace(early, '').replace(
            '      throw;\n    }', '''      throw;
    }
    if (items.size() > limit) {
      pos.erase(items.back().first);
      items.pop_back();
    }''')
        def inject(code):
            for marker, stage in (
                ('    items.emplace_front(key, std::move(value));', 1),
                ('      pos.emplace(key, items.begin());', 2),
            ):
                self.assertIn(marker, code)
                code = code.replace(marker, '      if (fail_stage == ' + str(stage) +
                                    ') throw std::bad_alloc();\n' + marker)
            return code
        self.check_program('#include <new>\nint fail_stage = 0;\n' +
                           inject(original) + '\n' + inject(fixed) + '''
template<class C>
void Seed(C& cache) {
  cache.items = {{1, "one"}, {2, "two"}};
  for (auto it = cache.items.begin(); it != cache.items.end(); ++it)
    cache.pos.emplace(it->first, it);
}
template<class C>
void Consistent(const C& cache) {
  assert(cache.items.size() == cache.pos.size());
  for (auto it = cache.items.begin(); it != cache.items.end(); ++it)
    assert(cache.pos.at(it->first) == it);
}
int main() {
  for (int stage : {1, 2}) {
    Cache bad{{}, {}, 2};
    Seed(bad);
    fail_stage = stage;
    bool threw = false;
    try { bad.Put(3, "three"); } catch (const std::bad_alloc&) { threw = true; }
    assert(threw && bad.items.size() == 1 && !bad.pos.contains(2));
    Consistent(bad);
    FixedCache good{{}, {}, 2};
    Seed(good);
    const auto before = good.items;
    threw = false;
    try { good.Put(3, "three"); } catch (const std::bad_alloc&) { threw = true; }
    assert(threw && good.items == before);
    Consistent(good);
    good.Put(1, "ignored"); // existing key never enters failing insertion.
    assert(good.items == before);
    fail_stage = 0;
    good.Put(3, "three");
    assert(good.items.size() == 2 && good.items.front().first == 3 &&
           good.items.back().first == 1 && !good.pos.contains(2));
    Consistent(good);
  }
}
''')

    def test_r4_unordered_handle_lifetime(self):
        original = load_card('unordered_pointer_rehash_erase_review')['code']
        self.assertIn('// A: прочитать *saved', original)
        self.assertIn('// B: прочитать *saved', original)
        safe = original.replace('// A: прочитать *saved',
            'assert(*saved == "ready" && saved == &cache.find(7)->second);').replace(
            '// B: прочитать *saved', 'assert(!cache.contains(7));')
        self.check_program(safe + '\nint main() { Inspect(); }\n')

    def test_exact_contract_reading_reference(self):
        ledger = json.loads((ROOT / 'docs/reviews/references/2026-10-26-bindings.json').read_text())
        example = next(r['example'] for r in ledger['references'] if r['id'] == 'library_contract_reading')
        self.check_program('#include <string>\nint main() {\n' + example + '''
  assert(word == "planet" && part == "ane");
  assert(word.substr(word.size()).empty());
  assert(word.substr(2, 100) == "anet");
  bool threw = false;
  try { (void)word.substr(word.size() + 1); }
  catch (const std::out_of_range&) { threw = true; }
  assert(threw && word == "planet");
}
''')


if __name__ == '__main__':
    unittest.main()
