#include "learning/reference_catalog.h"
#include "quiz/question.h"
#include "quiz/question_identity.h"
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
#include <utility>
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

std::string ReadReviewBytes(const std::filesystem::path& path) {
  Check(std::filesystem::is_regular_file(std::filesystem::symlink_status(path)), "invalid review file type");
  std::ifstream input(path, std::ios::binary);
  Check(input.is_open(), "cannot open reference review");
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

bool IsReviewedSha(std::string_view value) {
  return value.size() == 64 &&
         std::ranges::all_of(value, [](char ch) { return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'); });
}

void ApplyReferenceSupplement(boost::json::object& ledger, const boost::json::object& supplement,
                              const std::string& filename, bool historical) {
  const auto& reviewer = supplement.at("reviewer").as_object();
  const auto standard = supplement.at("standard_document").as_string();
  const bool design = standard == "Primary design sources";
  Check(supplement.at("schema_version") == 1 && supplement.at("reviewed_at").as_string() == filename.substr(0, 10) &&
            (standard == "N4950" || design) && reviewer.at("mode") == "self_review" &&
            !reviewer.at("independent").as_bool() && !reviewer.at("name").as_string().empty(),
        "invalid reference review provenance: " + filename);
  Check(!supplement.at("scope").as_string().empty() && !supplement.at("cards").as_array().empty(),
        "empty reference review: " + filename);
  auto& articles = ledger.at("references").as_array();
  auto& cards = ledger.at("cards").as_array();
  std::unordered_set<std::string> new_articles;
  for (const auto& entry : supplement.at("references").as_array()) {
    const auto& article = entry.as_object();
    const auto& id = article.at("id");
    Check(std::ranges::none_of(articles, [&](const auto& old) { return old.as_object().at("id") == id; }),
          "supplement rewrote a historical article");
    const auto* kind = article.if_contains("source_kind");
    Check((kind != nullptr) == design && (!kind || kind->as_string() == "design_principle"),
          "reference review mixes source subjects");
    Check(IsReviewedSha(article.at("content_revision").as_string()), "invalid article revision");
    new_articles.emplace(id.as_string());
    articles.push_back(entry);
  }

  // Only the frozen CONTENT-02 transition predates per-card predecessor fields.
  const auto* replacement_map = supplement.if_contains("replaces_card_revisions");
  Check(!replacement_map || (historical && filename == "2026-11-23-content02-containers.json"),
        "legacy reference predecessor map outside frozen history");
  std::size_t consumed = 0;
  std::unordered_set<std::string> seen;
  for (const auto& entry : supplement.at("cards").as_array()) {
    const auto& record = entry.as_object();
    const std::string id(record.at("question_id").as_string());
    Check(seen.insert(id).second, "duplicate reference review card: " + id);
    Check(IsReviewedSha(record.at("content_revision").as_string()) && !record.at("rationale").as_string().empty(),
          "invalid reference review record: " + id);
    const auto old = std::ranges::find_if(
        cards, [&](const auto& item) { return item.as_object().at("question_id") == record.at("question_id"); });
    const auto* previous_revision = record.if_contains("previous_content_revision");
    const auto* previous_refs = record.if_contains("previous_reference_ids");
    const auto* legacy_revision = replacement_map ? replacement_map->as_object().if_contains(id) : nullptr;
    if (old == cards.end()) {
      Check(!previous_revision && !previous_refs && !legacy_revision, "missing reference predecessor: " + id);
    } else {
      const auto& previous = old->as_object();
      Check(previous.at("public_id") == record.at("public_id"), "reference review changed public ID: " + id);
      if (legacy_revision) {
        Check(!previous_revision && !previous_refs && previous.at("content_revision") == *legacy_revision,
              "invalid historical reference predecessor: " + id);
        ++consumed;
      } else if (historical && filename == "2026-11-24-containers-preparation.json") {
        Check(!previous_revision && previous_refs && previous_refs->as_array().empty() &&
                  previous.at("reference_ids") == *previous_refs &&
                  previous.at("content_revision") == record.at("content_revision") &&
                  !record.at("reference_ids").as_array().empty(),
              "invalid historical preparation predecessor: " + id);
      } else {
        Check(previous_revision && previous_refs && previous.at("content_revision") == *previous_revision &&
                  previous.at("reference_ids") == *previous_refs,
              "reference predecessor differs from history: " + id);
        Check(historical || record.at("content_revision") != *previous_revision ||
                  record.at("reference_ids") != *previous_refs,
              "reference successor changes nothing: " + id);
      }
    }

    std::unordered_set<std::string> selected;
    for (const auto& reference : record.at("reference_ids").as_array()) {
      const std::string reference_id(reference.as_string());
      Check(selected.insert(reference_id).second &&
                std::ranges::any_of(articles,
                                    [&](const auto& article) { return article.as_object().at("id") == reference; }),
            "unknown or duplicate reference selection: " + id);
      new_articles.erase(reference_id);
    }
    boost::json::object current{{"question_id", record.at("question_id")},
                                {"public_id", record.at("public_id")},
                                {"content_revision", record.at("content_revision")},
                                {"reference_ids", record.at("reference_ids")},
                                {"rationale", record.at("rationale")}};
    if (old == cards.end()) {
      cards.push_back(std::move(current));
    } else {
      *old = std::move(current);
    }
  }
  Check(!replacement_map || consumed == replacement_map->as_object().size(), "unused legacy predecessor declaration");
  Check(historical || new_articles.empty(), "supplement contains unused new articles");
}

void CheckReferenceSupplementRejections(const boost::json::object& ledger, const boost::json::object& supplement,
                                        const std::string& filename) {
  // Exercise the strict future format with an actual historical successor.
  auto accepted = ledger;
  ApplyReferenceSupplement(accepted, supplement, filename, false);
  MustReject([&] { ApplyReferenceSupplement(accepted, supplement, filename, false); });

  const auto reject = [&](auto change) {
    auto candidate = ledger;
    auto invalid = supplement;
    change(invalid);
    MustReject([&] { ApplyReferenceSupplement(candidate, invalid, filename, false); });
  };
  reject([](auto& invalid) { invalid.at("reviewer").as_object()["independent"] = true; });
  reject(
      [](auto& invalid) { invalid.at("cards").as_array().front().as_object()["previous_content_revision"] = "stale"; });
  reject([](auto& invalid) {
    auto& record = invalid.at("cards").as_array().front().as_object();
    record.erase("previous_reference_ids");
  });
  reject([](auto& invalid) {
    auto& record = invalid.at("cards").as_array().front().as_object();
    record["reference_ids"] = boost::json::array{"missing-reference"};
  });
  reject([](auto& invalid) {
    auto& record = invalid.at("cards").as_array().front().as_object();
    record["content_revision"] = record.at("previous_content_revision");
    record["reference_ids"] = record.at("previous_reference_ids");
  });
  reject([](auto& invalid) {
    auto& records = invalid.at("cards").as_array();
    records.push_back(boost::json::value(records.front()));
  });
}

bool IsCoverageReview(const std::string& filename) {
  if (filename.find("-help-coverage") == std::string::npos)
    return false;
  const std::regex pattern(R"([0-9]{4}-[0-9]{2}-[0-9]{2}-help-coverage[0-9]{2}\.json)");
  Check(std::regex_match(filename, pattern), "invalid coverage review filename");
  return true;
}

void ApplyReviewedFile(boost::json::object& ledger, const boost::json::object& review, const std::string& filename,
                       bool historical) {
  if (IsCoverageReview(filename)) {
    const auto date = filename.substr(0, 10);
    CheckCoverageRejections(ledger, review, date);
    ApplyCoverageSupplement(ledger, review, date);
    auto replay = ledger;
    MustReject([&] { ApplyCoverageSupplement(replay, review, date); });
  } else {
    ApplyReferenceSupplement(ledger, review, filename, historical);
  }
}

boost::json::object ReplayReferenceHistory() {
  const std::filesystem::path root("docs/reviews/references");
  const auto manifest = boost::json::parse(ReadReviewBytes("tests/fixtures/reference_review_history.json")).as_object();
  const auto& frozen = manifest.at("reviews").as_array();
  Check(manifest.at("schema_version") == 1 && frozen.size() == 29, "invalid frozen reference review history");
  const std::regex pattern(R"([0-9]{4}-[0-9]{2}-[0-9]{2}-[a-z0-9-]+\.json)");
  std::unordered_set<std::string> seen;
  boost::json::object ledger;
  std::string last;
  for (const auto& entry : frozen) {
    const auto& record = entry.as_object();
    const std::string filename(record.at("file").as_string());
    Check(std::regex_match(filename, pattern) && seen.insert(filename).second, "invalid historical review filename");
    const auto bytes = ReadReviewBytes(root / filename);
    Check(QuestionContentRevision(bytes) == record.at("sha256").as_string(), "historical review changed: " + filename);
    const auto document = boost::json::parse(bytes).as_object();
    if (ledger.empty()) {
      Check(filename == "2026-10-26-bindings.json", "missing initial reference matrix");
      ledger = document;
    } else {
      if (filename == "2026-11-24-quality-fixes.json")
        CheckReferenceSupplementRejections(ledger, document, filename);
      ApplyReviewedFile(ledger, document, filename, true);
    }
    last = filename;
  }

  std::vector<std::filesystem::path> additions;
  for (const auto& entry : std::filesystem::directory_iterator(root)) {
    const auto filename = entry.path().filename().string();
    if (entry.path().extension() != ".json" || seen.contains(filename))
      continue;
    Check(std::regex_match(filename, pattern) && filename > last, "new review precedes frozen history: " + filename);
    additions.push_back(entry.path());
  }
  std::ranges::sort(additions);
  for (const auto& path : additions) {
    const auto document = boost::json::parse(ReadReviewBytes(path)).as_object();
    ApplyReviewedFile(ledger, document, path.filename().string(), false);
  }
  return ledger;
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
  const auto ledger = ReplayReferenceHistory();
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
