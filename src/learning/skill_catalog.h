#pragma once

#include "quiz/question.h"

#include <span>
#include <string_view>
#include <vector>

struct SkillDefinition {
  std::string_view id;
  std::string_view topic;
  std::string_view title;
  std::vector<std::string_view> prerequisites;
};

std::span<const SkillDefinition> SkillCatalog(std::string_view subject_id = kCppSubjectId);
std::span<const std::string_view> MasteryPilotSkillIds(std::string_view subject_id = kCppSubjectId);
bool IsMasteryPilotSkill(std::string_view id, std::string_view subject_id = kCppSubjectId);
const SkillDefinition* FindSkill(std::string_view id, std::string_view subject_id = kCppSubjectId);
void ValidateSkillCatalog();
