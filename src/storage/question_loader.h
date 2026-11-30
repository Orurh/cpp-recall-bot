#pragma once

#include "quiz/question.h"

#include <filesystem>
#include <span>
#include <string_view>

Question ParseQuestionContent(std::string_view content, std::string_view subject_id = kCppSubjectId);
Question LoadQuestion(const std::filesystem::path& path, std::string_view subject_id = kCppSubjectId);
std::vector<Question> LoadQuestions(const std::filesystem::path& directory);

// Explicit preview/loading boundary. Normal application startup still uses LoadQuestions.
std::vector<Question> LoadQuestionPackages(const std::filesystem::path& root,
                                           std::span<const std::string_view> subjects);
