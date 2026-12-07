#include "learning/training_recommendation.h"

#include "learning/learning_route_catalog.h"
#include "learning/skill_catalog.h"
#include "quiz/question.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using SkillStates = std::unordered_map<std::string, const SkillProgressSummary*>;

const SkillProgressSummary* FindProgress(const SkillStates& states, std::string_view skill_id) {
  const auto it = states.find(std::string(skill_id));
  return it == states.end() ? nullptr : it->second;
}

SkillMasteryStatus StatusOf(const SkillStates& states, std::string_view skill_id) {
  const auto* progress = FindProgress(states, skill_id);
  return progress == nullptr ? SkillMasteryStatus::kUnassessed : progress->mastery_status;
}

bool IsRecoveryApplication(const Question& question, const SkillStates& states) {
  return question.evidence_type == QuestionEvidenceType::kApplication &&
         StatusOf(states, question.skill_id) == SkillMasteryStatus::kNeedsRecovery;
}

int TopicLevel(const UserProgressSummary& summary, std::string_view topic) {
  const auto it = std::ranges::find(summary.topics, topic, &TopicProgressSummary::topic);
  return it == summary.topics.end() ? 3 : it->adaptive_level;
}

bool IsSafeNewQuestion(const Question& question, const UserProgressSummary& summary) {
  return question.level <= summary.unlocked_level && question.level <= TopicLevel(summary, question.topic);
}

bool PrerequisitesReady(const SkillDefinition& skill, const SkillStates& states, std::string_view subject_id) {
  return std::ranges::all_of(skill.prerequisites, [&](std::string_view prerequisite) {
    const auto status = StatusOf(states, prerequisite);
    if (IsMasteryPilotSkill(prerequisite, subject_id)) {
      return status == SkillMasteryStatus::kDemonstrated || status == SkillMasteryStatus::kRetained;
    }
    return status != SkillMasteryStatus::kUnassessed && status != SkillMasteryStatus::kNeedsRecovery;
  });
}

std::string SkillTitle(std::string_view skill_id, std::string_view subject_id = kCppSubjectId) {
  const auto* skill = FindSkill(skill_id, subject_id);
  return skill == nullptr ? std::string(skill_id) : std::string(skill->title);
}

TrainingRecommendation MakeRecommendation(TrainingRecommendationReason reason, const Question& question) {
  const auto skill_title = SkillTitle(question.skill_id, question.subject_id);
  TrainingRecommendation result{
      .reason = reason,
      .question_id = question.id,
      .skill_id = question.skill_id,
      .topic = question.topic,
      .level = question.level,
      .title = {},
      .description = {},
  };

  switch (reason) {
    case TrainingRecommendationReason::kDueReview:
      result.title = "Пора повторить: " + skill_title;
      result.description = "Этот материал уже созрел для отложенной проверки.";
      break;
    case TrainingRecommendationReason::kRecovery:
      result.title = "Восстановим: " + skill_title;
      result.description = "После ошибки на повторении потренируем самостоятельное применение навыка.";
      break;
    case TrainingRecommendationReason::kMissingEvidence:
      result.title = "Подтвердим: " + skill_title;
      result.description = "Нужно самостоятельное применение или чистый ответ из другого семейства.";
      break;
    case TrainingRecommendationReason::kKnowledgeGap:
      result.title = "Заполним пробел: " + skill_title;
      result.description = "В знакомой теме остался ещё не проверенный базовый навык.";
      break;
    case TrainingRecommendationReason::kNewSkill:
      result.title = "Следующий навык: " + skill_title;
      result.description = "Предыдущие необходимые знания уже пройдены; можно двигаться дальше.";
      break;
    case TrainingRecommendationReason::kGeneralPractice:
      result.title = "Закрепим текущий уровень";
      result.description = "Просроченных повторений нет — возьмём подходящее задание.";
      break;
  }
  return result;
}

const Question* BestQuestionForSkill(const QuestionBank& bank, std::string_view skill_id,
                                     const UserProgressSummary& summary,
                                     const std::unordered_map<std::string, QuestionReviewState>& review_states,
                                     const std::unordered_set<std::string>& clean_question_families,
                                     std::string_view subject_id, bool require_application,
                                     bool require_new_clean_family = false) {
  const Question* best = nullptr;
  auto best_score = std::numeric_limits<int>::min();

  QuestionSelection selection;
  selection.subject_id = subject_id;
  for (const auto& id : bank.Select(selection)) {
    const auto& question = bank.Get(id);
    const bool is_application = question.evidence_type == QuestionEvidenceType::kApplication;
    if (question.skill_id != skill_id || !IsSafeNewQuestion(question, summary) ||
        (require_application && !is_application)) {
      continue;
    }

    const bool family_is_new = !clean_question_families.contains(question.question_family_id);
    if (require_new_clean_family && !family_is_new) {
      continue;
    }
    const bool question_is_unseen = !review_states.contains(question.id);
    const int distance = std::abs(question.level - TopicLevel(summary, question.topic));
    const int score =
        (family_is_new ? 1'000 : 0) + (question_is_unseen ? 200 : 0) + (question.transfer ? 40 : 0) - distance * 10;

    if (best == nullptr || score > best_score || (score == best_score && question.id < best->id)) {
      best = &question;
      best_score = score;
    }
  }
  return best;
}

}  // namespace

bool CanIntroduceTrainingQuestion(const Question& question, const UserProgressSummary& summary) {
  const auto* skill = FindSkill(question.skill_id, question.subject_id);
  SkillStates states;
  for (const auto& progress : summary.skills)
    states.emplace(progress.skill_id, &progress);
  if (skill == nullptr || !IsSafeNewQuestion(question, summary))
    return false;
  return PrerequisitesReady(*skill, states, question.subject_id);
}

LearningRoute PlanContainerLearningRoute(const QuestionBank& questions, const UserProgressSummary& summary,
                                         const std::unordered_map<std::string, QuestionReviewState>& review_states,
                                         const std::unordered_set<std::string>& clean_question_families) {
  return PlanLearningRoute("containers_iterators", questions, summary, review_states, clean_question_families);
}

LearningRoute PlanLearningRoute(std::string_view route_id, const QuestionBank& questions,
                                const UserProgressSummary& summary,
                                const std::unordered_map<std::string, QuestionReviewState>& review_states,
                                const std::unordered_set<std::string>& clean_question_families) {
  const auto* definition = FindLearningRoute(route_id);
  if (definition == nullptr)
    throw std::invalid_argument("Неизвестный учебный маршрут.");
  LearningRoute result;
  result.id = definition->id;
  result.title = definition->title;
  for (const auto method : definition->methods)
    result.methods.emplace_back(method);
  const auto& stages = definition->stages;
  std::vector<std::string> titles;
  for (const auto& stage : stages)
    titles.emplace_back(stage.title);
  if (definition->requires_retention)
    titles.emplace_back("Отложенное закрепление: " + SkillTitle(definition->retention_skill_id));
  const auto ids = questions.Select(QuestionSelection{});
  std::size_t current = stages.size();
  for (std::size_t index = 0; index < stages.size(); ++index) {
    bool completed = true;
    for (const auto id : stages[index].question_ids) {
      if (std::ranges::find(ids, id) == ids.end()) {
        result.description = "Материалы маршрута пока недоступны. Можно выбрать свободную практику.";
        return result;
      }
      const auto review = review_states.find(std::string(id));
      const bool answered = review != review_states.end() && review->second.correct_count > 0;
      completed = completed && (stages[index].kind == LearningRouteStageKind::kIndependent
                                    ? clean_question_families.contains(questions.Get(id).question_family_id)
                                    : answered);
    }
    result.steps.push_back({titles[index], completed});
    if (!completed && current == stages.size())
      current = index;
  }
  const auto skill = std::ranges::find(summary.skills, definition->retention_skill_id, &SkillProgressSummary::skill_id);
  const bool retained = skill != summary.skills.end() && skill->mastery_status == SkillMasteryStatus::kRetained;
  if (definition->requires_retention)
    result.steps.push_back({titles.back(), current == stages.size() && retained});
  if (current == stages.size() && (!definition->requires_retention || retained)) {
    result.status = "completed";
    result.next_action = definition->requires_retention ? "Маршрут пройден" : "Практика пройдена";
    result.description = definition->requires_retention
                             ? "Отложенное применение навыка маршрута подтверждено, не вся тема. Плановые повторения "
                               "остаются в обычной тренировке."
                             : "Задания практики разобраны. Это не подтверждение или закрепление навыка; "
                               "самостоятельные ответы и плановые повторения учитываются отдельно.";
    return result;
  }
  result.next_action = titles[current];
  result.description =
      current < stages.size() && stages[current].kind == LearningRouteStageKind::kPractice
          ? "Короткий шаг со справкой. Выполнение практики ещё не означает подтверждение навыка."
          : "Нужен самостоятельный ответ без справки и исправлений. Закрепление проверяется позже, не за один заход.";
  const auto ceiling = [&](const Question& question) {
    const auto topic = std::ranges::find(summary.topics, question.topic, &TopicProgressSummary::topic);
    return std::min(summary.unlocked_level, topic == summary.topics.end() ? 3 : topic->adaptive_level);
  };
  std::unordered_set<std::string> selected_families;
  const auto add = [&](std::string_view id, TrainingQuestionPurpose purpose) {
    const auto& question = questions.Get(id);
    if (!selected_families.insert(question.question_family_id).second)
      return;
    result.plan.questions.push_back({std::string(id), purpose});
    if (purpose == TrainingQuestionPurpose::kNewMaterial)
      ++result.plan.new_question_target;
  };
  bool difficulty_locked = false;
  if (current < stages.size()) {
    for (const auto id : stages[current].question_ids) {
      const auto& question = questions.Get(id);
      const auto review = review_states.find(std::string(id));
      if (stages[current].kind == LearningRouteStageKind::kPractice && review != review_states.end() &&
          review->second.correct_count > 0)
        continue;
      if (question.level > ceiling(question)) {
        difficulty_locked = true;
        continue;
      }
      if (stages[current].kind == LearningRouteStageKind::kIndependent && review != review_states.end() &&
          !review->second.due)
        continue;
      add(id, review == review_states.end() ? TrainingQuestionPurpose::kNewMaterial
              : review->second.due          ? TrainingQuestionPurpose::kDueReview
                                            : TrainingQuestionPurpose::kEarlyReview);
    }
  }
  // At most one due review from earlier steps; never fill a short step with unrelated or harder cards.
  for (std::size_t index = 0; index < std::min(current, stages.size()); ++index) {
    bool added = false;
    for (const auto id : stages[index].question_ids) {
      const auto review = review_states.find(std::string(id));
      if (review != review_states.end() && review->second.due && questions.Get(id).level <= summary.unlocked_level) {
        add(id, TrainingQuestionPurpose::kDueReview);
        added = true;
        break;
      }
    }
    if (added)
      break;
  }
  result.status = result.plan.questions.empty() ? "waiting_review" : "ready";
  if (current < stages.size() && !result.plan.questions.empty() &&
      std::ranges::none_of(
          result.plan.questions,
          [&](const auto& entry) {
            return std::ranges::find(stages[current].question_ids, entry.question_id) !=
                   stages[current].question_ids.end();
          })) {
    result.next_action = "Повторить пройденное";
    result.description = "Уже наступило повторение знакомого материала. Следующий шаг маршрута пока недоступен.";
  }
  if (result.plan.questions.empty() && difficulty_locked) {
    result.status = "difficulty_locked";
    result.description =
        "Следующий шаг пока выше доступной сложности этой темы. Продолжай подходящую свободную практику.";
  }
  if (result.status == "waiting_review") {
    result.description =
        "Следующая самостоятельная проверка — после перерыва, когда наступит повторение. Сейчас можно тренировать "
        "другие темы.";
  }
  return result;
}

TrainingRecommendation RecommendTraining(const QuestionBank& questions, const UserProgressSummary& summary,
                                         const std::unordered_map<std::string, QuestionReviewState>& review_states,
                                         const std::unordered_set<std::string>& clean_question_families,
                                         std::string_view subject_id) {
  if (summary.adaptive_level < 1 || summary.adaptive_level > 10 || summary.unlocked_level < summary.adaptive_level ||
      summary.unlocked_level > 10) {
    throw std::invalid_argument("invalid progress levels for training recommendation");
  }

  SkillStates states;
  states.reserve(summary.skills.size());
  for (const auto& skill : summary.skills) {
    states.insert_or_assign(skill.skill_id, &skill);
  }

  QuestionSelection selection;
  selection.subject_id = subject_id;
  const auto candidates = questions.Select(selection);
  const Question* due = nullptr;
  for (const auto& id : candidates) {
    const auto state = review_states.find(id);
    if (state == review_states.end() || !state->second.due) {
      continue;
    }
    const auto& question = questions.Get(id);
    if (question.level > summary.unlocked_level) {
      continue;
    }
    if (due == nullptr) {
      due = &question;
      continue;
    }
    const bool recovery = IsRecoveryApplication(question, states);
    if (recovery != IsRecoveryApplication(*due, states)) {
      if (recovery) {
        due = &question;
      }
      continue;
    }
    const auto& best_state = review_states.at(due->id);
    const bool more_urgent =
        state->second.stage < best_state.stage ||
        (state->second.stage == best_state.stage && state->second.failed_count > best_state.failed_count);
    const bool same_priority =
        state->second.stage == best_state.stage && state->second.failed_count == best_state.failed_count;
    const bool earlier_due = state->second.seconds_until_due < best_state.seconds_until_due;
    const bool same_due = state->second.seconds_until_due == best_state.seconds_until_due;
    if (more_urgent || (same_priority && (earlier_due || (same_due && question.id < due->id)))) {
      due = &question;
    }
  }
  if (due != nullptr) {
    return MakeRecommendation(TrainingRecommendationReason::kDueReview, *due);
  }

  const auto best_for_skill = [&](std::string_view id, bool application, bool new_family = false) {
    const auto& families = clean_question_families;
    return BestQuestionForSkill(questions, id, summary, review_states, families, subject_id, application, new_family);
  };
  for (const auto& skill : summary.skills) {
    if (skill.mastery_status != SkillMasteryStatus::kNeedsRecovery) {
      continue;
    }
    if (const auto* question = best_for_skill(skill.skill_id, true)) {
      return MakeRecommendation(TrainingRecommendationReason::kRecovery, *question);
    }
  }

  std::vector<const SkillProgressSummary*> evidence_targets;
  for (const auto& skill : summary.skills) {
    const bool learning = skill.mastery_status == SkillMasteryStatus::kApplying ||
                          skill.mastery_status == SkillMasteryStatus::kEncountered;
    if (!IsMasteryPilotSkill(skill.skill_id, subject_id) || !learning) {
      continue;
    }
    evidence_targets.push_back(&skill);
  }
  std::ranges::sort(evidence_targets, [](const SkillProgressSummary* lhs, const SkillProgressSummary* rhs) {
    if (lhs->mastery_status != rhs->mastery_status) {
      return lhs->mastery_status == SkillMasteryStatus::kApplying;
    }
    if (lhs->clean_family_count != rhs->clean_family_count) {
      return lhs->clean_family_count > rhs->clean_family_count;
    }
    return lhs->skill_id < rhs->skill_id;
  });
  for (const auto* evidence_target : evidence_targets) {
    const bool needs_application = evidence_target->application_family_count == 0;
    if (const auto* question = best_for_skill(evidence_target->skill_id, needs_application, !needs_application)) {
      return MakeRecommendation(TrainingRecommendationReason::kMissingEvidence, *question);
    }
  }

  std::unordered_set<std::string_view> practiced_topics;
  practiced_topics.reserve(summary.topics.size());
  for (const auto& topic : summary.topics) {
    practiced_topics.insert(topic.topic);
  }

  const auto find_new_skill = [&](bool require_practiced_topic) -> const Question* {
    for (const auto skill_id : MasteryPilotSkillIds(subject_id)) {
      const auto* definition = FindSkill(skill_id, subject_id);
      if (definition == nullptr || StatusOf(states, skill_id) != SkillMasteryStatus::kUnassessed ||
          !PrerequisitesReady(*definition, states, subject_id) ||
          (require_practiced_topic && !practiced_topics.contains(definition->topic))) {
        continue;
      }
      if (const auto* question = best_for_skill(skill_id, false)) {
        return question;
      }
    }
    return nullptr;
  };

  if (const auto* gap = find_new_skill(true)) {
    return MakeRecommendation(TrainingRecommendationReason::kKnowledgeGap, *gap);
  }
  if (const auto* next = find_new_skill(false)) {
    return MakeRecommendation(TrainingRecommendationReason::kNewSkill, *next);
  }

  const Question* fallback = nullptr;
  int best_distance = std::numeric_limits<int>::max();
  for (const auto& id : candidates) {
    const auto& question = questions.Get(id);
    const bool unseen = !review_states.contains(question.id);
    // As in the mixed plan, previously attempted cards can be reviewed
    // within the unlocked maximum, even after a drop in topic difficulty
    // or prerequisite mastery. New cards still require both gates.
    if (question.level > summary.unlocked_level) {
      continue;
    }
    if (unseen) {
      const auto* definition = FindSkill(question.skill_id, subject_id);
      if (!IsSafeNewQuestion(question, summary) || definition == nullptr ||
          !PrerequisitesReady(*definition, states, subject_id)) {
        continue;
      }
    }
    const int distance = std::abs(question.level - TopicLevel(summary, question.topic));
    const bool best_unseen = fallback != nullptr && !review_states.contains(fallback->id);
    if (fallback == nullptr || (unseen && !best_unseen) || (unseen == best_unseen && distance < best_distance) ||
        (unseen == best_unseen && distance == best_distance && question.id < fallback->id)) {
      fallback = &question;
      best_distance = distance;
    }
  }
  if (fallback == nullptr) {
    throw NoTrainingQuestion();
  }
  return MakeRecommendation(TrainingRecommendationReason::kGeneralPractice, *fallback);
}

TrainingPlan PlanRecommendedTraining(const QuestionBank& questions, const UserProgressSummary& summary,
                                     const std::unordered_map<std::string, QuestionReviewState>& review_states,
                                     const std::unordered_set<std::string>& seen_question_families,
                                     const QuestionSelection& selection) {
  if (summary.adaptive_level < 1 || summary.adaptive_level > 10 || summary.unlocked_level < summary.adaptive_level ||
      summary.unlocked_level > 10) {
    throw std::invalid_argument("invalid progress levels for training plan");
  }
  constexpr std::size_t kGoal = 10;
  constexpr std::size_t kNewTarget = 6;
  constexpr std::size_t kReviewTarget = kGoal - kNewTarget;

  SkillStates states;
  for (const auto& skill : summary.skills) {
    states.emplace(skill.skill_id, &skill);
  }
  auto seen_families = seen_question_families;
  QuestionSelection subject_selection;
  subject_selection.subject_id = selection.subject_id;
  const auto ids = questions.Select(subject_selection);
  for (const auto& id : ids) {
    if (review_states.contains(id)) {
      seen_families.insert(questions.Get(id).question_family_id);
    }
  }

  struct Candidate {
    const Question* question;
    const QuestionReviewState* review;
    int distance;
    bool recovery_application;
  };
  std::vector<Candidate> fresh, due, variants, early;
  for (const auto& id : questions.Select(selection)) {
    const auto& question = questions.Get(id);
    if (question.level > summary.unlocked_level) {
      continue;
    }
    const auto found = review_states.find(id);
    const auto* review = found == review_states.end() ? nullptr : &found->second;
    const Candidate candidate{&question, review, std::abs(question.level - TopicLevel(summary, question.topic)),
                              review != nullptr && review->due && IsRecoveryApplication(question, states)};
    if (review != nullptr) {
      (review->due ? due : early).push_back(candidate);
      continue;
    }
    const auto* definition = FindSkill(question.skill_id, selection.subject_id);
    if (!IsSafeNewQuestion(question, summary) || definition == nullptr ||
        !PrerequisitesReady(*definition, states, selection.subject_id)) {
      continue;
    }
    (seen_families.contains(question.question_family_id) ? variants : fresh).push_back(candidate);
  }

  static thread_local std::mt19937 generator{std::random_device{}()};
  for (auto* pool : {&fresh, &due, &variants, &early}) {
    std::ranges::shuffle(*pool, generator);
    std::ranges::stable_sort(*pool, [](const Candidate& left, const Candidate& right) {
      if (left.recovery_application != right.recovery_application) {
        return left.recovery_application;
      }
      if (left.review != nullptr && right.review != nullptr) {
        if (!left.review->due && left.review->seconds_until_due != right.review->seconds_until_due) {
          return left.review->seconds_until_due < right.review->seconds_until_due;
        }
        if (left.review->stage != right.review->stage) {
          return left.review->stage < right.review->stage;
        }
        if (left.review->failed_count != right.review->failed_count) {
          return left.review->failed_count > right.review->failed_count;
        }
        if (left.review->seconds_until_due != right.review->seconds_until_due) {
          return left.review->seconds_until_due < right.review->seconds_until_due;
        }
      }
      return left.distance < right.distance;
    });
  }

  TrainingPlan plan{.new_question_target = kNewTarget};
  std::unordered_set<std::string> selected_families;
  std::unordered_map<std::string, std::size_t> topic_counts;
  std::unordered_map<std::string, std::size_t> review_topic_counts;
  const auto take = [&](const std::vector<Candidate>& pool, std::size_t limit, TrainingQuestionPurpose purpose) {
    auto& counts = purpose == TrainingQuestionPurpose::kDueReview ? review_topic_counts : topic_counts;
    for (std::size_t count = 0; count < limit && plan.questions.size() < kGoal; ++count) {
      const Candidate* best = nullptr;
      std::size_t best_topic_count = kGoal + 1;
      for (const auto& candidate : pool) {
        if (selected_families.contains(candidate.question->question_family_id)) {
          continue;
        }
        const auto topic_count = counts[candidate.question->topic];
        if (best == nullptr || topic_count < best_topic_count) {
          best = &candidate;
          best_topic_count = topic_count;
        }
      }
      if (best == nullptr) {
        break;
      }
      plan.questions.push_back({best->question->id, purpose});
      selected_families.insert(best->question->question_family_id);
      ++counts[best->question->topic];
    }
  };
  take(fresh, kNewTarget, TrainingQuestionPurpose::kNewMaterial);
  take(due, kReviewTarget, TrainingQuestionPurpose::kDueReview);
  // An unavailable category never blocks the other one. Due dates of unselected
  // questions stay untouched; fixes belong to LearningQueue, not this budget.
  take(fresh, kGoal, TrainingQuestionPurpose::kNewMaterial);
  take(due, kGoal, TrainingQuestionPurpose::kDueReview);
  take(variants, kGoal, TrainingQuestionPurpose::kFamiliarVariant);
  take(early, kGoal, TrainingQuestionPurpose::kEarlyReview);
  if (plan.questions.empty()) {
    // An empty filtered selection is normal; callers must not substitute other
    // topics/formats or bypass prerequisites to manufacture a session.
    return plan;
  }

  // Spread planned reviews through the primary queue instead of exhausting the
  // whole backlog before showing anything new. Keep order inside each category.
  auto selected = std::move(plan.questions);
  plan.questions.clear();
  std::vector<PlannedTrainingQuestion> learning, reviewing;
  for (auto& entry : selected) {
    (entry.purpose == TrainingQuestionPurpose::kDueReview ? reviewing : learning).push_back(std::move(entry));
  }
  std::size_t learning_index = 0, review_index = 0;
  const auto total = learning.size() + reviewing.size();
  for (std::size_t index = 0; index < total; ++index) {
    const bool review_slot = (index + 1) * reviewing.size() / total > index * reviewing.size() / total;
    plan.questions.push_back(review_slot ? std::move(reviewing[review_index++])
                                         : std::move(learning[learning_index++]));
  }
  return plan;
}
