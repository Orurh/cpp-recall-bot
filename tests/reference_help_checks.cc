#include "learning/learning_route_catalog.h"
#include "learning/reference_catalog.h"
#include "learning/training_recommendation.h"
#include "miniapp/miniapp_service.h"
#include "miniapp/session_snapshot.h"
#include "storage/attempt_repository.h"
#include "storage/question_loader.h"

#include <libpq-fe.h>
#include <boost/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {
void Check(bool condition, const char* message) {
  if (!condition)
    throw std::runtime_error(message);
}
template <typename F>
void Reject(F&& operation) {
  bool rejected = false;
  try {
    operation();
  } catch (const std::logic_error&) {
    rejected = true;
  }
  Check(rejected, "invalid reference or saved training request was accepted");
}
std::string Text(const boost::json::object& object, std::string_view key) {
  return std::string(object.at(key).as_string());
}

void CheckLegacyRollback(const QuestionBank& bank, const std::shared_ptr<DatabaseConnectionPool>& pool, PGconn* db,
                         std::int64_t uid) {
  AttemptRepository repository(pool);
  MiniAppService service(bank, pool);
  const boost::json::object request{
      {"modes", boost::json::array{"code"}}, {"topics", boost::json::array{}}, {"level", 3}};
  const auto first = service.StartSession(uid, request);
  const auto& question = first.at("question").as_object();
  static_cast<void>(service.OpenReference(
      uid, {{"question_id", Text(question, "id")},
            {"reference_id", Text(question.at("references").as_array().front().as_object(), "id")}}));
  const auto original = repository.LoadActiveTrainingSession(uid);
  static_cast<void>(service.StartSession(uid, request));
  const auto current = repository.LoadActiveTrainingSession(uid);
  const auto owner = std::to_string(uid);

  // Query and destructive replacement from 0f43b45, without is_current or any
  // knowledge of the new archive. The old image must still see exactly one row.
  const auto old_query =
      "SELECT a.session_id FROM active_training_sessions a JOIN sessions s "
      "ON s.id = a.session_id AND s.user_id = a.user_id WHERE a.user_id = " +
      owner + " AND a.expires_at > now() AND s.finished_at IS NULL";
  std::unique_ptr<PGresult, decltype(&PQclear)> loaded(PQexec(db, old_query.c_str()), PQclear);
  Check(loaded && PQresultStatus(loaded.get()) == PGRES_TUPLES_OK && PQntuples(loaded.get()) == 1,
        "the previous binary would see multiple current snapshots after rollback");
  const auto legacy_replace =
      "BEGIN; UPDATE sessions SET finished_at = now(), finish_reason = CASE WHEN EXISTS ("
      "SELECT 1 FROM active_training_sessions a WHERE a.session_id = sessions.id AND a.expires_at <= now()) "
      "THEN 'expired' ELSE 'miniapp_restarted' END WHERE user_id = " +
      owner +
      " AND left(mode, char_length('miniapp:')) = 'miniapp:' AND finished_at IS NULL; "
      "DELETE FROM active_training_sessions WHERE user_id = " +
      owner + "; COMMIT;";
  std::unique_ptr<PGresult, decltype(&PQclear)> replaced(PQexec(db, legacy_replace.c_str()), PQclear);
  Check(replaced && PQresultStatus(replaced.get()) == PGRES_COMMAND_OK, "legacy restart SQL failed");
  Check(repository.LoadSavedTrainingSessions(uid).size() == 2,
        "the previous binary's implicit restart lost unfinished trainings");

  const auto third =
      repository.StartActiveTrainingSession(uid, "miniapp:legacy", current->content_version, current->state_json);
  const auto old_update =
      "UPDATE active_training_sessions SET state_version = state_version + 1 WHERE user_id = " + owner;
  std::unique_ptr<PGresult, decltype(&PQclear)> updated(PQexec(db, old_update.c_str()), PQclear);
  Check(updated && PQresultStatus(updated.get()) == PGRES_COMMAND_OK, "legacy snapshot update failed");
  const auto mirrored_query =
      "SELECT a.state_version = saved.state_version FROM active_training_sessions a "
      "JOIN saved_training_sessions saved USING(session_id) WHERE a.user_id = " +
      owner;
  std::unique_ptr<PGresult, decltype(&PQclear)> mirrored(PQexec(db, mirrored_query.c_str()), PQclear);
  Check(mirrored && PQresultStatus(mirrored.get()) == PGRES_TUPLES_OK && PQntuples(mirrored.get()) == 1 &&
            std::string(PQgetvalue(mirrored.get(), 0, 0)) == "t",
        "legacy writes bypassed the snapshot mirror");
  MiniAppService forward_again(bank, pool);
  const auto resumed = forward_again.ResumeSession(uid, {{"session_id", original->session_id}});
  Check(resumed.at("question").as_object().at("assisted").as_bool(), "rollback lost the original assistance marker");
  static_cast<void>(forward_again.StopSession(uid));
  repository.FinishSession(current->session_id, "miniapp_stopped");
  repository.FinishSession(third, "miniapp_stopped");
  Check(repository.LoadSavedTrainingSessions(uid).empty(), "explicit completion retained hidden unfinished entries");
}
void CheckRealCardReferenceHelp(const char* url, PGconn* db, std::int64_t first_user) {
  const auto all = LoadQuestions("content/questions");
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  const std::vector<std::pair<std::string, std::string>> cases{
      {"flat_map_min_dangling_reference", "content02.preparation.flat_map_storage"},
      {"map_node_handle_change_key", "qa20261125.node_detached_trace"},
      {"map_transparent_lookup", "qa20261124.map_probe_contract"},
      {"optional_value_or_eager_argument", "content02.preparation.argument_or_action"},
      {"ranges_find_rvalue_vector_result", "qa20261125.borrowed_result_trace"},
      {"unordered_map_iterator_member_address_completion", "qa20261124.unordered_member_path"},
      {"unordered_map_reserve_vs_rehash", "content02.preparation.hash_table_units"},
      {"vector_reserve_bug_line", "audit20261126.index_precondition_trace"},
      {"pointer_after_local_lifetime", "qa20261125.local_scope_trace"},
      {"value_category_name_and_sum", "value_categories_basics"},
      {"map_find_iterator_completion", "qa20261124.map_lookup_checklist"},
      {"map_contains_completion", "qa20261124.map_lookup_checklist"},
      {"map_try_emplace_completion", "qa20261124.map_mutation_checklist"},
      {"map_insert_or_assign_completion", "qa20261124.map_mutation_checklist"},
      {"review_cache_read_contract", "qa20261124.map_lookup_checklist"},
      {"review_mark_existing_contract", "qa20261124.map_mutation_checklist"},
      {"reference_alias_and_copy", "qa20261125.reference_identity_trace"},
      {"reference_parameter_updates_argument", "qa20261125.reference_parameter_trace"},
      {"value_category_reference_call_assignment", "value_categories_basics"},
      {"reference_return_existing_member", "qa20261125.reference_result_trace"},
      {"const_reference_observes_changes", "qa20261125.reference_const_trace"},
      {"lvalue_rvalue_basic_definition", "value_categories_basics"},
      {"reference_definition", "qa20261125.reference_identity_trace"},
      {"reference_member_assignment", "qa20261125.reference_identity_trace"},
      {"c_str_from_temporary_dangles", "qa20261125.cstr_access"},
      {"unique_ptr_move_transfers_ownership", "qa20261125.unique_move_trace"},
      {"unique_ptr_borrow_without_transfer", "qa20261125.borrow_api_trace"},
      {"vector_raii_early_return", "qa20261124.automatic_scope_check"},
      {"raii_lock_guard_unlocks_during_unwinding", "qa20261125.mutex_unwind_trace"},
      {"vector_resize_adds_elements", "vector_storage"},
      {"find_missing_end_guard", "iterator_range"},
      {"vector_erase_return_next", "vector_iterators"},
      {"map_find_without_insertion", "qa20261124.map_lookup_checklist"},
      {"map_insert_or_assign_vs_try_emplace", "qa20261124.map_mutation_checklist"},
      {"map_update_existing_stock", "qa20261124.map_mutation_checklist"},
      {"forwarding_reference_lvalue_deduction", "forwarding_reference_basics"},
      {"move_if_noexcept_copy_fallback", "qa20261126.move_exception_trace"},
      {"oop_vector_base_slices_derived", "qa20261126.object_identity_trace"},
      {"oop_virtual_dispatch_basic", "qa20261126.call_context_trace"},
      {"oop_pure_virtual_destructor_definition", "qa20261126.destructor_definition_trace"},
      {"block_scope_destruction_order", "qa20261125.local_cleanup_trace"},
      {"pointer_reference_share_object", "qa20261125.live_alias_trace"},
      {"unique_ptr_make_get_observe", "unique_ptr_access"},
      {"unique_ptr_reset_destroys_now", "unique_ptr_reset"},
      {"raii_unique_ptr_caught_exception", "qa20261125.exception_owner_trace"},
      {"unique_ptr_borrow_across_owner_move", "qa20261125.unique_owner_transition"},
      {"srp_actor_not_method_count", "qa20261126.actor_change_trace"},
      {"srp_grading_and_public_ranking", "qa20261126.actor_change_trace"},
      {"srp_related_operations_one_actor", "qa20261126.actor_change_trace"},
      {"ocp_extend_selected_variation", "qa20261126.extension_trace"},
      {"lsp_override_does_not_prove_contract", "qa20261126.contract_trace"},
      {"isp_read_client_narrow_contract", "qa20261126.client_needs_trace"},
      {"dip_injection_is_not_abstraction", "qa20261126.dependency_trace"},
      {"sfinae_substitution_not_any_error", "sfinae"},
      {"sfinae_trailing_return_fallback", "sfinae"},
      {"sfinae_enable_if_integral_condition", "qa20261125.trait_selection"},
      {"sfinae_body_error_is_hard_error", "qa20261125.overload_phase_trace"},
  };
  for (const auto& [id, reference] : cases) {
    const auto target = std::ranges::find(all, id, &Question::id);
    Check(target != all.end(), "real-card reference fixture missing");
    // Four real cards in other topics satisfy the existing minimum selectable
    // level. The requested topic contains only the target, without fake metadata.
    std::vector<Question> cards{*target};
    for (const auto& card : all) {
      if (cards.size() == 5) {
        break;
      }
      if (card.level == target->level && card.topic != target->topic) {
        cards.push_back(card);
      }
    }
    Check(cards.size() == 5, "not enough cross-topic fixtures for selectable level");
    QuestionBank bank(std::move(cards));
    const auto uid = first_user++;
    repository.EnsureUser(uid);
    // Higher-level real cards need an appropriately unlocked test user; never
    // weaken the application's difficulty gate to exercise help.
    const auto level = std::to_string(target->level);
    const auto update = "UPDATE users SET adaptive_level = " + level + ", unlocked_level = " + level +
                        " WHERE user_id = " + std::to_string(uid);
    std::unique_ptr<PGresult, decltype(&PQclear)> updated(PQexec(db, update.c_str()), PQclear);
    Check(updated && PQresultStatus(updated.get()) == PGRES_COMMAND_OK, "cannot prepare reference user's level");
    MiniAppService service(bank, pool);
    const auto mode = target->kind == QuestionKind::kTheory         ? "theory"
                      : target->kind == QuestionKind::kApiKnowledge ? "api"
                                                                    : "code";
    const auto first = service.StartSession(
        uid,
        {{"modes", boost::json::array{mode}}, {"topics", boost::json::array{target->topic}}, {"level", target->level}});
    Check(Text(first.at("question").as_object(), "id") == id, "unexpected real-card fixture selected");
    const auto snapshot = repository.LoadActiveTrainingSession(uid);
    // Existing catalog articles must not be accessible simply because the code
    // mentions a vector. Reject before persisting assistance or changing XP.
    if (id == "oop_vector_base_slices_derived") {
      for (const auto unrelated : {"vector_storage", "vector_iterators", "object_slicing", "unknown-reference"}) {
        Reject(
            [&] { static_cast<void>(service.OpenReference(uid, {{"question_id", id}, {"reference_id", unrelated}})); });
        const auto after = repository.LoadActiveTrainingSession(uid);
        Check(after->state_version == snapshot->state_version && after->state_json == snapshot->state_json &&
                  !service.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(),
              "an unrelated or unknown article consumed independent-answer eligibility");
      }
      MiniAppService after_rejection(bank, pool);
      Check(!after_rejection.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(),
            "a rejected article persisted assistance across restart");
    }
    if (id == "sfinae_enable_if_integral_condition" || id == "sfinae_body_error_is_hard_error") {
      for (const auto old_reference : {"sfinae", "enable_if"}) {
        Reject([&] {
          static_cast<void>(service.OpenReference(uid, {{"question_id", id}, {"reference_id", old_reference}}));
        });
        const auto after = repository.LoadActiveTrainingSession(uid);
        Check(after->state_version == snapshot->state_version && after->state_json == snapshot->state_json &&
                  !service.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(),
              "retired ready-answer article changed independent-answer eligibility");
      }
    }
    if (id == "oop_virtual_dispatch_basic" || id == "oop_pure_virtual_destructor_definition") {
      const auto old_reference = id == "oop_virtual_dispatch_basic" ? "virtual_dispatch" : "virtual_destruction";
      Reject([&] {
        static_cast<void>(service.OpenReference(uid, {{"question_id", id}, {"reference_id", old_reference}}));
      });
      const auto after = repository.LoadActiveTrainingSession(uid);
      Check(after->state_version == snapshot->state_version && after->state_json == snapshot->state_json &&
                !service.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(),
            "retired virtual-function article changed independent-answer eligibility");
    }
    if (id == "move_if_noexcept_copy_fallback") {
      Reject([&] {
        const boost::json::object retired{{"question_id", id}, {"reference_id", "move01.noexcept_selection"}};
        static_cast<void>(service.OpenReference(uid, retired));
      });
      const auto after = repository.LoadActiveTrainingSession(uid);
      Check(after->state_version == snapshot->state_version && after->state_json == snapshot->state_json &&
                !service.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(),
            "retired move article changed independent-answer eligibility");
    }
    const boost::json::object request{{"question_id", id}, {"reference_id", reference}};
    const auto help = service.OpenReference(uid, request);
    Check(help.at("assisted").as_bool(), "reference was disclosed without marking help");
    if (target->standard == "Принципы проектирования") {
      Check(help.at("reference").as_object().at("source_kind").as_string() == "design_principle" &&
                first.at("question").as_object().at("standard").as_string() == target->standard,
            "design article or card was represented as a C++ standard rule");
    }
    MiniAppService restarted(bank, pool);
    Check(restarted.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(),
          "reference help disappeared after restart");
    const auto answer = std::holds_alternative<ShortAnswerTask>(target->task)
                            ? std::get<ShortAnswerTask>(target->task).accepted_answers.front()
                            : std::get<SingleChoiceTask>(target->task).correct_option_id;
    const auto receipt = restarted.SubmitAnswer(uid, {{"question_id", id}, {"answer", answer}});
    const auto& feedback = receipt.at("session").as_object().at("feedback").as_object();
    Check(feedback.at("assisted").as_bool() && feedback.at("xp_gained").as_int64() == 0,
          "reference-assisted answer earned XP");
    Check(repository.LoadCleanQuestionFamilies(uid).empty(), "reference help gave independent evidence");
    Check(repository.LoadProgressSummary(uid).answers.correct_first_answers == 0,
          "reference help counted as a clean first answer");
    static_cast<void>(restarted.StopSession(uid));
  }
}
void CheckLearningRouteSession(const char* url, std::int64_t uid) {
  QuestionBank bank(LoadQuestions("content/questions"));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  MiniAppService service(bank, pool);
  const auto prior = service.StartSession(
      uid, {{"modes", boost::json::array{"code"}}, {"topics", boost::json::array{"containers"}}, {"level", 2}});
  Reject([&] { static_cast<void>(service.StartSession(uid, {{"route_id", "unknown"}})); });
  Reject([&] { static_cast<void>(service.StartSession(uid, {{"route_id", "containers_iterators"}, {"level", 10}})); });
  const boost::json::object request{{"route_id", "containers_iterators"},
                                    {"request_id", "00000000-0000-4000-8000-000000000123"}};
  const auto first = service.StartSession(uid, request);
  Check(service.StartSession(uid, request).at("session_id") == first.at("session_id"),
        "duplicate route start created a new training");
  Check(service.StartSession(uid, {{"route_id", "containers_iterators"}}).at("session_id") == first.at("session_id"),
        "starting an active route again created a duplicate");
  Check(Text(first.at("question").as_object(), "id") == "vector_reserve_does_not_change_size",
        "route did not start with the introduction");
  const auto saved = repository.LoadSavedTrainingSessions(uid);
  Check(saved.size() == 1 && saved.front().session_id == prior.at("session_id").as_int64(),
        "route start destroyed earlier training");
  const auto reserve_card = "vector_reserve_does_not_change_size";
  const auto reserve_reference = "audit20261126.vector_storage_trace";
  static_cast<void>(service.OpenReference(uid, {{"question_id", reserve_card}, {"reference_id", reserve_reference}}));
  static_cast<void>(
      service.SubmitAnswer(uid, {{"question_id", "vector_reserve_does_not_change_size"}, {"answer", "a"}}));
  const auto next = service.NextQuestion(uid);
  Check(Text(next.at("question").as_object(), "id") == "vector_resize_adds_elements", "route order was shuffled");
  MiniAppService restarted(bank, pool);
  Check(Text(restarted.CurrentSession(uid), "learning_route_id") == "containers_iterators",
        "route identity disappeared after restart");
  const auto stored = repository.LoadActiveTrainingSession(uid);
  auto legacy = boost::json::parse(stored->state_json).as_object();
  legacy.erase("learning_route_id");
  Check(ParseMiniAppSessionSnapshot(boost::json::serialize(legacy), stored->session_id, stored->state_version, bank)
            .learning_route_id.empty(),
        "an old snapshot without route metadata became incompatible");
  Check(Text(restarted.CurrentSession(uid).at("question").as_object(), "id") == "vector_resize_adds_elements",
        "route progress disappeared after restart");
  const auto previous_id = prior.at("session_id").as_int64();
  static_cast<void>(restarted.ResumeSession(uid, {{"session_id", previous_id}}));
  const auto resumed = restarted.ResumeSession(uid, {{"session_id", first.at("session_id")}});
  Check(Text(resumed.at("question").as_object(), "id") == "vector_resize_adds_elements",
        "switching trainings discarded the route");
  const auto map = restarted.StartSession(uid, {{"route_id", "map_lookup"}});
  Check(Text(map, "learning_route_id") == "map_lookup" &&
            Text(map.at("question").as_object(), "id") == "map_find_without_insertion",
        "server did not start the catalog's second route");
  MiniAppService map_restart(bank, pool);
  Check(Text(map_restart.CurrentSession(uid), "learning_route_id") == "map_lookup",
        "second route failed snapshot validation");
  const auto older_route = map_restart.ResumeSession(uid, {{"session_id", first.at("session_id")}});
  Check(Text(older_route.at("question").as_object(), "id") == "vector_resize_adds_elements",
        "starting another catalog route destroyed the first one");
}
void CheckLifetimeRouteSession(const char* url, PGconn* db, std::int64_t uid) {
  QuestionBank bank(LoadQuestions("content/questions"));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  MiniAppService service(bank, pool);
  const auto manual = service.StartSession(
      uid, {{"modes", boost::json::array{"code"}}, {"topics", boost::json::array{"containers"}}, {"level", 2}});
  const auto first = service.StartSession(uid, {{"route_id", "lifetime_raii"}});
  Check(Text(first.at("question").as_object(), "id") == "block_scope_destruction_order",
        "the lifetime route did not start with its first stage");
  Check(first.at("topics").as_array().size() == 2, "the multi-topic route lost a topic");
  static_cast<void>(service.OpenReference(
      uid, {{"question_id", "block_scope_destruction_order"}, {"reference_id", "qa20261125.local_cleanup_trace"}}));
  const auto other = service.StartSession(uid, {{"route_id", "map_lookup"}});
  MiniAppService restarted(bank, pool);
  auto session = restarted.ResumeSession(uid, {{"session_id", first.at("session_id")}});
  Check(Text(session, "learning_route_id") == "lifetime_raii" &&
            session.at("question").as_object().at("assisted").as_bool(),
        "route switching or restart lost the lifetime card or its assistance");
  Check(restarted.StartSession(uid, {{"route_id", "lifetime_raii"}}).at("session_id") == first.at("session_id"),
        "repeated lifetime start created another active step");

  const auto* definition = FindLearningRoute("lifetime_raii");
  Check(definition != nullptr, "lifetime route definition missing");
  for (std::size_t step = 0; step < definition->stages.size(); ++step) {
    if (step != 0)
      session = restarted.StartSession(uid, {{"route_id", "lifetime_raii"}});
    for (const auto id : definition->stages[step].question_ids) {
      const auto& card = bank.Get(id);
      Check(Text(session.at("question").as_object(), "id") == id, "lifetime stage order changed");
      const auto references = ReferencesForQuestion(card);
      Check(!references.empty(), "a lifetime route card has no help");
      static_cast<void>(restarted.OpenReference(uid, {{"question_id", id}, {"reference_id", references.front()->id}}));
      const auto receipt = restarted.SubmitAnswer(
          uid, {{"question_id", id}, {"answer", std::get<SingleChoiceTask>(card.task).correct_option_id}});
      Check(receipt.at("session").as_object().at("feedback").as_object().at("xp_gained").as_int64() == 0,
            "guided lifetime practice awarded XP");
      session = restarted.NextQuestion(uid);
    }
    Check(Text(session, "status") == "completed", "a lifetime step was padded with unrelated cards");
  }
  Check(repository.LoadCleanQuestionFamilies(uid).empty() && repository.LoadProgressSummary(uid).xp_total == 0,
        "guided lifetime practice created independent evidence or XP");
  Reject([&] { static_cast<void>(restarted.StartSession(uid, {{"route_id", "lifetime_raii"}})); });
  const auto saved = repository.LoadSavedTrainingSessions(uid);
  Check(std::ranges::any_of(saved,
                            [&](const auto& item) { return item.session_id == manual.at("session_id").as_int64(); }) &&
            std::ranges::any_of(saved,
                                [&](const auto& item) { return item.session_id == other.at("session_id").as_int64(); }),
        "finishing the lifetime route destroyed a manual training or another "
        "route");

  const auto sql =
      "UPDATE question_progress SET next_review_at = now() - "
      "interval '1 second' WHERE user_id = " +
      std::to_string(uid) + " AND question_id = 'unique_ptr_borrow_across_owner_move'";
  std::unique_ptr<PGresult, decltype(&PQclear)> changed(PQexec(db, sql.c_str()), PQclear);
  Check(changed && PQresultStatus(changed.get()) == PGRES_COMMAND_OK, "cannot prepare a due lifetime retry");
  MiniAppService delayed(bank, pool);
  session = delayed.StartSession(uid, {{"route_id", "lifetime_raii"}});
  Check(Text(session.at("question").as_object(), "id") == "unique_ptr_borrow_across_owner_move" &&
            !session.at("question").as_object().at("assisted").as_bool(),
        "a delayed independent attempt inherited help from the previous step");
  const auto& final = bank.Get("unique_ptr_borrow_across_owner_move");
  static_cast<void>(delayed.SubmitAnswer(
      uid, {{"question_id", final.id}, {"answer", std::get<SingleChoiceTask>(final.task).correct_option_id}}));
  static_cast<void>(delayed.NextQuestion(uid));
  Check(repository.LoadCleanQuestionFamilies(uid).contains(final.question_family_id),
        "the later independent answer did not supply clean evidence");
  const TelegramMiniAppUser user{.id = uid, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
  const auto bootstrap = delayed.Bootstrap(user);
  const auto& routes = bootstrap.at("learning_routes").as_array();
  const auto route = std::ranges::find_if(
      routes, [](const auto& value) { return value.as_object().at("id").as_string() == "lifetime_raii"; });
  Check(route != routes.end() && route->as_object().at("status").as_string() == "waiting_review",
        "one clean answer certified delayed ownership retention");
}
void CheckGuardedNextTransition(const char* url, std::int64_t uid) {
  QuestionBank bank(LoadQuestions("content/questions"));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  auto service = std::make_unique<MiniAppService>(bank, pool);
  const auto first = service->StartSession(uid, {{"route_id", "containers_iterators"}});
  const auto session_id = first.at("session_id");
  boost::json::object request{{"session_id", session_id}, {"expected_total_attempts", 0}};
  Reject([&] { static_cast<void>(service->NextQuestion(uid, request)); });
  const auto& first_card = bank.Get(Text(first.at("question").as_object(), "id"));
  const auto receipt = service->SubmitAnswer(
      uid, {{"question_id", first_card.id}, {"answer", std::get<SingleChoiceTask>(first_card.task).correct_option_id}});
  request["expected_total_attempts"] =
      receipt.at("session").as_object().at("progress").as_object().at("total_attempts");
  const auto before = repository.LoadActiveTrainingSession(uid);
  for (const auto& invalid : {boost::json::value(-1), boost::json::value("1"), boost::json::value(99)}) {
    auto bad = request;
    bad["expected_total_attempts"] = invalid;
    Reject([&] { static_cast<void>(service->NextQuestion(uid, bad)); });
    Check(repository.LoadActiveTrainingSession(uid)->state_json == before->state_json,
          "invalid transition cursor changed the saved session");
  }
  // Model a committed Next whose acknowledgement never reached the original
  // worker: all three cached workers still hold the old feedback snapshot.
  MiniAppService reader(bank, pool);
  MiniAppService home(bank, pool);
  MiniAppService writer(bank, pool);
  Check(Text(reader.CurrentSession(uid), "phase") == "feedback", "reader did not cache old feedback");
  Check(Text(home.CurrentSession(uid), "phase") == "feedback", "home did not cache old feedback");
  const auto xp_before = repository.LoadProgressSummary(uid).xp_total;
  const auto second = writer.NextQuestion(uid, request);
  Check(Text(second.at("question").as_object(), "id") == "vector_resize_adds_elements",
        "guarded transition did not select the second card");
  const auto saved = repository.LoadActiveTrainingSession(uid);
  Check(reader.CurrentSession(uid) == second, "current session did not recover a committed transition");
  const TelegramMiniAppUser visitor{.id = uid, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
  Check(home.Bootstrap(visitor).at("session") == second, "bootstrap did not recover a committed transition");
  Check(repository.LoadProgressSummary(uid).xp_total == xp_before, "recovering a transition awarded XP");
  Check(service->NextQuestion(uid, request) == second &&
            repository.LoadActiveTrainingSession(uid)->state_version == saved->state_version,
        "retry advanced twice, reshuffled options or wrote another snapshot");
  service = std::make_unique<MiniAppService>(bank, pool);
  Check(service->NextQuestion(uid, request) == second, "guarded retry did not survive restart");
  const auto& second_card = bank.Get("vector_resize_adds_elements");
  const auto second_receipt = service->SubmitAnswer(
      uid,
      {{"question_id", second_card.id}, {"answer", std::get<SingleChoiceTask>(second_card.task).correct_option_id}});
  const auto after_second = repository.LoadActiveTrainingSession(uid);
  Reject([&] { static_cast<void>(service->NextQuestion(uid, request)); });
  Check(repository.LoadActiveTrainingSession(uid)->state_json == after_second->state_json,
        "a delayed request consumed feedback for a more recent answer");
  request["expected_total_attempts"] =
      second_receipt.at("session").as_object().at("progress").as_object().at("total_attempts");
  const auto summary = repository.LoadProgressSummary(uid);
  const auto completed = service->NextQuestion(uid, request);
  Check(Text(completed, "status") == "completed" && !repository.LoadActiveTrainingSession(uid),
        "guarded final transition did not complete the stage");
  Check(completed.at("summary").as_object().at("sessions_completed").as_int64() == summary.sessions_completed + 1 &&
            completed.at("session_id") == session_id,
        "receipt missed its own completion or training identity");
  service = std::make_unique<MiniAppService>(bank, pool);
  Check(service->NextQuestion(uid, request) == completed &&
            service->SessionResult(uid, {{"session_id", session_id}}) == completed,
        "completion replay or read did not survive restart");
  Check(Text(service->SessionResult(uid + 1, {{"session_id", session_id}}), "status") == "unavailable",
        "a completion receipt leaked to another user");
  auto wrong = request;
  wrong["expected_total_attempts"] = 1;
  Reject([&] { static_cast<void>(service->NextQuestion(uid, wrong)); });
  for (const auto& invalid : {boost::json::value(-1), boost::json::value("1"), boost::json::value(0)})
    Reject([&] { static_cast<void>(service->SessionResult(uid, {{"session_id", invalid}})); });
  const auto other = service->StartSession(uid, {{"route_id", "map_lookup"}});
  Check(service->NextQuestion(uid, request) == completed &&
            service->SessionResult(uid, {{"session_id", session_id}}) == completed,
        "old completion changed when a new training started");
  Check(service->CurrentSession(uid) == other && repository.LoadProgressSummary(uid).xp_total == summary.xp_total,
        "a stale session request touched another training or awarded XP");
  Check(Text(service->SessionResult(uid, {{"session_id", other.at("session_id")}}), "status") == "unavailable",
        "an unfinished training was reported as completed");
  static_cast<void>(service->StopSession(uid));
  Check(Text(service->SessionResult(uid, {{"session_id", other.at("session_id")}}), "status") == "unavailable",
        "a stopped training was reported as completed");
  service = std::make_unique<MiniAppService>(bank, pool);
  Check(service->SessionResult(uid, {{"session_id", session_id}}) == completed &&
            repository.LoadProgressSummary(uid).sessions_completed == summary.sessions_completed + 1,
        "completion history changed or duplicate completion was counted");
  QuestionBank changed_bank({bank.Get("map_find_without_insertion")});
  MiniAppService changed(changed_bank, pool);
  Check(changed.SessionResult(uid, {{"session_id", session_id}}) == completed,
        "completion result was rebuilt against the current question bank");
}

void CheckAtomicCompletion(const char* url, std::int64_t uid) {
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  const auto id = repository.StartActiveTrainingSession(uid, "miniapp:receipt-test", "fixture-v1", "{}");
  const auto before = repository.LoadActiveTrainingSession(uid);
  bool failed = false;
  try {
    static_cast<void>(repository.CompleteActiveTrainingSession(
        uid, id, before->state_version, 1,
        [](const UserProgressSummary&) -> std::string { throw std::runtime_error("simulated receipt failure"); }));
  } catch (const std::runtime_error&) {
    failed = true;
  }
  Check(failed && repository.LoadActiveTrainingSession(uid)->state_json == before->state_json &&
            !repository.LoadTrainingCompletion(uid, id) && repository.LoadProgressSummary(uid).sessions_completed == 0,
        "receipt failure committed a partial completion");
  failed = false;
  try {
    static_cast<void>(repository.CompleteActiveTrainingSession(
        uid, id, before->state_version, 1, [](const UserProgressSummary&) { return std::string("[]"); }));
  } catch (const std::runtime_error&) {
    failed = true;
  }
  Check(failed && repository.LoadActiveTrainingSession(uid)->state_version == before->state_version &&
            !repository.LoadTrainingCompletion(uid, id) && repository.LoadProgressSummary(uid).sessions_completed == 0,
        "database receipt constraint failure committed a partial completion");
  std::atomic<int> builds{0};
  const auto build = [&](const UserProgressSummary& summary) {
    ++builds;
    Check(summary.sessions_completed == 1, "transactional summary missed the completion");
    return std::string("{\"status\":\"completed\",\"fixture\":true}");
  };
  Reject([&] {
    static_cast<void>(repository.CompleteActiveTrainingSession(uid, id, before->state_version + 1, 1, build));
  });
  const auto finish = [&] {
    return repository.CompleteActiveTrainingSession(uid, id, before->state_version, 1, build);
  };
  auto first = std::async(std::launch::async, finish);
  auto second = std::async(std::launch::async, finish);
  const auto receipt = boost::json::parse(first.get());
  Check(boost::json::parse(second.get()) == receipt && builds == 1 && !repository.LoadActiveTrainingSession(uid) &&
            repository.LoadSavedTrainingSessions(uid).empty(),
        "concurrent completion built twice or left an unfinished snapshot");
  Check(boost::json::parse(*repository.LoadTrainingCompletion(uid, id)) == receipt &&
            !repository.LoadTrainingCompletion(uid + 1, id) && !repository.LoadTrainingCompletion(uid, id, 2),
        "receipt lookup did not enforce owner/cursor");
}

void CheckRealApiVariantEvidence(const char* url, std::int64_t uid) {
  QuestionBank bank(LoadQuestions("content/questions"));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  std::unordered_set<std::string> families;
  for (const auto id : {"map_find_iterator_completion", "map_contains_completion", "map_try_emplace_completion",
                        "map_insert_or_assign_completion"}) {
    const auto& card = bank.Get(id);
    const bool first_family = families.insert(card.question_family_id).second;
    const auto session_id = repository.StartSession(uid, "integration-written-api-variants");
    const auto outcome = repository.RecordSubmission({
        .user_id = uid,
        .session_id = session_id,
        .question_id = card.id,
        .topic = card.topic,
        .skill_id = card.skill_id,
        .question_family_id = card.question_family_id,
        .evidence_type = card.evidence_type,
        .answer = std::get<ShortAnswerTask>(card.task).accepted_answers.front(),
        .correct = true,
        .completed = true,
        .attempt_number = 1,
        .content_revision = card.content_revision,
    });
    Check(first_family ? outcome.xp_gained > 0 : outcome.xp_gained == 0,
          "writing a method variant farmed XP or lost the first real family award");
    repository.FinishSession(session_id, "completed");
    Check(repository.LoadCleanQuestionFamilies(uid).size() == families.size(),
          "a variant of a familiar API operation added independent evidence");
  }
  Check(families.size() == 2, "four written variants became four independent families");
}

void CheckPracticeNavigation(const char* url, std::int64_t uid) {
  QuestionBank bank(LoadQuestions("content/questions"));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  MiniAppService service(bank, pool);
  const TelegramMiniAppUser user{.id = uid, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
  const auto bootstrap = service.Bootstrap(user);
  std::unordered_set<std::string> sections;
  std::size_t practice_only = 0;
  for (const auto& value : bootstrap.at("learning_routes").as_array()) {
    const auto& route = value.as_object();
    if (route.at("practice_only").as_bool()) {
      ++practice_only;
      Check(Text(route, "id") == "lookup_code_review", "a teaching route was hidden as legacy practice");
    } else {
      sections.insert(Text(route, "section_id"));
    }
  }
  Check(practice_only == 1 && sections.size() == 4 && sections.contains("lifetime") && sections.contains("references"),
        "routes were not grouped by their target skill's topic");
  const auto legacy = service.StartSession(uid, {{"route_id", "lookup_code_review"}});
  const auto& legacy_question = legacy.at("question").as_object();
  static_cast<void>(service.OpenReference(
      uid, {{"question_id", Text(legacy_question, "id")},
            {"reference_id", Text(legacy_question.at("references").as_array().front().as_object(), "id")}}));
  const auto legacy_id = legacy.at("session_id").as_int64();
  for (const auto mode : {"write_code", "review_code"}) {
    const auto session = service.StartSession(uid, {{"modes", boost::json::array{mode}},
                                                    {"topics", boost::json::array{"containers"}},
                                                    {"level", 3},
                                                    {"balanced", true}});
    const auto& question = bank.Get(Text(session.at("question").as_object(), "id"));
    Check(question.topic == "containers" && question.level <= 3 &&
              question.kind ==
                  (std::string_view(mode) == "write_code" ? QuestionKind::kImplementation : QuestionKind::kDebugging),
          "filtered practice exceeded its topic, format or difficulty");
    const auto snapshot = repository.LoadActiveTrainingSession(uid);
    MiniAppService restarted(bank, pool);
    const auto restored = restarted.ResumeSession(uid, {{"session_id", snapshot->session_id}});
    Check(restored.at("modes").as_array().front().as_string() == mode &&
              restored.at("question") == session.at("question"),
          "a new format or question was lost after service restart");
  }
  Reject([&] {
    static_cast<void>(service.StartSession(
        uid,
        {{"modes", boost::json::array{"write_code"}}, {"topics", boost::json::array{"containers"}}, {"level", 4}}));
  });
  const auto current_id = repository.LoadActiveTrainingSession(uid)->session_id;
  Reject([&] {
    static_cast<void>(service.StartSession(uid, {{"modes", boost::json::array{"write_code"}},
                                                 {"topics", boost::json::array{"oop"}},
                                                 {"level", 3},
                                                 {"balanced", true}}));
  });
  Check(repository.LoadActiveTrainingSession(uid)->session_id == current_id,
        "an empty topic/format combination replaced the unfinished training");
  MiniAppService restarted(bank, pool);
  const auto restored = restarted.ResumeSession(uid, {{"session_id", legacy_id}});
  Check(restored.at("question").as_object().at("assisted").as_bool() &&
            Text(restored, "learning_route_id") == "lookup_code_review" &&
            repository.LoadSavedTrainingSessions(uid).size() == 2,
        "removing pilot navigation lost the old training, help or other sessions");
}

void CheckStagedHelpRouteSession(const char* url, PGconn* db, std::int64_t uid, std::string_view route_id) {
  QuestionBank bank(LoadQuestions("content/questions"));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  auto service = std::make_unique<MiniAppService>(bank, pool);
  const auto* definition = FindLearningRoute(route_id);
  Check(definition != nullptr, "staged help route definition missing");
  auto session = service->StartSession(uid, {{"route_id", definition->id}});
  std::int64_t other_route_id = 0;
  const auto execute = [&](const std::string& sql) {
    std::unique_ptr<PGresult, decltype(&PQclear)> result(PQexec(db, sql.c_str()), PQclear);
    Check(result && PQresultStatus(result.get()) == PGRES_COMMAND_OK, "staged help fixture SQL failed");
  };
  // A fixture, not a new user's earned level. The planner unit test covers
  // separate topic gates without manually raising real progress.
  execute("UPDATE users SET adaptive_level = 5, unlocked_level = 5 WHERE user_id = " + std::to_string(uid));
  const auto answer = [&](const Question& card) {
    return std::holds_alternative<ShortAnswerTask>(card.task)
               ? std::get<ShortAnswerTask>(card.task).accepted_answers.front()
               : std::get<SingleChoiceTask>(card.task).correct_option_id;
  };
  for (std::size_t step = 0; step < definition->stages.size(); ++step) {
    if (step != 0)
      session = service->StartSession(uid, {{"route_id", definition->id}});
    for (const auto id : definition->stages[step].question_ids) {
      const auto& card = bank.Get(id);
      Check(Text(session.at("question").as_object(), "id") == id, "staged help route order changed");
      static_cast<void>(service->OpenReference(
          uid, {{"question_id", id}, {"reference_id", ReferencesForQuestion(card).front()->id}}));
      if (step == 1) {
        const auto saved_id = session.at("session_id");
        other_route_id = service->StartSession(uid, {{"route_id", "map_lookup"}}).at("session_id").as_int64();
        service = std::make_unique<MiniAppService>(bank, pool);
        session = service->ResumeSession(uid, {{"session_id", saved_id}});
        Check(Text(session, "learning_route_id") == definition->id &&
                  session.at("question").as_object().at("assisted").as_bool(),
              "route switch or restart lost the assisted step");
      }
      const auto receipt = service->SubmitAnswer(uid, {{"question_id", id}, {"answer", answer(card)}});
      Check(receipt.at("session").as_object().at("feedback").as_object().at("xp_gained").as_int64() == 0,
            "helped route answer awarded XP");
      session = service->NextQuestion(uid);
    }
    Check(Text(session, "status") == "completed", "staged help step contains unrelated material");
    execute("UPDATE topic_progress SET adaptive_level = 5 WHERE user_id = " + std::to_string(uid));
    if (definition->stages[step].kind != LearningRouteStageKind::kIndependent)
      continue;
    const auto& card = bank.Get(definition->stages[step].question_ids.front());
    Reject([&] { static_cast<void>(service->StartSession(uid, {{"route_id", definition->id}})); });
    Check(!repository.LoadCleanQuestionFamilies(uid).contains(card.question_family_id),
          "helped application supplied clean evidence");
    // Simulate the due boundary, not a real measured learning delay.
    execute("UPDATE question_progress SET next_review_at = now() - interval '1 second' WHERE user_id = " +
            std::to_string(uid) + " AND question_id = '" + card.id + "'");
    session = service->StartSession(uid, {{"route_id", definition->id}});
    Check(Text(session.at("question").as_object(), "id") == card.id &&
              !session.at("question").as_object().at("assisted").as_bool(),
          "delayed retry retained assistance or selected a later stage");
    static_cast<void>(service->SubmitAnswer(uid, {{"question_id", card.id}, {"answer", answer(card)}}));
    session = service->NextQuestion(uid);
    Check(repository.LoadCleanQuestionFamilies(uid).contains(card.question_family_id),
          "independent route answer was not persisted");
  }
  const auto summary = repository.LoadProgressSummary(uid);
  if (!definition->requires_retention) {
    Check(summary.xp_total == 0 && repository.LoadCleanQuestionFamilies(uid).empty() &&
              std::ranges::none_of(summary.skills,
                                   [](const auto& skill) {
                                     return skill.mastery_status == SkillMasteryStatus::kDemonstrated ||
                                            skill.mastery_status == SkillMasteryStatus::kRetained;
                                   }),
          "all-help pilot practice awarded XP or certified mastery");
    Check(PlanLearningRoute(route_id, bank, summary, repository.LoadReviewStates(uid), {}).status == "completed",
          "practice-only pilot invented a retention gate after the last case");
    Check(std::ranges::any_of(repository.LoadSavedTrainingSessions(uid),
                              [&](const auto& saved) { return saved.session_id == other_route_id; }),
          "pilot completion destroyed the other unfinished route");
    return;
  }
  const auto target =
      std::ranges::find(summary.skills, definition->retention_skill_id, &SkillProgressSummary::skill_id);
  Check(target != summary.skills.end() && target->mastery_status != SkillMasteryStatus::kRetained,
        "mastery outside the map was lost or all-help practice certified retention");
  const TelegramMiniAppUser user{.id = uid, .first_name = {}, .last_name = {}, .username = {}, .language_code = {}};
  const auto bootstrap = service->Bootstrap(user);
  const auto& routes = bootstrap.at("learning_routes").as_array();
  const auto route = std::ranges::find_if(
      routes, [&](const auto& entry) { return entry.as_object().at("id").as_string() == definition->id; });
  Check(route != routes.end() && route->as_object().at("status").as_string() == "waiting_review",
        "route completed without delayed retained mastery");
  const auto saved = repository.LoadSavedTrainingSessions(uid);
  Check(std::ranges::any_of(saved, [&](const auto& entry) { return entry.session_id == other_route_id; }),
        "the staged help route destroyed the other unfinished route");
  if (route_id == "values_references") {
    // Two clean, distinct families are required. Opening every practice article
    // above deliberately supplied none; add one real-card clean fixture now.
    const auto& card = bank.Get("reference_alias_and_copy");
    const auto clean_session = repository.StartSession(uid, "integration-reference-clean-practice");
    static_cast<void>(repository.RecordSubmission({.user_id = uid,
                                                   .session_id = clean_session,
                                                   .question_id = card.id,
                                                   .topic = card.topic,
                                                   .skill_id = card.skill_id,
                                                   .question_family_id = card.question_family_id,
                                                   .evidence_type = card.evidence_type,
                                                   .answer = answer(card),
                                                   .correct = true,
                                                   .completed = true,
                                                   .attempt_number = 1,
                                                   .topic_level = 5,
                                                   .adaptive_level = 5,
                                                   .content_revision = card.content_revision}));
    repository.FinishSession(clean_session, "completed");
    const auto demonstrated = repository.LoadProgressSummary(uid);
    const auto skill =
        std::ranges::find(demonstrated.skills, definition->retention_skill_id, &SkillProgressSummary::skill_id);
    Check(skill != demonstrated.skills.end() && skill->mastery_status == SkillMasteryStatus::kDemonstrated,
          "two clean reference families did not demonstrate the skill outside the map");
    execute("UPDATE user_skill_state SET demonstrated_at = now() - interval '2 days' WHERE user_id = " +
            std::to_string(uid) + " AND skill_id = 'references.fundamentals'");
    execute("UPDATE question_progress SET next_review_at = now() - interval '1 second' WHERE user_id = " +
            std::to_string(uid) + " AND question_id = 'reference_return_existing_member'");
    service = std::make_unique<MiniAppService>(bank, pool);
    session = service->StartSession(uid, {{"route_id", definition->id}});
    const auto& final = bank.Get("reference_return_existing_member");
    Check(Text(session.at("question").as_object(), "id") == final.id, "due reference retention check missing");
    static_cast<void>(service->SubmitAnswer(uid, {{"question_id", final.id}, {"answer", answer(final)}}));
    static_cast<void>(service->NextQuestion(uid));
    const auto retained = repository.LoadProgressSummary(uid);
    const auto retained_skill =
        std::ranges::find(retained.skills, definition->retention_skill_id, &SkillProgressSummary::skill_id);
    Check(retained_skill != retained.skills.end() && retained_skill->mastery_status == SkillMasteryStatus::kRetained,
          "delayed clean reference application did not persist retention");
    const auto result = service->Bootstrap(user);
    const auto& updated_routes = result.at("learning_routes").as_array();
    const auto completed = std::ranges::find_if(
        updated_routes, [&](const auto& entry) { return entry.as_object().at("id").as_string() == definition->id; });
    Check(completed != updated_routes.end() && completed->as_object().at("status").as_string() == "completed",
          "retained reference route was not completed");
  }
}
}  // namespace

void CheckReferenceHelp(const char* url) {
  auto questions = LoadQuestions("content/questions");
  // This fixture exercises opening a reference, not a requirement that every
  // card disclose help. CR-000214 deliberately has no before-answer reference.
  std::erase_if(questions,
                [](const Question& q) { return q.public_id < "CR-000157" || ReferencesForQuestion(q).empty(); });
  QuestionBank bank(std::move(questions));
  auto pool = std::make_shared<DatabaseConnectionPool>(url, 3);
  AttemptRepository repository(pool);
  const auto uid = 3'000'000'000 + std::chrono::steady_clock::now().time_since_epoch().count() % 1'000'000'000;
  MiniAppService service(bank, pool);
  const auto first = service.StartSession(
      uid, {{"modes", boost::json::array{"code"}}, {"topics", boost::json::array{}}, {"level", 3}});
  const auto& question = first.at("question").as_object();
  const auto id = Text(question, "id");
  const auto reference = Text(question.at("references").as_array().front().as_object(), "id");
  const auto before = repository.LoadActiveTrainingSession(uid);
  const auto adaptive = repository.GetAdaptiveState(uid);
  Reject([&] { static_cast<void>(service.OpenReference(uid, {{"question_id", id}, {"reference_id", "unknown"}})); });
  Reject([&] {
    static_cast<void>(service.OpenReference(uid, {{"question_id", "another"}, {"reference_id", reference}}));
  });
  Check(repository.LoadActiveTrainingSession(uid)->state_version == before->state_version,
        "invalid help changed the session");
  const boost::json::object help_request{{"question_id", id}, {"reference_id", reference}};
  const auto help = service.OpenReference(uid, help_request);
  const auto helped = repository.LoadActiveTrainingSession(uid);
  Check(help.at("assisted").as_bool() && !help.at("reference").as_object().contains("correct_option_id"),
        "help leaked a grading key");
  Check(service.OpenReference(uid, help_request) == help &&
            repository.LoadActiveTrainingSession(uid)->state_version == helped->state_version,
        "reopening help was not idempotent");
  MiniAppService restored(bank, pool);
  Check(restored.CurrentSession(uid).at("question").as_object().at("assisted").as_bool(), "restart erased assistance");
  const auto& first_task = bank.Get(id).task;
  const auto answer = std::holds_alternative<ShortAnswerTask>(first_task)
                          ? std::get<ShortAnswerTask>(first_task).accepted_answers.front()
                          : std::get<SingleChoiceTask>(first_task).correct_option_id;
  const boost::json::object answer_request{{"question_id", id}, {"answer", answer}};
  const auto receipt = restored.SubmitAnswer(uid, answer_request);
  const auto& feedback = receipt.at("session").as_object().at("feedback").as_object();
  Check(feedback.at("assisted").as_bool() && feedback.at("xp_gained").as_int64() == 0, "assisted answer earned XP");
  Check(restored.SubmitAnswer(uid, answer_request) == receipt, "assisted receipt replay changed the result");
  Check(repository.GetAdaptiveState(uid) == adaptive, "help changed adaptive difficulty or family evidence");
  Check(repository.LoadTopicStates(uid).at(bank.Get(id).topic).promotion.families.empty(),
        "help supplied clean topic promotion evidence");
  const auto progress = repository.LoadProgressSummary(uid);
  Check(progress.first_try_correct_count == 0 && progress.answers.correct_first_answers == 0,
        "help counted as independent first-answer success");
  Check(repository.LoadCleanQuestionFamilies(uid).empty(), "help supplied clean family evidence");
  Check(repository.LoadReviewStates(uid).at(id).stage == 0, "help advanced the repetition stage");
  Reject([&] { static_cast<void>(restored.OpenReference(uid, help_request)); });

  const auto first_saved = repository.LoadActiveTrainingSession(uid);
  static_cast<void>(restored.StartSession(
      uid, {{"modes", boost::json::array{"code"}}, {"topics", boost::json::array{}}, {"level", 3}}));
  const auto second = repository.LoadActiveTrainingSession(uid);
  Reject([&] { static_cast<void>(restored.StopSession(uid, {{"session_id", first_saved->session_id}})); });
  Reject([&] { static_cast<void>(restored.NextQuestion(uid, {{"session_id", first_saved->session_id}})); });
  const auto saved = repository.LoadSavedTrainingSessions(uid);
  Check(saved.size() == 1 && saved.front().session_id == first_saved->session_id &&
            saved.front().state_json == first_saved->state_json,
        "starting a new training lost or changed the unfinished snapshot");
  Reject([&] {
    static_cast<void>(repository.UpdateActiveTrainingSession(uid, first_saved->session_id, first_saved->state_version,
                                                             first_saved->content_version, first_saved->state_json));
  });
  Reject([&] { static_cast<void>(restored.ResumeSession(uid + 1, {{"session_id", first_saved->session_id}})); });
  std::unique_ptr<PGconn, decltype(&PQfinish)> db(PQconnectdb(url), PQfinish);
  const auto update =
      "UPDATE users SET adaptive_level = 4, unlocked_level = 4, adaptive_promotion = "
      "'{\"level\":4,\"families\":[{\"id\":\"resume.new-family\",\"application\":true}]}' WHERE user_id = " +
      std::to_string(uid);
  std::unique_ptr<PGresult, decltype(&PQclear)> updated(PQexec(db.get(), update.c_str()), PQclear);
  Check(updated && PQresultStatus(updated.get()) == PGRES_COMMAND_OK, "cannot prepare changed progress fixture");
  MiniAppService restarted(bank, pool);
  const auto resumed = restarted.ResumeSession(uid, {{"session_id", first_saved->session_id}});
  Check(resumed.at("progress").as_object().at("adaptive_level").as_int64() == 4,
        "resuming an old training rolled back progress earned elsewhere");
  const auto resumed_record = repository.LoadActiveTrainingSession(uid);
  const auto resumed_snapshot = ParseMiniAppSessionSnapshot(resumed_record->state_json, resumed_record->session_id,
                                                            resumed_record->state_version, bank);
  Check(resumed_snapshot.quiz.adaptive_state == repository.GetAdaptiveState(uid) &&
            resumed_snapshot.quiz.adaptive_state.promotion.families.size() == 1 &&
            resumed_snapshot.quiz.adaptive_state.promotion.families.front().application,
        "resuming an old training lost family evidence earned in another session");
  Check(resumed.at("feedback") == receipt.at("session").as_object().at("feedback"),
        "saved feedback or assistance was lost");
  Check(repository.LoadSavedTrainingSessions(uid).front().session_id == second->session_id,
        "resuming one training discarded the other");
  static_cast<void>(restarted.StopSession(uid));
  Check(repository.LoadSavedTrainingSessions(uid).size() == 1, "explicitly finishing one training deleted another");
  const auto other = restarted.ResumeSession(uid, {{"session_id", second->session_id}});
  Check(other.at("phase").as_string() == "question", "saved unanswered training did not resume");
  static_cast<void>(restarted.StopSession(uid));
  const auto event_sql =
      "SELECT count(*) FROM learning_events WHERE event_name = 'reference_opened' AND user_id = " + std::to_string(uid);
  std::unique_ptr<PGresult, decltype(&PQclear)> events(PQexec(db.get(), event_sql.c_str()), PQclear);
  Check(events && PQresultStatus(events.get()) == PGRES_TUPLES_OK && std::string(PQgetvalue(events.get(), 0, 0)) == "1",
        "the immutable reference event was lost or duplicated after stopping");
  const auto incompatible_id = repository.StartActiveTrainingSession(uid, "miniapp:old-content", "old-content", "{}");
  MiniAppService incompatible(bank, pool);
  Reject([&] { static_cast<void>(incompatible.CurrentSession(uid)); });
  const auto unavailable = repository.LoadSavedTrainingSessions(uid);
  Check(!repository.LoadActiveTrainingSession(uid) && unavailable.size() == 1 &&
            unavailable.front().session_id == incompatible_id && unavailable.front().state_json == "{}",
        "an incompatible unfinished snapshot was silently deleted");
  CheckLegacyRollback(bank, pool, db.get(), uid + 2'000'000'000);
  CheckRealCardReferenceHelp(url, db.get(), uid + 4'000'000'000);
  CheckLearningRouteSession(url, uid + 5'000'000'000);
  CheckLifetimeRouteSession(url, db.get(), uid + 6'000'000'000);
  CheckStagedHelpRouteSession(url, db.get(), uid + 7'000'000'000, "template_packs_folds");
  CheckStagedHelpRouteSession(url, db.get(), uid + 10'000'000'000, "values_references");
  CheckStagedHelpRouteSession(url, db.get(), uid + 11'000'000'000, "lookup_code_review");
  CheckRealApiVariantEvidence(url, uid + 12'000'000'000);
  CheckPracticeNavigation(url, uid + 13'000'000'000);
  CheckGuardedNextTransition(url, uid + 8'000'000'000);
  CheckAtomicCompletion(url, uid + 9'000'000'000);
}
