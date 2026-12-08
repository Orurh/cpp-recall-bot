#include "miniapp/miniapp_service.h"

#include "app/quiz_session_service.h"
#include "app/training_mode.h"
#include "learning/achievement_catalog.h"
#include "learning/cpp_curriculum.h"
#include "learning/delayed_practice.h"
#include "learning/learning_route_catalog.h"
#include "learning/level_progress_policy.h"
#include "learning/module_catalog.h"
#include "learning/progress_summary.h"
#include "learning/reference_catalog.h"
#include "learning/reward_catalog.h"
#include "learning/skill_catalog.h"
#include "learning/subject_catalog.h"
#include "learning/theory_catalog.h"
#include "learning/training_recommendation.h"
#include "miniapp/answer_help.h"
#include "miniapp/session_snapshot.h"
#include "miniapp/shared_challenge.h"
#include "quiz/matching_round.h"
#include "quiz/question.h"
#include "quiz/quiz_service.h"
#include "quiz/topic_catalog.h"
#include "runtime/keyed_mutex.h"
#include "storage/attempt_repository.h"

#include <openssl/rand.h>
#include <spdlog/spdlog.h>
#include <boost/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace {

// Three questions make a short practice session; mastery and level promotion
// still require independent, unassisted evidence.
constexpr std::size_t kMinimumQuestionsForSelectableLevel = 3;

std::string CopyString(const boost::json::string& value) {
  return {value.data(), value.size()};
}

std::string RequireString(const boost::json::object& object, std::string_view key, std::size_t max_size = 4096) {
  const auto* value = object.if_contains(key);
  if (value == nullptr || !value->is_string()) {
    throw std::invalid_argument(std::string(key) + " must be a string");
  }
  auto result = CopyString(value->as_string());
  if (result.empty() || result.size() > max_size) {
    throw std::invalid_argument(std::string(key) + " has invalid length");
  }
  return result;
}

std::size_t RequireSize(const boost::json::object& object, std::string_view key) {
  const auto* value = object.if_contains(key);
  if (value == nullptr) {
    throw std::invalid_argument(std::string(key) + " is required");
  }
  if (value->is_uint64()) {
    if (value->as_uint64() > std::numeric_limits<std::size_t>::max()) {
      throw std::invalid_argument(std::string(key) + " is too large");
    }
    return static_cast<std::size_t>(value->as_uint64());
  }
  if (value->is_int64() && value->as_int64() >= 0) {
    return static_cast<std::size_t>(value->as_int64());
  }
  throw std::invalid_argument(std::string(key) + " must be non-negative");
}

int RequireLevel(const boost::json::object& object, std::string_view key) {
  const auto* value = object.if_contains(key);
  if (value == nullptr || !value->is_int64()) {
    throw std::invalid_argument(std::string(key) + " must be an integer");
  }
  const auto level = value->as_int64();
  if (level < 1 || level > 10) {
    throw std::invalid_argument(std::string(key) + " must be between 1 and 10");
  }
  return static_cast<int>(level);
}

bool OptionalBoolean(const boost::json::object& object, std::string_view key) {
  const auto* value = object.if_contains(key);
  if (value == nullptr) {
    return false;
  }
  if (!value->is_bool()) {
    throw std::invalid_argument(std::string(key) + " must be a boolean");
  }
  return value->as_bool();
}

std::size_t LevelQuestionCount(const QuestionBank& questions, int level, std::string_view sid = kCppSubjectId) {
  return questions
      .Select(QuestionSelection{
          .topics = {},
          .skill_ids = {},
          .kinds = {},
          .matching_only = false,
          .min_level = level,
          .max_level = level,
          .preferred_question_ids = {},
          .subject_id = std::string(sid),
      })
      .size();
}

std::string QuestionKindName(QuestionKind kind) {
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

std::string MatchingOutcomeName(MatchingPick outcome) {
  switch (outcome) {
    case MatchingPick::kIgnored:
      return "ignored";
    case MatchingPick::kSelected:
      return "selected";
    case MatchingPick::kMatched:
      return "matched";
    case MatchingPick::kMismatch:
      return "mismatch";
    case MatchingPick::kFinished:
      return "finished";
  }
  throw std::logic_error("unknown matching outcome");
}

std::string TrainingModeName(TrainingContentMode mode) {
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

TrainingContentMode ParseTrainingMode(std::string_view value) {
  if (value == "theory")
    return TrainingContentMode::kTheory;
  if (value == "api")
    return TrainingContentMode::kApi;
  if (value == "code")
    return TrainingContentMode::kCode;
  if (value == "matching")
    return TrainingContentMode::kMatching;
  if (value == "write_code")
    return TrainingContentMode::kWriteCode;
  if (value == "review_code")
    return TrainingContentMode::kReviewCode;
  throw std::invalid_argument("unknown training mode");
}

std::vector<TrainingContentMode> ParseModes(const boost::json::object& request) {
  const auto* value = request.if_contains("modes");
  if (value == nullptr || !value->is_array() || value->as_array().empty()) {
    throw std::invalid_argument("modes must be a non-empty array");
  }
  std::vector<TrainingContentMode> modes;
  for (const auto& item : value->as_array()) {
    if (!item.is_string()) {
      throw std::invalid_argument("every mode must be a string");
    }
    const auto mode = ParseTrainingMode(item.as_string());
    if (std::ranges::find(modes, mode) == modes.end()) {
      modes.push_back(mode);
    }
  }
  return modes;
}

std::vector<std::string> ParseTopics(const boost::json::object& request, std::string_view sid = kCppSubjectId) {
  const auto* value = request.if_contains("topics");
  if (value == nullptr || !value->is_array()) {
    throw std::invalid_argument("topics must be an array");
  }
  std::vector<std::string> topics;
  for (const auto& item : value->as_array()) {
    if (!item.is_string()) {
      throw std::invalid_argument("every topic must be a string");
    }
    auto topic = CopyString(item.as_string());
    if (!SubjectTopicTitle(sid, topic)) {
      throw std::invalid_argument("unknown training topic");
    }
    if (std::ranges::find(topics, topic) == topics.end()) {
      topics.push_back(std::move(topic));
    }
  }
  return topics;
}

boost::json::value Percentage(std::int64_t numerator, std::int64_t denominator) {
  if (denominator == 0)
    return nullptr;
  return static_cast<double>(
      std::round(1000.0L * static_cast<long double>(numerator) / static_cast<long double>(denominator)) / 10.0L);
}

boost::json::object SerializeAnswerStatistics(const AnswerStatistics& answers) {
  return {{"attempt_count", answers.attempts},
          {"correct_attempt_count", answers.correct_attempts},
          {"first_answer_count", answers.first_answers},
          {"correct_first_answer_count", answers.correct_first_answers},
          {"attempt_accuracy", Percentage(answers.correct_attempts, answers.attempts)},
          {"first_answer_accuracy", Percentage(answers.correct_first_answers, answers.first_answers)}};
}

boost::json::object SummaryJson(const UserProgressSummary& summary, const QuestionBank& bank, std::string_view sid) {
  std::unordered_map<std::string, const Question*> known_questions;
  QuestionSelection selection;
  selection.subject_id = sid;
  for (const auto& id : bank.Select(selection))
    known_questions.emplace(id, &bank.Get(id));
  std::map<std::string, AnswerStatistics> topic_answers;
  std::map<std::string, AnswerStatistics> skill_answers;
  std::int64_t unclassified_attempts = 0;
  for (const auto& item : summary.question_answers) {
    const auto found = known_questions.find(item.question_id);
    if (found == known_questions.end()) {
      unclassified_attempts += item.answers.attempts;
      continue;
    }
    topic_answers[found->second->topic] += item.answers;
    skill_answers[found->second->skill_id] += item.answers;
  }
  const auto groups = [](const auto& counts) {
    boost::json::array result;
    for (const auto& [id, answers] : counts) {
      auto item = SerializeAnswerStatistics(answers);
      item["id"] = id;
      result.emplace_back(std::move(item));
    }
    return result;
  };
  boost::json::array topics;
  topics.reserve(summary.topics.size());
  for (const auto& topic : summary.topics) {
    topics.emplace_back(boost::json::object{
        {"id", topic.topic},
        {"title", std::string(SubjectTopicTitle(sid, topic.topic).value_or(topic.topic))},
        {"level", topic.adaptive_level},
        {"evidence", topic.adaptive_evidence},
        {"completed", topic.completed_count},
        {"correct", topic.correct_count},
        {"failed", topic.failed_count},
        {"first_try_correct", topic.first_try_correct_count},
    });
  }

  boost::json::array skills;
  skills.reserve(summary.skills.size());
  std::int64_t learning_skill_count = 0;
  std::int64_t demonstrated_skill_count = 0;
  std::int64_t retained_skill_count = 0;
  std::int64_t recovery_skill_count = 0;
  for (const auto& skill : summary.skills) {
    const auto* definition = FindSkill(skill.skill_id, sid);
    switch (skill.mastery_status) {
      case SkillMasteryStatus::kEncountered:
      case SkillMasteryStatus::kApplying:
        ++learning_skill_count;
        break;
      case SkillMasteryStatus::kDemonstrated:
        ++demonstrated_skill_count;
        break;
      case SkillMasteryStatus::kRetained:
        ++retained_skill_count;
        break;
      case SkillMasteryStatus::kNeedsRecovery:
        ++recovery_skill_count;
        break;
      case SkillMasteryStatus::kUnassessed:
        break;
    }
    skills.emplace_back(boost::json::object{
        {"id", skill.skill_id},
        {"title", definition == nullptr ? skill.skill_id : std::string(definition->title)},
        {"mastery_status", SkillMasteryStatusName(skill.mastery_status)},
        {"successful_families", skill.successful_family_count},
        {"clean_families", skill.clean_family_count},
        {"application_families", skill.application_family_count},
        {"transfer_families", skill.transfer_family_count},
        {"questions_seen", skill.questions_seen},
        {"completed", skill.completed_count},
        {"correct", skill.correct_count},
        {"failed", skill.failed_count},
        {"first_try_correct", skill.first_try_correct_count},
    });
  }

  const auto first_try_rate = summary.completed_count == 0
                                  ? 0
                                  : static_cast<int>((summary.first_try_correct_count * 100) / summary.completed_count);

  boost::json::value next_reward = nullptr;
  std::int64_t previous_threshold = 0;
  for (const auto& reward : kXpRewardCatalog) {
    if (!reward.available) {
      continue;
    }
    if (summary.xp_total < reward.threshold) {
      const auto span = reward.threshold - previous_threshold;
      const auto progress = summary.xp_total - previous_threshold;
      next_reward = boost::json::object{
          {"id", reward.id},
          {"title", reward.title},
          {"threshold", reward.threshold},
          {"remaining", reward.threshold - summary.xp_total},
          {"progress_percent", span == 0 ? 100 : static_cast<int>((progress * 100) / span)},
      };
      break;
    }
    previous_threshold = reward.threshold;
  }

  return {
      {"adaptive_level", summary.adaptive_level},
      {"adaptive_evidence", summary.adaptive_evidence},
      {"unlocked_level", summary.unlocked_level},
      {"sessions_started", summary.sessions_started},
      {"sessions_completed", summary.sessions_completed},
      {"questions_seen", summary.questions_seen},
      {"completed", summary.completed_count},
      {"correct", summary.correct_count},
      {"failed", summary.failed_count},
      {"first_try_correct", summary.first_try_correct_count},
      {"due_review", summary.due_review_count},
      {"answer_metrics_version", 2},
      {"accuracy", Percentage(summary.answers.correct_attempts, summary.answers.attempts)},
      {"attempt_accuracy", Percentage(summary.answers.correct_attempts, summary.answers.attempts)},
      {"first_answer_accuracy", Percentage(summary.answers.correct_first_answers, summary.answers.first_answers)},
      {"attempt_count", summary.answers.attempts},
      {"correct_attempt_count", summary.answers.correct_attempts},
      {"first_answer_count", summary.answers.first_answers},
      {"correct_first_answer_count", summary.answers.correct_first_answers},
      {"completion_rate", Percentage(summary.sessions_completed, summary.sessions_started)},
      {"answer_statistics_by_topic", groups(topic_answers)},
      {"answer_statistics_by_skill", groups(skill_answers)},
      {"answer_statistics_grouping", "current_question_bank"},
      {"unclassified_attempt_count", unclassified_attempts},
      {"first_try_rate", first_try_rate},
      {"xp", boost::json::object{{"total", summary.xp_total}, {"next_reward", std::move(next_reward)}}},
      {"skill_mastery",
       boost::json::object{
           {"learning", learning_skill_count},
           {"demonstrated", demonstrated_skill_count},
           {"retained", retained_skill_count},
           {"needs_recovery", recovery_skill_count},
       }},
      {"topics", std::move(topics)},
      {"skills", std::move(skills)},
  };
}

boost::json::object SerializeRewardAccount(const UserProgressSummary& summary, const RewardAccount& account) {
  boost::json::array catalog;
  catalog.reserve(kXpRewardCatalog.size());
  for (const auto& reward : kXpRewardCatalog) {
    const bool unlocked = account.unlocked_reward_ids.contains(std::string(reward.id));
    catalog.emplace_back(boost::json::object{
        {"id", reward.id},
        {"title", reward.title},
        {"description", reward.description},
        {"threshold", reward.threshold},
        {"remaining", std::max<std::int64_t>(0, reward.threshold - summary.xp_total)},
        {"status", !reward.available ? "planned"
                   : unlocked        ? "unlocked"
                                     : "locked"},
    });
  }

  boost::json::array newly_unlocked;
  for (const auto& id : account.newly_unlocked_reward_ids) {
    const auto* reward = FindXpReward(id);
    if (reward != nullptr) {
      newly_unlocked.emplace_back(boost::json::object{{"id", reward->id}, {"title", reward->title}});
    }
  }

  const bool frames_unlocked = account.unlocked_reward_ids.contains("profile_frames");
  boost::json::array frames{
      boost::json::object{{"id", "none"}, {"title", "Без рамки"}, {"unlocked", true}},
      boost::json::object{{"id", "cpp_blue"}, {"title", "Угловые скобки"}, {"unlocked", frames_unlocked}},
      boost::json::object{{"id", "memory_green"}, {"title", "Контур памяти"}, {"unlocked", frames_unlocked}},
  };

  boost::json::array presets;
  for (const auto& preset : account.presets) {
    boost::json::array modes;
    for (const auto& mode : preset.modes) {
      modes.emplace_back(mode);
    }
    boost::json::array topics;
    for (const auto& topic : preset.topics) {
      topics.emplace_back(topic);
    }
    presets.emplace_back(boost::json::object{
        {"slot", preset.slot},
        {"name", preset.name},
        {"modes", std::move(modes)},
        {"topics", std::move(topics)},
        {"level", preset.level},
    });
  }

  const auto confirmed = static_cast<std::int64_t>(std::ranges::count_if(summary.skills, [](const auto& skill) {
    return skill.mastery_status == SkillMasteryStatus::kDemonstrated ||
           skill.mastery_status == SkillMasteryStatus::kRetained;
  }));
  const auto retained = static_cast<std::int64_t>(std::ranges::count_if(
      summary.skills, [](const auto& skill) { return skill.mastery_status == SkillMasteryStatus::kRetained; }));
  boost::json::array achievements;
  for (const auto& achievement : kAchievementCatalog) {
    std::int64_t progress = 0;
    if (achievement.metric == "completed") {
      progress = summary.completed_count;
    } else if (achievement.metric == "seen") {
      progress = summary.questions_seen;
    } else if (achievement.metric == "sessions") {
      progress = summary.sessions_completed;
    } else if (achievement.metric == "confirmed") {
      progress = confirmed;
    } else if (achievement.metric == "retained") {
      progress = retained;
    }
    const auto unlocked = account.achievement_unlocks.find(std::string(achievement.id));
    const bool earned = unlocked != account.achievement_unlocks.end();
    boost::json::value unlocked_at = nullptr;
    if (earned) {
      unlocked_at = unlocked->second;
    }
    achievements.emplace_back(boost::json::object{
        {"id", achievement.id},
        {"title", achievement.title},
        {"description", achievement.description},
        {"category", achievement.category},
        {"tier", achievement.tier},
        {"icon", achievement.icon},
        {"progress", earned ? achievement.target : std::min(progress, achievement.target)},
        {"target", achievement.target},
        {"completed", earned},
        {"unseen", earned && account.unseen_achievement_ids.contains(std::string(achievement.id))},
        {"unlocked_at", std::move(unlocked_at)},
    });
  }

  boost::json::array showcase;
  for (const auto& id : account.achievement_showcase) {
    showcase.emplace_back(id);
  }
  boost::json::object profile{
      {"selected_frame", account.profile_frame},
      {"frames", std::move(frames)},
      {"showcase", std::move(showcase)},
  };
  boost::json::object result;
  result["catalog"] = std::move(catalog);
  result["newly_unlocked"] = std::move(newly_unlocked);
  result["profile"] = std::move(profile);
  result["preset_slots"] = account.preset_slot_count;
  result["presets"] = std::move(presets);
  result["achievements"] = std::move(achievements);
  return result;
}

boost::json::object SerializeTrainingRecommendation(const TrainingRecommendation& recommendation) {
  return {
      {"reason", TrainingRecommendationReasonName(recommendation.reason)},
      {"title", recommendation.title},
      {"description", recommendation.description},
      {"skill_id", recommendation.skill_id},
      {"topic", recommendation.topic},
      {"topic_title", std::string(TopicTitle(recommendation.topic).value_or(recommendation.topic))},
      {"level", recommendation.level},
  };
}

boost::json::object SerializeCodingPractice(const UserProgressSummary& summary) {
  constexpr std::string_view skill_id = "containers.iterator_invalidation";
  constexpr int level = 3;
  const auto* skill = FindSkill(skill_id);
  std::string reason;
  if (skill == nullptr) {
    reason = "Упражнение пока недоступно.";
  } else {
    const auto topic = std::ranges::find(summary.topics, skill->topic, &TopicProgressSummary::topic);
    const int topic_level = topic == summary.topics.end() ? summary.adaptive_level : topic->adaptive_level;
    if (summary.unlocked_level < level || topic_level < level) {
      reason = "Сначала достигни L3 в теме «Контейнеры».";
    } else {
      // Match new-question prerequisites: assessed skills need clean demonstrated/retained evidence;
      // other catalog skills need prior evidence and must not be awaiting recovery.
      for (const auto prerequisite : skill->prerequisites) {
        const auto progress = std::ranges::find(summary.skills, prerequisite, &SkillProgressSummary::skill_id);
        const auto status =
            progress == summary.skills.end() ? SkillMasteryStatus::kUnassessed : progress->mastery_status;
        const bool ready =
            IsMasteryPilotSkill(prerequisite)
                ? status == SkillMasteryStatus::kDemonstrated || status == SkillMasteryStatus::kRetained
                : status != SkillMasteryStatus::kUnassessed && status != SkillMasteryStatus::kNeedsRecovery;
        if (!ready) {
          const auto* required = FindSkill(prerequisite);
          reason = "Сначала подтверди навык «" + std::string(required == nullptr ? prerequisite : required->title) +
                   "» в обычной практике.";
          break;
        }
      }
    }
  }
  return {{"id", "take_prefix"},        {"revision", 1},  {"skill_id", skill_id},
          {"topic", "containers"},      {"level", level}, {"available", reason.empty()},
          {"reason", std::move(reason)}};
}

boost::json::object SerializeLearningRoute(const LearningRoute& route) {
  boost::json::array steps, methods, topics;
  std::string_view section_id;
  bool practice_only = false;
  for (const auto& step : route.steps) {
    steps.emplace_back(boost::json::object{{"title", step.title}, {"completed", step.completed}});
  }
  for (const auto& method : route.methods)
    methods.emplace_back(method);
  if (const auto* definition = FindLearningRoute(route.id)) {
    for (const auto topic : definition->topics)
      topics.emplace_back(topic);
    const auto* target = FindSkill(definition->retention_skill_id);
    if (target != nullptr)
      section_id = target->topic;
    else if (!definition->topics.empty())
      section_id = definition->topics.front();
    practice_only = !definition->requires_retention;
  }
  return {{"id", route.id},
          {"title", route.title},
          {"next_action", route.next_action},
          {"description", route.description},
          {"status", route.status},
          {"steps", std::move(steps)},
          {"methods", std::move(methods)},
          {"section_id", section_id},
          {"practice_only", practice_only},
          {"topics", std::move(topics)}};
}

boost::json::object SerializeTrainingPlan(const TrainingPlan& plan) {
  const auto count = [&plan](TrainingQuestionPurpose purpose) {
    return static_cast<std::size_t>(std::ranges::count(plan.questions, purpose, &PlannedTrainingQuestion::purpose));
  };
  const auto fresh = count(TrainingQuestionPurpose::kNewMaterial);
  const auto reviews = count(TrainingQuestionPurpose::kDueReview);
  const auto variants = count(TrainingQuestionPurpose::kFamiliarVariant);
  const auto early = count(TrainingQuestionPurpose::kEarlyReview);
  std::string description;
  const bool shortage = fresh < plan.new_question_target;
  if (shortage) {
    description = fresh == 0 ? "Пока нет новых карточек подходящей сложности — закрепим знакомое."
                             : "Новых карточек подходящей сложности пока немного — добавим практику знакомого.";
  }
  return {{"new", fresh},
          {"review", reviews},
          {"variant", variants},
          {"early_review", early},
          {"total", plan.questions.size()},
          {"new_target", plan.new_question_target},
          {"new_shortage", shortage},
          {"description", description}};
}

std::string OptionText(const Question& question, std::string_view id) {
  const auto find = [id](const auto& task) -> std::string {
    if constexpr (requires { task.options; }) {
      const auto it = std::ranges::find(task.options, id, &AnswerOption::id);
      if (it == task.options.end()) {
        throw std::invalid_argument("unknown answer option");
      }
      return it->text;
    } else {
      throw std::invalid_argument("question does not contain answer options");
    }
  };
  return std::visit(find, question.task);
}

bool TheoryViewed(const MiniAppSessionState& session, std::string_view question_id) {
  return std::ranges::find(session.theory_viewed_question_ids, question_id) != session.theory_viewed_question_ids.end();
}

bool ReferenceViewed(const MiniAppSessionState& session, std::string_view question_id) {
  return std::ranges::find(session.reference_viewed_question_ids, question_id) !=
         session.reference_viewed_question_ids.end();
}

bool Assisted(const MiniAppSessionState& session, std::string_view question_id) {
  return TheoryViewed(session, question_id) || ReferenceViewed(session, question_id);
}

void ValidateRequestedSession(const MiniAppSessionState& session, const boost::json::object& request) {
  const auto* requested = request.if_contains("session_id");
  if (requested != nullptr && (!requested->is_int64() || requested->as_int64() != session.storage_session_id)) {
    throw std::logic_error("Открыта другая тренировка. Вернись на главный экран и выбери нужную.");
  }
}

// The tuple (session, question, content revision, attempt) identifies one
// presentation without changing persisted v2 snapshots. Older clients omit
// the additional guards; new clients cannot replay an answer into a repair.
std::string_view AnsweredPresentationRevision(const MiniAppSessionState& session) {
  if (!session.current_content_revision.empty())
    return session.current_content_revision;
  if (!session.last_feedback || !session.last_question_id)
    return {};
  const auto* id = session.last_feedback->if_contains("question_id");
  const auto* revision = session.last_feedback->if_contains("content_revision");
  if (!id || !id->is_string() || id->as_string() != *session.last_question_id)
    return {};
  if (!revision || !revision->is_string() || revision->as_string().size() != 64)
    return {};
  const auto& value = revision->as_string();
  return {value.data(), value.size()};
}

void ValidateRequestedPresentation(const MiniAppSessionState& session, const boost::json::object& request,
                                   std::string_view revision) {
  if (request.contains("expected_attempt") && RequireSize(request, "expected_attempt") != session.current_attempt)
    throw std::logic_error("Ответ относится к прежней попытке. Обнови тренировку.");
  if ((session.requires_content_revision || request.contains("content_revision")) &&
      (!request.contains("content_revision") || RequireString(request, "content_revision", 64) != revision))
    throw std::logic_error("Редакция карточки изменилась. Обнови тренировку.");
}

boost::json::object SerializeTheory(const auto& theory) {
  boost::json::array sources;
  sources.reserve(theory.sources.size());
  for (const auto source : theory.sources)
    sources.emplace_back(source);
  return {
      {"id", theory.id},
      {"title", theory.title},
      {"principle", theory.principle},
      {"mechanism", theory.mechanism},
      {"example", theory.example},
      {"common_mistake", theory.common_mistake},
      {"sources", std::move(sources)},
  };
}

MiniAppSessionState ParseOwnedSession(const ActiveTrainingSessionRecord& stored, const QuestionBank& questions) {
  auto session = ParseMiniAppSessionSnapshot(stored.state_json, stored.session_id, stored.state_version, questions);
  if (session.quiz.selection.subject_id != stored.subject_id)
    throw std::invalid_argument("stored session subject does not match snapshot");
  if (stored.subject_id != kCppSubjectId &&
      (!session.learning_route_id.empty() || !session.shared_challenge_id.empty() || !session.daily_day.empty() ||
       !session.delayed_practice_id.empty() || session.after_challenge_session_id != 0))
    throw std::invalid_argument("C++ practice mode used by another subject");
  return session;
}

boost::json::object SerializeSessionLearning(const MiniAppSessionState& session) {
  const auto completed = session.quiz.completed_question_ids.size();
  if (session.quiz.first_try_correct + session.assisted_first_try_correct > session.quiz.mastered_questions ||
      session.quiz.mastered_questions > completed) {
    throw std::logic_error("Mini App session learning counters are inconsistent");
  }
  return {
      {"completed", completed},
      {"first_try_correct", session.quiz.first_try_correct},
      {"corrected_after_error",
       session.quiz.mastered_questions - session.quiz.first_try_correct - session.assisted_first_try_correct},
      {"theory_opened", session.theory_viewed_question_ids.size()},
      {"reference_opened", session.reference_viewed_question_ids.size()},
      {"assisted_first_try", session.assisted_first_try_correct},
  };
}

}  // namespace

struct MiniAppService::Impl {
  using SessionState = MiniAppSessionState;

  static std::optional<boost::json::object> AnswerHelp(const boost::json::object& content) {
    return ArchivedAnswerHelp(content);
  }

  Impl(const QuestionBank& question_bank, std::shared_ptr<DatabaseConnectionPool> connection_pool,
       std::int64_t admin_id, std::string username, bool enable_linux, bool enable_help_economy)
      : questions(question_bank),
        quiz(question_bank),
        attempts(std::move(connection_pool)),
        feedback_admin_id(admin_id),
        bot_username(std::move(username)),
        linux_enabled(enable_linux),
        help_economy_enabled(enable_help_economy) {
    if (!bot_username.empty() && !IsValidBotUsername(bot_username))
      throw std::invalid_argument("invalid sharing bot username");
    std::vector<const Question*> content;
    for (const auto& id : questions.QuestionIds()) {
      content.push_back(&questions.Get(id));
    }
    attempts.ArchiveQuestionContent(content);
  }

  const QuestionBank& questions;
  QuizSessionService quiz;
  AttemptRepository attempts;
  const std::int64_t feedback_admin_id;
  const std::string bot_username;
  const bool linux_enabled;
  const bool help_economy_enabled;

  boost::json::object VectorGeneratorAvailability(
      const UserProgressSummary& summary, const std::unordered_map<std::string, QuestionReviewState>& reviews) const {
    const auto ids = questions.QuestionIds();
    const bool exists = std::ranges::find(ids, kVectorSizeBaseQuestion) != ids.end();
    const bool available = exists && questions.Get(kVectorSizeBaseQuestion).level <= summary.unlocked_level &&
                           (reviews.contains(std::string(kVectorSizeBaseQuestion)) ||
                            CanIntroduceTrainingQuestion(questions.Get(kVectorSizeBaseQuestion), summary));
    return {{"id", kVectorSizeGenerator},
            {"available", available},
            {"reason", available ? "Один пример с новыми операциями. Начатые тренировки сохранятся."
                                 : "Сначала подтверди время хранения объектов в основах языка."}};
  }
  KeyedMutex user_operations;
  std::mutex sessions_mutex;
  std::unordered_map<std::int64_t, std::shared_ptr<SessionState>> sessions;

  const Question* DelayedQuestion() const {
    try {
      const auto& preparation = questions.Get(kDelayedPreparationId);
      const auto& control = questions.Get(kDelayedControlId);
      if (preparation.content_revision == kDelayedPreparationRevision &&
          control.content_revision == kDelayedControlRevision)
        return &control;
    } catch (const std::logic_error&) {
      // A partial bank or a revised pilot is not an available recommendation.
    }
    return nullptr;
  }

  std::optional<std::int64_t> PendingDelayedPractice(std::int64_t user_id) {
    if (const auto current = FindSession(user_id); current && current->delayed_practice_id == kDelayedPracticeId)
      return current->storage_session_id;
    for (const auto& saved : attempts.LoadSavedTrainingSessions(user_id)) {
      try {
        if (saved.content_version == kMiniAppSessionContentVersion) {
          const auto snapshot = ParseOwnedSession(saved, questions);
          if (snapshot.delayed_practice_id == kDelayedPracticeId)
            return saved.session_id;
        }
      } catch (const std::exception&) {
        // Preserve incompatible saved sessions; never silently reinterpret them.
      }
    }
    return std::nullopt;
  }

  boost::json::value DelayedPracticeAvailability(std::int64_t user_id, const UserProgressSummary& summary) {
    const auto* question = DelayedQuestion();
    if (question == nullptr)
      return nullptr;
    if (const auto pending = PendingDelayedPractice(user_id))
      return boost::json::object{
          {"id", kDelayedPracticeId}, {"status", "in_progress"}, {"session_id", *pending}, {"familiar", true}};
    if (!CanIntroduceTrainingQuestion(*question, summary))
      return nullptr;
    DelayedPracticeState eligibility;
    try {
      eligibility = attempts.LoadDelayedPracticeState(user_id);
    } catch (const std::runtime_error&) {
      spdlog::warn("event=delayed_practice_availability outcome=unavailable");
      return nullptr;  // Optional diagnostics must not block ordinary practice.
    }
    if (!eligibility.ready)
      return nullptr;
    return boost::json::object{{"id", kDelayedPracticeId}, {"status", "ready"}, {"familiar", eligibility.familiar}};
  }

  const Question* ChallengeQuestion(std::string_view id) const {
    const auto* definition = FindSharedChallenge(id);
    if (definition == nullptr)
      return nullptr;
    try {
      const auto& question = questions.Get(definition->question_id);
      return SharedChallengeForQuestion(question) == definition ? &question : nullptr;
    } catch (const std::logic_error&) {
      return nullptr;
    }
  }

  boost::json::object ChallengePreview(std::string_view id, const UserProgressSummary& summary) const {
    const auto* question = ChallengeQuestion(id);
    if (question == nullptr)
      return {{"status", "unavailable"}, {"message", "Это задание больше недоступно по ссылке."}};
    const bool ready = CanIntroduceTrainingQuestion(*question, summary);
    return {{"id", id},
            {"status", ready ? "ready" : "locked"},
            {"public_id", question->public_id},
            {"topic_title", TopicTitle(question->topic).value_or(question->topic)},
            {"level", question->level},
            {"message", ready ? "Проверь код и выбери решение с обоснованием."
                              : "Это задание пока выше доступной сложности. Можно начать с подходящей практики."}};
  }

  void RestoreSession(std::int64_t user_id, bool refresh = false) {
    const auto cached = FindSession(user_id);
    if (cached && !refresh)
      return;
    const auto stored = attempts.LoadActiveTrainingSession(user_id);
    if (cached && stored && stored->session_id == cached->storage_session_id &&
        stored->state_version == cached->snapshot_version && stored->subject_id == cached->quiz.selection.subject_id &&
        stored->content_version == kMiniAppSessionContentVersion)
      return;
    if (cached)
      EraseSession(user_id);
    if (!stored)
      return;
    if (stored->content_version != kMiniAppSessionContentVersion) {
      spdlog::warn("event=session_restore outcome=incompatible");
      attempts.PreserveUnavailableTraining(user_id, stored->session_id, stored->state_version, "snapshot_incompatible");
      return;
    }
    std::optional<SessionState> restored;
    try {
      restored = ParseOwnedSession(*stored, questions);
    } catch (const std::exception& error) {
      spdlog::warn("event=session_restore outcome=invalid");
      attempts.PreserveUnavailableTraining(user_id, stored->session_id, stored->state_version, "snapshot_invalid");
      return;
    }
    static_cast<void>(StoreSession(user_id, std::move(*restored)));
  }

  void PersistSession(std::int64_t user_id, SessionState& session, bool review_failed = false,
                      std::optional<ReferenceViewContext> reference_view = std::nullopt) {
    const auto state_json = SerializeMiniAppSessionSnapshot(session);
    std::optional<ReviewFailureContext> failure;
    if (review_failed) {
      const auto& question = quiz.CurrentQuestion(session.quiz);
      failure = ReviewFailureContext{question.id, question.skill_id};
    }
    session.snapshot_version =
        attempts.UpdateActiveTrainingSession(user_id, session.storage_session_id, session.snapshot_version,
                                             kMiniAppSessionContentVersion, state_json, failure, reference_view);
  }

  boost::json::array SavedSessions(std::int64_t user_id) {
    boost::json::array result;
    for (const auto& saved : attempts.LoadSavedTrainingSessions(user_id)) {
      boost::json::object item{{"id", saved.session_id}, {"subject_id", saved.subject_id}, {"available", false}};
      try {
        if (saved.content_version != kMiniAppSessionContentVersion)
          throw std::invalid_argument("old content version");
        const auto snapshot = ParseOwnedSession(saved, questions);
        boost::json::array topics, modes;
        for (const auto& topic : snapshot.topics)
          topics.emplace_back(SubjectTopicTitle(saved.subject_id, topic).value_or(topic));
        for (const auto mode : snapshot.modes)
          modes.emplace_back(TrainingModeName(mode));
        item["topics"] = std::move(topics);
        item["modes"] = std::move(modes);
        item["level"] = snapshot.selected_level;
        item["completed"] = snapshot.quiz.completed_question_ids.size();
        item["total"] = snapshot.quiz.session_goal;
        item["available"] = true;
        item["learning_route_id"] = snapshot.learning_route_id;
        item["shared_challenge_id"] = snapshot.shared_challenge_id;
      } catch (const std::exception&) {
        // Keep the stored snapshot. Incompatible content is not silent data loss.
      }
      result.emplace_back(std::move(item));
    }
    return result;
  }

  std::shared_ptr<SessionState> RequireSession(std::int64_t user_id) {
    RestoreSession(user_id);
    std::scoped_lock lock(sessions_mutex);
    const auto it = sessions.find(user_id);
    if (it == sessions.end()) {
      throw std::logic_error("no active Mini App session");
    }
    return it->second;
  }

  boost::json::object ResumeSavedSession(std::int64_t user_id, std::int64_t id) {
    // The database, not this process's cache, owns the active pointer. Another
    // worker may have parked or completed the session after the metadata read.
    for (int retry = 0; retry < 3; ++retry) {
      if (const auto receipt = attempts.LoadTrainingCompletion(user_id, id)) {
        if (const auto cached = FindSession(user_id); cached && cached->storage_session_id == id)
          EraseSession(user_id);
        return boost::json::parse(*receipt).as_object();
      }
      const auto active = attempts.LoadActiveTrainingSession(user_id);
      if (active && active->session_id == id && active->content_version == kMiniAppSessionContentVersion) {
        auto restored = ParseOwnedSession(*active, questions);
        return OfferSession(user_id, *StoreSession(user_id, std::move(restored)));
      }
      const auto saved = attempts.LoadSavedTrainingSessions(user_id);
      const auto found = std::ranges::find(saved, id, &ActiveTrainingSessionRecord::session_id);
      if (found == saved.end())
        continue;  // A concurrent resume/completion may have moved the pointer.
      if (found->content_version != kMiniAppSessionContentVersion)
        throw std::logic_error("Эта сохранённая тренировка недоступна.");
      auto restored = ParseOwnedSession(*found, questions);
      // Keep queue, attempts, assistance and XP; other sessions may have changed progress.
      const auto& subject = restored.quiz.selection.subject_id;
      restored.quiz.adaptive_state = attempts.GetAdaptiveState(user_id, subject);
      restored.quiz.topic_states = attempts.LoadTopicStates(user_id, subject);
      // Preserve the review classification of already planned/presented cards.
      try {
        restored.snapshot_version =
            attempts.ResumeTrainingSession(user_id, id, found->state_version, kMiniAppSessionContentVersion,
                                           SerializeMiniAppSessionSnapshot(restored));
        restored.presentation_needs_persist = false;
        return OfferSession(user_id, *StoreSession(user_id, std::move(restored)));
      } catch (const SavedTrainingSessionConflict&) {
        // Retry only the optimistic resume conflict, never a database failure.
      }
    }
    throw std::logic_error("Тренировка изменилась или недоступна. Обнови главный экран.");
  }

  std::shared_ptr<SessionState> FindSession(std::int64_t user_id) {
    std::scoped_lock lock(sessions_mutex);
    const auto it = sessions.find(user_id);
    return it == sessions.end() ? nullptr : it->second;
  }

  std::shared_ptr<SessionState> StoreSession(std::int64_t user_id, SessionState session) {
    if (session.presentation_needs_persist) {
      PersistSession(user_id, session);
      session.presentation_needs_persist = false;
    }
    auto stored = std::make_shared<SessionState>(std::move(session));
    std::scoped_lock lock(sessions_mutex);
    sessions.insert_or_assign(user_id, stored);
    return stored;
  }

  void EraseSession(std::int64_t user_id) {
    std::scoped_lock lock(sessions_mutex);
    sessions.erase(user_id);
  }

  void PrepareCurrent(SessionState& session) {
    const auto& question = quiz.CurrentQuestion(session.quiz);
    session.current_content_revision = question.content_revision;
    session.option_order.clear();

    const auto collect_options = [&session](const auto& task) {
      if constexpr (requires { task.options; }) {
        for (const auto& option : task.options) {
          session.option_order.push_back(option.id);
        }
        static thread_local std::mt19937 generator{std::random_device{}()};
        std::ranges::shuffle(session.option_order, generator);
      }
    };
    std::visit(collect_options, question.task);

    session.matching.reset();
    if (const auto* task = std::get_if<MatchingTask>(&question.task)) {
      session.matching.emplace(task->pairs.size());
    }
    session.current_attempt = session.quiz.queue.CurrentAttempts() + 1;
    if (session.current_attempt == 1)
      ++session.questions_started;
    session.quiz.answered = false;
    session.last_question_id.reset();
    session.last_feedback.reset();
  }

  boost::json::object SerializeMatching(const SessionState& session, const MatchingTask& task) const {
    if (!session.matching) {
      throw std::logic_error("matching question has no matching state");
    }
    const auto& round = *session.matching;
    boost::json::array left;
    boost::json::array right;
    left.reserve(round.Size());
    right.reserve(round.Size());

    for (std::size_t position = 0; position < round.Size(); ++position) {
      const auto left_pair = round.PairIndex(MatchingSide::kLeft, position);
      const auto right_pair = round.PairIndex(MatchingSide::kRight, position);
      left.emplace_back(boost::json::object{
          {"position", position},
          {"text", task.pairs.at(left_pair).left},
          {"matched", round.IsMatched(left_pair)},
          {"selected", round.IsSelected(MatchingSide::kLeft, left_pair)},
      });
      right.emplace_back(boost::json::object{
          {"position", position},
          {"text", task.pairs.at(right_pair).right},
          {"matched", round.IsMatched(right_pair)},
          {"selected", round.IsSelected(MatchingSide::kRight, right_pair)},
      });
    }

    return {
        {"left", std::move(left)},         {"right", std::move(right)},    {"revision", round.Revision()},
        {"matched", round.MatchedCount()}, {"mistakes", round.Mistakes()}, {"last_mismatch", round.LastMismatch()},
        {"total", round.Size()},
    };
  }

  boost::json::object SerializeQuestion(const SessionState& session) const {
    const auto& question = quiz.CurrentQuestion(session.quiz);
    boost::json::array tags;
    for (const auto& tag : question.tags)
      tags.emplace_back(tag);

    boost::json::object task;
    if (const auto* single = std::get_if<SingleChoiceTask>(&question.task)) {
      task["type"] = "single_choice";
      boost::json::array options;
      for (const auto& id : session.option_order) {
        options.emplace_back(boost::json::object{{"id", id}, {"text", OptionText(question, id)}});
      }
      task["options"] = std::move(options);
      static_cast<void>(single);
    } else if (const auto* multiple = std::get_if<MultipleChoiceTask>(&question.task)) {
      task["type"] = "multiple_choice";
      boost::json::array options;
      for (const auto& id : session.option_order) {
        options.emplace_back(boost::json::object{{"id", id}, {"text", OptionText(question, id)}});
      }
      task["options"] = std::move(options);
      static_cast<void>(multiple);
    } else if (std::holds_alternative<ShortAnswerTask>(question.task)) {
      task["type"] = "short_answer";
    } else if (const auto* matching = std::get_if<MatchingTask>(&question.task)) {
      task["type"] = "matching";
      task["board"] = SerializeMatching(session, *matching);
    }

    boost::json::object result{
        {"id", question.id},
        {"public_id", question.public_id},
        {"content_revision", question.content_revision},
        {"shareable", !bot_username.empty() && SharedChallengeForQuestion(question) != nullptr},
        {"topic", question.topic},
        {"topic_title", std::string(SubjectTopicTitle(question.subject_id, question.topic).value_or(question.topic))},
        {"skill_id", question.skill_id},
        {"question_family_id", question.question_family_id},
        {"evidence_type", QuestionEvidenceTypeName(question.evidence_type)},
        {"transfer", question.transfer},
        {"kind", QuestionKindName(question.kind)},
        {"level", question.level},
        {"standard", question.standard},
        {"tags", std::move(tags)},
        {"text", question.text},
        {"task", std::move(task)},
    };
    if (question.code)
      result["code"] = *question.code;
    if (question.sample_language)
      result["sample_language"] = *question.sample_language;
    boost::json::array references;
    if (question.subject_id == kCppSubjectId) {
      for (const auto* entry : ReferencesForQuestion(question))
        references.emplace_back(boost::json::object{{"id", entry->id}, {"title", entry->title}});
    }
    result["references"] = std::move(references);
    result["assisted"] = Assisted(session, question.id);
    return result;
  }

  std::optional<boost::json::object> FeedbackContent(const SessionState& session) {
    if (!session.last_question_id || !session.last_feedback)
      return std::nullopt;
    const auto* revision = session.last_feedback->if_contains("content_revision");
    const auto* id = session.last_feedback->if_contains("question_id");
    if (!id || !id->is_string() || id->as_string() != *session.last_question_id || !revision ||
        !revision->is_string() ||
        (!session.current_content_revision.empty() && revision->as_string() != session.current_content_revision))
      return std::nullopt;
    const auto archived = attempts.LoadQuestionContent(*session.last_question_id, CopyString(revision->as_string()));
    if (!archived)
      return std::nullopt;
    return ParseFeedbackContent(*archived, *session.last_question_id, CopyString(revision->as_string()));
  }

  const TheoryBlock* FeedbackTheory(const SessionState& session, const std::optional<boost::json::object>& content) {
    if (session.quiz.selection.subject_id != kCppSubjectId)
      return nullptr;
    if (content) {
      const auto* family = content->if_contains("question_family_id");
      return FindTheoryForQuestion(CopyString(content->at("skill_id").as_string()),
                                   family && family->is_string() ? CopyString(family->as_string()) : "");
    }
    if (session.last_feedback->contains("content_revision"))
      return nullptr;  // A missing archive must never select from today's bank.
    const auto* skill = session.last_feedback->if_contains("skill_id");
    const auto* family = session.last_feedback->if_contains("question_family_id");
    if (skill && skill->is_string())
      return FindTheoryForQuestion(CopyString(skill->as_string()),
                                   family && family->is_string() ? CopyString(family->as_string()) : "");
    // Legacy revisionless v2 feedback has no mechanism identity. Preserve its
    // primary skill help without guessing today's family or disclosing its key.
    return FindTheoryForSkill(quiz.GetQuestion(*session.last_question_id).skill_id);
  }

  void RecordContact(std::int64_t user_id, const SessionState& session, std::string_view kind,
                     std::string_view reference_id = {}, std::string_view reference_revision = {}) {
    if (session.quiz.answered && (!session.last_question_id || !session.last_feedback))
      throw std::logic_error("answered session has no contact context");
    const auto question_id = session.quiz.answered ? *session.last_question_id : quiz.CurrentQuestion(session.quiz).id;
    std::string revision = session.current_content_revision;
    if (session.quiz.answered) {
      const auto* archived = session.last_feedback->if_contains("content_revision");
      revision = archived && archived->is_string() ? std::string(archived->as_string()) : "";
    }
    attempts.RecordStudyContact(
        user_id, session.storage_session_id, session.snapshot_version,
        {question_id, revision, session.current_attempt, kind, reference_id, reference_revision});
  }

  boost::json::object OfferSession(std::int64_t user_id, const SessionState& session) {
    boost::json::array modes;
    for (const auto mode : session.modes) {
      modes.emplace_back(TrainingModeName(mode));
    }
    boost::json::array topics;
    for (const auto& topic : session.topics)
      topics.emplace_back(topic);

    boost::json::object result{
        {"status", "active"},
        {"session_id", session.storage_session_id},
        {"subject_id", session.quiz.selection.subject_id},
        {"learning_route_id", session.learning_route_id},
        {"shared_challenge_id", session.shared_challenge_id},
        {"daily_day", session.daily_day},
        {"delayed_practice_id", session.delayed_practice_id},
        {"phase", session.quiz.answered ? "feedback" : "question"},
        {"modes", std::move(modes)},
        {"topics", std::move(topics)},
        {"selected_level", session.selected_level},
        {"tracks_level_progress", session.tracks_level_progress},
        {"progress",
         boost::json::object{
             {"question_number", session.questions_started},
             {"session_goal", session.quiz.session_goal},
             {"completed", session.quiz.completed_question_ids.size()},
             {"attempt", session.current_attempt},
             {"total_attempts", session.quiz.total_attempts},
             {"correct_attempts", session.quiz.correct_attempts},
             {"current_streak", session.quiz.current_streak},
             {"clean_streak", session.clean_streak},
             {"best_streak", session.quiz.best_streak},
             {"adaptive_level", session.quiz.adaptive_state.level},
             {"xp_gained", session.xp_gained},
             {"repair_phase", session.current_attempt > 1},
             {"repairs_remaining", session.quiz.queue.RepairPending().size()},
         }},
    };
    if (!session.quiz.training_plan.questions.empty()) {
      result["training_plan"] = SerializeTrainingPlan(session.quiz.training_plan);
    }
    if (session.quiz.answered) {
      if (!session.last_feedback) {
        throw std::logic_error("answered session has no feedback");
      }
      auto feedback = *session.last_feedback;
      if (!feedback.at("correct").as_bool()) {
        const auto content = FeedbackContent(session);
        feedback["theory_available"] = FeedbackTheory(session, content) != nullptr;
        // Resolve availability from the pinned archive, including older false flags.
        {
          feedback["answer_available"] = content && AnswerHelp(*content).has_value();
          const auto* explanation = content ? content->if_contains("explanation") : nullptr;
          feedback["explanation_available"] =
              explanation && explanation->is_string() &&
              explanation->as_string().find_first_not_of(" \t\r\n") != std::string::npos;
        }
      }
      result["feedback"] = std::move(feedback);
    } else {
      result["question"] = SerializeQuestion(session);
      const auto& question = quiz.CurrentQuestion(session.quiz);
      result.at("progress").as_object()["topic_level"] = quiz.TopicLevel(session.quiz, question.topic);
    }
    // Persist before returning content. A lost HTTP response may conservatively
    // overcount exposure, but never creates a clean learning result.
    std::string_view kind = "question_delivered";
    if (session.quiz.answered) {
      const auto& feedback = *session.last_feedback;
      const auto* revealed = feedback.if_contains("answer_revealed");
      kind = feedback.at("correct").as_bool() || (revealed && revealed->as_bool()) ? "answer_revealed"
                                                                                   : "feedback_delivered";
    }
    RecordContact(user_id, session, kind);
    if (help_economy_enabled) {
      const auto question_id =
          session.quiz.answered ? *session.last_question_id : quiz.CurrentQuestion(session.quiz).id;
      const std::string_view current_revision = session.current_content_revision;
      const auto revision = session.quiz.answered ? AnsweredPresentationRevision(session) : current_revision;
      const auto budget = attempts.LoadAnswerRevealBudget(user_id, session.storage_session_id, question_id, revision);
      const bool can_reveal = budget.already_revealed || budget.free_available || budget.tokens > 0;
      const int cost = budget.already_revealed || budget.free_available ? 0 : 1;
      result["answer_reveal_budget"] = boost::json::object{
          {"tokens", budget.tokens},
          {"free_available", budget.free_available},
          {"already_revealed", budget.already_revealed},
          {"can_reveal", can_reveal},
          {"token_cost", can_reveal ? boost::json::value(cost) : boost::json::value(nullptr)},
      };
    }
    return result;
  }

  boost::json::object ApplySubmission(std::int64_t user_id, SessionState& session, const Question& question,
                                      std::string_view storage_answer, std::string display_answer,
                                      AnswerSubmission submission) {
    if (submission.result == AnswerResult::kUnknownOption) {
      throw std::invalid_argument("answer contains an unknown option");
    }

    // A restored or concurrently prepared training can carry stale progress.
    // Rebase the adaptive calculation without changing its learning queue.
    const auto& subject = session.quiz.selection.subject_id;
    if (question.subject_id != subject || submission.session.selection.subject_id != subject)
      throw std::logic_error("answer subject does not match training");
    submission.session.adaptive_state = attempts.GetAdaptiveState(user_id, subject);
    submission.session.topic_states = attempts.LoadTopicStates(user_id, subject);
    const auto previous_adaptive_state = submission.session.adaptive_state;
    const auto previous_topic_state = quiz.TopicState(submission.session, question.topic);
    const int previous_level = previous_adaptive_state.level;
    const int previous_topic_level = previous_topic_state.level;
    const bool recent_reveal = attempts.HasRecentAnswerReveal(user_id, subject, question.id, question.content_revision);
    const bool assisted = Assisted(session, question.id) || recent_reveal;
    const bool correct = submission.result == AnswerResult::kCorrect;
    const int practiced_level = session.quiz.training_plan.questions.empty() ? session.selected_level : question.level;
    const bool application = question.evidence_type == QuestionEvidenceType::kApplication;
    if (submission.completed && !assisted) {
      if (CanApplyLevelEvidence(session.tracks_level_progress, practiced_level, previous_level)) {
        submission.session.adaptive_state =
            ApplyAdaptiveEvidence(previous_adaptive_state, question.level, correct, submission.attempts,
                                  question.question_family_id, application);
      }
      if (CanApplyLevelEvidence(session.tracks_level_progress, practiced_level, previous_topic_level)) {
        submission.session.topic_states.insert_or_assign(
            question.topic, ApplyAdaptiveEvidence(previous_topic_state, question.level, correct, submission.attempts,
                                                  question.question_family_id, application));
      }
    }

    const auto next_topic_state = quiz.TopicState(submission.session, question.topic);
    const bool theory_available =
        subject == kCppSubjectId && FindTheoryForQuestion(question.skill_id, question.question_family_id) != nullptr;

    std::optional<SessionState> next_session;
    std::optional<boost::json::object> next_feedback;
    const auto recorded = attempts.RecordSubmission(
        SubmissionRecord{
            .user_id = user_id,
            .session_id = session.storage_session_id,
            .question_id = question.id,
            .topic = question.topic,
            .skill_id = question.skill_id,
            .question_family_id = question.question_family_id,
            .evidence_type = question.evidence_type,
            .transfer = question.transfer,
            .answer = storage_answer,
            .correct = correct,
            .completed = submission.completed,
            .assisted = assisted,
            .attempt_number = submission.attempts,
            .topic_level = next_topic_state.level,
            .topic_level_evidence = next_topic_state.evidence,
            .adaptive_level = submission.session.adaptive_state.level,
            .adaptive_level_evidence = submission.session.adaptive_state.evidence,
            .content_revision = question.content_revision,
            .topic_promotion = next_topic_state.promotion,
            .adaptive_promotion = submission.session.adaptive_state.promotion,
            .subject_id = subject,
        },
        ActiveSessionUpdate{
            .expected_version = session.snapshot_version,
            .content_version = kMiniAppSessionContentVersion,
            .build_state_json =
                [&](const RecordSubmissionOutcome& outcome) {
                  SessionState candidate = session;
                  candidate.quiz = submission.session;
                  if (assisted && correct && submission.completed && submission.attempts == 1) {
                    --candidate.quiz.first_try_correct;
                    ++candidate.assisted_first_try_correct;
                  }
                  candidate.clean_streak = correct && submission.completed && submission.attempts == 1 && !assisted
                                               ? session.clean_streak + 1
                                               : 0;
                  candidate.xp_gained += outcome.xp_gained;
                  candidate.snapshot_version = session.snapshot_version + 1;

                  boost::json::object feedback{
                      {"question_id", question.id},
                      {"public_id", question.public_id},
                      {"content_revision", question.content_revision},
                      {"skill_id", question.skill_id},
                      {"question_family_id", question.question_family_id},
                      {"generated", session.quiz.generated_vector.has_value()},
                      {"shareable", !bot_username.empty() && SharedChallengeForQuestion(question) != nullptr},
                      {"correct", correct},
                      {"completed", submission.completed},
                      {"assisted", assisted},
                      {"attempts", submission.attempts},
                      {"answer", display_answer},
                      {"theory_available", !correct && theory_available},
                      {"theory_viewed", TheoryViewed(session, question.id)},
                      {"answer_available", !correct && !std::holds_alternative<MatchingTask>(question.task)},
                      {"explanation_available", question.explanation.find_first_not_of(" \t\r\n") != std::string::npos},
                      {"previous_topic_level", previous_topic_level},
                      {"topic_level", next_topic_state.level},
                      {"previous_adaptive_level", previous_level},
                      {"adaptive_level", candidate.quiz.adaptive_state.level},
                      {"xp_gained", outcome.xp_gained},
                  };
                  if (submission.completed) {
                    feedback["explanation"] = question.explanation;
                    if (const auto* single = std::get_if<SingleChoiceTask>(&question.task))
                      feedback["correct_answer"] = OptionText(question, single->correct_option_id);
                    if (question.source)
                      feedback["source"] = *question.source;
                  }
                  if (outcome.skill_mastery) {
                    const auto& mastery = *outcome.skill_mastery;
                    const auto* skill = FindSkill(mastery.skill_id, subject);
                    feedback["skill_mastery"] = boost::json::object{
                        {"skill_id", mastery.skill_id},
                        {"skill_title", skill == nullptr ? mastery.skill_id : std::string(skill->title)},
                        {"previous", SkillMasteryStatusName(mastery.previous)},
                        {"current", SkillMasteryStatusName(mastery.current)},
                        {"successful_families", mastery.successful_family_count},
                        {"clean_families", mastery.clean_family_count},
                        {"application_families", mastery.application_family_count},
                        {"transfer_families", mastery.transfer_family_count},
                    };
                  }
                  if (!outcome.rewards_unlocked.empty()) {
                    boost::json::array rewards;
                    for (const auto& id : outcome.rewards_unlocked) {
                      const auto* reward = FindXpReward(id);
                      if (reward != nullptr) {
                        rewards.emplace_back(boost::json::object{{"id", reward->id}, {"title", reward->title}});
                      }
                    }
                    feedback["rewards_unlocked"] = std::move(rewards);
                  }

                  candidate.last_question_id = question.id;
                  candidate.last_feedback = feedback;
                  next_feedback = feedback;
                  next_session = std::move(candidate);
                  return SerializeMiniAppSessionSnapshot(*next_session);
                },
            .expected_progress = AnswerProgressExpectation{previous_adaptive_state, previous_topic_state},
            .expected_recent_reveal = recent_reveal,
        });

    if (recorded.result == RecordSubmissionResult::kDuplicate) {
      const auto stored = attempts.LoadActiveTrainingSession(user_id);
      if (!stored || stored->session_id != session.storage_session_id ||
          stored->content_version != kMiniAppSessionContentVersion) {
        throw std::logic_error("cannot recover the already recorded Mini App answer");
      }
      session = ParseOwnedSession(*stored, questions);
      if (!session.last_feedback) {
        throw std::logic_error("restored Mini App answer has no feedback");
      }
      return *session.last_feedback;
    }
    if (!next_session || !next_feedback) {
      throw std::logic_error("active Mini App session update was not built");
    }
    session = std::move(*next_session);
    return std::move(*next_feedback);
  }
};

MiniAppService::MiniAppService(const QuestionBank& questions, std::string database_url, std::int64_t feedback_admin_id,
                               std::string bot_username, bool linux_enabled, bool help_economy_enabled)
    : MiniAppService(questions, std::make_shared<DatabaseConnectionPool>(std::move(database_url), 1), feedback_admin_id,
                     std::move(bot_username), linux_enabled, help_economy_enabled) {}

MiniAppService::MiniAppService(const QuestionBank& questions, std::shared_ptr<DatabaseConnectionPool> connection_pool,
                               std::int64_t feedback_admin_id, std::string bot_username, bool linux_enabled,
                               bool help_economy_enabled)
    : impl_(std::make_unique<Impl>(questions, std::move(connection_pool), feedback_admin_id, std::move(bot_username),
                                   linux_enabled, help_economy_enabled)) {}

MiniAppService::~MiniAppService() = default;

namespace {

boost::json::object FeedbackReceipt(const CardFeedbackRecord& record) {
  return {{"feedback_id", record.id},
          {"public_id", record.submission.public_id},
          {"content_revision", record.submission.content_revision},
          {"status", record.status}};
}

std::int64_t FeedbackRequestNumber(const boost::json::object& request, std::string_view key) {
  const auto number = RequireSize(request, key);
  if (number > static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max())) {
    throw std::invalid_argument("feedback identifier is too large");
  }
  return static_cast<std::int64_t>(number);
}

std::string RequireUuid(const boost::json::object& request, std::string_view key) {
  auto value = RequireString(request, key, 36);
  if (value.size() != 36) {
    throw std::invalid_argument("request identifier must be a UUID");
  }
  for (std::size_t i = 0; i < value.size(); ++i) {
    const char ch = value[i];
    const bool separator = i == 8 || i == 13 || i == 18 || i == 23;
    if ((separator && ch != '-') || (!separator && !((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')))) {
      throw std::invalid_argument("request identifier must be a lowercase UUID");
    }
  }
  return value;
}

}  // namespace

bool MiniAppService::CheckReady() {
  return impl_->questions.Size() > 0 && impl_->attempts.CheckReady();
}

boost::json::object MiniAppService::Statistics(std::int64_t user_id, const boost::json::object& request) {
  if (!IsFeedbackAdmin(user_id)) {
    throw FeedbackAccessDenied("Статистика доступна только владельцу приложения.");
  }
  const auto days = RequireSize(request, "days");
  if (days < 1 || days > 90) {
    throw std::invalid_argument("Выбери период от 1 до 90 дней.");
  }
  auto result = boost::json::parse(impl_->attempts.BetaStatistics(static_cast<int>(days))).as_object();
  result["shared_challenges"] = boost::json::parse(impl_->attempts.SharedChallengeStatistics(static_cast<int>(days)));
  return result;
}

boost::json::object MiniAppService::ShareChallenge(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto session = impl_->RequireSession(user_id);
  ValidateRequestedSession(*session, request);
  const auto& question = session->quiz.answered ? impl_->quiz.GetQuestion(session->quiz, *session->last_question_id)
                                                : impl_->quiz.CurrentQuestion(session->quiz);
  if (RequireString(request, "question_id", 256) != question.id ||
      RequireString(request, "content_revision", 64) != question.content_revision)
    throw std::logic_error("Карточка уже сменилась. Открой отправку на текущем задании.");
  const auto* challenge = SharedChallengeForQuestion(question);
  if (challenge == nullptr || impl_->bot_username.empty())
    throw std::invalid_argument("Отправка этого задания пока недоступна.");
  std::string text = "C++ Recall · " + question.public_id + "\n\n" + question.text;
  if (question.code)
    text += "\n\n" + *question.code;
  return {{"url", "https://t.me/" + impl_->bot_username + "?startapp=" + std::string(challenge->id)},
          {"text", std::move(text)}};
}

boost::json::object MiniAppService::Friends(std::int64_t user_id, const boost::json::object& request) {
  const auto action = RequireString(request, "action", 16);
  if (action == "discovery") {
    return {{"enabled", impl_->attempts.FriendDiscoveryEnabled(user_id)}};
  }
  if (action == "discovery_set") {
    const auto* enabled = request.if_contains("enabled");
    if (enabled == nullptr || !enabled->is_bool())
      throw std::invalid_argument("Некорректная настройка.");
    impl_->attempts.SetFriendDiscovery(user_id, enabled->as_bool());
    return {{"enabled", enabled->as_bool()}};
  }
  if (action == "discover") {
    if (impl_->bot_username.empty())
      throw std::invalid_argument("Поиск недоступен.");
    return {{"url", "https://t.me/" + impl_->bot_username + "?start=find_friends"}};
  }
  if (action == "invite") {
    if (impl_->bot_username.empty())
      throw std::invalid_argument("Приглашения недоступны.");
    std::array<unsigned char, 16> bytes{};
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1)
      throw std::runtime_error("secure invite generation failed");
    constexpr std::string_view hex = "0123456789abcdef";
    std::string token;
    for (const auto byte : bytes) {
      token.push_back(hex[byte >> 4]);
      token.push_back(hex[byte & 15]);
    }
    token = impl_->attempts.CreateFriendInvite(user_id, token);
    return {{"url", "https://t.me/" + impl_->bot_username + "?startapp=friend_" + token}};
  }
  if (action == "revoke") {
    impl_->attempts.RevokeFriendInvite(user_id);
  } else if (action == "accept") {
    const auto token = RequireString(request, "token", 32);
    if (token.size() != 32 || token.find_first_not_of("0123456789abcdef") != std::string::npos)
      throw std::invalid_argument("Приглашение недоступно.");
    impl_->attempts.AcceptFriendInvite(user_id, token);
  } else if (action == "remove" || action == "block") {
    const auto id = RequireString(request, "friendship_id", 18);
    if (id.find_first_not_of("0123456789") != std::string::npos)
      throw std::invalid_argument("Связь недоступна.");
    impl_->attempts.RemoveFriend(user_id, id, action == "block");
  } else if (action != "list") {
    throw std::invalid_argument("Неизвестное действие.");
  }
  boost::json::array friends;
  for (const auto& item : impl_->attempts.ListFriends(user_id))
    friends.emplace_back(boost::json::object{{"id", item.id}});
  return {{"friends", std::move(friends)}};
}

boost::json::object MiniAppService::ShareAchievement(std::int64_t user_id, const boost::json::object& request) {
  const auto id = RequireString(request, "achievement_id", 64);
  const auto item = std::ranges::find(kAchievementCatalog, id, &AchievementDefinition::id);
  if (item == kAchievementCatalog.end() || impl_->bot_username.empty() ||
      !impl_->attempts.OwnsAchievement(user_id, id)) {
    throw std::invalid_argument("эта медаль недоступна для отправки");
  }
  std::string text = "🏅 C++ Recall · Достижение\n«";
  text.append(item->title);
  text += "»\n";
  text.append(item->description);
  text += "\n\nПрактика C++, не профессиональная аттестация. Попробуй и ты!";
  boost::json::object result;
  result["url"] = "https://t.me/" + impl_->bot_username + "?startapp=medal";
  result["text"] = std::move(text);
  result["kind"] = "achievement";
  return result;
}

boost::json::object MiniAppService::RecordActivity(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto visit = RequireUuid(request, "visit_id");
  const auto sequence = FeedbackRequestNumber(request, "sequence");
  if (sequence > 1'000'000'000) {
    throw std::invalid_argument("activity sequence is too large");
  }
  std::string context = "home";
  std::string question_id;
  std::string kind;
  std::int64_t session_id = 0;
  const bool visible = OptionalBoolean(request, "visible");
  const auto requested_context = RequireString(request, "context", 16);
  if (!visible) {
    context = "hidden";
  } else if (requested_context == "admin" && IsFeedbackAdmin(user_id)) {
    context = "admin";
  } else if (requested_context == "report") {
    context = "report";
  } else if (requested_context == "shared-challenge" || requested_context == "coding") {
    // A preview or ungraded local function must not count as work on an unrelated saved card.
    context = "home";
  } else {
    impl_->RestoreSession(user_id);
    if (const auto session = impl_->FindSession(user_id)) {
      session_id = session->storage_session_id;
      const auto& question = session->quiz.answered ? impl_->quiz.GetQuestion(session->quiz, *session->last_question_id)
                                                    : impl_->quiz.CurrentQuestion(session->quiz);
      question_id = question.id;
      context = session->quiz.answered ? "feedback" : "question";
      if (requested_context == "theory" && Assisted(*session, question_id)) {
        context = "theory";
      }
      const auto review = session->quiz.review_states.find(question_id);
      kind = session->current_attempt > 1                  ? "repair"
             : review == session->quiz.review_states.end() ? "new"
             : review->second.due                          ? "review"
                                                           : "early_review";
    }
  }
  return {
      {"accepted", impl_->attempts.RecordActivity(user_id, visit, sequence, session_id, question_id, context, kind)}};
}

bool MiniAppService::IsFeedbackAdmin(std::int64_t user_id) const noexcept {
  return impl_->feedback_admin_id > 0 && user_id == impl_->feedback_admin_id;
}

boost::json::object MiniAppService::SubmitCardFeedback(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto request_id = RequireString(request, "request_id", 36);
  if (request_id.size() != 36) {
    throw std::invalid_argument("feedback request_id must be a UUID");
  }
  for (std::size_t i = 0; i < request_id.size(); ++i) {
    const bool separator = i == 8 || i == 13 || i == 18 || i == 23;
    const char ch = request_id[i];
    if ((separator && ch != '-') || (!separator && !((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')))) {
      throw std::invalid_argument("feedback request_id must be a lowercase UUID");
    }
  }
  const auto question_id = RequireString(request, "question_id", 256);
  const auto revision = RequireString(request, "content_revision", 64);
  const auto phase = RequireString(request, "phase", 16);
  const auto category = RequireString(request, "category", 32);
  const auto comment = RequireString(request, "comment", 8000);
  if (phase == "catalog" && !IsFeedbackAdmin(user_id))
    throw FeedbackAccessDenied("Каталог карточек доступен только владельцу приложения.");
  // A lost response can be retried even after the session has finished or the bank has changed.
  if (const auto existing = impl_->attempts.FindCardFeedback(user_id, request_id)) {
    const auto& first = existing->submission;
    if (first.question_id != question_id || first.content_revision != revision || first.phase != phase ||
        first.category != category || first.comment != comment) {
      throw std::logic_error("Этот номер запроса уже использован для другого отзыва.");
    }
    return FeedbackReceipt(*existing);
  }
  if (phase == "catalog") {
    const auto* question = impl_->questions.Find(question_id);
    if (!question || question->content_revision != revision)
      throw std::logic_error("Редакция карточки изменилась. Обнови каталог.");
    impl_->attempts.EnsureUser(user_id);
    return FeedbackReceipt(impl_->attempts.SaveCardFeedback({
        .user_id = user_id,
        .session_id = 0,
        .request_id = request_id,
        .question_id = question_id,
        .public_id = question->public_id,
        .content_revision = revision,
        .content_snapshot_json = question->content_snapshot_json,
        .phase = phase,
        .category = category,
        .comment = comment,
    }));
  }
  const auto session = impl_->RequireSession(user_id);
  const auto expected_phase = session->quiz.answered ? "feedback" : "question";
  const auto presented_id =
      session->quiz.answered ? *session->last_question_id : impl_->quiz.CurrentQuestion(session->quiz).id;
  if (phase != expected_phase || question_id != presented_id) {
    throw std::logic_error("Карточка уже сменилась. Открой форму отзыва на текущей карточке.");
  }
  std::string presented_revision;
  if (session->quiz.answered) {
    const auto* stored_revision = session->last_feedback->if_contains("content_revision");
    if (!stored_revision || !stored_revision->is_string() || stored_revision->as_string().empty()) {
      throw std::logic_error("Редакция сохранённого ответа неизвестна. Отзыв на неё недоступен.");
    }
    presented_revision = CopyString(stored_revision->as_string());
  } else {
    presented_revision = impl_->quiz.CurrentQuestion(session->quiz).content_revision;
  }
  if (revision != presented_revision) {
    throw std::logic_error("Редакция карточки изменилась. Открой форму отзыва заново.");
  }
  const auto snapshot = impl_->attempts.LoadQuestionContent(question_id, revision);
  if (!snapshot) {
    throw std::logic_error("Эта редакция карточки недоступна. Обнови приложение.");
  }
  const auto content = boost::json::parse(*snapshot).as_object();
  const auto record = impl_->attempts.SaveCardFeedback({
      .user_id = user_id,
      .session_id = session->storage_session_id,
      .request_id = request_id,
      .question_id = question_id,
      .public_id = CopyString(content.at("public_id").as_string()),
      .content_revision = revision,
      .content_snapshot_json = *snapshot,
      .phase = phase,
      .category = category,
      .comment = comment,
  });
  return FeedbackReceipt(record);
}

namespace {

// Fold ASCII and Russian Cyrillic without depending on the process locale.
std::string CatalogSearchKey(std::string_view input) {
  std::string result(input);
  for (std::size_t i = 0; i < result.size(); ++i) {
    const auto c = static_cast<unsigned char>(result[i]);
    if (c >= 'A' && c <= 'Z') {
      result[i] = static_cast<char>(c + ('a' - 'A'));
    } else if (c == 0xd0 && i + 1 < result.size()) {
      const auto next = static_cast<unsigned char>(result[i + 1]);
      if (next >= 0x90 && next <= 0x9f) {
        result[++i] = static_cast<char>(next + 0x20);
      } else if (next >= 0xa0 && next <= 0xaf) {
        result[i] = static_cast<char>(0xd1);
        result[++i] = static_cast<char>(next - 0x20);
      } else if (next == 0x81) {
        result[i] = static_cast<char>(0xd1);
        result[++i] = static_cast<char>(0x91);
      }
    }
  }
  return result;
}

std::string CatalogOptionalText(const boost::json::object& request, std::string_view key, std::size_t limit) {
  const auto* value = request.if_contains(key);
  if (!value)
    return {};
  if (!value->is_string() || value->as_string().size() > limit)
    throw std::invalid_argument("invalid catalog filter");
  return CopyString(value->as_string());
}

}  // namespace

boost::json::object MiniAppService::AdminCardCatalog(std::int64_t user_id, const boost::json::object& request) {
  if (!IsFeedbackAdmin(user_id))
    throw FeedbackAccessDenied("Каталог карточек доступен только владельцу приложения.");
  const auto page_size = request.contains("page_size") ? RequireSize(request, "page_size") : 20;
  const auto requested_page = request.contains("page") ? RequireSize(request, "page") : 1;
  if ((page_size != 20 && page_size != 50 && page_size != 100) || requested_page == 0)
    throw std::invalid_argument("invalid catalog pagination");
  const auto query = CatalogSearchKey(CatalogOptionalText(request, "query", 512));
  const auto topic = CatalogOptionalText(request, "topic", 256);
  const auto filter = request.contains("filter") ? RequireString(request, "filter", 32) : "all";
  constexpr std::array<std::string_view, 6> filters{"all", "missing", "no_theory", "issues", "unchecked", "checked"};
  if (std::ranges::find(filters, filter) == filters.end())
    throw std::invalid_argument("invalid catalog state filter");
  const auto anchor_id = CatalogOptionalText(request, "anchor_id", 256);
  const auto direction = CatalogOptionalText(request, "direction", 8);
  const bool valid_direction = direction.empty() || direction == "next" || direction == "prev";
  if (!valid_direction || (!direction.empty() && anchor_id.empty()))
    throw std::invalid_argument("invalid catalog navigation");
  const auto* anchor = anchor_id.empty() ? nullptr : impl_->questions.Find(anchor_id);
  if (!anchor_id.empty() && !anchor)
    throw std::invalid_argument("Карточка не найдена.");

  const auto reviews = impl_->attempts.LoadCatalogReviews(user_id);
  const auto counts = impl_->attempts.LoadOpenCardFeedbackCounts();
  std::vector<const Question*> cards;
  for (const auto& id : impl_->questions.QuestionIds())
    cards.push_back(&impl_->questions.Get(id));
  std::ranges::sort(cards, {}, [](const Question* q) { return q->public_id; });

  struct CatalogRow {
    const Question* question;
    bool reference;
    bool theory;
    bool reviewed;
    std::int64_t open_feedback;
  };
  std::vector<CatalogRow> matching;
  std::map<std::string, std::size_t> topics;
  std::size_t missing = 0;
  std::size_t checked = 0;
  for (const auto* q : cards) {
    const auto reviewed = reviews.find(q->id);
    const auto count = counts.find(q->id);
    const CatalogRow row{
        q,
        !ReferencesForQuestion(*q).empty(),
        FindTheoryForQuestion(q->skill_id, q->question_family_id) != nullptr,
        reviewed != reviews.end() && reviewed->second == q->content_revision,
        count == counts.end() ? std::int64_t{0} : count->second,
    };
    const auto card_topic = q->subject_id + ":" + q->topic;
    ++topics[card_topic];
    if (!row.reference)
      ++missing;
    if (row.reviewed)
      ++checked;
    if (!topic.empty() && topic != card_topic)
      continue;
    if ((filter == "missing" && row.reference) || (filter == "no_theory" && row.theory) ||
        (filter == "issues" && row.open_feedback == 0) || (filter == "unchecked" && row.reviewed) ||
        (filter == "checked" && !row.reviewed))
      continue;
    const auto contains = [&](std::string_view value) {
      return CatalogSearchKey(value).find(query) != std::string::npos;
    };
    if (!query.empty() && !contains(q->id) && !contains(q->public_id) && !contains(q->text) &&
        (!q->code || !contains(*q->code)))
      continue;
    matching.push_back(row);
  }

  const auto total = matching.size();
  const auto pages = std::max<std::size_t>(1, (total + page_size - 1) / page_size);
  auto page = std::min(requested_page, pages);
  std::string selected_id;
  if (anchor && !matching.empty()) {
    std::size_t index = 0;
    while (index < total && matching[index].question->public_id < anchor->public_id)
      ++index;
    const bool found = index < total && matching[index].question->id == anchor->id;
    if (direction == "next") {
      if (found)
        ++index;
      if (index < total)
        selected_id = matching[index].question->id;
    } else if (direction == "prev") {
      if (index > 0) {
        --index;
        selected_id = matching[index].question->id;
      }
    }
    page = std::min(index / page_size + 1, pages);
  }

  boost::json::array items;
  const auto offset = (page - 1) * page_size;
  for (auto i = offset; i < std::min(total, offset + page_size); ++i) {
    const auto& row = matching[i];
    const auto* q = row.question;
    items.emplace_back(boost::json::object{
        {"id", q->id},
        {"public_id", q->public_id},
        {"subject_id", q->subject_id},
        {"topic", q->topic},
        {"level", q->level},
        {"kind", QuestionKindName(q->kind)},
        {"text", q->text},
        {"content_revision", q->content_revision},
        {"has_reference", row.reference},
        {"has_theory", row.theory},
        {"reviewed", row.reviewed},
        {"open_feedback", row.open_feedback},
    });
  }
  boost::json::array topic_list;
  for (const auto& [id, count] : topics)
    topic_list.emplace_back(boost::json::object{{"id", id}, {"count", count}});
  return {{"items", std::move(items)},
          {"topics", std::move(topic_list)},
          {"page", page},
          {"page_size", page_size},
          {"pages", pages},
          {"total", total},
          {"bank_total", cards.size()},
          {"missing", missing},
          {"checked", checked},
          {"selected_id", selected_id}};
}

boost::json::object MiniAppService::AdminCardDetail(std::int64_t user_id, const boost::json::object& request) {
  if (!IsFeedbackAdmin(user_id))
    throw FeedbackAccessDenied("Каталог карточек доступен только владельцу приложения.");
  const auto* q = impl_->questions.Find(RequireString(request, "question_id", 256));
  if (!q)
    throw std::invalid_argument("Карточка не найдена.");
  boost::json::array references;
  for (const auto* entry : ReferencesForQuestion(*q))
    references.emplace_back(SerializeTheory(*entry));
  boost::json::value theory;
  if (const auto* block = FindTheoryForQuestion(q->skill_id, q->question_family_id))
    theory = SerializeTheory(*block);
  return {{"content", boost::json::parse(q->content_snapshot_json)},
          {"content_revision", q->content_revision},
          {"references", std::move(references)},
          {"theory", std::move(theory)}};
}

boost::json::object MiniAppService::AdminCardReviewed(std::int64_t user_id, const boost::json::object& request) {
  if (!IsFeedbackAdmin(user_id))
    throw FeedbackAccessDenied("Каталог карточек доступен только владельцу приложения.");
  const auto* q = impl_->questions.Find(RequireString(request, "question_id", 256));
  if (!q || q->content_revision != RequireString(request, "content_revision", 64))
    throw std::logic_error("Редакция карточки изменилась. Обнови каталог.");
  const auto* value = request.if_contains("reviewed");
  if (!value || !value->is_bool())
    throw std::invalid_argument("reviewed must be boolean");
  impl_->attempts.EnsureUser(user_id);
  impl_->attempts.SetCatalogReviewed(user_id, q->id, q->content_revision, value->as_bool());
  return {{"reviewed", value->as_bool()}, {"content_revision", q->content_revision}};
}

boost::json::object MiniAppService::ListCardFeedback(std::int64_t user_id, const boost::json::object& request) {
  if (!IsFeedbackAdmin(user_id)) {
    throw FeedbackAccessDenied("Очередь отзывов доступна только владельцу приложения.");
  }
  const auto requested_status = RequireString(request, "status", 16);
  const auto before_id = request.if_contains("before_id") ? FeedbackRequestNumber(request, "before_id") : 0;
  const auto records = impl_->attempts.ListCardFeedback(requested_status == "all" ? "" : requested_status, before_id);
  boost::json::array items;
  for (const auto& record : records) {
    auto item = FeedbackReceipt(record);
    item["question_id"] = record.submission.question_id;
    item["phase"] = record.submission.phase;
    item["category"] = record.submission.category;
    item["comment"] = record.submission.comment;
    item["content"] = boost::json::parse(record.submission.content_snapshot_json);
    item["decision"] = record.decision;
    item["source"] = record.source;
    item["version"] = record.version;
    item["created_at"] = record.created_at;
    item["updated_at"] = record.updated_at;
    item["references"] = boost::json::parse(record.reference_context_json);
    items.emplace_back(std::move(item));
  }
  return {{"items", std::move(items)}, {"next_before_id", records.size() == 30 ? records.back().id : 0}};
}

boost::json::object MiniAppService::ReviewCardFeedback(std::int64_t user_id, const boost::json::object& request) {
  if (!IsFeedbackAdmin(user_id)) {
    throw FeedbackAccessDenied("Очередь отзывов доступна только владельцу приложения.");
  }
  const auto status = RequireString(request, "status", 16);
  const auto optional_text = [&](std::string_view key, std::size_t limit) {
    const auto* value = request.if_contains(key);
    if (value == nullptr || !value->is_string()) {
      throw std::invalid_argument(std::string(key) + " must be a string");
    }
    auto text = CopyString(value->as_string());
    if (text.size() > limit || text.find('\0') != std::string::npos) {
      throw std::invalid_argument("feedback review text is too long or contains invalid characters");
    }
    return text;
  };
  const auto record = impl_->attempts.ReviewCardFeedback(
      FeedbackRequestNumber(request, "feedback_id"), FeedbackRequestNumber(request, "version"), user_id, status,
      optional_text("decision", 8000), optional_text("source", 2048));
  auto result = FeedbackReceipt(record);
  result["version"] = record.version;
  return result;
}

boost::json::object MiniAppService::Bootstrap(const TelegramMiniAppUser& user, std::string_view start_param,
                                              std::int64_t launch_auth_date) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user.id);
  impl_->attempts.EnsureUser(user.id);
  impl_->RestoreSession(user.id, true);
  const auto summary = impl_->attempts.LoadProgressSummary(user.id);
  const auto reward_account = impl_->attempts.LoadRewardAccount(user.id);
  const auto review_states = impl_->attempts.LoadReviewStates(user.id);
  const auto clean_question_families = impl_->attempts.LoadCleanQuestionFamilies(user.id);
  const auto recommendation = RecommendTraining(impl_->questions, summary, review_states, clean_question_families);
  auto recommendation_json = SerializeTrainingRecommendation(recommendation);
  const auto plan = PlanRecommendedTraining(impl_->questions, summary, review_states,
                                            impl_->attempts.LoadSeenQuestionFamilies(user.id));
  recommendation_json["title"] = "Новое и повторение";
  recommendation_json["plan"] = SerializeTrainingPlan(plan);
  boost::json::array routes;
  for (const auto& definition : LearningRouteCatalog()) {
    routes.emplace_back(SerializeLearningRoute(
        PlanLearningRoute(definition.id, impl_->questions, summary, review_states, clean_question_families)));
  }
  auto route_json = SerializeLearningRoute(
      PlanContainerLearningRoute(impl_->questions, summary, review_states, clean_question_families));
  boost::json::array modes{
      boost::json::object{{"id", "theory"}, {"title", "Теория"}},
      boost::json::object{{"id", "api"}, {"title", "Библиотека C++ (API/STL)"}},
      boost::json::object{{"id", "code"}, {"title", "Код: все форматы"}},
      boost::json::object{{"id", "write_code"}, {"title", "Написать код"}, {"default_selected", false}},
      boost::json::object{{"id", "review_code"}, {"title", "Проверить код"}, {"default_selected", false}},
      boost::json::object{{"id", "matching"}, {"title", "Только сопоставление"}},
  };
  boost::json::array topics;
  for (const auto& topic : TrainingTopics()) {
    topics.emplace_back(boost::json::object{{"id", std::string(topic.id)}, {"title", std::string(topic.title)}});
  }
  boost::json::array skills;
  for (const auto& skill : SkillCatalog()) {
    boost::json::array prerequisites;
    for (const auto prerequisite : skill.prerequisites) {
      prerequisites.emplace_back(prerequisite);
    }
    skills.emplace_back(boost::json::object{
        {"id", skill.id},
        {"topic", skill.topic},
        {"title", skill.title},
        {"assessable", IsMasteryPilotSkill(skill.id)},
        {"prerequisites", std::move(prerequisites)},
    });
  }
  boost::json::array modules;
  for (const auto& module : LearningModuleCatalog()) {
    boost::json::array module_skills;
    for (const auto skill_id : module.skill_ids) {
      module_skills.emplace_back(skill_id);
    }
    modules.emplace_back(boost::json::object{
        {"id", module.id},
        {"title", module.title},
        {"description", module.description},
        {"skill_ids", std::move(module_skills)},
    });
  }

  boost::json::array levels;
  for (int level = 1; level <= 10; ++level) {
    const auto question_count = LevelQuestionCount(impl_->questions, level);
    if (question_count == 0) {
      continue;
    }
    const bool ready = question_count >= kMinimumQuestionsForSelectableLevel;
    levels.emplace_back(boost::json::object{
        {"level", level},
        {"question_count", question_count},
        {"ready", ready},
        {"unlocked", ready && level <= summary.unlocked_level},
        {"current", level == summary.adaptive_level},
    });
  }

  boost::json::object result{
      {"user",
       boost::json::object{
           {"id", user.id},
           {"first_name", user.first_name},
           {"last_name", user.last_name},
           {"username", user.username},
       }},
      {"modes", std::move(modes)},
      {"topics", std::move(topics)},
      {"skills", std::move(skills)},
      {"modules", std::move(modules)},
      {"levels", std::move(levels)},
      {"recommendation", std::move(recommendation_json)},
      {"learning_route", std::move(route_json)},
      {"learning_routes", std::move(routes)},
      {"coding_practice", SerializeCodingPractice(summary)},
      {"vector_generator", impl_->VectorGeneratorAvailability(summary, review_states)},
      {"summary", SummaryJson(summary, impl_->questions, kCppSubjectId)},
      {"rewards", SerializeRewardAccount(summary, reward_account)},
      {"achievement_share_available", !impl_->bot_username.empty()},
      {"friends_available", !impl_->bot_username.empty()},
      {"feedback_admin", IsFeedbackAdmin(user.id)},
      {"saved_sessions", impl_->SavedSessions(user.id)},
      {"delayed_practice", impl_->DelayedPracticeAvailability(user.id, summary)},
  };
  const auto session = impl_->FindSession(user.id);
  result["session"] =
      session == nullptr ? boost::json::value(nullptr) : boost::json::value(impl_->OfferSession(user.id, *session));
  if (impl_->help_economy_enabled)
    result["help_token_balance"] = impl_->attempts.LoadHelpTokenBalance(user.id);
  if (start_param.starts_with("friend_") && start_param.size() == 39 &&
      start_param.substr(7).find_first_not_of("0123456789abcdef") == std::string_view::npos) {
    result["friend_invite"] = std::string(start_param.substr(7));
  }
  if (start_param.starts_with("review_")) {
    auto preview = impl_->ChallengePreview(start_param, summary);
    if (FindSharedChallenge(start_param) != nullptr && user.id > 0 && launch_auth_date > 0)
      impl_->attempts.RecordSharedChallengeLaunch(user.id, start_param, launch_auth_date,
                                                  CopyString(preview.at("status").as_string()));
    result["shared_challenge"] = std::move(preview);
  }
  return result;
}

boost::json::object MiniAppService::ResumeSession(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  return impl_->ResumeSavedSession(user_id, FeedbackRequestNumber(request, "session_id"));
}

boost::json::object MiniAppService::DailyPractice(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto practice_zone = request.contains("timezone") ? RequireString(request, "timezone", 128) : "UTC";
  const auto daily = impl_->attempts.LoadDailyPractice(user_id, practice_zone);
  std::string status = daily.completed    ? "completed"
                       : daily.closed     ? "closed"
                       : daily.session_id ? "in_progress"
                                          : "ready";
  if (!daily.session_id) {
    const auto summary = impl_->attempts.LoadProgressSummary(user_id);
    try {
      static_cast<void>(RecommendTraining(impl_->questions, summary, impl_->attempts.LoadReviewStates(user_id),
                                          impl_->attempts.LoadCleanQuestionFamilies(user_id)));
    } catch (const NoTrainingQuestion&) {
      status = "unavailable";
    }
  }
  if (daily.session_id && !daily.completed && !daily.closed) {
    if (daily.content_version != kMiniAppSessionContentVersion) {
      status = "unavailable";
    } else {
      // Validate content using the same snapshot parser as resume, never replace an assignment silently.
      const auto active = impl_->attempts.LoadActiveTrainingSession(user_id);
      auto saved = impl_->attempts.LoadSavedTrainingSessions(user_id);
      if (active)
        saved.push_back(*active);
      const auto found = std::ranges::find(saved, *daily.session_id, &ActiveTrainingSessionRecord::session_id);
      if (found == saved.end()) {
        status = "unavailable";
      } else {
        try {
          static_cast<void>(ParseOwnedSession(*found, impl_->questions));
        } catch (const std::exception&) {
          status = "unavailable";
        }
      }
    }
  }
  return {{"local_day", daily.local_day},
          {"timezone", daily.timezone},
          {"next_rollover", daily.next_rollover},
          {"status", std::move(status)},
          {"session_id", daily.session_id ? boost::json::value(*daily.session_id) : boost::json::value(nullptr)},
          {"practiced", daily.practiced},
          {"completed", daily.completed}};
}

boost::json::object MiniAppService::CppCurriculum(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  for (const auto& entry : request)
    if (entry.key() != "topic" && entry.key() != "unit_id")
      throw std::invalid_argument("Неизвестный параметр учебного каталога.");
  const auto topic = request.contains("topic") ? RequireString(request, "topic", 64) : "containers";
  auto catalog = BuildCppCurriculum(impl_->questions, impl_->attempts.LoadProgressSummary(user_id),
                                    impl_->attempts.LoadReviewStates(user_id), topic);
  if (!request.contains("unit_id"))
    return catalog;
  const auto unit_id = RequireString(request, "unit_id", 128);
  const boost::json::object* unit = nullptr;
  for (const auto& level : catalog.at("levels").as_array()) {
    for (const auto& item : level.as_object().at("units").as_array()) {
      if (item.as_object().at("id").as_string() == unit_id) {
        if (!level.as_object().at("unlocked").as_bool())
          throw std::invalid_argument("Материалы этой сложности пока недоступны.");
        unit = &item.as_object();
      }
    }
  }
  if (!unit)
    throw std::invalid_argument("Неизвестный учебный раздел.");
  std::unordered_set<std::string> families;
  for (const auto& id : unit->at("family_ids").as_array())
    families.insert(CopyString(id.as_string()));
  std::unordered_set<std::string> theory_ids, reference_ids;
  for (const auto& id : unit->at("theory_ids").as_array())
    theory_ids.insert(CopyString(id.as_string()));
  for (const auto& id : unit->at("reference_ids").as_array())
    reference_ids.insert(CopyString(id.as_string()));
  auto pending = impl_->attempts.LoadSavedTrainingSessions(user_id);
  if (const auto active = impl_->attempts.LoadActiveTrainingSession(user_id))
    pending.push_back(*active);
  // A standalone article is preparation, not an unrecorded hint for an open
  // assignment. Include parked sessions and future/repair questions, not just
  // the current visible card. No snapshot is mutated by browsing this catalog.
  for (const auto& saved : pending) {
    if (saved.subject_id != kCppSubjectId)
      continue;
    // An incompatible snapshot cannot be resumed against this catalog. Keep
    // its stored bytes for possible recovery, but do not block preparation.
    if (saved.content_version != kMiniAppSessionContentVersion)
      continue;
    std::optional<MiniAppSessionState> parsed;
    try {
      parsed = ParseOwnedSession(saved, impl_->questions);
    } catch (const std::logic_error&) {
      continue;
    } catch (const boost::system::system_error&) {
      continue;
    }
    const auto& snapshot = *parsed;
    auto pending_ids = snapshot.quiz.queue.ScheduledQuestionIds();
    for (const auto& entry : snapshot.quiz.training_plan.questions)
      if (std::ranges::find(snapshot.quiz.completed_question_ids, entry.question_id) ==
          snapshot.quiz.completed_question_ids.end())
        pending_ids.push_back(entry.question_id);
    for (const auto& id : pending_ids) {
      const auto& question = impl_->questions.Get(id);
      const auto* theory = FindTheoryForQuestion(question.skill_id, question.question_family_id);
      const auto references = ReferencesForQuestion(question);
      const bool shares_help = (theory && theory_ids.contains(std::string(theory->id))) ||
                               std::ranges::any_of(references, [&](const auto* reference) {
                                 return reference_ids.contains(std::string(reference->id));
                               });
      if (families.contains(question.question_family_id) || shares_help)
        return {
            {"blocked_session_id", saved.session_id},
            {"message",
             "Эти материалы связаны с незавершённой тренировкой. Продолжи её; справка внутри карточки учтёт помощь."}};
    }
  }
  boost::json::array theories, references;
  for (const auto& id : unit->at("theory_ids").as_array())
    for (const auto& block : TheoryCatalog())
      if (block.id == id.as_string())
        theories.emplace_back(SerializeTheory(block));
  for (const auto& id : unit->at("reference_ids").as_array())
    for (const auto& entry : ReferenceCatalog())
      if (entry.id == id.as_string())
        references.emplace_back(boost::json::object{{"id", entry.id},
                                                    {"title", entry.title},
                                                    {"principle", entry.principle},
                                                    {"mechanism", entry.mechanism},
                                                    {"example", entry.example},
                                                    {"common_mistake", entry.common_mistake},
                                                    {"sources", [&] {
                                                       boost::json::array urls;
                                                       for (const auto url : entry.sources)
                                                         urls.emplace_back(url);
                                                       return urls;
                                                     }()}});
  return {{"unit_id", unit_id}, {"theories", std::move(theories)}, {"references", std::move(references)}};
}

boost::json::object MiniAppService::Subjects(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto sid =
      request.contains("subject_id") ? RequireString(request, "subject_id", 64) : std::string(kCppSubjectId);
  boost::json::array subjects;
  for (const auto& catalog : CardSubjectCatalogs()) {
    if (catalog.id != kCppSubjectId && (!impl_->linux_enabled || catalog.id != "linux"))
      continue;
    QuestionSelection filter;
    filter.subject_id = catalog.id;
    if (!impl_->questions.Select(filter).empty())
      subjects.emplace_back(boost::json::object{{"id", catalog.id}, {"title", catalog.title}});
  }
  const auto* catalog = FindSubjectCatalog(sid);
  if (!catalog || (sid != kCppSubjectId && (!impl_->linux_enabled || sid != "linux")))
    throw std::invalid_argument("Этот предмет пока недоступен.");
  QuestionSelection filter;
  filter.subject_id = sid;
  if (impl_->questions.Select(filter).empty())
    throw std::invalid_argument("Этот предмет пока недоступен.");
  impl_->attempts.EnsureUser(user_id);
  const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
  const auto reviews = impl_->attempts.LoadReviewStates(user_id, sid);
  boost::json::array topics, skills, modes, levels;
  for (const auto& topic : catalog->topics)
    topics.emplace_back(boost::json::object{{"id", topic.id}, {"title", topic.title}});
  for (const auto& skill : catalog->skills) {
    boost::json::array prerequisites;
    for (const auto prerequisite : skill.prerequisites)
      prerequisites.emplace_back(prerequisite);
    boost::json::object item;
    item["id"] = skill.id;
    item["title"] = skill.title;
    item["topic"] = skill.topic;
    item["prerequisites"] = std::move(prerequisites);
    skills.emplace_back(std::move(item));
  }
  for (const auto mode : catalog->modes) {
    auto selection = QuestionSelectionForModes(std::array{mode});
    selection.subject_id = sid;
    if (!impl_->questions.Select(selection).empty())
      modes.emplace_back(TrainingModeName(mode));
  }
  for (int level = 1; level <= 10; ++level) {
    const auto count = LevelQuestionCount(impl_->questions, level, sid);
    if (count == 0)
      continue;
    const bool ready = count >= kMinimumQuestionsForSelectableLevel;
    boost::json::object item;
    item["level"] = level;
    item["question_count"] = count;
    item["ready"] = ready;
    item["unlocked"] = ready && level <= summary.unlocked_level;
    levels.emplace_back(std::move(item));
  }
  boost::json::value recommendation = nullptr;
  try {
    const auto clean = impl_->attempts.LoadCleanQuestionFamilies(user_id, sid);
    const auto recommended = RecommendTraining(impl_->questions, summary, reviews, clean, sid);
    auto item = SerializeTrainingRecommendation(recommended);
    item["topic_title"] = std::string(SubjectTopicTitle(sid, item.at("topic").as_string()).value_or(""));
    const auto plan = PlanRecommendedTraining(impl_->questions, summary, reviews,
                                              impl_->attempts.LoadSeenQuestionFamilies(user_id, sid), filter);
    item["plan"] = SerializeTrainingPlan(plan);
    recommendation = std::move(item);
  } catch (const NoTrainingQuestion&) {
    // A valid subject can temporarily have no eligible recommendation.
  }
  return {{"subjects", std::move(subjects)},
          {"subject_id", sid},
          {"topics", std::move(topics)},
          {"skills", std::move(skills)},
          {"modes", std::move(modes)},
          {"levels", std::move(levels)},
          {"summary", SummaryJson(summary, impl_->questions, sid)},
          {"recommendation", std::move(recommendation)}};
}

boost::json::object MiniAppService::StartSession(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto sid =
      request.contains("subject_id") ? RequireString(request, "subject_id", 64) : std::string(kCppSubjectId);
  if (sid != kCppSubjectId) {
    if (sid != "linux" || !impl_->linux_enabled)
      throw std::invalid_argument("Этот предмет пока недоступен.");
    for (const auto key : {"learning_unit_id", "delayed_practice", "exercise_generator", "daily", "challenge_id",
                           "after_challenge_session_id", "route_id"})
      if (request.contains(key))
        throw std::invalid_argument("Этот формат доступен только для C++.");
  }
  const auto unit_id =
      request.contains("learning_unit_id") ? RequireString(request, "learning_unit_id", 128) : std::string{};
  const bool unit_practice = !unit_id.empty();
  std::vector<std::string> unit_questions;
  if (request.contains("learning_unit_id")) {
    for (const auto& entry : request)
      if (entry.key() != "learning_unit_id" && entry.key() != "request_id")
        throw std::invalid_argument("Задания учебного раздела выбирает сервер.");
    static_cast<void>(RequireUuid(request, "request_id"));
    unit_questions = ResolveCppLearningUnitQuestions(impl_->questions, unit_id);
  }
  const auto matches_unit = [&](const MiniAppSessionState& snapshot) {
    if (snapshot.quiz.selection.subject_id != kCppSubjectId || unit_questions.empty() ||
        snapshot.quiz.selection.preferred_question_ids.empty())
      return false;
    const auto& owner = impl_->questions.Get(unit_questions.front());
    const auto& selection = snapshot.quiz.selection;
    return selection.skill_ids == std::vector<std::string>{owner.skill_id} && selection.min_level == owner.level &&
           selection.max_level == owner.level;
  };
  const auto delayed_id =
      request.contains("delayed_practice") ? RequireString(request, "delayed_practice", 64) : std::string{};
  const bool delayed = request.contains("delayed_practice");
  if (delayed) {
    if (delayed_id != kDelayedPracticeId)
      throw std::invalid_argument("Неизвестная проверка после паузы.");
    for (const auto& entry : request)
      if (entry.key() != "delayed_practice" && entry.key() != "request_id")
        throw std::invalid_argument("Задание проверки выбирает сервер.");
  }
  const auto generator_id =
      request.if_contains("exercise_generator") ? RequireString(request, "exercise_generator", 64) : std::string{};
  const bool generated = !generator_id.empty();
  if (generated) {
    if (generator_id != kVectorSizeGenerator)
      throw std::invalid_argument("Неизвестный генератор упражнения.");
    for (const auto key : {"daily", "challenge_id", "after_challenge_session_id", "route_id", "recommended", "balanced",
                           "level", "topics", "modes", "seed"})
      if (request.contains(key))
        throw std::invalid_argument("Параметры упражнения выбирает сервер.");
  }
  const bool daily = OptionalBoolean(request, "daily");
  std::optional<DailyPracticeStart> daily_start;
  if (daily) {
    for (const auto key : {"challenge_id", "after_challenge_session_id", "route_id", "recommended", "balanced", "level",
                           "topics", "modes", "exercise_generator"})
      if (request.contains(key))
        throw std::invalid_argument("Задание дня выбирает сервер, без дополнительных настроек.");
    const auto practice_zone = request.contains("timezone") ? RequireString(request, "timezone", 128) : "UTC";
    const auto expected_day = RequireString(request, "daily_day", 10);
    const auto assignment = impl_->attempts.LoadDailyPractice(user_id, practice_zone);
    if (assignment.local_day != expected_day)
      throw std::logic_error("Наступил новый день. Обнови главный экран.");
    if (assignment.session_id) {
      if (assignment.completed)
        return boost::json::parse(*impl_->attempts.LoadTrainingCompletion(user_id, *assignment.session_id)).as_object();
      if (assignment.closed)
        throw std::logic_error("Это задание уже закрыто. Можно выбрать обычную тренировку.");
      return impl_->ResumeSavedSession(user_id, *assignment.session_id);
    }
    daily_start.emplace();
    daily_start->local_day = assignment.local_day;
  }
  const auto challenge_id =
      request.if_contains("challenge_id") ? RequireString(request, "challenge_id", 64) : std::string{};
  const bool shared = !challenge_id.empty();
  const auto after_challenge = request.if_contains("after_challenge_session_id")
                                   ? FeedbackRequestNumber(request, "after_challenge_session_id")
                                   : 0;
  if ((shared || after_challenge) &&
      (request.contains("route_id") || request.contains("recommended") || request.contains("balanced") ||
       request.contains("level") || request.contains("topics") || request.contains("modes") ||
       (shared && after_challenge)))
    throw std::invalid_argument("Некорректные настройки задания по ссылке.");
  // Daily uniqueness belongs to the server day, not a client-generated request UUID.
  const auto request_id =
      !daily && request.if_contains("request_id") ? RequireUuid(request, "request_id") : std::string{};
  if (!request_id.empty()) {
    if (const auto previous = impl_->attempts.FindSessionByRequest(user_id, request_id)) {
      const auto active = impl_->attempts.LoadActiveTrainingSession(user_id);
      if (!active || active->session_id != *previous) {
        if (unit_practice) {
          const auto saved = impl_->attempts.LoadSavedTrainingSessions(user_id);
          const auto found = std::ranges::find(saved, *previous, &ActiveTrainingSessionRecord::session_id);
          if (found != saved.end() && found->content_version == kMiniAppSessionContentVersion) {
            const auto snapshot = ParseOwnedSession(*found, impl_->questions);
            if (!matches_unit(snapshot))
              throw std::logic_error("Этот запрос уже относится к другому учебному разделу.");
            return impl_->ResumeSavedSession(user_id, *previous);
          }
        }
        if (delayed && impl_->DelayedQuestion() != nullptr) {
          const auto saved = impl_->attempts.LoadSavedTrainingSessions(user_id);
          const auto found = std::ranges::find(saved, *previous, &ActiveTrainingSessionRecord::session_id);
          if (found != saved.end() && found->content_version == kMiniAppSessionContentVersion) {
            const auto snapshot = ParseOwnedSession(*found, impl_->questions);
            if (snapshot.delayed_practice_id != delayed_id)
              throw std::logic_error("Этот запрос уже относится к другой тренировке.");
            // A lost response can be retried after another device parks this
            // control. Resume the owned snapshot, including its assistance.
            return impl_->ResumeSavedSession(user_id, *previous);
          }
        }
        throw std::logic_error("Эта тренировка уже завершена. Обнови главный экран.");
      }
      auto snapshot = ParseOwnedSession(*active, impl_->questions);
      if (snapshot.quiz.selection.subject_id != sid)
        throw std::logic_error("Этот запрос уже относится к другому предмету.");
      if (snapshot.shared_challenge_id != challenge_id || snapshot.after_challenge_session_id != after_challenge ||
          snapshot.quiz.generated_vector.has_value() != generated || snapshot.delayed_practice_id != delayed_id)
        throw std::logic_error("Этот запрос уже относится к другой тренировке.");
      if ((unit_practice && !matches_unit(snapshot)) ||
          (!unit_practice && !snapshot.quiz.selection.preferred_question_ids.empty() &&
           snapshot.shared_challenge_id.empty() && snapshot.delayed_practice_id.empty()))
        throw std::logic_error("Этот запрос уже относится к другому учебному разделу.");
      const auto restored = impl_->StoreSession(user_id, std::move(snapshot));
      return impl_->OfferSession(user_id, *restored);
    }
  }
  const bool recommended = OptionalBoolean(request, "recommended");
  const bool balanced = OptionalBoolean(request, "balanced");
  const auto route_id = request.if_contains("route_id") ? RequireString(request, "route_id", 64) : std::string{};
  const bool routed = !route_id.empty();
  if (delayed) {
    impl_->RestoreSession(user_id);
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    const auto available = impl_->DelayedPracticeAvailability(user_id, summary);
    if (available.is_null())
      throw std::invalid_argument("Проверка пока недоступна. Обнови главный экран или выбери обычную тренировку.");
    if (const auto* pending = available.as_object().if_contains("session_id"))
      return impl_->ResumeSavedSession(user_id, pending->as_int64());
  }
  if (routed && (FindLearningRoute(route_id) == nullptr || recommended || balanced || request.if_contains("level") ||
                 request.if_contains("topics") || request.if_contains("modes"))) {
    throw std::invalid_argument("Некорректные настройки учебного маршрута.");
  }
  if (shared) {
    const auto* question = impl_->ChallengeQuestion(challenge_id);
    if (question == nullptr)
      throw std::invalid_argument("Это задание больше недоступно по ссылке.");
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    if (!CanIntroduceTrainingQuestion(*question, summary))
      throw std::invalid_argument("Это задание пока выше доступной сложности. Начни с подходящей практики.");
    impl_->RestoreSession(user_id);
    if (const auto current = impl_->FindSession(user_id); current && current->shared_challenge_id == challenge_id)
      return impl_->OfferSession(user_id, *current);
    for (const auto& saved : impl_->attempts.LoadSavedTrainingSessions(user_id)) {
      if (saved.content_version != kMiniAppSessionContentVersion)
        continue;
      std::optional<Impl::SessionState> restored;
      try {
        restored = ParseOwnedSession(saved, impl_->questions);
      } catch (const std::exception&) {
        continue;  // Keep incompatible snapshots; never delete another training.
      }
      if (restored->shared_challenge_id != challenge_id)
        continue;
      const auto& subject = restored->quiz.selection.subject_id;
      restored->quiz.adaptive_state = impl_->attempts.GetAdaptiveState(user_id, subject);
      restored->quiz.topic_states = impl_->attempts.LoadTopicStates(user_id, subject);
      // Preserve the review classification of already planned/presented cards.
      restored->snapshot_version = impl_->attempts.ResumeTrainingSession(user_id, saved.session_id, saved.state_version,
                                                                         kMiniAppSessionContentVersion,
                                                                         SerializeMiniAppSessionSnapshot(*restored));
      restored->presentation_needs_persist = false;
      return impl_->OfferSession(user_id, *impl_->StoreSession(user_id, std::move(*restored)));
    }
  }
  if (routed) {
    impl_->RestoreSession(user_id);
    const auto current = impl_->FindSession(user_id);
    if (current && current->learning_route_id == route_id)
      return impl_->OfferSession(user_id, *current);
  }
  const auto unlocked_level = impl_->attempts.GetUnlockedLevel(user_id, sid);
  auto review_states = impl_->attempts.LoadReviewStates(user_id, sid);

  std::vector<TrainingContentMode> modes;
  std::vector<std::string> topics;
  int selected_level = 1;
  QuestionSelection selection;
  std::optional<TrainingRecommendation> recommendation;
  TrainingPlan training_plan;

  if (unit_practice) {
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    unit_questions = CppLearningUnitQuestions(impl_->questions, summary, unit_id, review_states);
    const auto& question = impl_->questions.Get(unit_questions.front());
    modes = {TrainingContentMode::kTheory, TrainingContentMode::kApi, TrainingContentMode::kCode};
    topics = {question.topic};
    selected_level = question.level;
    selection = QuestionSelectionForModes(modes, topics);
    selection.skill_ids = {question.skill_id};
    selection.preferred_question_ids = unit_questions;
    for (const auto& id : unit_questions) {
      const auto found = review_states.find(id);
      training_plan.questions.push_back({id, found == review_states.end() ? TrainingQuestionPurpose::kNewMaterial
                                             : found->second.due          ? TrainingQuestionPurpose::kDueReview
                                                                          : TrainingQuestionPurpose::kEarlyReview});
      if (found == review_states.end())
        ++training_plan.new_question_target;
    }
  } else if (generated) {
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    const auto availability = impl_->VectorGeneratorAvailability(summary, review_states);
    if (!availability.at("available").as_bool())
      throw std::invalid_argument(CopyString(availability.at("reason").as_string()));
    const auto& question = impl_->questions.Get(kVectorSizeBaseQuestion);
    modes = {TrainingContentMode::kCode};
    topics = {question.topic};
    selected_level = question.level;
    selection = QuestionSelectionForModes(modes, topics);
    training_plan.questions.push_back(
        {question.id, review_states.contains(question.id)
                          ? (review_states.at(question.id).due ? TrainingQuestionPurpose::kDueReview
                                                               : TrainingQuestionPurpose::kEarlyReview)
                          : TrainingQuestionPurpose::kNewMaterial});
    training_plan.new_question_target = review_states.contains(question.id) ? 0 : 1;
  } else if (delayed) {
    const auto& question = *impl_->DelayedQuestion();
    modes = {TrainingContentMode::kCode};
    topics = {question.topic};
    selected_level = question.level;
    selection = QuestionSelectionForModes(modes, topics);
    selection.preferred_question_ids = {question.id};
    training_plan.questions.push_back({question.id, TrainingQuestionPurpose::kDueReview});
  } else if (daily) {
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    try {
      recommendation = RecommendTraining(impl_->questions, summary, review_states,
                                         impl_->attempts.LoadCleanQuestionFamilies(user_id, sid));
    } catch (const NoTrainingQuestion&) {
      throw std::invalid_argument("Подходящего задания пока нет. Можно выбрать тему самостоятельно.");
    }
    const auto& question = impl_->questions.Get(recommendation->question_id);
    modes = {TrainingContentMode::kTheory, TrainingContentMode::kApi, TrainingContentMode::kCode};
    topics = {question.topic};
    selected_level = question.level;
    selection = QuestionSelectionForModes(modes, topics);
    selection.preferred_question_ids = {question.id};
    const auto review = review_states.find(question.id);
    const auto seen_families = impl_->attempts.LoadSeenQuestionFamilies(user_id, sid);
    const bool seen_family = seen_families.contains(question.question_family_id);
    auto purpose = seen_family ? TrainingQuestionPurpose::kFamiliarVariant : TrainingQuestionPurpose::kNewMaterial;
    if (review != review_states.end())
      purpose = review->second.due ? TrainingQuestionPurpose::kDueReview : TrainingQuestionPurpose::kEarlyReview;
    training_plan.questions.push_back({question.id, purpose});
    training_plan.new_question_target = purpose == TrainingQuestionPurpose::kNewMaterial ? 1 : 0;
    daily_start->question_id = question.id;
    daily_start->selection_reason = std::string(TrainingRecommendationReasonName(recommendation->reason));
  } else if (shared) {
    const auto& question = *impl_->ChallengeQuestion(challenge_id);
    modes = {TrainingContentMode::kReviewCode};
    topics = {question.topic};
    selected_level = question.level;
    selection = QuestionSelectionForModes(modes, topics);
    selection.preferred_question_ids = {question.id};
    const auto review = review_states.find(question.id);
    training_plan.questions.push_back({question.id, review == review_states.end()
                                                        ? TrainingQuestionPurpose::kNewMaterial
                                                    : review->second.due ? TrainingQuestionPurpose::kDueReview
                                                                         : TrainingQuestionPurpose::kEarlyReview});
    training_plan.new_question_target = review == review_states.end() ? 1 : 0;
  } else if (after_challenge) {
    const auto completion = impl_->attempts.LoadTrainingCompletion(user_id, after_challenge);
    if (!completion)
      throw std::invalid_argument("Сначала заверши задание по ссылке.");
    const auto receipt = boost::json::parse(*completion).as_object();
    const auto* id = receipt.if_contains("shared_challenge_id");
    const auto* definition = id && id->is_string() ? FindSharedChallenge(CopyString(id->as_string())) : nullptr;
    if (definition == nullptr)
      throw std::invalid_argument("Это не результат задания по ссылке.");
    const auto& question = impl_->questions.Get(definition->question_id);
    modes = {TrainingContentMode::kWriteCode, TrainingContentMode::kReviewCode};
    topics = {question.topic};
    selected_level = unlocked_level;
    selection = QuestionSelectionForModes(modes, topics);
    selection.max_level = selected_level;
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    training_plan = PlanRecommendedTraining(impl_->questions, summary, review_states,
                                            impl_->attempts.LoadSeenQuestionFamilies(user_id, sid), selection);
    std::erase_if(training_plan.questions, [&](const auto& entry) { return entry.question_id == question.id; });
    training_plan.new_question_target = std::min(training_plan.new_question_target, training_plan.questions.size());
    if (training_plan.questions.empty())
      throw std::invalid_argument("Похожих заданий на доступной сложности пока нет. Можно выбрать другую тему.");
  } else if (routed) {
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    auto route = PlanLearningRoute(route_id, impl_->questions, summary, review_states,
                                   impl_->attempts.LoadCleanQuestionFamilies(user_id, sid));
    if (route.status != "ready" || route.plan.questions.empty()) {
      throw std::invalid_argument(route.description);
    }
    training_plan = std::move(route.plan);
    // The explicit route plan may introduce theory before code/application.
    // Do not silently filter catalogued stages to code-only questions.
    modes = {TrainingContentMode::kTheory, TrainingContentMode::kApi, TrainingContentMode::kCode};
    for (const auto topic : FindLearningRoute(route_id)->topics)
      topics.emplace_back(topic);
    selected_level = unlocked_level;
    selection = QuestionSelectionForModes(modes, topics);
  } else if (recommended) {
    const auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    const auto clean_question_families = impl_->attempts.LoadCleanQuestionFamilies(user_id, sid);
    recommendation = RecommendTraining(impl_->questions, summary, review_states, clean_question_families, sid);
    QuestionSelection filter;
    filter.subject_id = sid;
    training_plan = PlanRecommendedTraining(impl_->questions, summary, review_states,
                                            impl_->attempts.LoadSeenQuestionFamilies(user_id, sid), filter);
    modes = {TrainingContentMode::kTheory, TrainingContentMode::kApi, TrainingContentMode::kCode};
    selected_level = summary.unlocked_level;
    selection = QuestionSelectionForModes(modes, topics);
  } else {
    modes = ParseModes(request);
    topics = ParseTopics(request, sid);
    const auto* catalog = FindSubjectCatalog(sid);
    for (const auto mode : modes)
      if (!ContainsTrainingMode(catalog->modes, mode))
        throw std::invalid_argument("Формат недоступен для предмета.");
    selected_level = RequireLevel(request, "level");
    selection = QuestionSelectionForModes(modes, topics);
  }

  selection.subject_id = sid;
  if (selected_level > unlocked_level) {
    throw std::invalid_argument("этот уровень ещё не открыт");
  }
  if (!unit_practice && !generated && !daily && !delayed && !recommended && !routed && !shared && !after_challenge &&
      LevelQuestionCount(impl_->questions, selected_level, sid) < kMinimumQuestionsForSelectableLevel) {
    throw std::invalid_argument("для этого уровня пока недостаточно вопросов");
  }
  selection.min_level = daily || delayed || recommended || routed || shared || after_challenge ? 1 : selected_level;
  selection.max_level = selected_level;
  if (balanced && !recommended) {
    // User-selected topics and formats restrict BOTH new material and reviews.
    // A chosen difficulty is a ceiling, not permission to exceed prerequisites.
    auto summary = impl_->attempts.LoadProgressSummary(user_id, sid);
    summary.unlocked_level = selected_level;
    summary.adaptive_level = std::min(summary.adaptive_level, selected_level);
    for (auto& topic : summary.topics)
      topic.adaptive_level = std::min(topic.adaptive_level, selected_level);
    selection.min_level = 1;
    training_plan = PlanRecommendedTraining(impl_->questions, summary, review_states,
                                            impl_->attempts.LoadSeenQuestionFamilies(user_id, sid), selection);
  }
  if ((recommended || balanced) && training_plan.questions.empty())
    throw std::invalid_argument("Для выбранных тем, форматов и сложности пока нет подходящих заданий.");
  if (!impl_->quiz.HasQuestions(selection)) {
    throw std::invalid_argument("на выбранном уровне нет вопросов для этих тем и форматов");
  }

  auto adaptive_state = impl_->attempts.GetAdaptiveState(user_id, sid);
  auto topic_states = impl_->attempts.LoadTopicStates(user_id, sid);
  auto quiz = impl_->quiz.Start(selection, adaptive_state, std::move(topic_states), std::move(review_states),
                                std::move(training_plan));
  if (generated) {
    static thread_local std::mt19937_64 generator{std::random_device{}()};
    const auto seed = generator();
    quiz.generated_vector =
        GeneratedVectorQuestion{seed, GenerateVectorSizeQuestion(impl_->questions.Get(kVectorSizeBaseQuestion), seed)};
    impl_->attempts.ArchiveQuestionContent({&quiz.generated_vector->question});
  }
  std::string storage_mode =
      recommended ? "miniapp:recommended:" + std::string(TrainingRecommendationReasonName(recommendation->reason)) +
                        ":level-" + std::to_string(selected_level)
                  : "miniapp:" + TrainingModeStorageName(modes) + ":level-" + std::to_string(selected_level);
  if (routed)
    storage_mode = "miniapp:route:" + route_id + ":level-" + std::to_string(selected_level);
  if (shared)
    storage_mode = "miniapp:challenge:" + challenge_id;
  if (after_challenge)
    storage_mode = "miniapp:challenge-followup:" + std::to_string(after_challenge);
  if (daily)
    storage_mode = "miniapp:daily:" + daily_start->local_day;
  if (generated)
    storage_mode = "miniapp:generated:" + generator_id;
  if (delayed)
    storage_mode = "miniapp:delayed:" + delayed_id;
  if (unit_practice)
    storage_mode = "miniapp:unit:" + unit_id;
  Impl::SessionState state{
      .quiz = std::move(quiz),
      .storage_session_id = 0,
      .snapshot_version = 0,
      .modes = std::move(modes),
      .topics = std::move(topics),
      .selected_level = selected_level,
      .tracks_level_progress = !generated && !shared && !delayed &&
                               (unit_practice || routed || recommended || after_challenge ||
                                IsProgressionPractice(selected_level, unlocked_level)),
      .option_order = {},
      .matching = std::nullopt,
      .questions_started = 0,
      .current_attempt = 1,
      .xp_gained = 0,
      .theory_viewed_question_ids = {},
      .last_question_id = std::nullopt,
      .last_feedback = std::nullopt,
  };
  impl_->PrepareCurrent(state);
  if (routed)
    state.learning_route_id = route_id;
  state.shared_challenge_id = challenge_id;
  state.delayed_practice_id = delayed_id;
  state.after_challenge_session_id = after_challenge;
  if (daily)
    state.daily_day = daily_start->local_day;
  const auto initial_snapshot = SerializeMiniAppSessionSnapshot(state);
  const auto& subject = state.quiz.selection.subject_id;
  state.storage_session_id = impl_->attempts.StartActiveTrainingSession(
      user_id, storage_mode, kMiniAppSessionContentVersion, initial_snapshot, request_id, daily_start, subject);
  if (daily)
    return impl_->ResumeSavedSession(user_id, state.storage_session_id);
  if (!request_id.empty()) {
    const auto active = impl_->attempts.LoadActiveTrainingSession(user_id);
    if (!active || active->session_id != state.storage_session_id) {
      throw std::logic_error("Не удалось восстановить начатую тренировку. Обнови главный экран.");
    }
    auto snapshot = ParseOwnedSession(*active, impl_->questions);
    const auto restored = impl_->StoreSession(user_id, std::move(snapshot));
    return impl_->OfferSession(user_id, *restored);
  }
  state.snapshot_version = 1;
  const auto stored = impl_->StoreSession(user_id, std::move(state));
  return impl_->OfferSession(user_id, *stored);
}

boost::json::object MiniAppService::CurrentSession(std::int64_t user_id) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  impl_->RestoreSession(user_id, true);
  return impl_->OfferSession(user_id, *impl_->RequireSession(user_id));
}

boost::json::object MiniAppService::SubmitAnswer(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  impl_->RestoreSession(user_id, true);
  const auto stored = impl_->RequireSession(user_id);
  auto& session = *stored;
  ValidateRequestedSession(session, request);
  const auto question_id = RequireString(request, "question_id", 256);
  if (session.quiz.answered) {
    if (session.last_question_id == question_id && session.last_feedback) {
      ValidateRequestedPresentation(session, request, AnsweredPresentationRevision(session));
      return {{"session", impl_->OfferSession(user_id, session)}};
    }
    throw std::logic_error("the current question is already answered");
  }
  const auto& question = impl_->quiz.CurrentQuestion(session.quiz);
  if (question.id != question_id) {
    throw std::logic_error("stale question id");
  }
  ValidateRequestedPresentation(session, request, question.content_revision);

  std::optional<AnswerSubmission> submission;
  std::string storage_answer;
  std::string display_answer;

  if (std::holds_alternative<SingleChoiceTask>(question.task)) {
    const auto answer = RequireString(request, "answer", 256);
    submission.emplace(impl_->quiz.SubmitAnswer(session.quiz, answer));
    storage_answer = boost::json::serialize(answer);
    display_answer = OptionText(question, answer);
  } else if (std::holds_alternative<MultipleChoiceTask>(question.task)) {
    const auto* value = request.if_contains("answer");
    if (value == nullptr || !value->is_array() || value->as_array().empty()) {
      throw std::invalid_argument("answer must be a non-empty array");
    }
    std::vector<std::string> answers;
    std::unordered_set<std::string> unique;
    boost::json::array stored_answers;
    for (const auto& item : value->as_array()) {
      if (!item.is_string()) {
        throw std::invalid_argument("every answer must be a string");
      }
      auto answer = CopyString(item.as_string());
      if (!unique.insert(answer).second) {
        throw std::invalid_argument("duplicate answer option");
      }
      answers.push_back(answer);
    }
    std::ranges::sort(answers);
    for (const auto& answer : answers)
      stored_answers.emplace_back(answer);
    submission.emplace(impl_->quiz.SubmitAnswer(session.quiz, std::span<const std::string>(answers)));
    storage_answer = boost::json::serialize(stored_answers);
    for (const auto& answer : answers) {
      if (!display_answer.empty())
        display_answer += ", ";
      display_answer += OptionText(question, answer);
    }
  } else if (std::holds_alternative<ShortAnswerTask>(question.task)) {
    const auto answer = RequireString(request, "answer", 4096);
    submission.emplace(impl_->quiz.SubmitAnswer(session.quiz, answer));
    storage_answer = boost::json::serialize(answer);
    display_answer = answer;
  } else {
    throw std::invalid_argument("matching answers must use the matching endpoint");
  }

  impl_->ApplySubmission(user_id, session, question, storage_answer, std::move(display_answer), std::move(*submission));
  return {{"session", impl_->OfferSession(user_id, session)}};
}

boost::json::object MiniAppService::SelectMatching(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  impl_->RestoreSession(user_id, true);
  const auto stored = impl_->RequireSession(user_id);
  auto& session = *stored;
  ValidateRequestedSession(session, request);
  const auto question_id = RequireString(request, "question_id", 256);
  if (session.quiz.answered) {
    if (session.last_question_id == question_id && session.last_feedback) {
      ValidateRequestedPresentation(session, request, AnsweredPresentationRevision(session));
      return {{"outcome", "finished"}, {"session", impl_->OfferSession(user_id, session)}};
    }
    throw std::logic_error("the current question is already answered");
  }
  const auto& question = impl_->quiz.CurrentQuestion(session.quiz);
  if (question.id != question_id) {
    throw std::logic_error("stale question id");
  }
  ValidateRequestedPresentation(session, request, question.content_revision);
  const auto* task = std::get_if<MatchingTask>(&question.task);
  if (task == nullptr || !session.matching) {
    throw std::invalid_argument("current question is not matching");
  }

  const auto side_text = RequireString(request, "side", 8);
  const auto side = side_text == "left"    ? MatchingSide::kLeft
                    : side_text == "right" ? MatchingSide::kRight
                                           : throw std::invalid_argument("unknown matching side");
  auto next = session;
  const auto outcome = next.matching->Select(side, RequireSize(request, "position"), RequireSize(request, "revision"));
  if (outcome == MatchingPick::kFinished) {
    const auto mistakes = next.matching->Mistakes();
    const auto storage_answer = boost::json::serialize(boost::json::object{
        {"source", "mini_app_api"},
        {"matched", next.matching->MatchedCount()},
        {"mistakes", mistakes},
    });
    const auto display_answer = std::to_string(task->pairs.size()) + "/" + std::to_string(task->pairs.size()) +
                                " пар, ошибок: " + std::to_string(mistakes);
    impl_->ApplySubmission(user_id, next, question, storage_answer, display_answer,
                           impl_->quiz.SubmitMatchingAnswer(next.quiz, mistakes == 0));
  } else if (outcome != MatchingPick::kIgnored) {
    impl_->PersistSession(user_id, next, outcome == MatchingPick::kMismatch);
  }
  session = std::move(next);

  return {
      {"outcome", MatchingOutcomeName(outcome)},
      {"session", impl_->OfferSession(user_id, session)},
  };
}

boost::json::object MiniAppService::OpenTheory(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto stored = impl_->RequireSession(user_id);
  auto& session = *stored;
  ValidateRequestedSession(session, request);
  // Recover a committed opening after a lost acknowledgement before attempting
  // another write, just as OpenReference does.
  const auto durable = impl_->attempts.LoadActiveTrainingSession(user_id);
  if (!durable || durable->session_id != session.storage_session_id ||
      durable->content_version != kMiniAppSessionContentVersion) {
    throw std::logic_error("Тренировка изменилась. Открой её заново с главного экрана.");
  }
  if (durable->state_version != session.snapshot_version) {
    session = ParseOwnedSession(*durable, impl_->questions);
  }
  const auto question_id = RequireString(request, "question_id", 256);
  const auto kind = request.contains("kind") ? RequireString(request, "kind", 16) : "principle";
  if (kind != "principle" && kind != "answer")
    throw std::invalid_argument("Неизвестный вид помощи.");

  if (!session.quiz.answered || !session.last_question_id || !session.last_feedback ||
      *session.last_question_id != question_id) {
    throw std::logic_error("теория доступна только после ответа на текущую карточку");
  }
  const auto* correct = session.last_feedback->if_contains("correct");
  if (correct == nullptr || !correct->is_bool() || correct->as_bool()) {
    throw std::logic_error("разбор теории открывается после ошибки");
  }
  if (request.contains("content_revision") &&
      session.last_feedback->at("content_revision").as_string() != RequireString(request, "content_revision", 64)) {
    throw std::logic_error("Редакция карточки изменилась. Открой разбор текущего результата.");
  }

  if (request.contains("expected_attempt") && RequireSize(request, "expected_attempt") != session.current_attempt)
    throw std::logic_error("Попытка изменилась. Открой разбор текущего результата.");

  const auto* revealed = session.last_feedback->if_contains("answer_revealed");
  if (kind == "answer" && revealed && revealed->is_bool() && revealed->as_bool())
    return {{"session", impl_->OfferSession(user_id, session)}};

  const auto content = impl_->FeedbackContent(session);
  // Revisionless v2 feedback predates archived answer disclosure. Preserve its
  // existing principle-only help, never use today's key as an answer fallback.
  if (!content && (kind == "answer" || session.last_feedback->contains("content_revision")))
    throw std::invalid_argument("Разбор этой редакции карточки недоступен.");
  if (kind == "answer") {
    const auto help = Impl::AnswerHelp(*content);
    if (!help)
      throw std::invalid_argument("Раскрытие ответа для этого формата пока недоступно.");
    auto next = session;
    if (!TheoryViewed(next, question_id))
      next.theory_viewed_question_ids.push_back(question_id);
    for (const auto& field : *help)
      (*next.last_feedback)[field.key()] = field.value();
    (*next.last_feedback)["answer_available"] = true;
    (*next.last_feedback)["explanation_available"] =
        help->at("explanation").as_string().find_first_not_of(" \t\r\n") != std::string::npos;
    (*next.last_feedback)["answer_revealed"] = true;
    (*next.last_feedback)["theory_viewed"] = true;
    // No answer submission: commit the disclosure and assistance together before
    // returning content. Repair position, attempts, XP and mastery stay intact.
    if (impl_->help_economy_enabled) {
      const auto revision = CopyString(session.last_feedback->at("content_revision").as_string());
      const AnswerRevealContext reveal{question_id, revision, session.current_attempt};
      const auto snapshot = SerializeMiniAppSessionSnapshot(next);
      auto& repo = impl_->attempts;
      const auto id = next.storage_session_id;
      const auto cursor = next.snapshot_version;
      const auto version = kMiniAppSessionContentVersion;
      next.snapshot_version = repo.CommitAnswerReveal(user_id, id, cursor, version, snapshot, reveal);
    } else {
      impl_->PersistSession(user_id, next);
    }
    session = std::move(next);
    return {{"session", impl_->OfferSession(user_id, session)}};
  }

  const auto* theory = impl_->FeedbackTheory(session, content);
  if (theory == nullptr) {
    throw std::invalid_argument("для этого навыка теоретический разбор ещё не готов");
  }

  if (!TheoryViewed(session, question_id)) {
    auto next = session;
    next.theory_viewed_question_ids.push_back(question_id);
    (*next.last_feedback)["theory_viewed"] = true;
    impl_->PersistSession(user_id, next);
    session = std::move(next);
  }

  impl_->RecordContact(user_id, session, "theory_opened");
  return {
      {"theory", SerializeTheory(*theory)},
      {"session", impl_->OfferSession(user_id, session)},
  };
}

boost::json::object MiniAppService::OpenReference(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto stored = impl_->RequireSession(user_id);
  auto& session = *stored;
  ValidateRequestedSession(session, request);
  // A commit may have succeeded even if its acknowledgement was lost. Refresh
  // before retrying so the cached session cannot forget persisted assistance.
  const auto durable = impl_->attempts.LoadActiveTrainingSession(user_id);
  if (!durable || durable->session_id != session.storage_session_id ||
      durable->content_version != kMiniAppSessionContentVersion) {
    throw std::logic_error("Тренировка изменилась. Открой её заново с главного экрана.");
  }
  if (durable->state_version != session.snapshot_version) {
    auto restored = ParseOwnedSession(*durable, impl_->questions);
    if (restored.presentation_needs_persist) {
      impl_->PersistSession(user_id, restored);
      restored.presentation_needs_persist = false;
    }
    session = std::move(restored);
  }
  const auto question_id = RequireString(request, "question_id", 256);
  const auto reference_id = RequireString(request, "reference_id", 64);
  // Only the unanswered card: opening help must never retroactively change an
  // already committed answer, its XP or mastery evidence.
  if (session.quiz.answered || impl_->quiz.CurrentQuestion(session.quiz).id != question_id) {
    throw std::logic_error("справка доступна до ответа на текущую карточку");
  }
  const auto& question = impl_->quiz.CurrentQuestion(session.quiz);
  if ((session.requires_content_revision || request.contains("content_revision")) &&
      (!request.contains("content_revision") ||
       RequireString(request, "content_revision", 64) != question.content_revision)) {
    throw std::logic_error("Редакция карточки изменилась. Открой справку текущей карточки.");
  }
  if (question.subject_id != kCppSubjectId)
    throw std::logic_error("Справка для этого предмета пока недоступна.");
  const auto entries = ReferencesForQuestion(question);
  const auto found = std::ranges::find_if(entries, [&](const auto* entry) { return entry->id == reference_id; });
  if (found == entries.end()) {
    throw std::invalid_argument("эта справка не относится к текущей карточке");
  }
  const auto revision = ReferenceContentRevision(**found);
  auto content_json = ReferenceContentSnapshot(**found);
  const auto views =
      impl_->attempts.LoadReferenceViews(user_id, session.storage_session_id, question_id, question.content_revision);
  const auto previous = std::ranges::find_if(views, [&](const ReferenceViewRecord& view) {
    return view.reference_id == reference_id && view.reference_content_revision == revision;
  });
  if (previous != views.end()) {
    content_json = previous->reference_snapshot_json;
  }
  if (previous == views.end() || !ReferenceViewed(session, question_id)) {
    auto next = session;
    if (!ReferenceViewed(next, question_id)) {
      next.reference_viewed_question_ids.push_back(question_id);
    }
    // Archive and first opening commit atomically with the assistance marker.
    // Reopening a second article is recorded too, without extra card analytics.
    impl_->PersistSession(user_id, next, false,
                          ReferenceViewContext{question_id, question.content_revision, reference_id, revision,
                                               content_json, next.current_attempt});
    session = std::move(next);
  }
  impl_->RecordContact(user_id, session, "reference_opened", reference_id, revision);
  return {{"reference", boost::json::parse(content_json)},
          {"reference_content_revision", revision},
          {"question_content_revision", question.content_revision},
          {"assisted", true}};
}

boost::json::object MiniAppService::SessionResult(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto id = FeedbackRequestNumber(request, "session_id");
  if (id <= 0)
    throw std::invalid_argument("session identifier must be positive");
  const auto receipt = impl_->attempts.LoadTrainingCompletion(user_id, id);
  if (receipt) {
    const auto cached = impl_->FindSession(user_id);
    if (cached && cached->storage_session_id == id)
      impl_->EraseSession(user_id);
  }
  return receipt ? boost::json::parse(*receipt).as_object() : boost::json::object{{"status", "unavailable"}};
}

boost::json::object MiniAppService::NextQuestion(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  if (request.contains("session_id") && request.contains("expected_total_attempts")) {
    const auto receipt =
        impl_->attempts.LoadTrainingCompletion(user_id, FeedbackRequestNumber(request, "session_id"),
                                               FeedbackRequestNumber(request, "expected_total_attempts"));
    if (receipt) {
      // A prior COMMIT may have succeeded despite a lost database/HTTP reply.
      // Only discard a stale cache of that training, never another active one.
      const auto cached = impl_->FindSession(user_id);
      if (cached && cached->storage_session_id == FeedbackRequestNumber(request, "session_id"))
        impl_->EraseSession(user_id);
      return boost::json::parse(*receipt).as_object();
    }
  }
  // A committed intermediate transition may not have reached this worker's
  // cache (lost COMMIT acknowledgement or another worker). The durable
  // snapshot owns the presentation, including its exact option order.
  impl_->RestoreSession(user_id, true);
  const auto stored = impl_->RequireSession(user_id);
  auto& session = *stored;
  ValidateRequestedSession(session, request);
  const bool guarded = request.contains("expected_total_attempts");
  if (guarded && RequireSize(request, "expected_total_attempts") != session.quiz.total_attempts) {
    throw std::logic_error("Этот переход относится к прежнему ответу. Обнови состояние тренировки.");
  }
  if (!session.quiz.answered) {
    // A lost response may be retried after PrepareCurrent, including after a
    // process restart. Never advance twice or reshuffle the prepared question.
    if (guarded && session.quiz.total_attempts > 0)
      return impl_->OfferSession(user_id, session);
    throw std::logic_error("answer the current question first");
  }

  auto next = session;
  // Manual/legacy practice has no fixed plan. Only future candidates need
  // current review data; queued and completed cards retain their original role.
  if (next.quiz.training_plan.questions.empty() && next.quiz.queue.PrimaryEmpty()) {
    auto retained = next.quiz.queue.ScheduledQuestionIds();
    retained.insert(retained.end(), next.quiz.completed_question_ids.begin(), next.quiz.completed_question_ids.end());
    if (retained.size() < next.quiz.session_goal) {
      auto current_reviews = impl_->attempts.LoadReviewStates(user_id, next.quiz.selection.subject_id);
      for (const auto& id : retained) {
        current_reviews.erase(id);
        if (const auto found = next.quiz.review_states.find(id); found != next.quiz.review_states.end())
          current_reviews.emplace(id, found->second);
      }
      next.quiz.review_states = std::move(current_reviews);
    }
  }
  next.quiz = impl_->quiz.Refill(next.quiz);
  if (next.quiz.queue.Empty()) {
    const auto storage_session_id = session.storage_session_id;
    const auto xp_gained = session.xp_gained;
    const auto learning = SerializeSessionLearning(session);
    const auto& subject = session.quiz.selection.subject_id;
    // Repeatable special one-card tasks are practice, not a token source.
    const bool ordinary_credit = !session.quiz.generated_vector && session.shared_challenge_id.empty();
    const bool solved_goal =
        session.quiz.session_goal > 0 && session.quiz.completed_question_ids.size() == session.quiz.session_goal;
    const bool grant_help_token = impl_->help_economy_enabled && ordinary_credit && solved_goal;
    const auto receipt = impl_->attempts.CompleteActiveTrainingSession(
        user_id, storage_session_id, session.snapshot_version, static_cast<std::int64_t>(session.quiz.total_attempts),
        [&](const UserProgressSummary& summary) {
          boost::json::object result;
          result["status"] = "completed";
          result["session_id"] = storage_session_id;
          result["result_version"] = 1;
          result["shared_challenge_id"] = session.shared_challenge_id;
          result["xp_gained"] = xp_gained;
          result["learning"] = learning;
          result["subject_id"] = subject;
          result["summary"] = SummaryJson(summary, impl_->questions, subject);
          if (impl_->help_economy_enabled)
            result["help_token_granted"] = grant_help_token;
          return boost::json::serialize(result);
        },
        subject, grant_help_token);
    impl_->EraseSession(user_id);
    return boost::json::parse(receipt).as_object();
  }

  impl_->PrepareCurrent(next);
  try {
    impl_->PersistSession(user_id, next);
  } catch (...) {
    // The transaction outcome may be unknown. Never keep a known-stale
    // candidate in memory or attempt a second write using its old version.
    impl_->EraseSession(user_id);
    throw;
  }
  session = std::move(next);
  return impl_->OfferSession(user_id, session);
}

boost::json::object MiniAppService::StopSession(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  impl_->RestoreSession(user_id, true);
  std::string subject(kCppSubjectId);
  if (const auto session = impl_->FindSession(user_id)) {
    ValidateRequestedSession(*session, request);
    subject = session->quiz.selection.subject_id;
    if (!session->daily_day.empty()) {
      // Parking a daily task must not destroy its only resumable snapshot.
      const auto summary = impl_->attempts.LoadProgressSummary(user_id, subject);
      return {{"status", "paused"}, {"summary", SummaryJson(summary, impl_->questions, subject)}};
    }
    impl_->attempts.FinishSession(session->storage_session_id, "miniapp_stopped");
    impl_->EraseSession(user_id);
  }
  const auto summary = impl_->attempts.LoadProgressSummary(user_id, subject);
  return {{"status", "stopped"}, {"summary", SummaryJson(summary, impl_->questions, subject)}};
}

boost::json::object MiniAppService::AcknowledgeAchievement(std::int64_t user_id, const boost::json::object& request) {
  const auto id = RequireString(request, "achievement_id", 64);
  if (std::ranges::none_of(kAchievementCatalog, [&](const auto& achievement) { return achievement.id == id; })) {
    throw std::invalid_argument("неизвестное достижение");
  }
  impl_->attempts.AcknowledgeAchievement(user_id, id);
  return {{"acknowledged", true}};
}

boost::json::object MiniAppService::SetAchievementShowcase(std::int64_t user_id, const boost::json::object& request) {
  const auto* value = request.if_contains("achievement_ids");
  if (value == nullptr || !value->is_array() || value->as_array().size() > 3) {
    throw std::invalid_argument("выбери не более трёх медалей");
  }
  std::vector<std::string> ids;
  for (const auto& item : value->as_array()) {
    if (!item.is_string() || item.as_string().empty() || item.as_string().size() > 64) {
      throw std::invalid_argument("неверный идентификатор медали");
    }
    ids.push_back(CopyString(item.as_string()));
  }
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  impl_->attempts.SetAchievementShowcase(user_id, ids);
  return {{"showcase", value->as_array()}};
}

boost::json::object MiniAppService::SetProfileFrame(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto frame_id = RequireString(request, "frame_id", 32);
  static constexpr std::array<std::string_view, 3> kFrames{"none", "cpp_blue", "memory_green"};
  if (std::ranges::find(kFrames, frame_id) == kFrames.end()) {
    throw std::invalid_argument("неизвестная рамка профиля");
  }
  impl_->attempts.SetProfileFrame(user_id, frame_id);
  const auto summary = impl_->attempts.LoadProgressSummary(user_id);
  return {{"rewards", SerializeRewardAccount(summary, impl_->attempts.LoadRewardAccount(user_id))}};
}

boost::json::object MiniAppService::SaveTrainingPreset(std::int64_t user_id, const boost::json::object& request) {
  [[maybe_unused]] auto user_operation = impl_->user_operations.Acquire(user_id);
  const auto slot_value = RequireSize(request, "slot");
  if (slot_value < 1 || slot_value > 2) {
    throw std::invalid_argument("номер набора должен быть 1 или 2");
  }
  const auto modes = ParseModes(request);
  std::vector<std::string> mode_names;
  mode_names.reserve(modes.size());
  for (const auto mode : modes) {
    mode_names.push_back(TrainingModeName(mode));
  }
  auto topics = ParseTopics(request);
  const auto level = RequireLevel(request, "level");
  if (level > impl_->attempts.GetUnlockedLevel(user_id)) {
    throw std::invalid_argument("нельзя сохранить ещё не открытую сложность");
  }
  impl_->attempts.SaveTrainingPreset(user_id, TrainingPreset{
                                                  .slot = static_cast<int>(slot_value),
                                                  .name = RequireString(request, "name", 80),
                                                  .modes = std::move(mode_names),
                                                  .topics = std::move(topics),
                                                  .level = level,
                                              });
  const auto summary = impl_->attempts.LoadProgressSummary(user_id);
  return {{"rewards", SerializeRewardAccount(summary, impl_->attempts.LoadRewardAccount(user_id))}};
}
