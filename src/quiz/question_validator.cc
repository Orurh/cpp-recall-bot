#include "question_validator.h"

#include "learning/module_catalog.h"
#include "learning/skill_catalog.h"
#include "learning/subject_catalog.h"
#include "quiz/topic_catalog.h"

#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace {

[[noreturn]]
void ValidationError(const Question& question, std::string_view message) {
  const std::string id = question.id.empty() ? "<empty-id>" : question.id;

  throw std::invalid_argument("question '" + id + "': " + std::string(message));
}

void RequireNotEmpty(const Question& question, std::string_view value, std::string_view field) {
  if (!value.empty()) {
    return;
  }

  ValidationError(question, std::string(field) + " must not be empty");
}

void ValidateTags(const Question& question) {
  if (question.tags.empty()) {
    ValidationError(question, "tags must contain at least one value");
  }

  std::unordered_set<std::string_view> seen;

  for (const auto& tag : question.tags) {
    if (tag.empty()) {
      ValidationError(question, "tag must not be empty");
    }

    if (!seen.insert(tag).second) {
      ValidationError(question, "duplicate tag: " + tag);
    }
  }
}

std::unordered_set<std::string_view> ValidateOptions(const Question& question,
                                                     const std::vector<AnswerOption>& options) {
  constexpr std::size_t k_max_options = 10;

  if (options.size() < 2) {
    ValidationError(question,
                    "choice task must contain "
                    "at least two options");
  }

  if (options.size() > k_max_options) {
    ValidationError(question,
                    "choice task must contain "
                    "at most 10 options");
  }

  std::unordered_set<std::string_view> option_ids;

  for (const auto& option : options) {
    if (option.id.empty()) {
      ValidationError(question, "option id must not be empty");
    }

    if (option.text.empty()) {
      ValidationError(question, "option text must not be empty");
    }

    if (!option_ids.insert(option.id).second) {
      ValidationError(question, "duplicate option id: " + option.id);
    }
  }

  return option_ids;
}

void ValidateSingleChoice(const Question& question, const SingleChoiceTask& task) {
  const auto option_ids = ValidateOptions(question, task.options);

  RequireNotEmpty(question, task.correct_option_id, "correct_option_id");

  if (!option_ids.contains(task.correct_option_id)) {
    ValidationError(question,
                    "correct_option_id does not "
                    "reference an existing option: " +
                        task.correct_option_id);
  }
}

void ValidateBugHunter(const Question& question) {
  if (std::ranges::find(question.tags, "bug_hunter_line") == question.tags.end()) {
    return;
  }
  const auto* task = std::get_if<SingleChoiceTask>(&question.task);
  if (question.kind != QuestionKind::kDebugging || task == nullptr || !question.code || question.code->empty()) {
    ValidationError(question, "bug_hunter_line requires debugging, code and single_choice");
  }
  std::vector<std::string_view> lines;
  const std::string_view code = *question.code;
  std::size_t start = 0;
  do {
    const auto end = code.find('\n', start);
    lines.push_back(code.substr(start, end == std::string_view::npos ? end : end - start));
    if (end == std::string_view::npos) {
      break;
    }
    start = end + 1;
  } while (start <= code.size());
  for (const auto& option : task->options) {
    const std::string_view id = option.id;
    if (!id.starts_with("line_") || id.size() <= 5 || id[5] < '1' || id[5] > '9') {
      ValidationError(question, "bug_hunter_line option id must be line_<positive integer> without leading zeros");
    }
    std::size_t number = 0;
    const auto [end, error] = std::from_chars(id.data() + 5, id.data() + id.size(), number);
    if (error != std::errc{} || end != id.data() + id.size() || number == 0 || number > lines.size()) {
      ValidationError(question, "bug_hunter_line option references an invalid code line");
    }
    const auto line = lines[number - 1];
    const auto first = line.find_first_not_of(" \t\r\f\v");
    if (first == std::string_view::npos) {
      ValidationError(question, "bug_hunter_line option references an empty code line");
    }
    const auto trimmed = line.substr(first, line.find_last_not_of(" \t\r\f\v") - first + 1);
    if (option.text != "Строка " + std::to_string(number) + ": " + std::string(trimmed)) {
      ValidationError(question, "bug_hunter_line option text must identify its exact code line");
    }
  }
}

void ValidateMultipleChoice(const Question& question, const MultipleChoiceTask& task) {
  const auto option_ids = ValidateOptions(question, task.options);

  if (task.correct_option_ids.empty()) {
    ValidationError(question,
                    "multiple_choice must contain "
                    "at least one correct option");
  }

  std::unordered_set<std::string_view> correct_ids;

  for (const auto& id : task.correct_option_ids) {
    if (id.empty()) {
      ValidationError(question,
                      "correct option id must not "
                      "be empty");
    }

    if (!correct_ids.insert(id).second) {
      ValidationError(question, "duplicate correct option id: " + id);
    }

    if (!option_ids.contains(id)) {
      ValidationError(question,
                      "correct option id does not "
                      "reference an existing option: " +
                          id);
    }
  }
}

void ValidateMatching(const Question& question, const MatchingTask& task) {
  if (task.pairs.size() < 2 || task.pairs.size() > 6) {
    ValidationError(question, "matching requires between 2 and 6 pairs");
  }

  std::unordered_set<std::string_view> ids;
  std::unordered_set<std::string_view> left_values;
  std::unordered_set<std::string_view> right_values;

  for (const auto& pair : task.pairs) {
    RequireNotEmpty(question, pair.id, "matching pair id");
    RequireNotEmpty(question, pair.left, "matching pair left");
    RequireNotEmpty(question, pair.right, "matching pair right");
    if (!ids.insert(pair.id).second || !left_values.insert(pair.left).second ||
        !right_values.insert(pair.right).second) {
      ValidationError(question, "matching pairs must have unique ids and labels");
    }
  }
}

void ValidateShortAnswer(const Question& question, const ShortAnswerTask& task) {
  if (question.subject_id == kCppSubjectId && task.grading != ShortAnswerGrading::kLegacy)
    ValidationError(question, "C++ short answer grading must retain legacy semantics");
  if (task.accepted_answers.empty()) {
    ValidationError(question,
                    "short_answer must contain "
                    "at least one accepted answer");
  }

  std::unordered_set<std::string_view> answers;

  for (const auto& answer : task.accepted_answers) {
    if (answer.empty()) {
      ValidationError(question,
                      "accepted answer must not "
                      "be empty");
    }

    constexpr std::string_view kWhitespace = " \t\n\r\f\v";
    const bool leading_whitespace = kWhitespace.find(answer.front()) != std::string_view::npos;
    const bool trailing_whitespace = kWhitespace.find(answer.back()) != std::string_view::npos;
    if (task.grading == ShortAnswerGrading::kLiteral && (leading_whitespace || trailing_whitespace)) {
      ValidationError(question, "literal accepted answer must not have surrounding ASCII whitespace");
    }

    if (!answers.insert(answer).second) {
      ValidationError(question, "duplicate accepted answer: " + answer);
    }
  }
}

// The online manual may change; standard fixes the upstream release used for review.
// The package README records the corresponding versioned upstream archive.
void ValidateLinuxMetadata(const Question& question) {
  if (question.standard != "Linux man-pages 6.15")
    ValidationError(question, "Linux pilot requires Linux man-pages 6.15");
  constexpr std::string_view prefix = "https://man7.org/linux/man-pages/man2/";
  if (!question.source || !std::string_view(*question.source).starts_with(prefix))
    ValidationError(question, "Linux source must be an approved man2 page");
  const auto page = std::string_view(*question.source).substr(prefix.size());
  const bool io = page == "open.2.html" || page == "close.2.html" || page == "read.2.html" || page == "write.2.html";
  const bool descriptors = page == "dup.2.html" || page == "fcntl.2.html";
  const bool processes = page == "fork.2.html" || page == "execve.2.html";
  if (!io && !descriptors && !processes)
    ValidationError(question, "Linux source page is outside the pilot");
  if (!question.source_section)
    ValidationError(question, "Linux source section is required");
  const auto& section = *question.source_section;
  if (section != "DESCRIPTION" && section != "NOTES" && section != "RETURN VALUE" && section != "ERRORS")
    ValidationError(question, "Linux source section must identify a manual page section");
  if (question.code.has_value() != question.sample_language.has_value())
    ValidationError(question, "Linux code requires explicit sample_language");
  if (question.sample_language && *question.sample_language != "c" && *question.sample_language != "shell" &&
      *question.sample_language != "text")
    ValidationError(question, "unsupported Linux sample language");
  if (question.kind == QuestionKind::kImplementation)
    ValidationError(question, "Linux implementation grading is not enabled");
  if (const auto* task = std::get_if<ShortAnswerTask>(&question.task);
      task != nullptr && task->grading != ShortAnswerGrading::kLiteral)
    ValidationError(question, "Linux short answers require literal grading");
  if (std::ranges::find(question.tags, "generated_vector_size") != question.tags.end())
    ValidationError(question, "C++ generator tag is not supported in Linux");
}

void ValidateMasteryPilotCoverage(const std::vector<Question>& questions, std::string_view subject_id) {
  constexpr std::size_t kMinimumQuestionFamilies = 2;
  constexpr std::size_t kMinimumApplicationFamilies = 1;

  for (const auto skill_id : MasteryPilotSkillIds(subject_id)) {
    std::unordered_set<std::string_view> families;
    std::unordered_set<std::string_view> application_families;

    for (const auto& question : questions) {
      if (question.skill_id != skill_id || (subject_id != kCppSubjectId && question.level > 3)) {
        continue;
      }

      families.insert(question.question_family_id);
      if (question.evidence_type == QuestionEvidenceType::kApplication) {
        application_families.insert(question.question_family_id);
      }
    }

    if (families.size() < kMinimumQuestionFamilies) {
      throw std::invalid_argument("mastery pilot skill '" + std::string(skill_id) + "' has only " +
                                  std::to_string(families.size()) + " question families; required " +
                                  std::to_string(kMinimumQuestionFamilies));
    }
    if (application_families.size() < kMinimumApplicationFamilies) {
      throw std::invalid_argument("mastery pilot skill '" + std::string(skill_id) + "' has only " +
                                  std::to_string(application_families.size()) +
                                  " application question families; required " +
                                  std::to_string(kMinimumApplicationFamilies));
    }
  }
}

}  // namespace

void ValidateQuestion(const Question& question, std::string_view subject_id) {
  if (question.subject_id != subject_id || FindSubjectCatalog(subject_id) == nullptr)
    ValidationError(question, "question does not belong to the requested subject package");
  if (subject_id == "linux")
    ValidateLinuxMetadata(question);

  RequireNotEmpty(question, question.id, "id");

  RequireNotEmpty(question, question.topic, "topic");

  if (!SubjectTopicTitle(subject_id, question.topic)) {
    ValidationError(question, "unknown topic: " + question.topic);
  }

  RequireNotEmpty(question, question.skill_id, "skill_id");
  const auto* skill = FindSkill(question.skill_id, subject_id);
  if (skill == nullptr) {
    ValidationError(question, "unknown skill: " + question.skill_id);
  }
  if (skill->topic != question.topic) {
    ValidationError(question, "skill topic does not match question topic: " + question.skill_id);
  }

  RequireNotEmpty(question, question.question_family_id, "question_family_id");
  const std::string family_prefix = question.skill_id + ".";
  if (!question.question_family_id.starts_with(family_prefix) ||
      question.question_family_id.size() == family_prefix.size()) {
    ValidationError(question, "question_family_id must start with skill_id followed by a family name");
  }

  if (question.transfer && question.evidence_type != QuestionEvidenceType::kApplication) {
    ValidationError(question, "transfer evidence must have evidence_type 'application'");
  }

  RequireNotEmpty(question, question.standard, "standard");

  RequireNotEmpty(question, question.text, "text");

  RequireNotEmpty(question, question.explanation, "explanation");

  if ((question.kind == QuestionKind::kCodeReading || question.kind == QuestionKind::kDebugging ||
       question.kind == QuestionKind::kImplementation) &&
      (!question.code || question.code->empty())) {
    ValidationError(question, "applied question kind requires a non-empty code sample");
  }

  if (question.level < 1 || question.level > 10) {
    ValidationError(question, "level must be between 1 and 10");
  }

  ValidateTags(question);

  std::visit(
      [&question](const auto& task) {
        using TaskType = std::decay_t<decltype(task)>;

        if constexpr (std::is_same_v<TaskType, SingleChoiceTask>) {
          ValidateSingleChoice(question, task);

        } else if constexpr (std::is_same_v<TaskType, MultipleChoiceTask>) {
          ValidateMultipleChoice(question, task);

        } else if constexpr (std::is_same_v<TaskType, ShortAnswerTask>) {
          ValidateShortAnswer(question, task);
        } else if constexpr (std::is_same_v<TaskType, MatchingTask>) {
          ValidateMatching(question, task);
        }
      },
      question.task);
  ValidateBugHunter(question);
}

void ValidateQuestions(const std::vector<Question>& questions, std::string_view subject_id) {
  ValidateSkillCatalog();

  if (questions.empty()) {
    throw std::invalid_argument("question bank is empty");
  }

  std::unordered_set<std::string_view> ids;
  std::unordered_map<std::string_view, const Question*> families;

  for (const auto& question : questions) {
    ValidateQuestion(question, subject_id);

    if (!ids.insert(question.id).second) {
      throw std::invalid_argument("duplicate question id: " + question.id);
    }

    const auto [family, inserted] = families.emplace(question.question_family_id, &question);
    if (!inserted) {
      const auto& first = *family->second;
      if (first.skill_id != question.skill_id || first.transfer != question.transfer) {
        throw std::invalid_argument("question family has inconsistent evidence metadata: " +
                                    question.question_family_id);
      }
    }
  }

  if (subject_id == kCppSubjectId)
    ValidateLearningModuleCoverage(questions);
  ValidateMasteryPilotCoverage(questions, subject_id);
}
