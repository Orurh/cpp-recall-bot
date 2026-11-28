#include "learning/content_source.h"
#include "quiz/question_identity.h"

#include <boost/json.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

using Bank = std::unordered_map<std::string, boost::json::object>;
using ReviewDocuments = std::vector<std::pair<std::string, boost::json::object>>;
using History = std::unordered_map<std::string, std::vector<std::string>>;

void Check(bool condition, std::string_view message) {
  if (!condition)
    throw std::runtime_error(std::string(message));
}

boost::json::object ReadObject(const std::filesystem::path& path) {
  std::ifstream input(path);
  Check(input.is_open(), "cannot open content review fixture");
  const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  return boost::json::parse(text).as_object();
}

bool IsRevision(std::string_view value) {
  return value.size() == 64 &&
         std::ranges::all_of(value, [](char ch) { return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'); });
}

bool IsLegacyAssistedReview(std::string_view name) {
  return name == "2026-10-25-batch02-templates-and-sources.json" || name == "2026-10-25-batch03-oop-foundations.json" ||
         name == "2026-10-25-batch04-oop-completion.json" || name == "2026-10-25-batch05-remaining-60.json";
}

bool IsLegacySource(std::string_view url) {
  // Only the four historical assisted ledgers may use these earlier sources.
  return url.starts_with("https://eel.is/c++draft/") || url.starts_with("https://timsong-cpp.github.io/cppwp/n4659/") ||
         url.starts_with("https://timsong-cpp.github.io/cppwp/std23/") ||
         url.starts_with("https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#") ||
         url == "https://man7.org/linux/man-pages/man5/elf.5.html" ||
         url == "https://itanium-cxx-abi.github.io/cxx-abi/abi.html" ||
         url == "https://itanium-cxx-abi.github.io/cxx-abi/abi.html#mangling" ||
         url == "https://www3.cs.stonybrook.edu/~pramod.ganapathi/doc/algorithms/Algo-Sorting.pdf#page=3" ||
         url == "https://www.cs.cornell.edu/courses/cs2110/2026fa/lectures/lec07/" ||
         url == "https://www.cs.cornell.edu/courses/cs2110/2026fa/lectures/lec18/";
}

// A more precise clause citation can support a card citing the whole section.
// A section citation cannot replace an explicitly cited clause.
bool CoversCardSource(std::string_view reviewed, std::string_view card, LearningSourceKind kind) {
  if (reviewed == card)
    return true;
  if (kind != LearningSourceKind::kCppStandard || !IsLearningSource(card, kind) ||
      card.find('#') != std::string_view::npos)
    return false;
  const auto fragment = reviewed.find('#');
  return fragment != std::string_view::npos && fragment + 1 < reviewed.size() && reviewed.substr(0, fragment) == card;
}

ReviewDocuments LoadReviews(const std::filesystem::path& root) {
  std::vector<std::filesystem::path> paths;
  for (const auto& file : std::filesystem::directory_iterator(root)) {
    if (file.path().extension() != ".json")
      continue;
    Check(std::filesystem::is_regular_file(file.symlink_status()), "invalid review file type");
    paths.push_back(file.path());
  }
  std::ranges::sort(paths);
  ReviewDocuments documents;
  for (const auto& path : paths)
    documents.emplace_back(path.filename().string(), ReadObject(path));
  return documents;
}

// Integrity and provenance, not an automatic proof of technical correctness.
void ValidateHistory(const ReviewDocuments& documents, const Bank& bank) {
  Check(!documents.empty(), "missing content review history");
  History history;
  for (const auto& [name, document] : documents) {
    Check(document.at("schema_version").as_int64() == 1, "unsupported content review schema");
    const auto* subject = document.if_contains("review_subject");
    const bool design = subject != nullptr && subject->as_string() == "software_design";
    Check(subject == nullptr || subject->as_string() == "cpp_language" || design, "unknown content review subject");
    Check(document.at("standard_document").as_string() == (design ? "Primary design sources" : "N4950"),
          "review must identify sources for its subject");
    const auto source_kind = design ? LearningSourceKind::kDesignPrinciple : LearningSourceKind::kCppStandard;
    Check(!document.at("reviewed_at").as_string().empty(), "review date missing");
    const auto& reviewer = document.at("reviewer").as_object();
    Check(!reviewer.at("name").as_string().empty(), "reviewer missing");
    const auto mode = reviewer.at("mode").as_string();
    const bool legacy_assisted = IsLegacyAssistedReview(name) && mode == "assisted_review" && !design;
    Check(mode == "self_review" || mode == "independent_review" || legacy_assisted, "invalid review mode");
    Check(reviewer.at("independent").as_bool() == (mode == "independent_review"), "contradictory review independence");

    const auto& records = document.at("reviews").as_array();
    Check(!records.empty(), "empty content review ledger");
    const boost::json::object empty;
    const auto* replacement_map = document.if_contains("replaces_card_revisions");
    const auto& replacements = replacement_map == nullptr ? empty : replacement_map->as_object();
    std::unordered_set<std::string> seen;
    std::size_t consumed = 0;
    for (const auto& value : records) {
      const auto& record = value.as_object();
      const std::string id(record.at("question_id").as_string());
      Check(seen.insert(id).second, "duplicate card in content review ledger");
      const auto found = bank.find(id);
      Check(found != bank.end(), "reviewed card is no longer in the bank");
      const auto& question = found->second;
      for (const auto field : {"public_id", "skill_id", "question_family_id", "standard"})
        Check(record.at(field) == question.at(field), "review metadata does not match the card");
      const auto standard = record.at("standard").as_string();
      const bool cpp_standard = standard == "C++17" || standard == "C++20" || standard == "C++23";
      Check((design && standard == "Принципы проектирования") || (!design && cpp_standard),
            "design principle was confused with a rule of the C++ standard");
      Check(record.at("decision").as_string() == "accepted", "card still needs a review decision");
      Check(!record.at("rationale").as_string().empty(), "review decision needs a rationale");

      const std::string revision(record.at("content_revision").as_string());
      Check(IsRevision(revision), "invalid reviewed revision");
      auto& revisions = history[id];
      const auto* predecessor = replacements.if_contains(id);
      if (revisions.empty()) {
        Check(predecessor == nullptr, "replacement has no preceding review");
      } else {
        Check(predecessor != nullptr && predecessor->as_string() == revisions.back(), "review predecessor differs");
        Check(std::ranges::find(revisions, revision) == revisions.end(), "repeated reviewed revision");
        ++consumed;
      }
      revisions.push_back(revision);

      const auto& sources = record.at("sources").as_array();
      Check(!sources.empty(), "review must include sources");
      bool includes_card_source = false;
      for (const auto& source : sources) {
        const auto& url = source.as_string();
        const std::string_view address(url.data(), url.size());
        Check(IsLearningSource(address, source_kind) || (legacy_assisted && IsLegacySource(address)),
              "review source does not match its subject");
        const auto& card_source = question.at("source").as_string();
        const std::string_view card_address(card_source.data(), card_source.size());
        includes_card_source = includes_card_source || CoversCardSource(address, card_address, source_kind);
      }
      // Older revisions may have used a different source. The final accepted
      // record must cite the source of the actual card (except legacy assisted
      // ledgers, which predate that contract).
      const auto current = QuestionContentRevision(CanonicalQuestionJson(question));
      if (current == revision && !legacy_assisted)
        Check(includes_card_source, "card source missing from its review: " + id + " in " + name);
    }
    Check(consumed == replacements.size(), "unused review predecessor");
  }
  Check(history.size() == bank.size(), "content review history does not cover the bank");
  for (const auto& [id, question] : bank) {
    const auto current = QuestionContentRevision(CanonicalQuestionJson(question));
    Check(history.at(id).back() == current, "card changed: repeat the technical review of " + id);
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
  Check(rejected, "stale or incomplete review was silently accepted");
}

void CheckSourceCoverage() {
  constexpr auto kind = LearningSourceKind::kCppStandard;
  constexpr std::string_view section = "https://timsong-cpp.github.io/cppwp/n4950/sequence.reqmts";
  constexpr std::string_view clause = "https://timsong-cpp.github.io/cppwp/n4950/sequence.reqmts#48";
  Check(CoversCardSource(section, section, kind), "exact section citation rejected");
  Check(CoversCardSource(clause, section, kind), "more precise clause citation rejected");
  Check(!CoversCardSource(section, clause, kind), "section citation replaced an explicit clause");
  Check(!CoversCardSource("https://timsong-cpp.github.io/cppwp/n4950/sequence.reqmts#49", clause, kind),
        "different clause accepted");
  Check(!CoversCardSource("https://timsong-cpp.github.io/cppwp/n4950/sequence.reqmts.general#48", section, kind),
        "different section accepted");
  Check(!CoversCardSource("https://timsong-cpp.github.io/cppwp/n4950/sequence.reqmts#", section, kind),
        "empty clause accepted");
  Check(!CoversCardSource(clause, section, LearningSourceKind::kDesignPrinciple),
        "C++ clause compatibility applied to design source");
}

void CheckHistoryRejections(const ReviewDocuments& documents, const Bank& bank) {
  const std::string id = "aggregate_reference_paren_vs_brace";
  for (const auto field : {"text", "explanation", "code", "source"}) {
    auto changed = bank;
    changed.at(id)[field] = "changed after review";
    MustReject([&] { ValidateHistory(documents, changed); });
  }
  auto changed_key = bank;
  changed_key.at(id).at("task").as_object()["correct_option_id"] = "changed";
  MustReject([&] { ValidateHistory(documents, changed_key); });

  const auto strict =
      std::ranges::find_if(documents, [](const auto& item) { return item.first == "2026-10-25-high-risk.json"; });
  Check(strict != documents.end(), "missing high-risk review fixture");
  const auto strict_index = static_cast<std::size_t>(std::distance(documents.begin(), strict));
  const auto reject_record = [&](auto change) {
    auto candidate = documents;
    auto& record = candidate.at(strict_index).second.at("reviews").as_array().front().as_object();
    change(record);
    MustReject([&] { ValidateHistory(candidate, bank); });
  };
  for (const auto field : {"public_id", "skill_id", "question_family_id", "standard", "decision", "content_revision"})
    reject_record([&](auto& record) { record[field] = "changed"; });
  reject_record([](auto& record) { record["sources"] = boost::json::array{}; });
  reject_record([](auto& record) { record["sources"] = boost::json::array{"https://example.com/unreviewed"}; });

  auto duplicate = documents;
  auto& records = duplicate.at(strict_index).second.at("reviews").as_array();
  records.push_back(boost::json::value(records.front()));
  MustReject([&] { ValidateHistory(duplicate, bank); });

  auto wrong_subject = documents;
  wrong_subject.at(strict_index).second["review_subject"] = "software_design";
  MustReject([&] { ValidateHistory(wrong_subject, bank); });
  const auto design =
      std::ranges::find_if(documents, [](const auto& item) { return item.first == "2026-10-27-solid.json"; });
  Check(design != documents.end(), "missing design review fixture");
  const auto design_index = static_cast<std::size_t>(std::distance(documents.begin(), design));
  auto wrong_design_source = documents;
  wrong_design_source.at(design_index).second.at("reviews").as_array().front().as_object()["sources"] =
      boost::json::array{"https://timsong-cpp.github.io/cppwp/n4950/basic.life"};
  MustReject([&] { ValidateHistory(wrong_design_source, bank); });
  auto false_independent = documents;
  false_independent.at(strict_index).second.at("reviewer").as_object()["independent"] = true;
  MustReject([&] { ValidateHistory(false_independent, bank); });
  auto fake_legacy = documents;
  fake_legacy.at(strict_index).second.at("reviewer").as_object()["mode"] = "assisted_review";
  MustReject([&] { ValidateHistory(fake_legacy, bank); });

  const auto successor = std::ranges::find_if(documents, [](const auto& item) {
    const auto* previous = item.second.if_contains("replaces_card_revisions");
    return previous != nullptr && !previous->as_object().empty();
  });
  Check(successor != documents.end(), "missing successor review fixture");
  const auto successor_index = static_cast<std::size_t>(std::distance(documents.begin(), successor));
  auto stale = documents;
  auto& predecessors = stale.at(successor_index).second.at("replaces_card_revisions").as_object();
  predecessors.begin()->value() = std::string(64, '0');
  MustReject([&] { ValidateHistory(stale, bank); });
  auto unused = documents;
  unused.at(successor_index).second.at("replaces_card_revisions").as_object()["unknown-card"] = std::string(64, '0');
  MustReject([&] { ValidateHistory(unused, bank); });
  auto repeated = documents;
  const auto copy = repeated.at(successor_index);
  repeated.insert(repeated.begin() + static_cast<std::ptrdiff_t>(successor_index + 1), copy);
  MustReject([&] { ValidateHistory(repeated, bank); });
  auto missing = documents;
  missing.erase(missing.begin() + static_cast<std::ptrdiff_t>(successor_index));
  MustReject([&] { ValidateHistory(missing, bank); });
}

}  // namespace

void CheckContentReviews() {
  Bank bank;
  for (const auto& file : std::filesystem::recursive_directory_iterator("content/questions")) {
    if (!file.is_regular_file() || file.path().extension() != ".json")
      continue;
    auto question = ReadObject(file.path());
    const std::string id(question.at("id").as_string());
    Check(bank.emplace(id, std::move(question)).second, "duplicate question id in review fixture");
  }
  const auto documents = LoadReviews("docs/reviews/content");
  CheckSourceCoverage();
  ValidateHistory(documents, bank);
  CheckHistoryRejections(documents, bank);
  std::cout << "content review history: " << bank.size() << '/' << bank.size()
            << " (integrity only, not independent editorial acceptance)\n";
}
