#include "session_snapshot.h"
#include "learning/delayed_practice.h"
#include "miniapp/shared_challenge.h"

#include "app/training_mode.h"
#include "learning/adaptive_level.h"
#include "learning/learning_queue.h"
#include "learning/learning_route_catalog.h"
#include "learning/review_state.h"
#include "quiz/matching_round.h"
#include "quiz/question.h"
#include "quiz/question_bank.h"
#include "quiz/session.h"
#include "storage/question_loader.h"

#include <boost/json.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace {

constexpr std::size_t kMaximumSnapshotItems = 1'000;

std::string CopyString(const boost::json::string& value) {
  return {value.data(), value.size()};
}

const boost::json::value& RequireValue(const boost::json::object& object, std::string_view key) {
  const auto* value = object.if_contains(key);
  if (value == nullptr) {
    throw std::invalid_argument("session snapshot field is missing: " + std::string(key));
  }
  return *value;
}

const boost::json::object& RequireObject(const boost::json::object& object, std::string_view key) {
  const auto& value = RequireValue(object, key);
  if (!value.is_object()) {
    throw std::invalid_argument("session snapshot field must be an object: " + std::string(key));
  }
  return value.as_object();
}

const boost::json::array& RequireArray(const boost::json::object& object, std::string_view key,
                                       std::size_t maximum = kMaximumSnapshotItems) {
  const auto& value = RequireValue(object, key);
  if (!value.is_array() || value.as_array().size() > maximum) {
    throw std::invalid_argument("session snapshot field must be a bounded array: " + std::string(key));
  }
  return value.as_array();
}

std::string RequireString(const boost::json::object& object, std::string_view key, std::size_t maximum = 4096) {
  const auto& value = RequireValue(object, key);
  if (!value.is_string()) {
    throw std::invalid_argument("session snapshot field must be a string: " + std::string(key));
  }
  auto result = CopyString(value.as_string());
  if (result.empty() || result.size() > maximum) {
    throw std::invalid_argument("session snapshot string has invalid length: " + std::string(key));
  }
  return result;
}

std::int64_t RequireInt64(const boost::json::object& object, std::string_view key) {
  const auto& value = RequireValue(object, key);
  if (value.is_int64()) {
    return value.as_int64();
  }
  if (value.is_uint64() && value.as_uint64() <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
    return static_cast<std::int64_t>(value.as_uint64());
  }
  throw std::invalid_argument("session snapshot field must be an integer: " + std::string(key));
}

std::size_t RequireSize(const boost::json::object& object, std::string_view key,
                        std::size_t maximum = kMaximumSnapshotItems) {
  const auto value = RequireInt64(object, key);
  if (value < 0 || static_cast<std::uint64_t>(value) > maximum) {
    throw std::invalid_argument("session snapshot size is outside its allowed range: " + std::string(key));
  }
  return static_cast<std::size_t>(value);
}

int RequireInt(const boost::json::object& object, std::string_view key, int minimum, int maximum) {
  const auto value = RequireInt64(object, key);
  if (value < minimum || value > maximum) {
    throw std::invalid_argument("session snapshot integer is outside its allowed range: " + std::string(key));
  }
  return static_cast<int>(value);
}

bool RequireBool(const boost::json::object& object, std::string_view key) {
  const auto& value = RequireValue(object, key);
  if (!value.is_bool()) {
    throw std::invalid_argument("session snapshot field must be a boolean: " + std::string(key));
  }
  return value.as_bool();
}

boost::json::array StringsToJson(const std::vector<std::string>& values) {
  boost::json::array result;
  result.reserve(values.size());
  for (const auto& value : values) {
    result.emplace_back(value);
  }
  return result;
}

std::vector<std::string> ParseStrings(const boost::json::array& values, std::string_view field,
                                      bool allow_empty = true) {
  std::vector<std::string> result;
  std::unordered_set<std::string> unique;
  result.reserve(values.size());
  for (const auto& value : values) {
    if (!value.is_string()) {
      throw std::invalid_argument("session snapshot array must contain strings: " + std::string(field));
    }
    auto item = CopyString(value.as_string());
    if (item.empty() || item.size() > 256 || !unique.insert(item).second) {
      throw std::invalid_argument("session snapshot contains an invalid or duplicate value: " + std::string(field));
    }
    result.push_back(std::move(item));
  }
  if (!allow_empty && result.empty()) {
    throw std::invalid_argument("session snapshot array must not be empty: " + std::string(field));
  }
  return result;
}

std::string_view TrainingModeName(TrainingContentMode mode) {
  switch (mode) {
    case TrainingContentMode::kTheory:
      return "theory";
    case TrainingContentMode::kApi:
      return "api";
    case TrainingContentMode::kCode:
      return "code";
    case TrainingContentMode::kMatching:
      return "matching";
    case TrainingContentMode::kWriteCode:
      return "write_code";
    case TrainingContentMode::kReviewCode:
      return "review_code";
  }
  throw std::logic_error("unknown training mode");
}

TrainingContentMode ParseTrainingMode(std::string_view mode) {
  if (mode == "theory")
    return TrainingContentMode::kTheory;
  if (mode == "api")
    return TrainingContentMode::kApi;
  if (mode == "code")
    return TrainingContentMode::kCode;
  if (mode == "matching")
    return TrainingContentMode::kMatching;
  if (mode == "write_code")
    return TrainingContentMode::kWriteCode;
  if (mode == "review_code")
    return TrainingContentMode::kReviewCode;
  throw std::invalid_argument("session snapshot contains an unknown training mode");
}

std::string_view QuestionKindName(QuestionKind kind) {
  switch (kind) {
    case QuestionKind::kTheory:
      return "theory";
    case QuestionKind::kApiKnowledge:
      return "api_knowledge";
    case QuestionKind::kCodeReading:
      return "code_reading";
    case QuestionKind::kDebugging:
      return "debugging";
    case QuestionKind::kImplementation:
      return "implementation";
  }
  throw std::logic_error("unknown question kind");
}

QuestionKind ParseQuestionKind(std::string_view kind) {
  if (kind == "theory")
    return QuestionKind::kTheory;
  if (kind == "api_knowledge")
    return QuestionKind::kApiKnowledge;
  if (kind == "code_reading")
    return QuestionKind::kCodeReading;
  if (kind == "debugging")
    return QuestionKind::kDebugging;
  if (kind == "implementation")
    return QuestionKind::kImplementation;
  throw std::invalid_argument("session snapshot contains an unknown question kind");
}

boost::json::object AdaptiveStateToJson(const AdaptiveLevelState& state) {
  return {{"level", state.level}, {"evidence", state.evidence}, {"promotion", AdaptivePromotionToJson(state)}};
}

AdaptiveLevelState ParseAdaptiveState(const boost::json::object& object) {
  AdaptiveLevelState state{
      .level = RequireInt(object, "level", 1, 10),
      .evidence = RequireInt(object, "evidence", -3, 3),
  };
  if (object.if_contains("promotion"))
    state.promotion = ParseAdaptivePromotion(RequireObject(object, "promotion"), state.level);
  ValidateAdaptiveLevelState(state);
  return state;
}

boost::json::object SelectionToJson(const QuestionSelection& selection) {
  boost::json::array kinds;
  kinds.reserve(selection.kinds.size());
  for (const auto kind : selection.kinds) {
    kinds.emplace_back(QuestionKindName(kind));
  }
  return {
      {"topics", StringsToJson(selection.topics)},
      {"skill_ids", StringsToJson(selection.skill_ids)},
      {"kinds", std::move(kinds)},
      {"matching_only", selection.matching_only},
      {"min_level", selection.min_level},
      {"max_level", selection.max_level},
      {"preferred_question_ids", StringsToJson(selection.preferred_question_ids)},
      {"subject_id", selection.subject_id},
  };
}

QuestionSelection ParseSelection(const boost::json::object& object) {
  QuestionSelection selection{
      .topics = ParseStrings(RequireArray(object, "topics"), "topics"),
      .skill_ids = ParseStrings(RequireArray(object, "skill_ids"), "skill_ids"),
      .kinds = {},
      .matching_only = RequireBool(object, "matching_only"),
      .min_level = RequireInt(object, "min_level", 1, 10),
      .max_level = RequireInt(object, "max_level", 1, 10),
      .preferred_question_ids = ParseStrings(RequireArray(object, "preferred_question_ids"), "preferred_question_ids"),
  };
  if (object.contains("subject_id")) {
    selection.subject_id = RequireString(object, "subject_id", 64);
    if (!IsKnownSubjectId(selection.subject_id))
      throw std::invalid_argument("unknown session subject");
  }
  if (selection.min_level > selection.max_level) {
    throw std::invalid_argument("session snapshot has an inverted question level range");
  }
  for (const auto& value : RequireArray(object, "kinds")) {
    if (!value.is_string()) {
      throw std::invalid_argument("session snapshot question kind must be a string");
    }
    const auto kind = ParseQuestionKind(CopyString(value.as_string()));
    if (std::ranges::find(selection.kinds, kind) != selection.kinds.end()) {
      throw std::invalid_argument("session snapshot contains a duplicate question kind");
    }
    selection.kinds.push_back(kind);
  }
  return selection;
}

boost::json::object QuizToJson(const MiniAppSessionState& session) {
  const auto& quiz = session.quiz;
  const auto serialize_queue = [](const auto& entries) {
    boost::json::array result;
    result.reserve(entries.size());
    for (const auto& entry : entries) {
      result.emplace_back(boost::json::object{{"question_id", entry.question_id}, {"attempts", entry.attempts}});
    }
    return result;
  };

  boost::json::array topic_states;
  topic_states.reserve(quiz.topic_states.size());
  for (const auto& [topic, state] : quiz.topic_states) {
    topic_states.emplace_back(boost::json::object{
        {"topic", topic},
        {"state", AdaptiveStateToJson(state)},
    });
  }

  // Only session-owned questions need their original review classification.
  // Unplanned refill candidates are loaded from storage when actually needed.
  auto retained = quiz.queue.ScheduledQuestionIds();
  retained.insert(retained.end(), quiz.completed_question_ids.begin(), quiz.completed_question_ids.end());
  for (const auto& entry : quiz.training_plan.questions)
    retained.push_back(entry.question_id);
  if (session.last_question_id)
    retained.push_back(*session.last_question_id);
  std::ranges::sort(retained);
  retained.erase(std::unique(retained.begin(), retained.end()), retained.end());
  boost::json::array review_states;
  review_states.reserve(retained.size());
  for (const auto& question_id : retained) {
    const auto found = quiz.review_states.find(question_id);
    if (found == quiz.review_states.end())
      continue;
    const auto& state = found->second;
    review_states.emplace_back(boost::json::object{
        {"question_id", question_id},
        {"due", state.due},
        {"stage", state.stage},
        {"seconds_until_due", state.seconds_until_due},
        {"correct_count", state.correct_count},
        {"failed_count", state.failed_count},
    });
  }

  boost::json::array plan_questions;
  for (const auto& entry : quiz.training_plan.questions) {
    plan_questions.emplace_back(boost::json::object{{"question_id", entry.question_id},
                                                    {"purpose", TrainingQuestionPurposeName(entry.purpose)}});
  }

  boost::json::object result{
      {"primary_queue", serialize_queue(quiz.queue.PrimaryPending())},
      {"repair_queue", serialize_queue(quiz.queue.RepairPending())},
      {"selection", SelectionToJson(quiz.selection)},
      {"completed_question_ids", StringsToJson(quiz.completed_question_ids)},
      {"topic_states", std::move(topic_states)},
      {"review_states", std::move(review_states)},
      {"session_goal", quiz.session_goal},
      {"total_attempts", quiz.total_attempts},
      {"correct_attempts", quiz.correct_attempts},
      {"mastered_questions", quiz.mastered_questions},
      {"first_try_correct", quiz.first_try_correct},
      {"current_streak", quiz.current_streak},
      {"best_streak", quiz.best_streak},
      {"initial_level", quiz.initial_level},
      {"adaptive_state", AdaptiveStateToJson(quiz.adaptive_state)},
      {"answered", quiz.answered},
      {"training_plan", boost::json::object{{"questions", std::move(plan_questions)},
                                            {"new_question_target", quiz.training_plan.new_question_target}}},
  };
  if (quiz.generated_vector) {
    result["generated_vector"] =
        boost::json::object{{"generator", kVectorSizeGenerator},
                            {"seed", std::to_string(quiz.generated_vector->seed)},
                            {"content", boost::json::parse(quiz.generated_vector->question.content_snapshot_json)}};
  }
  return result;
}

// Only completed history may refer to a removed card. A live foreign card
// must still be rejected, and unknown pending cards must never be restored.
bool IsRetiredCompletion(const QuizSession& quiz, const QuestionBank& questions, std::string_view id) {
  return questions.Find(id) == nullptr &&
         std::ranges::find(quiz.completed_question_ids, id) != quiz.completed_question_ids.end();
}

void ValidateHistoricalQuestion(const QuizSession& quiz, const QuestionBank& questions, std::string_view id) {
  if (IsRetiredCompletion(quiz, questions, id))
    return;
  if (questions.Get(id).subject_id != quiz.selection.subject_id)
    throw std::invalid_argument("historical question belongs to another subject");
}

QuizSession ParseQuiz(const boost::json::object& object, const QuestionBank& questions) {
  const auto parse_queue = [&object, &questions](std::string_view field) {
    std::vector<LearningQueue::Entry> result;
    result.reserve(RequireArray(object, field).size());
    for (const auto& value : RequireArray(object, field)) {
      if (!value.is_object()) {
        throw std::invalid_argument("session snapshot queue entry must be an object");
      }
      const auto& entry = value.as_object();
      auto question_id = RequireString(entry, "question_id", 256);
      static_cast<void>(questions.Get(question_id));
      result.push_back({
          .question_id = std::move(question_id),
          .attempts = RequireSize(entry, "attempts", 1'000),
      });
    }
    return result;
  };
  auto primary_queue = parse_queue("primary_queue");
  auto repair_queue = parse_queue("repair_queue");

  std::unordered_map<std::string, AdaptiveLevelState> topic_states;
  for (const auto& value : RequireArray(object, "topic_states")) {
    if (!value.is_object()) {
      throw std::invalid_argument("session snapshot topic state must be an object");
    }
    const auto& item = value.as_object();
    if (!topic_states.emplace(RequireString(item, "topic", 256), ParseAdaptiveState(RequireObject(item, "state")))
             .second) {
      throw std::invalid_argument("session snapshot contains a duplicate topic state");
    }
  }

  std::unordered_map<std::string, QuestionReviewState> review_states;
  // Existing v2 snapshots stored the complete history. Allow bounded legacy
  // arrays above 1,000; new writes contain only session-owned entries.
  for (const auto& value : RequireArray(object, "review_states", 10'000)) {
    if (!value.is_object()) {
      throw std::invalid_argument("session snapshot review state must be an object");
    }
    const auto& item = value.as_object();
    QuestionReviewState state{
        .due = RequireBool(item, "due"),
        .stage = RequireInt(item, "stage", 0, 5),
        .seconds_until_due = RequireInt64(item, "seconds_until_due"),
        .correct_count = RequireInt64(item, "correct_count"),
        .failed_count = RequireInt64(item, "failed_count"),
    };
    if (state.correct_count < 0 || state.failed_count < 0) {
      throw std::invalid_argument("session snapshot review counters must not be negative");
    }
    if (!review_states.emplace(RequireString(item, "question_id", 256), state).second) {
      throw std::invalid_argument("session snapshot contains a duplicate review state");
    }
  }

  QuizSession result{
      .queue = LearningQueue(std::move(primary_queue), std::move(repair_queue), LearningQueue::RestoreStateTag{}),
      .selection = ParseSelection(RequireObject(object, "selection")),
      .completed_question_ids = ParseStrings(RequireArray(object, "completed_question_ids"), "completed_question_ids"),
      .topic_states = std::move(topic_states),
      .review_states = std::move(review_states),
      .session_goal = RequireSize(object, "session_goal", 100),
      .total_attempts = RequireSize(object, "total_attempts", 10'000),
      .correct_attempts = RequireSize(object, "correct_attempts", 10'000),
      .mastered_questions = RequireSize(object, "mastered_questions", 10'000),
      .first_try_correct = RequireSize(object, "first_try_correct", 10'000),
      .current_streak = RequireSize(object, "current_streak", 10'000),
      .best_streak = RequireSize(object, "best_streak", 10'000),
      .initial_level = RequireInt(object, "initial_level", 1, 10),
      .adaptive_state = ParseAdaptiveState(RequireObject(object, "adaptive_state")),
      .answered = RequireBool(object, "answered"),
  };
  // Optional addition to v2: existing active sessions keep their old queue and
  // refill policy. A new plan is never silently created during restoration.
  if (object.if_contains("training_plan") != nullptr) {
    const auto& plan = RequireObject(object, "training_plan");
    result.training_plan.new_question_target = RequireSize(plan, "new_question_target", 10);
    std::unordered_set<std::string> planned_ids;
    const auto available = questions.Select(result.selection);
    for (const auto& value : RequireArray(plan, "questions")) {
      if (!value.is_object()) {
        throw std::invalid_argument("training plan entry must be an object");
      }
      const auto& entry = value.as_object();
      const auto id = RequireString(entry, "question_id", 256);
      const auto name = RequireString(entry, "purpose", 32);
      std::optional<TrainingQuestionPurpose> purpose;
      for (const auto candidate : {TrainingQuestionPurpose::kNewMaterial, TrainingQuestionPurpose::kDueReview,
                                   TrainingQuestionPurpose::kFamiliarVariant, TrainingQuestionPurpose::kEarlyReview}) {
        if (name == TrainingQuestionPurposeName(candidate)) {
          purpose = candidate;
        }
      }
      const bool available_or_retired =
          std::ranges::find(available, id) != available.end() || IsRetiredCompletion(result, questions, id);
      if (!purpose || !planned_ids.insert(id).second || !available_or_retired) {
        throw std::invalid_argument("invalid, duplicate or unavailable training plan question");
      }
      result.training_plan.questions.push_back({id, *purpose});
    }
    if (!planned_ids.empty()) {
      if (planned_ids.size() != result.session_goal || planned_ids.size() > 10) {
        throw std::invalid_argument("training plan size does not match session goal");
      }
      for (const auto& id : result.queue.ScheduledQuestionIds()) {
        if (!planned_ids.contains(id)) {
          throw std::invalid_argument("scheduled question is missing from training plan");
        }
      }
      for (const auto& id : result.completed_question_ids) {
        if (!planned_ids.contains(id)) {
          throw std::invalid_argument("completed question is missing from training plan");
        }
      }
    }
  }
  for (const auto& id : result.queue.ScheduledQuestionIds()) {
    if (questions.Get(id).subject_id != result.selection.subject_id)
      throw std::invalid_argument("session queue contains a question from another subject");
  }
  for (const auto& id : result.completed_question_ids)
    ValidateHistoricalQuestion(result, questions, id);
  if (object.if_contains("generated_vector")) {
    if (result.selection.subject_id != kCppSubjectId)
      throw std::invalid_argument("generated vector requires C++ subject");
    const auto& generated = RequireObject(object, "generated_vector");
    const auto seed_text = RequireString(generated, "seed", 20);
    std::uint64_t seed = 0;
    const auto [end, error] = std::from_chars(seed_text.data(), seed_text.data() + seed_text.size(), seed);
    if (RequireString(generated, "generator", 64) != kVectorSizeGenerator || error != std::errc{} ||
        end != seed_text.data() + seed_text.size() || std::to_string(seed) != seed_text)
      throw std::invalid_argument("unsupported generated vector descriptor");
    const auto saved = ParseQuestionContent(boost::json::serialize(RequireObject(generated, "content")));
    const auto& base = questions.Get(kVectorSizeBaseQuestion);
    if (saved.id != base.id || saved.public_id != base.public_id || saved.skill_id != base.skill_id ||
        saved.topic != base.topic || saved.question_family_id != base.question_family_id ||
        saved.evidence_type != base.evidence_type || saved.transfer != base.transfer || saved.level != base.level ||
        result.session_goal != 1 || result.training_plan.questions.size() != 1 ||
        result.training_plan.questions.front().question_id != base.id)
      throw std::invalid_argument("generated vector identity does not match its family/session");
    const auto regenerated = GenerateVectorSizeQuestion(saved, seed);
    if (regenerated.content_snapshot_json != saved.content_snapshot_json)
      throw std::invalid_argument("generated vector content does not match its descriptor");
    result.generated_vector = GeneratedVectorQuestion{seed, saved};
  }
  return result;
}

boost::json::object MatchingToJson(const MatchingRound& round) {
  const auto state = round.State();
  boost::json::array left_order;
  boost::json::array right_order;
  boost::json::array matched;
  left_order.reserve(state.left_order.size());
  right_order.reserve(state.right_order.size());
  matched.reserve(state.matched.size());
  for (const auto index : state.left_order)
    left_order.emplace_back(index);
  for (const auto index : state.right_order)
    right_order.emplace_back(index);
  for (const auto value : state.matched)
    matched.emplace_back(value);

  return {
      {"left_order", std::move(left_order)},
      {"right_order", std::move(right_order)},
      {"matched", std::move(matched)},
      {"selected_left", state.selected_left ? boost::json::value(*state.selected_left) : boost::json::value(nullptr)},
      {"selected_right",
       state.selected_right ? boost::json::value(*state.selected_right) : boost::json::value(nullptr)},
      {"mistakes", state.mistakes},
      {"revision", state.revision},
      {"last_mismatch", state.last_mismatch},
  };
}

std::vector<std::size_t> ParseIndices(const boost::json::array& values, std::string_view field) {
  std::vector<std::size_t> result;
  result.reserve(values.size());
  for (const auto& value : values) {
    if (!value.is_int64() && !value.is_uint64()) {
      throw std::invalid_argument("session snapshot matching index must be an integer: " + std::string(field));
    }
    const auto index = value.is_uint64() ? value.as_uint64() : static_cast<std::uint64_t>(value.as_int64());
    if ((value.is_int64() && value.as_int64() < 0) || index > 6) {
      throw std::invalid_argument("session snapshot matching index is outside its allowed range");
    }
    result.push_back(static_cast<std::size_t>(index));
  }
  return result;
}

std::optional<std::size_t> ParseOptionalIndex(const boost::json::object& object, std::string_view key) {
  const auto& value = RequireValue(object, key);
  if (value.is_null())
    return std::nullopt;
  boost::json::object wrapped{{"value", value}};
  return RequireSize(wrapped, "value", 6);
}

MatchingRound ParseMatching(const boost::json::object& object) {
  std::vector<bool> matched;
  for (const auto& value : RequireArray(object, "matched")) {
    if (!value.is_bool()) {
      throw std::invalid_argument("session snapshot matching flags must be boolean");
    }
    matched.push_back(value.as_bool());
  }
  return MatchingRound(MatchingRoundState{
      .left_order = ParseIndices(RequireArray(object, "left_order"), "left_order"),
      .right_order = ParseIndices(RequireArray(object, "right_order"), "right_order"),
      .matched = std::move(matched),
      .selected_left = ParseOptionalIndex(object, "selected_left"),
      .selected_right = ParseOptionalIndex(object, "selected_right"),
      .mistakes = RequireSize(object, "mistakes", 10'000),
      .revision = RequireSize(object, "revision", 10'000),
      .last_mismatch = RequireBool(object, "last_mismatch"),
  });
}

void ValidatePresentationState(MiniAppSessionState& session, const QuestionBank& questions) {
  if (session.quiz.answered != session.last_question_id.has_value() ||
      session.quiz.answered != session.last_feedback.has_value()) {
    throw std::invalid_argument("session snapshot feedback state is inconsistent");
  }

  std::optional<std::string> presented_question_id;
  if (session.quiz.answered) {
    presented_question_id = session.last_question_id;
  } else {
    presented_question_id = session.quiz.queue.Current();
  }
  if (!presented_question_id) {
    throw std::invalid_argument("session snapshot has no presented question");
  }
  // Completed feedback is durable history, not a pending presentation.
  // Never restore a missing question that still requires another answer.
  if (session.quiz.answered && IsRetiredCompletion(session.quiz, questions, *presented_question_id)) {
    const auto& feedback = *session.last_feedback;
    const auto* id = feedback.if_contains("question_id");
    const auto* revision = feedback.if_contains("content_revision");
    const auto* completed = feedback.if_contains("completed");
    const auto* correct = feedback.if_contains("correct");
    if (!id || !id->is_string() || id->as_string() != *presented_question_id || !revision || !revision->is_string() ||
        revision->as_string().size() != 64 || revision->as_string() != session.current_content_revision || !completed ||
        !completed->is_bool() || !completed->as_bool() || !correct || !correct->is_bool()) {
      throw std::invalid_argument("retired feedback has no valid completed presentation");
    }
    return;
  }
  const auto& question =
      session.quiz.generated_vector && session.quiz.generated_vector->question.id == *presented_question_id
          ? session.quiz.generated_vector->question
          : questions.Get(*presented_question_id);
  if (question.subject_id != session.quiz.selection.subject_id)
    throw std::invalid_argument("presented question belongs to another subject");

  // Feedback belongs to the committed revision, not the current catalog.
  if (!session.current_content_revision.empty() && session.current_content_revision != question.content_revision) {
    if (session.quiz.answered)
      return;
    if (question.content_revision.empty() || session.quiz.generated_vector)
      throw std::invalid_argument("cannot refresh an unidentified or generated presentation");

    // Rebuild the unfinished presentation and reset help for this revision.
    // Preserve attempts, queue, counters and existing matching mistakes.
    const auto mistakes = session.matching ? session.matching->Mistakes() : 0;
    const auto matching_revision = session.matching ? session.matching->Revision() : 0;
    if (mistakes != 0 && !std::holds_alternative<MatchingTask>(question.task))
      throw std::invalid_argument("cannot transfer matching mistakes to a different task type");
    session.option_order.clear();
    session.matching.reset();
    std::visit(
        [&session](const auto& task) {
          if constexpr (requires { task.options; }) {
            for (const auto& option : task.options)
              session.option_order.push_back(option.id);
            static thread_local std::mt19937 generator{std::random_device{}()};
            std::ranges::shuffle(session.option_order, generator);
          }
        },
        question.task);
    if (const auto* task = std::get_if<MatchingTask>(&question.task)) {
      auto state = MatchingRound(task->pairs.size()).State();
      state.mistakes = mistakes;
      state.revision = matching_revision + 1;
      session.matching.emplace(std::move(state));
    }
    std::erase(session.theory_viewed_question_ids, question.id);
    std::erase(session.reference_viewed_question_ids, question.id);
    session.current_content_revision = question.content_revision;
    session.requires_content_revision = true;
    session.presentation_needs_persist = true;
  }

  if (const auto* single_choice = std::get_if<SingleChoiceTask>(&question.task)) {
    std::vector<std::string> expected;
    for (const auto& option : single_choice->options)
      expected.push_back(option.id);
    auto actual = session.option_order;
    std::ranges::sort(expected);
    std::ranges::sort(actual);
    if (actual != expected || session.matching) {
      throw std::invalid_argument("session snapshot choice presentation is incompatible with the question");
    }
  } else if (const auto* multiple_choice = std::get_if<MultipleChoiceTask>(&question.task)) {
    std::vector<std::string> expected;
    for (const auto& option : multiple_choice->options)
      expected.push_back(option.id);
    auto actual = session.option_order;
    std::ranges::sort(expected);
    std::ranges::sort(actual);
    if (actual != expected || session.matching) {
      throw std::invalid_argument("session snapshot choice presentation is incompatible with the question");
    }
  } else if (std::holds_alternative<ShortAnswerTask>(question.task)) {
    if (!session.option_order.empty() || session.matching) {
      throw std::invalid_argument("session snapshot short-answer presentation is invalid");
    }
  } else if (const auto* matching_task = std::get_if<MatchingTask>(&question.task)) {
    if (!session.option_order.empty() || !session.matching || session.matching->Size() != matching_task->pairs.size()) {
      throw std::invalid_argument("session snapshot matching presentation is incompatible with the question");
    }
  }
}

}  // namespace

std::string SerializeMiniAppSessionSnapshot(const MiniAppSessionState& session) {
  if (session.storage_session_id < 0 || session.snapshot_version < 0 || session.modes.empty()) {
    throw std::invalid_argument("cannot serialize an invalid Mini App session");
  }

  boost::json::array modes;
  modes.reserve(session.modes.size());
  for (const auto mode : session.modes)
    modes.emplace_back(TrainingModeName(mode));

  boost::json::object result{
      {"schema_version", kMiniAppSessionSnapshotSchemaVersion},
      {"quiz", QuizToJson(session)},
      {"modes", std::move(modes)},
      {"topics", StringsToJson(session.topics)},
      {"selected_level", session.selected_level},
      {"tracks_level_progress", session.tracks_level_progress},
      {"option_order", StringsToJson(session.option_order)},
      {"questions_started", session.questions_started},
      {"current_attempt", session.current_attempt},
      {"current_content_revision", session.current_content_revision},
      {"requires_content_revision", session.requires_content_revision},
      {"xp_gained", session.xp_gained},
      {"theory_viewed_question_ids", StringsToJson(session.theory_viewed_question_ids)},
      {"reference_viewed_question_ids", StringsToJson(session.reference_viewed_question_ids)},
      {"assisted_first_try_correct", session.assisted_first_try_correct},
      {"clean_streak", session.clean_streak},
      {"learning_route_id", session.learning_route_id},
      {"shared_challenge_id", session.shared_challenge_id},
      {"daily_day", session.daily_day},
      {"delayed_practice_id", session.delayed_practice_id},
      {"after_challenge_session_id", session.after_challenge_session_id},
      {"last_question_id",
       session.last_question_id ? boost::json::value(*session.last_question_id) : boost::json::value(nullptr)},
      {"last_feedback",
       session.last_feedback ? boost::json::value(*session.last_feedback) : boost::json::value(nullptr)},
  };
  result["matching"] =
      session.matching ? boost::json::value(MatchingToJson(*session.matching)) : boost::json::value(nullptr);
  return boost::json::serialize(result);
}

MiniAppSessionState ParseMiniAppSessionSnapshot(std::string_view json, std::int64_t storage_session_id,
                                                std::int64_t snapshot_version, const QuestionBank& questions) {
  if (json.size() > 1024 * 1024)
    throw std::invalid_argument("session snapshot exceeds storage size limit");
  if (storage_session_id <= 0 || snapshot_version <= 0) {
    throw std::invalid_argument("persisted Mini App session identity is invalid");
  }
  const auto parsed = boost::json::parse(json);
  if (!parsed.is_object()) {
    throw std::invalid_argument("Mini App session snapshot must be a JSON object");
  }
  const auto& object = parsed.as_object();
  if (RequireInt(object, "schema_version", 1, kMiniAppSessionSnapshotSchemaVersion) !=
      kMiniAppSessionSnapshotSchemaVersion) {
    throw std::invalid_argument("unsupported Mini App session snapshot version");
  }

  std::vector<TrainingContentMode> modes;
  for (const auto& value : RequireArray(object, "modes")) {
    if (!value.is_string()) {
      throw std::invalid_argument("session snapshot training mode must be a string");
    }
    const auto mode = ParseTrainingMode(CopyString(value.as_string()));
    if (std::ranges::find(modes, mode) != modes.end()) {
      throw std::invalid_argument("session snapshot contains a duplicate training mode");
    }
    modes.push_back(mode);
  }
  if (modes.empty() || (ContainsTrainingMode(modes, TrainingContentMode::kMatching) && modes.size() != 1)) {
    throw std::invalid_argument("session snapshot contains an invalid training mode combination");
  }

  std::optional<MatchingRound> matching;
  const auto& matching_value = RequireValue(object, "matching");
  if (!matching_value.is_null()) {
    if (!matching_value.is_object()) {
      throw std::invalid_argument("session snapshot matching state must be an object or null");
    }
    matching.emplace(ParseMatching(matching_value.as_object()));
  }

  std::optional<std::string> last_question_id;
  const auto& question_value = RequireValue(object, "last_question_id");
  if (!question_value.is_null()) {
    if (!question_value.is_string()) {
      throw std::invalid_argument("session snapshot last question id must be a string or null");
    }
    last_question_id = CopyString(question_value.as_string());
  }

  std::optional<boost::json::object> last_feedback;
  const auto& feedback_value = RequireValue(object, "last_feedback");
  if (!feedback_value.is_null()) {
    if (!feedback_value.is_object()) {
      throw std::invalid_argument("session snapshot feedback must be an object or null");
    }
    last_feedback = feedback_value.as_object();
  }

  MiniAppSessionState session{
      .quiz = ParseQuiz(RequireObject(object, "quiz"), questions),
      .storage_session_id = storage_session_id,
      .snapshot_version = snapshot_version,
      .modes = std::move(modes),
      .topics = ParseStrings(RequireArray(object, "topics"), "topics"),
      .selected_level = RequireInt(object, "selected_level", 1, 10),
      .tracks_level_progress = RequireBool(object, "tracks_level_progress"),
      .option_order = ParseStrings(RequireArray(object, "option_order"), "option_order"),
      .matching = std::move(matching),
      .questions_started = RequireSize(object, "questions_started", 100),
      .current_attempt = RequireSize(object, "current_attempt", 1'000),
      .xp_gained = RequireInt64(object, "xp_gained"),
      .theory_viewed_question_ids =
          ParseStrings(RequireArray(object, "theory_viewed_question_ids"), "theory_viewed_question_ids"),
      .last_question_id = std::move(last_question_id),
      .last_feedback = std::move(last_feedback),
  };
  if (const auto* revision = object.if_contains("current_content_revision")) {
    if (!revision->is_string() || revision->as_string().size() > 64) {
      throw std::invalid_argument("invalid presented content revision");
    }
    session.current_content_revision = CopyString(revision->as_string());
  }
  if (session.current_attempt == 0 || session.current_attempt > 1'000 || session.xp_gained < 0) {
    throw std::invalid_argument("session snapshot contains invalid attempt or XP counters");
  }
  std::unordered_set<std::string_view> unique_theory_questions;
  for (const auto& question_id : session.theory_viewed_question_ids) {
    ValidateHistoricalQuestion(session.quiz, questions, question_id);
    if (!unique_theory_questions.insert(question_id).second) {
      throw std::invalid_argument("session snapshot contains a duplicate viewed theory question");
    }
  }
  if (object.contains("requires_content_revision")) {
    session.requires_content_revision = RequireBool(object, "requires_content_revision");
  }
  if (const auto* references = object.if_contains("reference_viewed_question_ids")) {
    if (!references->is_array()) {
      throw std::invalid_argument("viewed references must be an array");
    }
    session.reference_viewed_question_ids = ParseStrings(references->as_array(), "reference_viewed_question_ids");
    std::unordered_set<std::string_view> unique;
    for (const auto& id : session.reference_viewed_question_ids) {
      ValidateHistoricalQuestion(session.quiz, questions, id);
      if (!unique.insert(id).second) {
        throw std::invalid_argument("duplicate viewed reference question");
      }
    }
  }
  ValidatePresentationState(session, questions);
  if (object.contains("assisted_first_try_correct")) {
    session.assisted_first_try_correct = RequireSize(object, "assisted_first_try_correct", 100);
  }
  // Older snapshots cannot prove the order of clean answers.
  if (object.contains("clean_streak")) {
    session.clean_streak = RequireSize(object, "clean_streak", 100);
    if (session.clean_streak > session.quiz.first_try_correct)
      throw std::invalid_argument("invalid clean streak");
  }
  if (const auto* delayed = object.if_contains("delayed_practice_id")) {
    if (!delayed->is_string() || (!delayed->as_string().empty() && delayed->as_string() != kDelayedPracticeId))
      throw std::invalid_argument("invalid delayed practice snapshot");
    session.delayed_practice_id = CopyString(delayed->as_string());
  }
  if (const auto* route = object.if_contains("learning_route_id")) {
    if (!route->is_string() ||
        (!route->as_string().empty() && FindLearningRoute(CopyString(route->as_string())) == nullptr)) {
      throw std::invalid_argument("invalid learning route in snapshot");
    }
    session.learning_route_id = CopyString(route->as_string());
  }
  if (const auto* daily = object.if_contains("daily_day")) {
    if (!daily->is_string() || (!daily->as_string().empty() && daily->as_string().size() != 10))
      throw std::invalid_argument("invalid daily session day");
    session.daily_day = CopyString(daily->as_string());
  }
  if (const auto* challenge = object.if_contains("shared_challenge_id")) {
    if (!challenge->is_string())
      throw std::invalid_argument("invalid shared challenge in snapshot");
    session.shared_challenge_id = CopyString(challenge->as_string());
    if (!session.shared_challenge_id.empty()) {
      const auto* definition = FindSharedChallenge(session.shared_challenge_id);
      if (definition == nullptr || !session.learning_route_id.empty() || session.tracks_level_progress ||
          session.quiz.training_plan.questions.size() != 1 ||
          session.quiz.training_plan.questions.front().question_id != definition->question_id)
        throw std::invalid_argument("incompatible shared challenge snapshot");
    }
  }
  if (object.contains("after_challenge_session_id")) {
    session.after_challenge_session_id = RequireInt64(object, "after_challenge_session_id");
    if (session.after_challenge_session_id < 0 ||
        (session.after_challenge_session_id > 0 && !session.shared_challenge_id.empty()))
      throw std::invalid_argument("invalid shared challenge continuation");
  }
  if (!session.delayed_practice_id.empty() &&
      (!session.learning_route_id.empty() || !session.shared_challenge_id.empty() || !session.daily_day.empty() ||
       session.after_challenge_session_id != 0 || session.tracks_level_progress || session.quiz.generated_vector ||
       session.quiz.training_plan.questions.size() != 1 ||
       session.quiz.training_plan.questions.front().question_id != kDelayedControlId))
    throw std::invalid_argument("incompatible delayed practice snapshot");
  if (session.quiz.first_try_correct + session.assisted_first_try_correct > session.quiz.mastered_questions) {
    throw std::invalid_argument("invalid assisted completion counters");
  }
  return session;
}
