#pragma once

#include "quiz/question.h"

#include <vector>

void ValidateQuestion(const Question& question, std::string_view subject_id = kCppSubjectId);
void ValidateQuestions(const std::vector<Question>& questions, std::string_view subject_id = kCppSubjectId);
