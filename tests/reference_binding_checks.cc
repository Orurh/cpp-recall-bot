#include "learning/reference_catalog.h"
#include "quiz/question.h"
#include "storage/question_loader.h"

#include <boost/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {

void Check(bool condition, std::string_view message) {
  if (!condition) {
    throw std::runtime_error(std::string(message));
  }
}

template <typename Operation>
void MustReject(Operation&& operation) {
  bool rejected = false;
  try {
    operation();
  } catch (const std::exception&) {
    rejected = true;
  }
  Check(rejected, "a stale, incomplete or incorrect reference review was accepted");
}

// New coverage supplements are data, not new test cases. This narrow contract
// fills a missing reference at the same reviewed question revision.
void ApplyCoverageSupplement(boost::json::object& ledger, const boost::json::object& supplement,
                             std::string_view date) {
  const auto& reviewer = supplement.at("reviewer").as_object();
  Check(supplement.at("schema_version") == 1 && supplement.at("reviewed_at").as_string() == date &&
            supplement.at("standard_document") == "N4950" && reviewer.at("mode") == "self_review" &&
            !reviewer.at("independent").as_bool() && !reviewer.at("name").as_string().empty(),
        "invalid coverage review provenance");
  Check(!supplement.at("scope").as_string().empty() && !supplement.at("cards").as_array().empty(),
        "empty coverage review");
  auto& articles = ledger.at("references").as_array();
  auto& cards = ledger.at("cards").as_array();
  std::unordered_set<std::string> new_articles;
  for (const auto& entry : supplement.at("references").as_array()) {
    const auto& id = entry.as_object().at("id");
    Check(std::ranges::none_of(articles, [&](const auto& old) { return old.as_object().at("id") == id; }),
          "coverage review replaced a historical article");
    new_articles.emplace(id.as_string());
    articles.push_back(entry);
  }
  std::unordered_set<std::string> seen;
  for (const auto& entry : supplement.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(seen.insert(id).second, "duplicate coverage card");
    const auto old = std::ranges::find_if(
        cards, [&](const auto& item) { return item.as_object().at("question_id") == record.at("question_id"); });
    Check(old != cards.end(), "missing coverage predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("public_id") == record.at("public_id") &&
              record.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              record.at("previous_reference_ids").as_array().empty() && !record.at("reference_ids").as_array().empty(),
          "coverage review must fill an empty binding at the same question revision");
    Check(!record.at("rationale").as_string().empty(), "missing coverage rationale");
    std::unordered_set<std::string> selected;
    for (const auto& reference : record.at("reference_ids").as_array()) {
      const std::string reference_id(reference.as_string());
      Check(selected.insert(reference_id).second &&
                std::ranges::any_of(articles,
                                    [&](const auto& article) { return article.as_object().at("id") == reference; }),
            "unknown or duplicate coverage reference");
      new_articles.erase(reference_id);
    }
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(new_articles.empty(), "coverage review contains unused new articles");
}

std::vector<std::filesystem::path> CoverageReviewPaths(const std::filesystem::path& root) {
  const std::regex pattern(R"([0-9]{4}-[0-9]{2}-[0-9]{2}-help-coverage[0-9]{2}\.json)");
  std::vector<std::filesystem::path> paths;
  for (const auto& entry : std::filesystem::directory_iterator(root)) {
    const auto name = entry.path().filename().string();
    if (entry.path().extension() != ".json" || name.find("-help-coverage") == std::string::npos)
      continue;
    Check(std::regex_match(name, pattern) && std::filesystem::is_regular_file(entry.symlink_status()),
          "invalid coverage review filename or file type");
    paths.push_back(entry.path());
  }
  std::ranges::sort(paths);
  return paths;
}

void CheckCoverageRejections(const boost::json::object& ledger, const boost::json::object& supplement,
                             std::string_view date) {
  const auto reject = [&](auto change) {
    auto candidate = ledger;
    auto invalid = supplement;
    change(invalid);
    MustReject([&] { ApplyCoverageSupplement(candidate, invalid, date); });
  };
  reject([](auto& invalid) { invalid.at("reviewer").as_object()["independent"] = true; });
  reject([](auto& invalid) { invalid.at("cards").as_array().clear(); });
  reject([](auto& invalid) {
    auto& cards = invalid.at("cards").as_array();
    cards.push_back(boost::json::value(cards.front()));
  });
  reject([](auto& invalid) { invalid.at("cards").as_array().front().as_object()["previous_content_revision"] = ""; });
  reject([](auto& invalid) {
    invalid.at("cards").as_array().front().as_object()["reference_ids"] = boost::json::array{};
  });
  reject([](auto& invalid) {
    invalid.at("cards").as_array().front().as_object()["reference_ids"] = boost::json::array{"missing-reference"};
  });
}

// Traceability and relevance decisions, not an automatic proof of C++ semantics.
void ValidateLedger(const boost::json::object& ledger, const std::vector<Question>& questions) {
  Check(ledger.at("schema_version").as_int64() == 1, "unsupported reference review schema");
  Check(ledger.at("standard_document").as_string() == "N4950", "missing reference standard edition");
  Check(!ledger.at("reviewed_at").as_string().empty(), "missing reference review date");
  Check(ledger.at("reviewer").as_object().at("mode").as_string() == "self_review" &&
            !ledger.at("reviewer").as_object().at("independent").as_bool(),
        "reference self-review misrepresented as independent audit");
  std::unordered_set<std::string> articles;
  for (const auto& value : ledger.at("references").as_array()) {
    const auto& record = value.as_object();
    const std::string id(record.at("id").as_string());
    Check(articles.insert(id).second, "duplicate reference review");
    const auto entry = std::ranges::find(ReferenceCatalog(), id, &ReferenceEntry::id);
    Check(entry != ReferenceCatalog().end(), "reviewed reference no longer exists");
    Check(record.at("content_revision").as_string() == ReferenceContentRevision(*entry),
          "reference text changed: recheck its affected bindings");
    Check(record.at("example").as_string() == entry->example, "reference example fixture diverged");
    const auto* kind = record.if_contains("source_kind");
    Check(kind == nullptr || kind->as_string() == "design_principle", "unknown article source kind");
    Check((kind != nullptr) == (entry->source_kind == LearningSourceKind::kDesignPrinciple),
          "design article was attributed to the language standard");
  }
  Check(articles.size() == ReferenceCatalog().size(), "unreviewed reference article");
  std::unordered_set<std::string> cards;
  for (const auto& value : ledger.at("cards").as_array()) {
    const auto& record = value.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(cards.insert(id).second, "duplicate card in reference review");
    const auto question = std::ranges::find(questions, id, &Question::id);
    Check(question != questions.end(), "reviewed reference card no longer exists");
    Check(record.at("public_id").as_string() == question->public_id &&
              record.at("content_revision").as_string() == question->content_revision,
          "card changed: recheck its references");
    Check(!record.at("rationale").as_string().empty(), "missing relevance rationale");
    const auto actual = ReferencesForQuestion(*question);
    const auto& expected = record.at("reference_ids").as_array();
    Check(actual.size() == expected.size(), "unexpected or missing article attached to card");
    std::unordered_set<std::string> seen;
    for (std::size_t index = 0; index < actual.size(); ++index) {
      const std::string reference(expected[index].as_string());
      Check(seen.insert(reference).second && articles.contains(reference), "invalid reviewed reference id");
      Check(actual[index]->id == reference, "wrong article or order attached to card");
    }
  }
  Check(cards.size() == questions.size(), "reference matrix does not cover the current bank");
}

}  // namespace

void CheckReferenceBindings() {
  const auto questions = LoadQuestions("content/questions");
  ValidateReferenceCatalog(questions);
  for (const auto& question : questions)
    if (question.topic == "containers")
      Check(!ReferencesForQuestion(question).empty(), "containers card has no before-answer preparation");
  std::ifstream input("docs/reviews/references/2026-10-26-bindings.json");
  Check(input.is_open(), "cannot open reference review matrix");
  const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  auto ledger = boost::json::parse(text).as_object();
  // Preserve the historical review. Later, independently dated supplements may
  // append articles/cards and replace ONLY explicitly pinned old revisions.
  std::ifstream supplement_input("docs/reviews/references/2026-11-23-content02-containers.json");
  Check(supplement_input.is_open(), "missing current reference review supplement");
  const std::string supplement_text{std::istreambuf_iterator<char>(supplement_input), std::istreambuf_iterator<char>()};
  const auto supplement = boost::json::parse(supplement_text).as_object();
  Check(supplement.at("schema_version") == 1 && supplement.at("standard_document") == "N4950" &&
            supplement.at("reviewed_at") == "2026-11-23" &&
            supplement.at("reviewer").as_object().at("mode") == "self_review" &&
            !supplement.at("reviewer").as_object().at("independent").as_bool(),
        "invalid current reference review provenance");
  for (const auto& entry : supplement.at("references").as_array()) {
    const auto id = entry.as_object().at("id");
    Check(std::ranges::none_of(ledger.at("references").as_array(),
                               [&](const auto& old) { return old.as_object().at("id") == id; }),
          "supplement rewrote an old reference review");
    ledger.at("references").as_array().push_back(entry);
  }
  const auto& replacements = supplement.at("replaces_card_revisions").as_object();
  Check(replacements.size() == 1 && replacements.contains("stable_sort_equivalent_order"),
        "unexpected historical reference replacement");
  for (const auto& entry : supplement.at("cards").as_array()) {
    const auto id = std::string(entry.as_object().at("question_id").as_string());
    auto& cards = ledger.at("cards").as_array();
    const auto old = std::ranges::find_if(
        cards, [&](const auto& record) { return record.as_object().at("question_id").as_string() == id; });
    if (old != cards.end()) {
      const auto* expected = replacements.if_contains(id);
      Check(expected && old->as_object().at("content_revision") == *expected,
            "supplement replaced an unpinned historical card");
      *old = entry;
    } else {
      Check(!replacements.contains(id), "supplement replacement has no original card");
      cards.push_back(entry);
    }
  }
  std::ifstream preparation_input("docs/reviews/references/2026-11-24-containers-preparation.json");
  Check(preparation_input.is_open(), "missing containers preparation review");
  const std::string preparation_text{std::istreambuf_iterator<char>(preparation_input),
                                     std::istreambuf_iterator<char>()};
  const auto preparation = boost::json::parse(preparation_text).as_object();
  Check(preparation.at("schema_version") == 1 && preparation.at("standard_document") == "N4950" &&
            preparation.at("reviewed_at") == "2026-11-24" &&
            preparation.at("reviewer").as_object().at("mode") == "self_review" &&
            !preparation.at("reviewer").as_object().at("independent").as_bool() &&
            preparation.at("references").as_array().size() == 8 && preparation.at("cards").as_array().size() == 8,
        "invalid preparation review scope or provenance");
  for (const auto& entry : preparation.at("references").as_array()) {
    Check(std::ranges::none_of(ledger.at("references").as_array(),
                               [&](const auto& old) { return old.as_object().at("id") == entry.as_object().at("id"); }),
          "preparation rewrote an old article");
    ledger.at("references").as_array().push_back(entry);
  }
  for (const auto& entry : preparation.at("cards").as_array()) {
    const auto& record = entry.as_object();
    auto& cards = ledger.at("cards").as_array();
    const auto old = std::ranges::find_if(
        cards, [&](const auto& item) { return item.as_object().at("question_id") == record.at("question_id"); });
    Check(old != cards.end() && old->as_object().at("content_revision") == record.at("content_revision") &&
              old->as_object().at("reference_ids") == record.at("previous_reference_ids") &&
              record.at("previous_reference_ids").as_array().empty(),
          "preparation changed a card revision or overwrote existing help");
    *old = entry;
  }
  // MOVE-01 reviews explicitly pin both articles and their exact question revisions.
  std::ifstream move_input("docs/reviews/references/2026-11-24-move01.json");
  Check(move_input.is_open(), "missing MOVE-01 before-answer review");
  const std::string move_text{std::istreambuf_iterator<char>(move_input), std::istreambuf_iterator<char>()};
  const auto move_review = boost::json::parse(move_text).as_object();
  const auto& move_references = move_review.at("references").as_array();
  const auto& move_cards = move_review.at("cards").as_array();
  const auto& reviewer = move_review.at("reviewer").as_object();
  const bool valid_provenance = move_review.at("schema_version") == 1 &&
                                move_review.at("standard_document") == "N4950" &&
                                reviewer.at("mode") == "self_review" && !reviewer.at("independent").as_bool();
  Check(valid_provenance && move_references.size() == 2 && move_cards.size() == 2,
        "unexpected MOVE-01 review provenance or scope");
  std::unordered_set<std::string> move_articles;
  for (const auto& value : move_references) {
    const auto& entry = value.as_object();
    const std::string id(entry.at("id").as_string());
    const bool known_article = id == "move01.named_reference_category" || id == "move01.noexcept_selection";
    Check(known_article && move_articles.insert(id).second, "unexpected or repeated MOVE-01 article");
    ledger.at("references").as_array().push_back(value);
  }
  std::unordered_set<std::string> move_ids;
  auto& reviewed_cards = ledger.at("cards").as_array();
  for (const auto& value : move_cards) {
    const auto& record = value.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool is_named_question = id == "move_named_rvalue_reference_is_lvalue";
    const bool is_noexcept_question = id == "move_if_noexcept_copy_fallback";
    const bool single_binding = record.at("reference_ids").as_array().size() == 1;
    const bool valid_card = (is_named_question || is_noexcept_question) && move_ids.insert(id).second && single_binding;
    Check(valid_card, "MOVE-01 review contains unexpected or repeated question");
    const auto old = std::ranges::find_if(
        reviewed_cards, [&](const auto& entry) { return entry.as_object().at("question_id").as_string() == id; });
    Check(old == reviewed_cards.end(), "MOVE-01 overwrote historical reference matrix");
    reviewed_cards.push_back(value);
  }
  Check(move_articles.size() == 2 && move_ids.size() == 2, "MOVE-01 reviewed scope incomplete");

  // Preserve historical review entries; apply only six pinned successor decisions.
  std::ifstream quality_input("docs/reviews/references/2026-11-24-quality-fixes.json");
  Check(quality_input.is_open(), "missing question quality review");
  const std::string quality_text{std::istreambuf_iterator<char>(quality_input), std::istreambuf_iterator<char>()};
  const auto quality = boost::json::parse(quality_text).as_object();
  const auto& quality_reviewer = quality.at("reviewer").as_object();
  const bool quality_schema = quality.at("schema_version") == 1;
  const bool quality_standard = quality.at("standard_document") == "N4950";
  const bool quality_self_review = quality_reviewer.at("mode") == "self_review";
  const bool quality_independent = quality_reviewer.at("independent").as_bool();
  Check(quality_schema && quality_standard && quality_self_review && !quality_independent,
        "invalid question quality review provenance");
  const auto& quality_refs = quality.at("references").as_array();
  const auto& quality_cards = quality.at("cards").as_array();
  Check(quality_refs.size() == 3 && quality_cards.size() == 6, "unexpected quality review scope");
  const std::unordered_set<std::string> expected_quality_refs{
      "qa20261124.algorithm_constraints", "qa20261124.automatic_scope_check", "qa20261124.map_probe_contract"};
  std::unordered_set<std::string> actual_quality_refs;
  for (const auto& entry : quality_refs) {
    const std::string id(entry.as_object().at("id").as_string());
    Check(expected_quality_refs.contains(id) && actual_quality_refs.insert(id).second,
          "unexpected or repeated quality reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> allowed_quality_ids;
  allowed_quality_ids.insert("ranges_sort_list_constraints");
  allowed_quality_ids.insert("vector_raii_early_return");
  allowed_quality_ids.insert("map_transparent_lookup");
  allowed_quality_ids.insert("weak_ptr_lock_is_atomic_access");
  allowed_quality_ids.insert("ranges_search_local_owner_return");
  allowed_quality_ids.insert("vector_append_exception_contract");
  std::unordered_set<std::string> quality_ids;
  for (const auto& entry : quality_cards) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(allowed_quality_ids.contains(id) && quality_ids.insert(id).second, "unexpected quality review card");
    auto& current_cards = ledger.at("cards").as_array();
    const auto expected_question_id = record.at("question_id");
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == expected_question_id;
    };
    const auto old = std::ranges::find_if(current_cards, same_question);
    Check(old != current_cards.end(), "quality review card is missing from history");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "quality review predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(actual_quality_refs.size() == 3 && quality_ids.size() == 6, "quality review scope incomplete");
  // Apply the five exact vector QA successors without changing historical ledgers.
  std::ifstream vector_input("docs/reviews/references/2026-11-24-vector-qa-batch01.json");
  Check(vector_input.is_open(), "missing vector QA reference review");
  const std::string vector_text{std::istreambuf_iterator<char>(vector_input), std::istreambuf_iterator<char>()};
  const auto vector_review = boost::json::parse(vector_text).as_object();
  Check(vector_review.at("schema_version") == 1 && vector_review.at("standard_document") == "N4950" &&
            vector_review.at("reviewer").as_object().at("mode") == "self_review" &&
            !vector_review.at("reviewer").as_object().at("independent").as_bool(),
        "invalid vector QA review provenance");
  const std::unordered_set<std::string> expected_vector_ids{
      "erase_remove_vector_size", "vector_access_complexity_matching", "vector_invalidation_multiple_choice",
      "vector_erase_filter_loop", "vector_reserve_bug_line"};
  std::unordered_set<std::string> actual_vector_ids;
  Check(vector_review.at("references").as_array().empty(), "vector QA must not change existing articles");
  for (const auto& entry : vector_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(expected_vector_ids.contains(id) && actual_vector_ids.insert(id).second, "unexpected vector QA card");
    auto& current_cards = ledger.at("cards").as_array();
    const auto old = std::ranges::find_if(current_cards, [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    });
    Check(old != current_cards.end(), "missing vector QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id") &&
              record.at("reference_ids") == record.at("previous_reference_ids"),
          "vector QA predecessor or unchanged reference differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(actual_vector_ids == expected_vector_ids, "vector QA review scope incomplete");
  // Exact successor mappings for map QA; the original articles are unchanged.
  std::ifstream map_input("docs/reviews/references/2026-11-24-map-qa-batch02.json");
  Check(map_input.is_open(), "missing map QA reference review");
  const std::string map_text{std::istreambuf_iterator<char>(map_input), std::istreambuf_iterator<char>()};
  const auto map_review = boost::json::parse(map_text).as_object();
  Check(map_review.at("schema_version") == 1 && map_review.at("standard_document") == "N4950" &&
            map_review.at("reviewer").as_object().at("mode") == "self_review" &&
            !map_review.at("reviewer").as_object().at("independent").as_bool(),
        "invalid map QA review provenance");
  const auto& map_refs = map_review.at("references").as_array();
  const auto& map_cards = map_review.at("cards").as_array();
  Check(map_refs.size() == 2 && map_cards.size() == 11, "unexpected map QA scope");
  const std::unordered_set<std::string> expected_map_refs{"qa20261124.map_lookup_checklist",
                                                          "qa20261124.map_mutation_checklist"};
  std::unordered_set<std::string> map_ref_ids;
  for (const auto& entry : map_refs) {
    const std::string id(entry.as_object().at("id").as_string());
    Check(expected_map_refs.contains(id) && map_ref_ids.insert(id).second, "unexpected map QA article");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_map_ids;
  expected_map_ids.insert("map_find_iterator_completion");
  expected_map_ids.insert("map_contains_completion");
  expected_map_ids.insert("map_try_emplace_completion");
  expected_map_ids.insert("map_insert_or_assign_completion");
  expected_map_ids.insert("review_cache_read_contract");
  expected_map_ids.insert("review_mark_existing_contract");
  expected_map_ids.insert("map_lookup_methods_matching");
  expected_map_ids.insert("map_subscript_inserts_default_value");
  expected_map_ids.insert("map_find_without_insertion");
  expected_map_ids.insert("map_insert_or_assign_vs_try_emplace");
  expected_map_ids.insert("map_update_existing_stock");
  std::unordered_set<std::string> map_ids;
  for (const auto& entry : map_cards) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(expected_map_ids.contains(id) && map_ids.insert(id).second, "unexpected map QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing map QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "map QA predecessor differs from reviewed history");
    const auto& selected = record.at("reference_ids").as_array();
    Check(selected.size() == 1 && expected_map_refs.contains(std::string(selected.front().as_string())),
          "map QA restored a broad answer table");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(map_ref_ids == expected_map_refs && map_ids == expected_map_ids, "map QA scope incomplete");
  // Exact unordered QA successors. Earlier reviews and articles stay immutable.
  std::ifstream unordered_input("docs/reviews/references/2026-11-24-unordered-qa-batch03.json");
  Check(unordered_input.is_open(), "missing unordered QA reference review");
  const std::string unordered_text{std::istreambuf_iterator<char>(unordered_input), std::istreambuf_iterator<char>()};
  const auto unordered_review = boost::json::parse(unordered_text).as_object();
  Check(unordered_review.at("schema_version") == 1 && unordered_review.at("standard_document") == "N4950" &&
            unordered_review.at("reviewer").as_object().at("mode") == "self_review" &&
            !unordered_review.at("reviewer").as_object().at("independent").as_bool(),
        "invalid unordered QA review provenance");
  const std::unordered_set<std::string> expected_unordered_refs{
      "qa20261124.unordered_member_path", "qa20261124.unordered_handle_check", "qa20261124.unordered_commit_check"};
  std::unordered_set<std::string> unordered_refs;
  for (const auto& entry : unordered_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    Check(expected_unordered_refs.contains(id) && unordered_refs.insert(id).second, "unexpected unordered QA article");
    ledger.at("references").as_array().push_back(entry);
  }
  const std::unordered_set<std::string> expected_unordered_ids{
      "unordered_hash_equality_contract", "unordered_map_iterator_member_address_completion",
      "unordered_map_reserve_vs_rehash", "unordered_pointer_rehash_erase_review",
      "lru_insert_failure_atomicity_review"};
  std::unordered_set<std::string> unordered_ids;
  for (const auto& entry : unordered_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(expected_unordered_ids.contains(id) && unordered_ids.insert(id).second, "unexpected unordered QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing unordered QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "unordered QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(unordered_refs == expected_unordered_refs && unordered_ids == expected_unordered_ids,
        "unordered QA scope incomplete");
  // Exact reviewed STL successors. Keep the historical articles intact.
  std::ifstream stl_input("docs/reviews/references/2026-11-25-stl-qa-batch04.json");
  Check(stl_input.is_open(), "missing STL QA reference review");
  const std::string stl_text{std::istreambuf_iterator<char>(stl_input), std::istreambuf_iterator<char>()};
  const auto stl_review = boost::json::parse(stl_text).as_object();
  Check(stl_review.at("schema_version") == 1 && stl_review.at("standard_document") == "N4950" &&
            stl_review.at("reviewer").as_object().at("mode") == "self_review" &&
            !stl_review.at("reviewer").as_object().at("independent").as_bool(),
        "invalid STL QA review provenance");
  std::unordered_set<std::string> expected_stl_refs;
  expected_stl_refs.insert("qa20261125.boundary_trace");
  expected_stl_refs.insert("qa20261125.order_pair_trace");
  expected_stl_refs.insert("qa20261125.projection_trace");
  expected_stl_refs.insert("qa20261125.algorithm_contract_check");
  std::unordered_set<std::string> stl_refs;
  for (const auto& entry : stl_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    Check(expected_stl_refs.contains(id) && stl_refs.insert(id).second, "unexpected STL QA article");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_stl_ids;
  expected_stl_ids.insert("lower_bound_partition_precondition");
  expected_stl_ids.insert("lower_bound_first_equal_position");
  expected_stl_ids.insert("lower_bound_descending_boundary");
  expected_stl_ids.insert("lower_bound_candidate_not_match");
  expected_stl_ids.insert("comparator_equivalence_not_equality");
  expected_stl_ids.insert("ranges_sort_member_projection");
  expected_stl_ids.insert("stl_algorithms_matching");
  expected_stl_ids.insert("comparator_cycle_counterexample");
  std::unordered_set<std::string> stl_ids;
  for (const auto& entry : stl_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(expected_stl_ids.contains(id) && stl_ids.insert(id).second, "unexpected STL QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing STL QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "STL QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(stl_refs == expected_stl_refs && stl_ids == expected_stl_ids, "STL QA scope incomplete");
  // Exact reviewed successors for composed algorithm contracts.
  std::ifstream composed_input("docs/reviews/references/2026-11-25-composed-qa-batch05.json");
  Check(composed_input.is_open(), "missing composed QA reference review");
  const std::string composed_text{std::istreambuf_iterator<char>(composed_input), std::istreambuf_iterator<char>()};
  const auto composed_review = boost::json::parse(composed_text).as_object();
  const auto& composed_reviewer = composed_review.at("reviewer").as_object();
  Check(composed_review.at("schema_version") == 1 && composed_review.at("standard_document") == "N4950",
        "invalid composed QA schema");
  Check(composed_reviewer.at("mode") == "self_review" && !composed_reviewer.at("independent").as_bool(),
        "invalid composed QA provenance");
  std::unordered_set<std::string> expected_composed_refs;
  expected_composed_refs.insert("qa20261125.stable_order_trace");
  expected_composed_refs.insert("qa20261125.multi_key_trace");
  expected_composed_refs.insert("qa20261125.interval_position_trace");
  expected_composed_refs.insert("qa20261125.snapshot_owner_trace");
  expected_composed_refs.insert("qa20261125.dedup_trace");
  std::unordered_set<std::string> composed_refs;
  for (const auto& entry : composed_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_composed_refs.contains(id) && composed_refs.insert(id).second;
    Check(accepted, "unexpected composed QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_composed_ids;
  expected_composed_ids.insert("stable_sort_equivalent_order");
  expected_composed_ids.insert("stable_sort_multi_key_review");
  expected_composed_ids.insert("map_interval_query_review");
  expected_composed_ids.insert("snapshot_owns_projected_keys_review");
  expected_composed_ids.insert("deduplicate_first_seen_contract_review");
  std::unordered_set<std::string> composed_ids;
  for (const auto& entry : composed_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_composed_ids.contains(id) && composed_ids.insert(id).second;
    Check(accepted, "unexpected composed QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing composed QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "composed QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(composed_refs == expected_composed_refs && composed_ids == expected_composed_ids,
        "composed QA scope incomplete");
  // Exact reviewed successors for non-owning views and ranges.
  std::ifstream views_input("docs/reviews/references/2026-11-25-views-qa-batch06.json");
  Check(views_input.is_open(), "missing views QA reference review");
  const std::string views_text{std::istreambuf_iterator<char>(views_input), std::istreambuf_iterator<char>()};
  const auto views_review = boost::json::parse(views_text).as_object();
  const auto& views_reviewer = views_review.at("reviewer").as_object();
  Check(views_review.at("schema_version") == 1 && views_review.at("standard_document") == "N4950",
        "invalid views QA schema");
  Check(views_reviewer.at("mode") == "self_review" && !views_reviewer.at("independent").as_bool(),
        "invalid views QA provenance");
  std::unordered_set<std::string> expected_views_refs;
  expected_views_refs.insert("qa20261125.span_const_trace");
  expected_views_refs.insert("qa20261125.borrowed_result_trace");
  expected_views_refs.insert("qa20261125.local_owner_trace");
  expected_views_refs.insert("qa20261125.span_address_trace");
  expected_views_refs.insert("qa20261125.span_alias_trace");
  expected_views_refs.insert("qa20261125.span_extent_trace");
  expected_views_refs.insert("qa20261125.string_owner_trace");
  std::unordered_set<std::string> views_refs;
  for (const auto& entry : views_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_views_refs.contains(id) && views_refs.insert(id).second;
    Check(accepted, "unexpected views QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_views_ids;
  expected_views_ids.insert("const_span_mutable_elements");
  expected_views_ids.insert("ranges_find_rvalue_vector_result");
  expected_views_ids.insert("ranges_search_local_owner_return");
  expected_views_ids.insert("ranges_sort_list_constraints");
  expected_views_ids.insert("span_after_vector_reallocation");
  expected_views_ids.insert("span_observes_owner_changes");
  expected_views_ids.insert("span_owner_mutation_without_reallocation");
  expected_views_ids.insert("string_view_from_temporary_string");
  std::unordered_set<std::string> views_ids;
  for (const auto& entry : views_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_views_ids.contains(id) && views_ids.insert(id).second;
    Check(accepted, "unexpected views QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing views QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "views QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(views_refs == expected_views_refs && views_ids == expected_views_ids, "views QA scope incomplete");
  // Exact reviewed successors for the final container QA batch.
  std::ifstream closing_input("docs/reviews/references/2026-11-25-container-final-qa-batch07.json");
  Check(closing_input.is_open(), "missing closing QA reference review");
  const std::string closing_text{std::istreambuf_iterator<char>(closing_input), std::istreambuf_iterator<char>()};
  const auto closing_review = boost::json::parse(closing_text).as_object();
  const auto& closing_reviewer = closing_review.at("reviewer").as_object();
  Check(closing_review.at("schema_version") == 1 && closing_review.at("standard_document") == "N4950",
        "invalid closing QA schema");
  Check(closing_reviewer.at("mode") == "self_review" && !closing_reviewer.at("independent").as_bool(),
        "invalid closing QA provenance");
  std::unordered_set<std::string> expected_closing_refs;
  expected_closing_refs.insert("qa20261125.node_collision_trace");
  expected_closing_refs.insert("qa20261125.node_detached_trace");
  expected_closing_refs.insert("qa20261125.append_contract_trace");
  expected_closing_refs.insert("qa20261125.filter_exception_trace");
  expected_closing_refs.insert("qa20261125.invoke_method_trace");
  expected_closing_refs.insert("qa20261125.invoke_member_trace");
  std::unordered_set<std::string> closing_refs;
  for (const auto& entry : closing_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_closing_refs.contains(id) && closing_refs.insert(id).second;
    Check(accepted, "unexpected closing QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_closing_ids;
  expected_closing_ids.insert("map_node_collision_preserves_payload");
  expected_closing_ids.insert("map_node_handle_change_key");
  expected_closing_ids.insert("flat_map_min_dangling_reference");
  expected_closing_ids.insert("vector_append_selected_transaction_review");
  expected_closing_ids.insert("vector_filter_transaction_review");
  expected_closing_ids.insert("invoke_const_member_function");
  expected_closing_ids.insert("invoke_member_data_write");
  expected_closing_ids.insert("optional_value_or_eager_argument");
  std::unordered_set<std::string> closing_ids;
  for (const auto& entry : closing_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_closing_ids.contains(id) && closing_ids.insert(id).second;
    Check(accepted, "unexpected closing QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing closing QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "closing QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(closing_refs == expected_closing_refs && closing_ids == expected_closing_ids, "closing QA scope incomplete");
  // Exact reviewed successors for lifetime and reference QA.
  std::ifstream lifetime_input("docs/reviews/references/2026-11-25-lifetime-references-qa-batch08.json");
  Check(lifetime_input.is_open(), "missing lifetime QA reference review");
  const std::string lifetime_text{std::istreambuf_iterator<char>(lifetime_input), std::istreambuf_iterator<char>()};
  const auto lifetime_review = boost::json::parse(lifetime_text).as_object();
  const auto& lifetime_reviewer = lifetime_review.at("reviewer").as_object();
  Check(lifetime_review.at("schema_version") == 1 && lifetime_review.at("standard_document") == "N4950",
        "invalid lifetime QA schema");
  Check(lifetime_reviewer.at("mode") == "self_review" && !lifetime_reviewer.at("independent").as_bool(),
        "invalid lifetime QA provenance");
  std::unordered_set<std::string> expected_lifetime_refs;
  expected_lifetime_refs.insert("qa20261125.aggregate_initializer_trace");
  expected_lifetime_refs.insert("qa20261125.temporary_binding_trace");
  expected_lifetime_refs.insert("qa20261125.object_storage_trace");
  expected_lifetime_refs.insert("qa20261125.local_scope_trace");
  expected_lifetime_refs.insert("qa20261125.live_alias_trace");
  expected_lifetime_refs.insert("qa20261125.returned_owner_trace");
  expected_lifetime_refs.insert("qa20261125.reference_const_trace");
  expected_lifetime_refs.insert("qa20261125.reference_identity_trace");
  expected_lifetime_refs.insert("qa20261125.reference_parameter_trace");
  expected_lifetime_refs.insert("qa20261125.reference_result_trace");
  expected_lifetime_refs.insert("qa20261125.cstr_access");
  std::unordered_set<std::string> lifetime_refs;
  for (const auto& entry : lifetime_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_lifetime_refs.contains(id) && lifetime_refs.insert(id).second;
    Check(accepted, "unexpected lifetime QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_lifetime_ids;
  expected_lifetime_ids.insert("aggregate_reference_paren_vs_brace");
  expected_lifetime_ids.insert("c_str_from_temporary_dangles");
  expected_lifetime_ids.insert("const_reference_extends_temporary");
  expected_lifetime_ids.insert("lifetime_definition");
  expected_lifetime_ids.insert("optional_emplace_starts_object_lifetime");
  expected_lifetime_ids.insert("placement_new_starts_new_lifetime");
  expected_lifetime_ids.insert("pointer_after_local_lifetime");
  expected_lifetime_ids.insert("pointer_reference_share_object");
  expected_lifetime_ids.insert("return_reference_does_not_extend_temporary");
  expected_lifetime_ids.insert("return_rvalue_reference_to_local");
  expected_lifetime_ids.insert("const_reference_observes_changes");
  expected_lifetime_ids.insert("reference_alias_and_copy");
  expected_lifetime_ids.insert("reference_definition");
  expected_lifetime_ids.insert("reference_member_assignment");
  expected_lifetime_ids.insert("reference_parameter_updates_argument");
  expected_lifetime_ids.insert("reference_return_existing_member");
  std::unordered_set<std::string> lifetime_ids;
  for (const auto& entry : lifetime_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_lifetime_ids.contains(id) && lifetime_ids.insert(id).second;
    Check(accepted, "unexpected lifetime QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing lifetime QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "lifetime QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(lifetime_refs == expected_lifetime_refs && lifetime_ids == expected_lifetime_ids,
        "lifetime QA scope incomplete");
  // Exact reviewed successors for smart pointer QA.
  std::ifstream owner_input("docs/reviews/references/2026-11-25-smart-pointers-qa-batch09.json");
  Check(owner_input.is_open(), "missing owner QA reference review");
  const std::string owner_text{std::istreambuf_iterator<char>(owner_input), std::istreambuf_iterator<char>()};
  const auto owner_review = boost::json::parse(owner_text).as_object();
  const auto& owner_reviewer = owner_review.at("reviewer").as_object();
  Check(owner_review.at("schema_version") == 1 && owner_review.at("standard_document") == "N4950",
        "invalid owner QA schema");
  Check(owner_reviewer.at("mode") == "self_review" && !owner_reviewer.at("independent").as_bool(),
        "invalid owner QA provenance");
  std::unordered_set<std::string> expected_owner_refs;
  expected_owner_refs.insert("qa20261125.alias_owner_trace");
  expected_owner_refs.insert("qa20261125.shared_count_trace");
  expected_owner_refs.insert("qa20261125.ownership_graph_trace");
  expected_owner_refs.insert("qa20261125.shared_group_trace");
  expected_owner_refs.insert("qa20261125.shared_concurrency_trace");
  expected_owner_refs.insert("qa20261125.unique_owner_transition");
  expected_owner_refs.insert("qa20261125.borrow_api_trace");
  expected_owner_refs.insert("qa20261125.unique_move_trace");
  expected_owner_refs.insert("qa20261125.owner_scope_trace");
  expected_owner_refs.insert("qa20261125.weak_lifetime_trace");
  std::unordered_set<std::string> owner_refs;
  for (const auto& entry : owner_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_owner_refs.contains(id) && owner_refs.insert(id).second;
    Check(accepted, "unexpected owner QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_owner_ids;
  expected_owner_ids.insert("shared_ptr_alias_keeps_owner_alive");
  expected_owner_ids.insert("shared_ptr_copy_use_count");
  expected_owner_ids.insert("shared_ptr_cycle_requires_weak_back_reference");
  expected_owner_ids.insert("shared_ptr_duplicate_control_blocks");
  expected_owner_ids.insert("shared_ptr_same_instance_data_race");
  expected_owner_ids.insert("smart_pointers_matching");
  expected_owner_ids.insert("unique_ptr_borrow_across_owner_move");
  expected_owner_ids.insert("unique_ptr_borrow_without_transfer");
  expected_owner_ids.insert("unique_ptr_make_get_observe");
  expected_owner_ids.insert("unique_ptr_move_transfers_ownership");
  expected_owner_ids.insert("unique_ptr_reset_destroys_now");
  expected_owner_ids.insert("unique_ptr_scope_deletes_object");
  expected_owner_ids.insert("weak_ptr_lock_is_atomic_access");
  std::unordered_set<std::string> owner_ids;
  for (const auto& entry : owner_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_owner_ids.contains(id) && owner_ids.insert(id).second;
    Check(accepted, "unexpected owner QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing owner QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "owner QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(owner_refs == expected_owner_refs && owner_ids == expected_owner_ids, "owner QA scope incomplete");
  // Exact reviewed successors for RAII QA.
  std::ifstream raii_input("docs/reviews/references/2026-11-25-raii-qa-batch10.json");
  Check(raii_input.is_open(), "missing RAII QA reference review");
  const std::string raii_text{std::istreambuf_iterator<char>(raii_input), std::istreambuf_iterator<char>()};
  const auto raii_review = boost::json::parse(raii_text).as_object();
  const auto& raii_reviewer = raii_review.at("reviewer").as_object();
  Check(raii_review.at("schema_version") == 1 && raii_review.at("standard_document") == "N4950",
        "invalid RAII QA schema");
  Check(raii_reviewer.at("mode") == "self_review" && !raii_reviewer.at("independent").as_bool(),
        "invalid RAII QA provenance");
  std::unordered_set<std::string> expected_raii_refs;
  expected_raii_refs.insert("qa20261125.file_exit_trace");
  expected_raii_refs.insert("qa20261125.mutex_unwind_trace");
  expected_raii_refs.insert("qa20261125.member_order_trace");
  expected_raii_refs.insert("qa20261125.resource_assignment_trace");
  expected_raii_refs.insert("qa20261125.partial_init_trace");
  expected_raii_refs.insert("qa20261125.raw_owner_special_members");
  expected_raii_refs.insert("qa20261125.local_cleanup_trace");
  expected_raii_refs.insert("qa20261125.exception_owner_trace");
  expected_raii_refs.insert("qa20261125.raii_concept_trace");
  std::unordered_set<std::string> raii_refs;
  for (const auto& entry : raii_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_raii_refs.contains(id) && raii_refs.insert(id).second;
    Check(accepted, "unexpected RAII QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_raii_ids;
  expected_raii_ids.insert("raii_closes_file_on_early_exit");
  expected_raii_ids.insert("raii_definition");
  expected_raii_ids.insert("raii_lock_guard_unlocks_during_unwinding");
  expected_raii_ids.insert("raii_member_destruction_dependency");
  expected_raii_ids.insert("raii_move_assignment_releases_old_resource");
  expected_raii_ids.insert("raii_partial_construction_cleanup");
  expected_raii_ids.insert("raii_raw_owner_copy_double_delete");
  expected_raii_ids.insert("raii_reverse_local_destruction_order");
  expected_raii_ids.insert("raii_state_rollback_commit");
  expected_raii_ids.insert("raii_unique_ptr_caught_exception");
  expected_raii_ids.insert("block_scope_destruction_order");
  std::unordered_set<std::string> raii_ids;
  for (const auto& entry : raii_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_raii_ids.contains(id) && raii_ids.insert(id).second;
    Check(accepted, "unexpected RAII QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing RAII QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "RAII QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(raii_refs == expected_raii_refs && raii_ids == expected_raii_ids, "RAII QA scope incomplete");
  // Exact reviewed successors for move/copy QA.
  std::ifstream move_qa_input("docs/reviews/references/2026-11-25-move-copy-qa-batch11.json");
  Check(move_qa_input.is_open(), "missing move/copy QA reference review");
  const std::string move_qa_text{std::istreambuf_iterator<char>(move_qa_input), std::istreambuf_iterator<char>()};
  const auto move_qa_review = boost::json::parse(move_qa_text).as_object();
  const auto& move_qa_reviewer = move_qa_review.at("reviewer").as_object();
  Check(move_qa_review.at("schema_version") == 1 && move_qa_review.at("standard_document") == "N4950",
        "invalid move/copy QA schema");
  Check(move_qa_reviewer.at("mode") == "self_review" && !move_qa_reviewer.at("independent").as_bool(),
        "invalid move/copy QA provenance");
  std::unordered_set<std::string> expected_move_qa_refs;
  std::unordered_set<std::string> move_qa_refs;
  for (const auto& entry : move_qa_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_move_qa_refs.contains(id) && move_qa_refs.insert(id).second;
    Check(accepted, "unexpected move/copy QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_move_qa_ids;
  expected_move_qa_ids.insert("copy_semantics_definition");
  expected_move_qa_ids.insert("move_semantics_definition");
  expected_move_qa_ids.insert("copy_constructor_const_ref_non_const_source");
  expected_move_qa_ids.insert("copy_constructor_non_const_ref_const_source");
  expected_move_qa_ids.insert("special_members_mutable_copy_from_rvalue");
  expected_move_qa_ids.insert("lvalue_rvalue_basic_definition");
  expected_move_qa_ids.insert("value_category_name_and_sum");
  expected_move_qa_ids.insert("value_category_reference_call_assignment");
  std::unordered_set<std::string> move_qa_ids;
  for (const auto& entry : move_qa_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_move_qa_ids.contains(id) && move_qa_ids.insert(id).second;
    Check(accepted, "unexpected move/copy QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing move/copy QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "move/copy QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(move_qa_refs == expected_move_qa_refs && move_qa_ids == expected_move_qa_ids, "move/copy QA scope incomplete");
  // Exact reviewed successors for storage QA.
  std::ifstream storage_qa_input("docs/reviews/references/2026-11-25-storage-qa-batch12.json");
  Check(storage_qa_input.is_open(), "missing storage QA reference review");
  const std::string storage_qa_text{std::istreambuf_iterator<char>(storage_qa_input), std::istreambuf_iterator<char>()};
  const auto storage_qa_review = boost::json::parse(storage_qa_text).as_object();
  const auto& storage_qa_reviewer = storage_qa_review.at("reviewer").as_object();
  Check(storage_qa_review.at("schema_version") == 1 && storage_qa_review.at("standard_document") == "N4950",
        "invalid storage QA schema");
  Check(storage_qa_reviewer.at("mode") == "self_review" && !storage_qa_reviewer.at("independent").as_bool(),
        "invalid storage QA provenance");
  std::unordered_set<std::string> expected_storage_qa_refs;
  std::unordered_set<std::string> storage_qa_refs;
  for (const auto& entry : storage_qa_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_storage_qa_refs.contains(id) && storage_qa_refs.insert(id).second;
    Check(accepted, "unexpected storage QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_storage_qa_ids;
  expected_storage_qa_ids.insert("dynamic_object_outlives_pointer_scope");
  expected_storage_qa_ids.insert("language_core_scope_definition");
  expected_storage_qa_ids.insert("static_local_persists_between_calls");
  expected_storage_qa_ids.insert("static_object_surrounds_main");
  expected_storage_qa_ids.insert("subobject_inherits_storage_duration");
  expected_storage_qa_ids.insert("thread_local_has_one_object_per_thread");
  expected_storage_qa_ids.insert("default_argument_lambda_static");
  std::unordered_set<std::string> storage_qa_ids;
  for (const auto& entry : storage_qa_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_storage_qa_ids.contains(id) && storage_qa_ids.insert(id).second;
    Check(accepted, "unexpected storage QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing storage QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "storage QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(storage_qa_refs == expected_storage_qa_refs && storage_qa_ids == expected_storage_qa_ids,
        "storage QA scope incomplete");
  // Exact reviewed successors for linkage QA.
  std::ifstream linkage_qa_input("docs/reviews/references/2026-11-25-linkage-qa-batch13.json");
  Check(linkage_qa_input.is_open(), "missing linkage QA reference review");
  const std::string linkage_qa_text{std::istreambuf_iterator<char>(linkage_qa_input), std::istreambuf_iterator<char>()};
  const auto linkage_qa_review = boost::json::parse(linkage_qa_text).as_object();
  const auto& linkage_qa_reviewer = linkage_qa_review.at("reviewer").as_object();
  Check(linkage_qa_review.at("schema_version") == 1 && linkage_qa_review.at("standard_document") == "N4950",
        "invalid linkage QA schema");
  Check(linkage_qa_reviewer.at("mode") == "self_review" && !linkage_qa_reviewer.at("independent").as_bool(),
        "invalid linkage QA provenance");
  std::unordered_set<std::string> expected_linkage_qa_refs;
  std::unordered_set<std::string> linkage_qa_refs;
  for (const auto& entry : linkage_qa_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_linkage_qa_refs.contains(id) && linkage_qa_refs.insert(id).second;
    Check(accepted, "unexpected linkage QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_linkage_qa_ids;
  expected_linkage_qa_ids.insert("extern_variable_declaration");
  expected_linkage_qa_ids.insert("inline_keyword_meaning");
  expected_linkage_qa_ids.insert("inline_thread_local_across_tus");
  expected_linkage_qa_ids.insert("linkage_definition");
  expected_linkage_qa_ids.insert("odr_basic_definition");
  expected_linkage_qa_ids.insert("static_internal_linkage");
  expected_linkage_qa_ids.insert("translation_unit_definition");
  std::unordered_set<std::string> linkage_qa_ids;
  for (const auto& entry : linkage_qa_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_linkage_qa_ids.contains(id) && linkage_qa_ids.insert(id).second;
    Check(accepted, "unexpected linkage QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing linkage QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "linkage QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(linkage_qa_refs == expected_linkage_qa_refs && linkage_qa_ids == expected_linkage_qa_ids,
        "linkage QA scope incomplete");
  // Exact reviewed successors for overload QA.
  std::ifstream overload_qa_input("docs/reviews/references/2026-11-25-overload-qa-batch14.json");
  Check(overload_qa_input.is_open(), "missing overload QA reference review");
  const std::string overload_qa_text{std::istreambuf_iterator<char>(overload_qa_input),
                                     std::istreambuf_iterator<char>()};
  const auto overload_qa_review = boost::json::parse(overload_qa_text).as_object();
  const auto& overload_qa_reviewer = overload_qa_review.at("reviewer").as_object();
  Check(overload_qa_review.at("schema_version") == 1 && overload_qa_review.at("standard_document") == "N4950",
        "invalid overload QA schema");
  Check(overload_qa_reviewer.at("mode") == "self_review" && !overload_qa_reviewer.at("independent").as_bool(),
        "invalid overload QA provenance");
  std::unordered_set<std::string> expected_overload_qa_refs;
  std::unordered_set<std::string> overload_qa_refs;
  for (const auto& entry : overload_qa_review.at("references").as_array()) {
    const std::string id(entry.as_object().at("id").as_string());
    const bool accepted = expected_overload_qa_refs.contains(id) && overload_qa_refs.insert(id).second;
    Check(accepted, "unexpected overload QA reference");
    ledger.at("references").as_array().push_back(entry);
  }
  std::unordered_set<std::string> expected_overload_qa_ids;
  expected_overload_qa_ids.insert("oop_overload_static_dispatch");
  expected_overload_qa_ids.insert("oop_overload_then_virtual_dispatch");
  expected_overload_qa_ids.insert("oop_override_vs_overload");
  expected_overload_qa_ids.insert("oop_private_inheritance_conversion");
  expected_overload_qa_ids.insert("oop_using_restores_base_overload");
  expected_overload_qa_ids.insert("oop_virtual_default_argument");
  expected_overload_qa_ids.insert("constrained_overload_selection");
  std::unordered_set<std::string> overload_qa_ids;
  for (const auto& entry : overload_qa_review.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    const bool accepted = expected_overload_qa_ids.contains(id) && overload_qa_ids.insert(id).second;
    Check(accepted, "unexpected overload QA card");
    auto& cards = ledger.at("cards").as_array();
    const auto same_question = [&](const auto& item) {
      return item.as_object().at("question_id") == record.at("question_id");
    };
    const auto old = std::ranges::find_if(cards, same_question);
    Check(old != cards.end(), "missing overload QA predecessor");
    const auto& previous = old->as_object();
    Check(previous.at("content_revision") == record.at("previous_content_revision") &&
              previous.at("reference_ids") == record.at("previous_reference_ids") &&
              previous.at("public_id") == record.at("public_id"),
          "overload QA predecessor differs from reviewed history");
    *old = boost::json::object{{"question_id", record.at("question_id")},
                               {"public_id", record.at("public_id")},
                               {"content_revision", record.at("content_revision")},
                               {"reference_ids", record.at("reference_ids")},
                               {"rationale", record.at("rationale")}};
  }
  Check(overload_qa_refs == expected_overload_qa_refs && overload_qa_ids == expected_overload_qa_ids,
        "overload QA scope incomplete");
  // Supplements include changed cards even when their reference selection is empty.
  const auto apply_qa = [&](const char* path, const char* date, std::size_t card_count, std::size_t reference_count,
                            const char* standard = "N4950") {
    std::ifstream input(path);
    Check(input.is_open(), "missing QA reference supplement");
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    const auto supplement = boost::json::parse(text).as_object();
    Check(supplement.at("schema_version") == 1 && supplement.at("standard_document") == standard &&
              supplement.at("reviewed_at") == date &&
              supplement.at("reviewer").as_object().at("mode") == "self_review" &&
              !supplement.at("reviewer").as_object().at("independent").as_bool(),
          "invalid QA reference provenance");
    Check(supplement.at("cards").as_array().size() == card_count &&
              supplement.at("references").as_array().size() == reference_count,
          "unexpected QA reference scope");
    for (const auto& entry : supplement.at("references").as_array()) {
      const auto id = entry.as_object().at("id");
      Check(std::ranges::none_of(ledger.at("references").as_array(),
                                 [&](const auto& old) { return old.as_object().at("id") == id; }),
            "QA supplement rewrote a historical article");
      ledger.at("references").as_array().push_back(entry);
    }
    std::unordered_set<std::string> seen;
    for (const auto& entry : supplement.at("cards").as_array()) {
      const auto& record = entry.as_object();
      const std::string id(record.at("question_id").as_string());
      Check(seen.insert(id).second, "duplicate QA reference successor");
      auto& cards = ledger.at("cards").as_array();
      const auto same_question = [&](const auto& item) {
        return item.as_object().at("question_id") == record.at("question_id");
      };
      const auto old = std::ranges::find_if(cards, same_question);
      Check(old != cards.end(), "missing QA reference predecessor");
      const auto& previous = old->as_object();
      Check(previous.at("content_revision") == record.at("previous_content_revision") &&
                previous.at("reference_ids") == record.at("previous_reference_ids") &&
                previous.at("public_id") == record.at("public_id"),
            "QA reference predecessor differs from reviewed history");
      Check(record.at("content_revision") != record.at("previous_content_revision") ||
                record.at("reference_ids") != record.at("previous_reference_ids"),
            "QA reference successor changes nothing");
      *old = boost::json::object{{"question_id", record.at("question_id")},
                                 {"public_id", record.at("public_id")},
                                 {"content_revision", record.at("content_revision")},
                                 {"reference_ids", record.at("reference_ids")},
                                 {"rationale", record.at("rationale")}};
    }
  };
  apply_qa("docs/reviews/references/2026-11-25-templates-qa-batch15.json", "2026-11-25", 8, 0);
  apply_qa("docs/reviews/references/2026-11-25-packs-sfinae-qa-batch16.json", "2026-11-25", 7, 2);
  apply_qa("docs/reviews/references/2026-11-25-concurrency-qa-batch17.json", "2026-11-25", 9, 0);
  apply_qa("docs/reviews/references/2026-11-26-audit-distinguishing.json", "2026-11-26", 12, 4);
  apply_qa("docs/reviews/references/2026-11-26-virtual-functions-qa-batch18.json", "2026-11-26", 12, 3);
  apply_qa("docs/reviews/references/2026-11-26-object-design-qa-batch19.json", "2026-11-26", 9, 1);
  apply_qa("docs/reviews/references/2026-11-26-static-polymorphism-qa-batch20.json", "2026-11-26", 8, 1);
  apply_qa("docs/reviews/references/2026-11-26-solid-qa-batch21.json", "2026-11-26", 7, 5, "Primary design sources");
  apply_qa("docs/reviews/references/2026-11-26-core-final-qa-batch22.json", "2026-11-26", 7, 0);
  const auto coverage_paths = CoverageReviewPaths("docs/reviews/references");
  Check(!coverage_paths.empty(), "missing coverage review history");
  for (const auto& path : coverage_paths) {
    std::ifstream coverage_input(path);
    Check(coverage_input.is_open(), "cannot open coverage review");
    const std::string coverage_text{std::istreambuf_iterator<char>(coverage_input), std::istreambuf_iterator<char>()};
    const auto coverage_review = boost::json::parse(coverage_text).as_object();
    const auto date = path.filename().string().substr(0, 10);
    CheckCoverageRejections(ledger, coverage_review, date);
    ApplyCoverageSupplement(ledger, coverage_review, date);
    auto replay = ledger;
    MustReject([&] { ApplyCoverageSupplement(replay, coverage_review, date); });
  }
  ValidateLedger(ledger, questions);

  // Only the intended MOVE-01 card receives each preparation article.
  const auto named_move = std::ranges::find(questions, "move_named_rvalue_reference_is_lvalue", &Question::id);
  const auto noexcept_move = std::ranges::find(questions, "move_if_noexcept_copy_fallback", &Question::id);
  Check(named_move != questions.end() && noexcept_move != questions.end(), "MOVE-01 cards missing");
  const auto named_help = ReferencesForQuestion(*named_move);
  const auto noexcept_help = ReferencesForQuestion(*noexcept_move);
  const bool correct_named_help = named_help.size() == 1 && named_help[0]->id == "move01.named_reference_category";
  const auto move_exception_id = "qa20261126.move_exception_trace";
  const bool correct_noexcept_help = noexcept_help.size() == 1 && noexcept_help[0]->id == move_exception_id;
  Check(correct_named_help && correct_noexcept_help, "MOVE-01 preparation missing or attached to wrong card");
  for (const auto& question : questions) {
    if (question.id == named_move->id || question.id == noexcept_move->id) {
      continue;
    }
    for (const auto* entry : ReferencesForQuestion(question)) {
      Check(entry->id != "move01.named_reference_category", "MOVE-01 named reference help leaked");
      Check(entry->id != "move01.noexcept_selection", "retired MOVE-01 noexcept help leaked");
      Check(entry->id != "qa20261126.move_exception_trace", "MOVE-01 noexcept help leaked");
    }
  }
  const auto forwarding = std::ranges::find(questions, "forwarding_reference_lvalue_deduction", &Question::id);
  Check(forwarding != questions.end(), "missing forwarding card");
  const auto introduction = ReferencesForQuestion(*forwarding);
  Check(introduction.size() == 1 && introduction.front()->id == "forwarding_reference_basics",
        "forwarding card has no specific before-answer introduction");
  for (const auto& question : questions) {
    if (question.skill_id == "templates.deduction" && question.id != forwarding->id) {
      const auto references = ReferencesForQuestion(question);
      Check(std::ranges::none_of(references,
                                 [](const auto* entry) { return entry->id == "forwarding_reference_basics"; }),
            "forwarding introduction leaked to a different deduction mechanism");
    }
  }

  std::size_t bound_cards = 0;
  for (const auto& question : questions) {
    const auto expected = ReferencesForQuestion(question);
    bound_cards += !expected.empty();
    auto changed = question;
    changed.tags = {"vector", "map", "lifetime", "invoke_result", "span", "fold_expression"};
    Check(ReferencesForQuestion(changed) == expected, "tag overlap changed reviewed reference selection");
    changed.content_revision = "not-reviewed";
    Check(ReferencesForQuestion(changed).empty(), "stale card inherited references");
    changed = question;
    changed.id = "unknown-" + question.id;
    Check(ReferencesForQuestion(changed).empty(), "an unknown card inherited references");
  }
  Check(bound_cards == ReferenceBindingCatalog().size(), "unused or duplicate compiled binding");

  for (const bool duplicate : {false, true}) {
    auto changed = ledger;
    auto& cards = changed.at("cards").as_array();
    if (duplicate) {
      cards.push_back(boost::json::value(cards.front()));
    } else {
      cards.pop_back();
    }
    MustReject([&] { ValidateLedger(changed, questions); });
  }
  for (const auto field : {"content_revision", "public_id", "question_id", "rationale"}) {
    auto changed = ledger;
    changed.at("cards").as_array().front().as_object()[field] = "";
    MustReject([&] { ValidateLedger(changed, questions); });
  }
  for (const auto replacement : {"vector_storage", "missing-reference"}) {
    auto changed = ledger;
    auto& cards = changed.at("cards").as_array();
    auto& slicing = std::ranges::find_if(cards, [](const auto& value) {
                      return value.as_object().at("question_id").as_string() == "oop_vector_base_slices_derived";
                    })->as_object();
    slicing["reference_ids"] = boost::json::array{replacement};
    MustReject([&] { ValidateLedger(changed, questions); });
  }
  auto stale_article = ledger;
  stale_article.at("references").as_array().front().as_object()["content_revision"] = "not-reviewed";
  MustReject([&] { ValidateLedger(stale_article, questions); });
  auto changed_entry = ReferenceCatalog().front();
  Check(changed_entry.source_kind == LearningSourceKind::kDesignPrinciple,
        "design reference fixture is no longer first");
  auto language = changed_entry;
  language.source_kind = LearningSourceKind::kCppStandard;
  Check(ReferenceContentRevision(changed_entry) != ReferenceContentRevision(language),
        "reference hash ignores its source domain");
  const auto design_url = changed_entry.sources.front();
  Check(IsLearningSource(design_url, LearningSourceKind::kDesignPrinciple) &&
            !IsLearningSource(design_url, LearningSourceKind::kCppStandard) &&
            !IsLearningSource("https://example.com/solid", LearningSourceKind::kDesignPrinciple) &&
            !IsLearningSource("https://blog.cleancoder.com.attacker.invalid/", LearningSourceKind::kDesignPrinciple),
        "primary source validation mixed subjects or accepted an arbitrary host");
  changed_entry.mechanism = "changed after review";
  Check(ReferenceContentRevision(changed_entry) != ReferenceContentRevision(ReferenceCatalog().front()),
        "article hash ignores explanatory text");

  auto stale_card = questions;
  const auto bindings = ReferenceBindingCatalog();
  const auto first_id = bindings.front().question_id;
  std::ranges::find(stale_card, first_id, &Question::id)->content_revision = "not-reviewed";
  MustReject([&] { ValidateReferenceCatalog(stale_card); });
  auto missing_card = questions;
  std::erase_if(missing_card, [first_id](const Question& question) { return question.id == first_id; });
  MustReject([&] { ValidateReferenceCatalog(missing_card); });
}
