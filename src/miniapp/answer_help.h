#pragma once

#include "quiz/question_identity.h"

#include <boost/json.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

// Read only the archived revision presented to the learner, never today's key.
inline boost::json::object ParseFeedbackContent(std::string_view snapshot, std::string_view question_id,
                                                std::string_view revision) {
  auto content = boost::json::parse(snapshot).as_object();
  if (revision.size() != 64 || content.at("id").as_string() != question_id ||
      QuestionContentRevision(CanonicalQuestionJson(content)) != revision) {
    throw std::invalid_argument("Редакция разбора недоступна. Открой карточку заново.");
  }
  return content;
}

inline std::optional<boost::json::object> SingleChoiceAnswerHelp(const boost::json::object& content) {
  const auto& task = content.at("task").as_object();
  if (task.at("type").as_string() != "single_choice")
    return std::nullopt;
  const auto& key = task.at("correct_option_id").as_string();
  for (const auto& value : task.at("options").as_array()) {
    const auto& option = value.as_object();
    if (option.at("id").as_string() != key)
      continue;
    boost::json::object result{{"correct_answer", option.at("text")}, {"explanation", ""}};
    if (const auto* explanation = content.if_contains("explanation"); explanation && explanation->is_string())
      result["explanation"] = *explanation;
    if (const auto* source = content.if_contains("source"); source && source->is_string())
      result["source"] = *source;
    return result;
  }
  throw std::invalid_argument("Ответ для этой редакции недоступен.");
}

// For short answers show all accepted forms; for multiple choice show the full
 // correct set in archived option order. Matching has its own interaction flow.
inline std::optional<boost::json::object> ArchivedAnswerHelp(const boost::json::object& content) {
  if (auto single = SingleChoiceAnswerHelp(content))
    return single;
  const auto& task = content.at("task").as_object();
  const auto& type = task.at("type").as_string();
  std::string answer;
  const auto append = [&](const boost::json::string& value) {
    if (!answer.empty())
      answer += "\n";
    answer.append(value.data(), value.size());
  };
  if (type == "short_answer") {
    const auto& answers = task.at("accepted_answers").as_array();
    for (const auto& value : answers)
      append(value.as_string());
  } else if (type == "multiple_choice") {
    const auto& keys = task.at("correct_option_ids").as_array();
    std::size_t matched = 0;
    for (const auto& value : task.at("options").as_array()) {
      const auto& option = value.as_object();
      for (const auto& key : keys) {
        if (option.at("id") != key)
          continue;
        append(option.at("text").as_string());
        ++matched;
      }
    }
    if (matched != keys.size())
      throw std::invalid_argument("Ответ для этой редакции недоступен.");
  } else {
    return std::nullopt;
  }
  if (answer.empty())
    return std::nullopt;
  boost::json::object result{{"correct_answer", answer}, {"explanation", ""}};
  if (const auto* explanation = content.if_contains("explanation"); explanation && explanation->is_string())
    result["explanation"] = *explanation;
  if (const auto* source = content.if_contains("source"); source && source->is_string())
    result["source"] = *source;
  return result;
}
