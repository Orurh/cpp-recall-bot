#include "app/quiz_session_service.h"
#include "learning/skill_catalog.h"
#include "miniapp/miniapp_service.h"
#include "miniapp/session_snapshot.h"
#include "storage/attempt_repository.h"
#include "storage/question_loader.h"

#include <libpq-fe.h>
#include <boost/json.hpp>

#include <algorithm>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

void Check(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void Sql(PGconn* db, const std::string& sql) {
  std::unique_ptr<PGresult, decltype(&PQclear)> result(PQexec(db, sql.c_str()), PQclear);
  Check(result && PQresultStatus(result.get()) == PGRES_COMMAND_OK, "balanced training SQL fixture failed");
}

std::string Text(const boost::json::object& value, std::string_view key) {
  return std::string(value.at(key).as_string());
}

}  // namespace

void CheckTrainingBalance(const char* url) {
  auto loaded = LoadQuestions("content/questions");
  std::erase_if(loaded,
                [](const Question& question) { return !std::holds_alternative<SingleChoiceTask>(question.task); });
  QuestionBank bank(std::move(loaded));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  std::unique_ptr<PGconn, decltype(&PQfinish)> connection(PQconnectdb(url), PQfinish);
  Check(connection && PQstatus(connection.get()) == CONNECTION_OK, "balanced training database unavailable");
  const auto uid = -2'000'000'000 - std::chrono::steady_clock::now().time_since_epoch().count() % 1'000'000'000;
  const auto user = std::to_string(uid);
  repository.EnsureUser(uid);
  Sql(connection.get(), "UPDATE users SET adaptive_level = 5, unlocked_level = 5 WHERE user_id = " + user);
  // Synthetic prior learning: only easy questions become due; advanced material
  // is not made eligible just to fill the new-material quota.
  std::size_t due = 0;
  for (const auto& id : bank.QuestionIds()) {
    const auto& question = bank.Get(id);
    const auto* skill = FindSkill(question.skill_id);
    if (question.level > 2 || skill == nullptr || skill->prerequisites.empty()) {
      continue;
    }
    Sql(connection.get(),
        "INSERT INTO question_progress(user_id, question_id, completed_count, correct_count, "
        "review_stage, next_review_at) VALUES (" +
            user + ", '" + id + "', 1, 1, 1, now() - interval '2 days')");
    ++due;
  }
  Check(due >= 4, "balanced fixture has too few due questions");

  MiniAppService service(bank, pool);
  const TelegramMiniAppUser telegram_user{
      .id = uid, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
  const auto bootstrap = service.Bootstrap(telegram_user);
  const auto recommendation = bootstrap.at("recommendation").as_object().at("plan").as_object();
  Check(recommendation.at("new").as_uint64() == 6 && recommendation.at("review").as_uint64() == 4,
        "bootstrap did not describe a balanced primary plan");
  auto session =
      service.StartSession(uid, {{"recommended", true}, {"request_id", "20000000-0000-4000-8000-000000000001"}});
  const auto saved_plan = session.at("training_plan");
  Check(saved_plan.as_object().at("new").as_uint64() == 6 && saved_plan.as_object().at("review").as_uint64() == 4,
        "recommended API still narrowed the whole session to one due question");
  Check(session.at("topics").as_array().empty(), "recommended training was restricted to the due topic");
  const auto first_question = Text(session.at("question").as_object(), "id");
  MiniAppService restored(bank, pool);
  const auto resumed = restored.Bootstrap(telegram_user).at("session").as_object();
  Check(Text(resumed.at("question").as_object(), "id") == first_question && resumed.at("training_plan") == saved_plan,
        "restart changed the current card or balanced plan");
  const auto retry =
      restored.StartSession(uid, {{"recommended", true}, {"request_id", "20000000-0000-4000-8000-000000000001"}});
  Check(Text(retry.at("question").as_object(), "id") == first_question && retry.at("training_plan") == saved_plan,
        "an idempotent start rebuilt the saved plan");

  int easy_checked = 0;
  for (int index = 0; index < 10; ++index) {
    const auto& question = bank.Get(Text(session.at("question").as_object(), "id"));
    const auto before = repository.GetAdaptiveState(uid);
    const auto& answer = std::get<SingleChoiceTask>(question.task).correct_option_id;
    const boost::json::object request{{"question_id", question.id}, {"answer", answer}};
    const auto receipt = restored.SubmitAnswer(uid, request);
    if (index == 0) {
      Check(restored.SubmitAnswer(uid, request) == receipt, "a lost answer receipt changed the balanced session");
    }
    const auto after = repository.GetAdaptiveState(uid);
    if (question.level < before.level) {
      ++easy_checked;
      Check(before == after, "an easy card in a mixed session raised the overall adaptive evidence");
    }
    session = restored.NextQuestion(uid);
    if (index < 9) {
      Check(Text(session, "status") == "active", "mixed training finished before all planned cards");
    }
  }
  Check(Text(session, "status") == "completed" && easy_checked >= 4,
        "the balanced plan did not complete or omitted easy review coverage");
  Check(repository.LoadReviewStates(uid).size() >= due + 6,
        "new answers were not stored independently from previously learned cards");

  const auto manual = restored.StartSession(
      uid, {{"level", 1}, {"topics", boost::json::array{}}, {"modes", boost::json::array{"theory", "api", "code"}}});
  Check(!manual.contains("training_plan") && manual.at("selected_level").as_int64() == 1 &&
            !manual.at("tracks_level_progress").as_bool(),
        "manual replay was converted to mixed or progression practice");
  const auto before_manual = repository.GetAdaptiveState(uid);
  const auto& manual_question = bank.Get(Text(manual.at("question").as_object(), "id"));
  static_cast<void>(
      restored.SubmitAnswer(uid, {{"question_id", manual_question.id},
                                  {"answer", std::get<SingleChoiceTask>(manual_question.task).correct_option_id}}));
  Check(repository.GetAdaptiveState(uid) == before_manual, "lower manual practice changed overall family evidence");
  static_cast<void>(restored.StopSession(uid));

  // A learner may have a long history, including retired card IDs. The
  // idempotent start must not persist that entire history inside its snapshot.
  const auto history_user = uid - 500;
  repository.EnsureUser(history_user);
  Sql(connection.get(), "INSERT INTO question_progress(user_id, question_id, correct_count) SELECT " +
                            std::to_string(history_user) +
                            ", 'historical-fixture-' || n, 1 FROM generate_series(1,1001) n");
  boost::json::object history_request{{"level", 1}};
  history_request["topics"] = boost::json::array{};
  history_request["modes"] = boost::json::array{"theory", "api", "code"};
  history_request["request_id"] = "20000000-0000-4000-8000-000000000099";
  MiniAppService history_service(bank, pool);
  auto history_session = history_service.StartSession(history_user, history_request);
  Check(history_session.at("progress").as_object().at("session_goal").as_uint64() > 3,
        "history fixture must cross an adaptive batch boundary");
  std::unordered_set<std::string> history_answered;
  for (int i = 0; i < 4; ++i) {
    MiniAppService worker(bank, pool);
    const auto current = worker.CurrentSession(history_user);
    Check(current.at("question") == history_session.at("question"), "large history changed resumed question");
    if (i == 0)
      Check(worker.StartSession(history_user, history_request).at("question") == current.at("question"),
            "large-history request retry changed presentation");
    const auto& card = bank.Get(Text(current.at("question").as_object(), "id"));
    Check(history_answered.insert(card.id).second, "large-history refill repeated a completed card");
    const auto stored = repository.LoadActiveTrainingSession(history_user);
    const auto quiz = boost::json::parse(stored->state_json).as_object().at("quiz").as_object();
    Check(quiz.at("review_states").as_array().size() <= 10, "snapshot grew with unrelated history");
    const auto& answer = std::get<SingleChoiceTask>(card.task).correct_option_id;
    static_cast<void>(worker.SubmitAnswer(history_user, {{"question_id", card.id}, {"answer", answer}}));
    history_session = worker.NextQuestion(history_user);
  }
  Check(repository.LoadReviewStates(history_user).size() >= 1'005, "compaction discarded durable review history");

  // Synthetic ownership only: an existing card serves as a stand-in.
  // The production content loader still rejects non-C++ packages.
  auto foreign = bank.Get(first_question);
  foreign.subject_id = "linux";
  const auto foreign_id = foreign.id;
  QuestionBank foreign_bank({foreign});
  QuizSessionService engine(foreign_bank);
  QuestionSelection foreign_selection;
  foreign_selection.subject_id = "linux";
  MiniAppSessionState foreign_state{
      .quiz = engine.Start(foreign_selection, 3),
      .modes = {TrainingContentMode::kTheory},
      .selected_level = foreign.level,
      .questions_started = 1,
      .current_content_revision = foreign.content_revision,
  };
  for (const auto& option : std::get<SingleChoiceTask>(foreign.task).options)
    foreign_state.option_order.push_back(option.id);
  const auto foreign_user = uid - 700;
  repository.EnsureUser(foreign_user);
  const auto foreign_user_text = std::to_string(foreign_user);
  Sql(connection.get(), "UPDATE users SET adaptive_level=5, unlocked_level=5 WHERE user_id=" + foreign_user_text);
  const auto initial = SerializeMiniAppSessionSnapshot(foreign_state);
  const auto foreign_session = repository.StartActiveTrainingSession(
      foreign_user, "subject-fixture", kMiniAppSessionContentVersion, initial, {}, std::nullopt, "linux");
  MiniAppService foreign_service(foreign_bank, pool);
  const auto parked_by = repository.StartActiveTrainingSession(foreign_user, "park-fixture", "test-v1", "{}");
  const boost::json::object resume{{"session_id", foreign_session}};
  const auto offered = foreign_service.ResumeSession(foreign_user, resume);
  Check(repository.LoadSavedTrainingSessions(foreign_user).size() == 1, "subject resume lost parked session");
  Check(Text(offered, "subject_id") == "linux", "service did not restore subject");
  Check(Text(offered.at("question").as_object(), "id") == foreign_id, "service did not restore card");
  Check(offered.at("question").as_object().at("references").as_array().empty(),
        "foreign subject inherited C++ reference catalog");
  const auto correct = std::get<SingleChoiceTask>(foreign.task).correct_option_id;
  const boost::json::object foreign_answer{{"question_id", foreign_id}, {"answer", correct}};
  const auto foreign_feedback = foreign_service.SubmitAnswer(foreign_user, foreign_answer);
  Check(foreign_service.SubmitAnswer(foreign_user, foreign_answer) == foreign_feedback,
        "subject answer retry changed feedback");
  const auto cpp_level = repository.GetAdaptiveLevel(foreign_user);
  const auto linux_level = repository.GetAdaptiveLevel(foreign_user, "linux");
  Check(cpp_level == 5 && linux_level == 3, "service read or wrote difficulty from wrong subject");
  Check(repository.LoadReviewStates(foreign_user).empty() &&
            repository.LoadReviewStates(foreign_user, "linux").contains(foreign_id),
        "service mixed review history");
  MiniAppService foreign_worker(foreign_bank, pool);
  const auto finished = foreign_worker.NextQuestion(foreign_user);
  Check(Text(finished, "status") == "completed" && Text(finished, "subject_id") == "linux",
        "service completed wrong subject");
  Check(!repository.LoadActiveTrainingSession(foreign_user) &&
            repository.LoadTrainingCompletion(foreign_user, foreign_session).has_value(),
        "subject completion was not durable");
  const auto cpp_summary = repository.LoadProgressSummary(foreign_user);
  const auto linux_summary = repository.LoadProgressSummary(foreign_user, "linux");
  Check(cpp_summary.answers.attempts == 0 && linux_summary.answers.attempts == 1,
        "subject service completion mixed progress");
  bool foreign_start_rejected = false;
  try {
    static_cast<void>(foreign_service.StartSession(foreign_user, {{"subject_id", "linux"}}));
  } catch (const std::invalid_argument&) {
    foreign_start_rejected = true;
  }
  Check(foreign_start_rejected, "public start enabled an unreviewed subject");
  repository.FinishSession(parked_by, "completed");

  // Real card metadata, a synthetic account, and exactly three independent
  // families make persistence between HTTP service instances observable.
  std::vector<Question> progression_cards;
  std::unordered_set<std::string> progression_families;
  for (const auto& id : bank.QuestionIds()) {
    const auto& card = bank.Get(id);
    if (card.topic == "containers" && card.level == 3 && card.evidence_type == QuestionEvidenceType::kApplication &&
        progression_families.insert(card.question_family_id).second) {
      progression_cards.push_back(card);
      if (progression_cards.size() == 3)
        break;
    }
  }
  Check(progression_cards.size() == 3, "progression fixture needs three actual L3 application families");
  // Three independent questions suffice for manual selection; unrelated
  // topics must not be required to reach the availability threshold.
  QuestionBank progression_bank(std::move(progression_cards));
  const auto progression_user = uid - 1;
  MiniAppService starter(progression_bank, pool);
  auto progression_session = starter.StartSession(
      progression_user,
      {{"level", 3}, {"topics", boost::json::array{"containers"}}, {"modes", boost::json::array{"code"}}});
  for (int answered = 0; answered < 3; ++answered) {
    MiniAppService fresh_worker(progression_bank, pool);
    const auto resumed_progression = fresh_worker.CurrentSession(progression_user);
    Check(resumed_progression.at("question") == progression_session.at("question"),
          "service restart changed the pending progression card");
    const auto& card = progression_bank.Get(Text(resumed_progression.at("question").as_object(), "id"));
    const boost::json::object request{{"question_id", card.id},
                                      {"answer", std::get<SingleChoiceTask>(card.task).correct_option_id}};
    const auto receipt = fresh_worker.SubmitAnswer(progression_user, request);
    const auto global = repository.GetAdaptiveState(progression_user);
    const auto topic = repository.LoadTopicStates(progression_user).at("containers");
    Check(global == topic && global.level == (answered < 2 ? 3 : 4) &&
              global.promotion.families.size() == (answered < 2 ? static_cast<std::size_t>(answered + 1) : 0),
          "service restart lost family evidence or promotion bypassed three distinct clean families");
    Check(fresh_worker.SubmitAnswer(progression_user, request) == receipt &&
              repository.GetAdaptiveState(progression_user) == global,
          "replayed API answer changed progression evidence");
    progression_session = fresh_worker.NextQuestion(progression_user);
  }
  Check(Text(progression_session, "status") == "completed" && repository.GetUnlockedLevel(progression_user) == 4,
        "three independent clean applications did not unlock the next difficulty");

  // Park one training with an unfinished correction, promote in another,
  // then resume through a different service instance.
  const auto parked_user = uid - 2;
  const boost::json::object progression_request{
      {"level", 3}, {"topics", boost::json::array{"containers"}}, {"modes", boost::json::array{"code"}}};
  MiniAppService parking_worker(progression_bank, pool);
  const auto parked_start = parking_worker.StartSession(parked_user, progression_request);
  const auto& parked_card = progression_bank.Get(Text(parked_start.at("question").as_object(), "id"));
  const auto& parked_task = std::get<SingleChoiceTask>(parked_card.task);
  const auto wrong = std::ranges::find_if(
      parked_task.options, [&](const auto& option) { return option.id != parked_task.correct_option_id; });
  Check(wrong != parked_task.options.end(), "parked progression fixture has no incorrect option");
  const boost::json::object wrong_request{{"question_id", parked_card.id}, {"answer", wrong->id}};
  static_cast<void>(parking_worker.SubmitAnswer(parked_user, wrong_request));
  const auto parked_next = parking_worker.NextQuestion(parked_user);
  const auto parked_snapshot = repository.LoadActiveTrainingSession(parked_user);
  Check(parked_snapshot.has_value() && Text(parked_next.at("question").as_object(), "id") != parked_card.id,
        "parked training must contain a deferred error");

  MiniAppService other_worker(progression_bank, pool);
  auto other = other_worker.StartSession(parked_user, progression_request);
  for (int answered = 0; answered < 3; ++answered) {
    const auto& card = progression_bank.Get(Text(other.at("question").as_object(), "id"));
    const auto& task = std::get<SingleChoiceTask>(card.task);
    const boost::json::object request{{"question_id", card.id}, {"answer", task.correct_option_id}};
    static_cast<void>(other_worker.SubmitAnswer(parked_user, request));
    other = other_worker.NextQuestion(parked_user);
  }
  const auto promoted = repository.GetAdaptiveState(parked_user);
  const auto promoted_topic = repository.LoadTopicStates(parked_user).at("containers");
  Check(Text(other, "status") == "completed" && promoted.level == 4 && promoted == promoted_topic &&
            repository.GetUnlockedLevel(parked_user) == 4,
        "the separate training did not establish the newer progress");

  MiniAppService resume_worker(progression_bank, pool);
  auto resumed_old = resume_worker.ResumeSession(parked_user, {{"session_id", parked_snapshot->session_id}});
  Check(resumed_old.at("question") == parked_next.at("question"),
        "resuming after promotion replaced the parked question or its option order");
  const auto rebased = repository.LoadActiveTrainingSession(parked_user);
  Check(rebased.has_value() && rebased->session_id == parked_snapshot->session_id,
        "resume did not restore the parked training identity");
  const auto parsed =
      ParseMiniAppSessionSnapshot(rebased->state_json, rebased->session_id, rebased->state_version, progression_bank);
  Check(parsed.quiz.adaptive_state == promoted && parsed.quiz.topic_states.at("containers") == promoted_topic &&
            parsed.quiz.queue.RepairPending().size() == 1,
        "resuming an older training lost its repair queue or restored stale adaptive state");

  for (int answered = 0; answered < 3; ++answered) {
    const auto& card = progression_bank.Get(Text(resumed_old.at("question").as_object(), "id"));
    const boost::json::object request{{"question_id", card.id},
                                      {"answer", std::get<SingleChoiceTask>(card.task).correct_option_id}};
    const auto receipt = resume_worker.SubmitAnswer(parked_user, request);
    const auto& feedback = receipt.at("session").as_object().at("feedback").as_object();
    Check(feedback.at("attempts").as_uint64() == (card.id == parked_card.id ? 2U : 1U),
          "resuming after promotion lost the original attempt count");
    Check(resume_worker.SubmitAnswer(parked_user, request) == receipt &&
              repository.GetAdaptiveState(parked_user) == promoted &&
              repository.LoadTopicStates(parked_user).at("containers") == promoted_topic &&
              repository.GetUnlockedLevel(parked_user) == 4,
          "an old lower-level answer or its replay changed newer adaptive progress");
    resumed_old = resume_worker.NextQuestion(parked_user);
  }
  Check(Text(resumed_old, "status") == "completed" && repository.LoadSavedTrainingSessions(parked_user).empty(),
        "the parked training failed to finish after its original repair");

  // Exercise the sparse recommendation fix through the actual API, not only
  // through the pure planner. A previously learned L5 card is the only one.
  const auto& early_card = bank.Get("fold_and_empty_pack_identity");
  QuestionBank early_bank({early_card});
  const auto early_user = uid - 3;
  const auto early_owner = std::to_string(early_user);
  repository.EnsureUser(early_user);
  Sql(connection.get(), "UPDATE users SET adaptive_level=3, unlocked_level=5 WHERE user_id=" + early_owner);
  Sql(connection.get(),
      "INSERT INTO question_progress(user_id, question_id, completed_count, correct_count, "
      "review_stage, next_review_at) VALUES (" +
          early_owner + ", '" + early_card.id + "', 1, 1, 3, now() + interval '1 day')");
  MiniAppService early_service(early_bank, pool, 0, "", false, true);
  const TelegramMiniAppUser early_visitor{
      .id = early_user, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
  const auto early_home = early_service.Bootstrap(early_visitor);
  Check(early_home.at("recommendation").is_object(), "sparse early review prevented bootstrap");
  const auto early_session = early_service.StartSession(early_user, {{"recommended", true}});
  Check(Text(early_session.at("question").as_object(), "id") == early_card.id &&
            early_session.at("progress").as_object().at("session_goal").as_uint64() == 1,
        "sparse recommended API did not start the available known card");
  const auto early_snapshot = repository.LoadActiveTrainingSession(early_user);
  Check(early_snapshot.has_value(), "sparse early review was not persisted");
  const auto early_parsed = ParseMiniAppSessionSnapshot(early_snapshot->state_json, early_snapshot->session_id,
                                                        early_snapshot->state_version, early_bank);
  Check(early_parsed.quiz.training_plan.questions.front().purpose == TrainingQuestionPurpose::kEarlyReview &&
            !repository.LoadReviewStates(early_user).at(early_card.id).due,
        "a voluntary early review was relabelled as due or changed its schedule");
  // The valid one-card recommended plan earns the ordinary completion
  // credit, unlike repeatable generated or shared challenges.
  const auto& early_task = std::get<SingleChoiceTask>(early_card.task);
  const boost::json::object early_answer{{"question_id", early_card.id}, {"answer", early_task.correct_option_id}};
  static_cast<void>(early_service.SubmitAnswer(early_user, early_answer));
  const auto early_result = early_service.NextQuestion(early_user);
  Check(Text(early_result, "status") == "completed" && early_result.at("help_token_granted").as_bool(),
        "a legitimate short ordinary training did not earn a credit");
  const auto early_id = early_session.at("session_id").as_int64();
  const auto early_budget =
      repository.LoadAnswerRevealBudget(early_user, early_id, early_card.id, early_card.content_revision);
  Check(early_budget.tokens == 1, "short training credit was not persisted");

  // Regression: sparse L8-L10 must be available both in the home metadata and
  // through the manual session API. Two cards are still insufficient.
  const auto all_expert_cards = LoadQuestions("content/questions");
  QuestionBank full_bank(all_expert_cards);
  MiniAppService full_service(full_bank, pool);
  for (int level = 8; level <= 10; ++level) {
    std::vector<Question> cards;
    std::unordered_set<std::string> families;
    for (const auto& question : all_expert_cards) {
      if (question.topic != "containers" || question.level != level ||
          !families.insert(question.question_family_id).second)
        continue;
      cards.push_back(question);
      if (cards.size() == 3)
        break;
    }
    Check(cards.size() == 3, "expert fixture requires three families");

    QuestionBank sparse_bank(cards);
    const auto learner = uid - 100 - level;
    repository.EnsureUser(learner);
    Sql(connection.get(), "UPDATE users SET unlocked_level=10 WHERE user_id=" + std::to_string(learner));
    MiniAppService sparse_service(sparse_bank, pool);
    const TelegramMiniAppUser visitor{
        .id = learner, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
    const auto home = full_service.Bootstrap(visitor);
    bool found = false;
    for (const auto& item : home.at("levels").as_array()) {
      const auto& entry = item.as_object();
      if (entry.at("level").as_int64() != level)
        continue;
      found = true;
      Check(entry.at("question_count").as_uint64() >= 3, "expert level needs at least three questions");
      Check(entry.at("ready").as_bool(), "three-card expert level is not ready");
      Check(entry.at("unlocked").as_bool(), "three-card expert level is locked on the home screen");
    }
    Check(found, "expert level is absent from home metadata");

    boost::json::object expert_request;
    expert_request["level"] = level;
    expert_request["topics"] = boost::json::array{"containers"};
    expert_request["modes"] = boost::json::array{"theory", "api", "code"};
    const auto expert_session = sparse_service.StartSession(learner, expert_request);
    Check(expert_session.at("status") == "active" && expert_session.at("selected_level").as_int64() == level &&
              expert_session.at("progress").as_object().at("session_goal").as_uint64() == 3,
          "three-card expert level could not start a short session");

    if (level != 8)
      continue;
    std::vector<Question> underfilled_questions;
    int retained = 0;
    for (const auto& question : all_expert_cards) {
      if (question.level == level) {
        if (question.topic != "containers" || retained >= 2)
          continue;
        ++retained;
      }
      underfilled_questions.push_back(question);
    }
    QuestionBank insufficient_bank(std::move(underfilled_questions));
    const auto underfilled = learner - 200;
    repository.EnsureUser(underfilled);
    Sql(connection.get(), "UPDATE users SET unlocked_level=10 WHERE user_id=" + std::to_string(underfilled));
    MiniAppService insufficient_service(insufficient_bank, pool);
    const TelegramMiniAppUser underfilled_visitor{
        .id = underfilled, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
    const auto underfilled_home = insufficient_service.Bootstrap(underfilled_visitor);
    bool underfilled_found = false;
    for (const auto& item : underfilled_home.at("levels").as_array()) {
      if (item.as_object().at("level").as_int64() != level)
        continue;
      underfilled_found = true;
      Check(item.as_object().at("question_count").as_uint64() == 2,
            "underfilled fixture must contain exactly two cards");
      Check(!item.as_object().at("ready").as_bool() && !item.as_object().at("unlocked").as_bool(),
            "two-card expert level is advertised as ready");
    }
    Check(underfilled_found, "underfilled level is absent from home metadata");
    bool rejected = false;
    try {
      static_cast<void>(insufficient_service.StartSession(underfilled, expert_request));
    } catch (const std::invalid_argument&) {
      rejected = true;
    }
    Check(rejected, "two-card expert level bypassed the coverage gate");
  }
}
