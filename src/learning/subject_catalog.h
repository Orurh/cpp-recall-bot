#pragma once

#include "app/training_mode.h"
#include "learning/skill_catalog.h"
#include "quiz/topic_catalog.h"

#include <optional>
#include <span>
#include <string_view>

// Descriptive metadata, not permission to publish or start a subject.
struct SubjectCatalogDefinition {
  std::string_view id;
  std::string_view title;
  std::span<const TopicDefinition> topics;
  std::span<const SkillDefinition> skills;
  std::span<const TrainingContentMode> modes;
  std::span<const std::string_view> mastery_skills;
};

std::span<const SubjectCatalogDefinition> CardSubjectCatalogs();
const SubjectCatalogDefinition* FindSubjectCatalog(std::string_view subject_id);
std::optional<std::string_view> SubjectTopicTitle(std::string_view subject_id, std::string_view topic_id);
void ValidateSubjectCatalogs(std::span<const SubjectCatalogDefinition> catalogs);
