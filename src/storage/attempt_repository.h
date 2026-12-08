#pragma once

#include "learning/adaptive_level.h"
#include "learning/delayed_practice.h"
#include "learning/progress_summary.h"
#include "learning/review_state.h"
#include "quiz/card_feedback.h"
#include "quiz/question.h"
#include "storage/database_connection_pool.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class SavedTrainingSessionConflict : public std::logic_error {
 public:
  SavedTrainingSessionConflict() : std::logic_error("Сохранённая тренировка изменилась или недоступна.") {}
};

struct SubmissionRecord {
  std::int64_t user_id = 0;
  std::int64_t session_id = 0;
  std::string_view question_id;
  std::string_view topic;
  std::string_view skill_id;
  std::string_view question_family_id;
  QuestionEvidenceType evidence_type = QuestionEvidenceType::kRecognition;
  bool transfer = false;
  std::string_view answer;
  bool correct = false;
  bool completed = false;
  bool assisted = false;
  std::size_t attempt_number = 0;
  int topic_level = 3;
  int topic_level_evidence = 0;
  int adaptive_level = 3;
  int adaptive_level_evidence = 0;
  std::string_view content_revision = {};
  AdaptivePromotionEvidence topic_promotion = {};
  AdaptivePromotionEvidence adaptive_promotion = {};
  std::string_view subject_id = kCppSubjectId;
};

enum class RecordSubmissionResult : std::uint8_t {
  kInserted,
  kDuplicate,
};

struct SkillMasteryChange {
  std::string skill_id;
  SkillMasteryStatus previous = SkillMasteryStatus::kUnassessed;
  SkillMasteryStatus current = SkillMasteryStatus::kUnassessed;
  std::int64_t successful_family_count = 0;
  std::int64_t clean_family_count = 0;
  std::int64_t application_family_count = 0;
  std::int64_t transfer_family_count = 0;
};

struct RecordSubmissionOutcome {
  RecordSubmissionResult result = RecordSubmissionResult::kInserted;
  std::optional<SkillMasteryChange> skill_mastery;
  std::int64_t xp_gained = 0;
  std::vector<std::string> rewards_unlocked;
};

struct ActiveTrainingSessionRecord {
  std::int64_t session_id = 0;
  std::int64_t state_version = 0;
  std::string content_version;
  std::string state_json;
  std::string subject_id = std::string(kCppSubjectId);
};

struct DailyPracticeRecord {
  std::string local_day;
  std::string timezone;
  std::string next_rollover;
  std::optional<std::int64_t> session_id;
  std::string question_id;
  std::string selection_reason;
  std::string content_version;
  bool practiced = false;
  bool completed = false;
  bool closed = false;
};

struct DailyPracticeStart {
  std::string local_day;
  std::string question_id;
  std::string selection_reason;
};

struct AnswerProgressExpectation {
  AdaptiveLevelState adaptive;
  AdaptiveLevelState topic;
};

struct ActiveSessionUpdate {
  std::int64_t expected_version = 0;
  std::string_view content_version;
  std::function<std::string(const RecordSubmissionOutcome&)> build_state_json;
  std::optional<AnswerProgressExpectation> expected_progress = std::nullopt;
  std::optional<bool> expected_recent_reveal = std::nullopt;
};

struct AnswerRevealBudget {
  std::int64_t tokens = 0;
  bool free_available = false;
  bool already_revealed = false;
};

struct AnswerRevealContext {
  std::string_view question_id;
  std::string_view content_revision;
  std::size_t attempt_number = 1;
};

struct StudyContactContext {
  std::string_view question_id;
  std::string_view question_content_revision;
  std::size_t attempt_number = 1;
  std::string_view kind;
  std::string_view reference_id = {};
  std::string_view reference_content_revision = {};
};

// An incorrect pair is a failure signal, not a completed matching answer.
struct ReviewFailureContext {
  std::string_view question_id;
  std::string_view skill_id;
};

struct TrainingPreset {
  int slot = 1;
  std::string name;
  std::vector<std::string> modes;
  std::vector<std::string> topics;
  int level = 1;
};

struct ReferenceViewContext {
  std::string_view question_id;
  std::string_view question_content_revision;
  std::string_view reference_id;
  std::string_view reference_content_revision;
  std::string_view reference_snapshot_json;
  std::size_t attempt_number = 1;
};

struct ReferenceViewRecord {
  std::int64_t id = 0;
  std::string reference_id;
  std::string reference_content_revision;
  std::string reference_snapshot_json;
  std::size_t attempt_number = 1;
  std::string opened_at;
};

struct RewardAccount {
  std::unordered_set<std::string> unlocked_reward_ids;
  std::vector<std::string> newly_unlocked_reward_ids;
  std::string profile_frame = "none";
  int preset_slot_count = 1;
  std::vector<TrainingPreset> presets;
  std::unordered_map<std::string, std::string> achievement_unlocks;
  std::unordered_set<std::string> unseen_achievement_ids;
  std::vector<std::string> achievement_showcase;
};

class AttemptRepository {
 public:
  explicit AttemptRepository(std::string database_url);
  explicit AttemptRepository(std::shared_ptr<DatabaseConnectionPool> connection_pool);
  ~AttemptRepository();

  AttemptRepository(const AttemptRepository&) = delete;
  AttemptRepository& operator=(const AttemptRepository&) = delete;

  AttemptRepository(AttemptRepository&&) noexcept;
  AttemptRepository& operator=(AttemptRepository&&) noexcept;

  void EnsureUser(std::int64_t user_id);
  // Opaque relationship IDs, never Telegram IDs, are exposed to clients.
  struct Friendship {
    std::string id;
  };
  [[nodiscard]] std::string CreateFriendInvite(std::int64_t user_id, std::string_view token);
  void RevokeFriendInvite(std::int64_t user_id);
  void AcceptFriendInvite(std::int64_t user_id, std::string_view token);
  [[nodiscard]] std::vector<Friendship> ListFriends(std::int64_t user_id);
  void RemoveFriend(std::int64_t user_id, std::string_view friendship_id, bool block);

  [[nodiscard]] bool FriendDiscoveryEnabled(std::int64_t user_id);
  void SetFriendDiscovery(std::int64_t user_id, bool enabled);
  void BeginFriendDiscovery(std::int64_t user_id, int request_id);
  [[nodiscard]] std::vector<std::int64_t> MatchFriendDiscovery(std::int64_t user_id, int request_id,
                                                               const std::vector<std::int64_t>& selected);

  [[nodiscard]] bool CheckReady();
  void RecordBotStart(std::int64_t user_id, std::int64_t message_id);
  void RecordSharedChallengeLaunch(std::int64_t user_id, std::string_view challenge_id, std::int64_t auth_date,
                                   std::string_view outcome);
  [[nodiscard]] std::string SharedChallengeStatistics(int days);
  [[nodiscard]] bool RecordActivity(std::int64_t user_id, std::string_view visit_id, std::int64_t sequence,
                                    std::int64_t session_id, std::string_view question_id, std::string_view context,
                                    std::string_view practice_kind);
  [[nodiscard]] std::string BetaStatistics(int days);
  [[nodiscard]] std::optional<std::int64_t> FindSessionByRequest(std::int64_t user_id, std::string_view request_id);

  [[nodiscard]]
  int GetAdaptiveLevel(std::int64_t user_id, std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  AdaptiveLevelState GetAdaptiveState(std::int64_t user_id, std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  int GetUnlockedLevel(std::int64_t user_id, std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  std::unordered_map<std::string, int> LoadTopicLevels(std::int64_t user_id,
                                                       std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  std::unordered_map<std::string, AdaptiveLevelState> LoadTopicStates(std::int64_t user_id,
                                                                      std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  std::unordered_map<std::string, QuestionReviewState> LoadReviewStates(std::int64_t user_id,
                                                                        std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  std::unordered_set<std::string> LoadCleanQuestionFamilies(std::int64_t user_id,
                                                            std::string_view subject_id = kCppSubjectId);

  [[nodiscard]] std::unordered_set<std::string> LoadSeenQuestionFamilies(std::int64_t user_id,
                                                                         std::string_view subject_id = kCppSubjectId);

  // Learning counters are subject-specific; XP remains account-wide.
  [[nodiscard]]
  UserProgressSummary LoadProgressSummary(std::int64_t user_id, std::string_view subject_id = kCppSubjectId);

  // Read-only recommendation; a preview does not deliver or assess a question.
  [[nodiscard]] DelayedPracticeState LoadDelayedPracticeState(std::int64_t user_id);

  [[nodiscard]]
  RewardAccount LoadRewardAccount(std::int64_t user_id);

  [[nodiscard]] bool OwnsAchievement(std::int64_t user_id, std::string_view achievement_id);
  void AcknowledgeAchievement(std::int64_t user_id, std::string_view achievement_id);
  void SetAchievementShowcase(std::int64_t user_id, const std::vector<std::string>& ids);
  void SetProfileFrame(std::int64_t user_id, std::string_view frame_id);

  void SaveTrainingPreset(std::int64_t user_id, const TrainingPreset& preset);

  void ArchiveQuestionContent(const std::vector<const Question*>& questions);
  [[nodiscard]] std::optional<std::string> LoadQuestionContent(std::string_view question_id, std::string_view revision);
  [[nodiscard]] std::vector<ReferenceViewRecord> LoadReferenceViews(std::int64_t user_id, std::int64_t session_id,
                                                                    std::string_view question_id,
                                                                    std::string_view question_content_revision);
  [[nodiscard]] std::optional<CardFeedbackRecord> FindCardFeedback(std::int64_t user_id, std::string_view request_id);
  [[nodiscard]] CardFeedbackRecord SaveCardFeedback(const CardFeedbackSubmission& submission);
  [[nodiscard]] std::unordered_map<std::string, std::string> LoadCatalogReviews(std::int64_t user_id);
  [[nodiscard]] std::unordered_map<std::string, std::int64_t> LoadOpenCardFeedbackCounts();
  void SetCatalogReviewed(std::int64_t user_id, std::string_view question_id, std::string_view revision, bool reviewed);
  [[nodiscard]] std::vector<CardFeedbackRecord> ListCardFeedback(std::string_view status, std::int64_t before_id);
  [[nodiscard]] CardFeedbackRecord ReviewCardFeedback(std::int64_t feedback_id, std::int64_t expected_version,
                                                      std::int64_t reviewer_id, std::string_view status,
                                                      std::string_view decision, std::string_view source);

  [[nodiscard]]
  std::int64_t StartSession(std::int64_t user_id, std::string_view mode, std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  std::optional<ActiveTrainingSessionRecord> LoadActiveTrainingSession(std::int64_t user_id);
  [[nodiscard]] DailyPracticeRecord LoadDailyPractice(std::int64_t user_id, std::string_view proposed_timezone = {});
  [[nodiscard]] std::vector<ActiveTrainingSessionRecord> LoadSavedTrainingSessions(std::int64_t user_id);
  void PreserveUnavailableTraining(std::int64_t user_id, std::int64_t session_id, std::int64_t expected_version,
                                   std::string_view reason);
  [[nodiscard]] std::int64_t ResumeTrainingSession(std::int64_t user_id, std::int64_t session_id,
                                                   std::int64_t expected_version, std::string_view content_version,
                                                   std::string_view state_json);

  [[nodiscard]]
  std::int64_t StartActiveTrainingSession(std::int64_t user_id, std::string_view mode, std::string_view content_version,
                                          std::string_view state_json, std::string_view request_id = {},
                                          std::optional<DailyPracticeStart> daily = std::nullopt,
                                          std::string_view subject_id = kCppSubjectId);

  [[nodiscard]]
  std::int64_t UpdateActiveTrainingSession(std::int64_t user_id, std::int64_t session_id, std::int64_t expected_version,
                                           std::string_view content_version, std::string_view state_json,
                                           std::optional<ReviewFailureContext> review_failure = std::nullopt,
                                           std::optional<ReferenceViewContext> reference_view = std::nullopt);

  // User-wide balance, independent of any active training or subject.
  [[nodiscard]] std::int64_t LoadHelpTokenBalance(std::int64_t user_id);

  [[nodiscard]]
  AnswerRevealBudget LoadAnswerRevealBudget(std::int64_t user_id, std::int64_t session_id, std::string_view question_id,
                                            std::string_view revision);
  [[nodiscard]]
  std::int64_t CommitAnswerReveal(std::int64_t user_id, std::int64_t session_id, std::int64_t expected_version,
                                  std::string_view content_version, std::string_view state_json,
                                  const AnswerRevealContext& reveal);

  // Recent explicit wrong-answer disclosure, scoped to the exact archived revision.
  [[nodiscard]] bool HasRecentAnswerReveal(std::int64_t user_id, std::string_view subject_id,
                                           std::string_view question_id, std::string_view revision);

  // Every successful server offer is retained, including repeated requests.
  // Throws for an unowned/stale snapshot; never changes learning progress.
  void RecordStudyContact(std::int64_t user_id, std::int64_t session_id, std::int64_t expected_version,
                          const StudyContactContext& contact);

  [[nodiscard]]
  RecordSubmissionOutcome RecordSubmission(const SubmissionRecord& submission);

  [[nodiscard]]
  RecordSubmissionOutcome RecordSubmission(const SubmissionRecord& submission,
                                           const ActiveSessionUpdate& active_session_update);

  void FinishSession(std::int64_t session_id, std::string_view finish_reason);

  // Completion and its immutable result commit together. The callback must not
  // acquire another connection; it receives progress including this completion.
  [[nodiscard]] std::string CompleteActiveTrainingSession(
      std::int64_t user_id, std::int64_t session_id, std::int64_t expected_version, std::int64_t total_attempts,
      const std::function<std::string(const UserProgressSummary&)>& build_receipt,
      std::string_view subject_id = kCppSubjectId, bool grant_help_token = false);
  [[nodiscard]] std::optional<std::string> LoadTrainingCompletion(
      std::int64_t user_id, std::int64_t session_id, std::optional<std::int64_t> total_attempts = std::nullopt);

  void FinishOpenSessions(std::int64_t user_id, std::string_view finish_reason);

  void FinishOpenSessionsWithModePrefix(std::int64_t user_id, std::string_view mode_prefix,
                                        std::string_view finish_reason);

 private:
  [[nodiscard]]
  RecordSubmissionOutcome RecordSubmissionImpl(const SubmissionRecord& submission,
                                               const ActiveSessionUpdate* active_session_update);

  struct Impl;
  std::unique_ptr<Impl> impl_;
};
