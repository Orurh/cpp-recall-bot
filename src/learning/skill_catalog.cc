#include "skill_catalog.h"

#include "learning/subject_catalog.h"
#include "quiz/topic_catalog.h"

#include <algorithm>
#include <array>
#include <functional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace {

const std::vector<SkillDefinition> kSkills{
    {"core.scope", "language_core", "Области видимости и поиск имён", {}},
    {"core.undefined_behavior", "language_core", "Неопределённое поведение", {}},
    {"core.const", "language_core", "Константность", {}},
    {"core.value_categories", "language_core", "Категории значений", {}},
    {"core.storage_duration", "language_core", "Хранение и размещение объектов", {}},
    {"build.translation_units", "language_core", "Единицы трансляции и заголовки", {"core.scope"}},
    {"build.compilation_linking", "language_core", "Компиляция и компоновка", {"build.translation_units"}},
    {"build.linkage", "language_core", "Связывание имён", {"build.translation_units"}},
    {"build.odr", "language_core", "Правило одного определения", {"build.linkage"}},
    {"build.abi",
     "language_core",
     "Бинарный интерфейс приложения (ABI)",
     {"build.compilation_linking", "build.linkage"}},
    {"functions.default_arguments", "language_core", "Аргументы по умолчанию", {"core.scope"}},
    {"core.copy_semantics", "language_core", "Семантика копирования", {"core.storage_duration"}},
    {"raii.fundamentals", "language_core", "Основы RAII", {"core.storage_duration"}},
    {"core.coroutines",
     "language_core",
     "Корутины и управление их состоянием",
     {"raii.fundamentals", "core.storage_duration"}},
    {"core.exception_safety", "language_core", "Исключения и гарантии безопасности", {"raii.fundamentals"}},
    {"references.fundamentals", "references", "Основы ссылок", {"core.value_categories"}},
    {"lifetime.objects", "lifetime", "Время жизни объектов", {"core.storage_duration"}},
    {"lifetime.smart_pointers", "lifetime", "Умные указатели", {"lifetime.objects", "raii.fundamentals"}},
    {"special_members.copy_construction",
     "special_member_functions",
     "Конструкторы копирования",
     {"core.copy_semantics", "references.fundamentals", "lifetime.objects"}},
    {"special_members.generation",
     "special_member_functions",
     "Генерация специальных функций-членов",
     {"oop.objects", "core.copy_semantics"}},
    {"special_members.assignment",
     "special_member_functions",
     "Копирующее и перемещающее присваивание",
     {"special_members.generation", "references.fundamentals", "move.fundamentals"}},
    {"special_members.resource_ownership",
     "special_member_functions",
     "Владение ресурсами и специальные функции",
     {"special_members.assignment", "raii.fundamentals"}},
    {"move.fundamentals",
     "move_semantics",
     "Основы семантики перемещения",
     {"core.value_categories", "lifetime.objects"}},
    {"oop.objects", "oop", "Объекты и классы", {"core.scope"}},
    {"oop.encapsulation", "oop", "Инкапсуляция", {"oop.objects"}},
    {"oop.abstraction", "oop", "Абстракция и интерфейсы", {"oop.encapsulation"}},
    {"oop.inheritance", "oop", "Наследование", {"oop.objects"}},
    {"oop.polymorphism", "oop", "Полиморфизм", {"oop.objects"}},
    {"oop.static_polymorphism", "oop", "Статический полиморфизм", {"oop.polymorphism"}},
    {"oop.dynamic_polymorphism", "oop", "Динамический полиморфизм", {"oop.polymorphism", "oop.inheritance"}},
    {"oop.virtual_functions", "oop", "Виртуальные функции", {"oop.dynamic_polymorphism"}},
    {"oop.abstract_classes", "oop", "Абстрактные классы", {"oop.virtual_functions"}},
    {"oop.virtual_destruction", "oop", "Виртуальное разрушение", {"oop.virtual_functions", "lifetime.objects"}},
    {"oop.object_slicing", "oop", "Срезка объектов", {"oop.inheritance", "core.copy_semantics"}},
    {"oop.composition", "oop", "Композиция и наследование", {"oop.inheritance"}},
    {"oop.srp", "oop", "Единственная ответственность (SRP)", {"oop.objects"}},
    {"oop.ocp", "oop", "Открытость и закрытость (OCP)", {"oop.abstraction"}},
    {"oop.lsp", "oop", "Подстановка подтипов (LSP)", {"oop.inheritance"}},
    {"oop.isp", "oop", "Разделение интерфейсов (ISP)", {"oop.abstraction"}},
    {"oop.dip", "oop", "Инверсия зависимостей (DIP)", {"oop.abstraction"}},
    {"oop.overload_override",
     "oop",
     "Перегрузка и переопределение",
     {"oop.static_polymorphism", "oop.virtual_functions"}},
    {"containers.vector", "containers", "std::vector", {"core.storage_duration"}},
    {"containers.iterator_invalidation", "containers", "Инвалидация итераторов", {"containers.vector"}},
    {"containers.map_lookup", "containers", "Поиск в std::map", {}},
    {"containers.unordered", "containers", "Хеш-контейнеры", {}},
    {"algorithms.stl", "containers", "Алгоритмы стандартной библиотеки", {"containers.vector"}},
    {"ranges.fundamentals", "containers", "Диапазоны (ranges) и заимствованные диапазоны", {"algorithms.stl"}},
    {"library.non_owning_views", "containers", "Невладеющие представления", {"core.storage_duration"}},
    {"library.allocators",
     "containers",
     "Аллокаторы и polymorphic memory resources",
     {"core.storage_duration", "containers.vector"}},
    {"library.callables", "containers", "Вызываемые объекты и std::invoke", {"oop.objects", "references.fundamentals"}},
    {"library.vocabulary_types", "containers", "Типы-словари стандартной библиотеки", {"core.copy_semantics"}},
    {"algorithms.sorting", "language_core", "Алгоритмы сортировки", {}},
    {"templates.instantiation", "templates", "Инстанцирование шаблонов", {"core.scope"}},
    {"templates.deduction",
     "templates",
     "Вывод аргументов шаблона",
     {"core.value_categories", "references.fundamentals"}},
    {"templates.constexpr", "templates", "if constexpr и зависимые выражения", {"templates.instantiation"}},
    {"templates.type_traits", "templates", "Преобразования и вычисления типов", {"templates.deduction"}},
    {"templates.sfinae",
     "templates",
     "Исключение перегрузок при подстановке (SFINAE)",
     {"templates.deduction", "templates.instantiation", "templates.type_traits"}},
    {"templates.concepts",
     "templates",
     "Ограничения шаблонов (concepts) и requires-выражения",
     {"templates.deduction", "templates.instantiation"}},
    {"templates.parameter_packs", "templates", "Пакеты параметров и их раскрытие", {"templates.deduction"}},
    {"templates.fold_expressions", "templates", "Свёртки непустого пакета", {"templates.parameter_packs"}},
    {"templates.variadic", "templates", "Свёртки: пустой пакет и начальное значение", {"templates.fold_expressions"}},
    {"concurrency.execution", "concurrency", "Потоки выполнения", {}},
    {"concurrency.primitives", "concurrency", "Примитивы синхронизации", {"concurrency.execution"}},
    {"concurrency.memory_model",
     "concurrency",
     "Модель памяти и гонки данных",
     {"concurrency.execution", "core.undefined_behavior"}},
    {"concurrency.atomics",
     "concurrency",
     "Атомарные операции и порядок операций с памятью (memory ordering)",
     {"concurrency.memory_model"}},
    {"concurrency.async", "concurrency", "Асинхронные задачи и их результаты (future)", {"concurrency.execution"}},
};

const std::vector<std::string_view> kMasteryPilotSkills{
    "core.storage_duration",
    "raii.fundamentals",
    "lifetime.objects",
    "lifetime.smart_pointers",
    "containers.iterator_invalidation",
    "containers.map_lookup",
    "containers.vector",
    "concurrency.atomics",
    "concurrency.async",
    "oop.dynamic_polymorphism",
    "oop.virtual_functions",
    "oop.encapsulation",
    "oop.inheritance",
    "oop.objects",
    "oop.static_polymorphism",
    "oop.object_slicing",
    "oop.overload_override",
    "templates.instantiation",
    "templates.deduction",
    "special_members.copy_construction",
};

constexpr std::array<TopicDefinition, 1> kLinuxTopics{{
    {"linux.process_io", "Процессы и файловый ввод-вывод"},
}};

const std::vector<SkillDefinition> kLinuxSkills{
    {"linux.process_io.descriptors", "linux.process_io", "Файловые дескрипторы", {}},
    {"linux.process_io.open_descriptions",
     "linux.process_io",
     "Открытые файловые описания",
     {"linux.process_io.descriptors"}},
    {"linux.process_io.inheritance",
     "linux.process_io",
     "Наследование дескрипторов",
     {"linux.process_io.open_descriptions"}},
};

constexpr std::array<std::string_view, 3> kLinuxMastery{
    "linux.process_io.descriptors",
    "linux.process_io.open_descriptions",
    "linux.process_io.inheritance",
};

constexpr std::array<TrainingContentMode, 6> kCppModes{
    TrainingContentMode::kTheory,   TrainingContentMode::kApi,       TrainingContentMode::kCode,
    TrainingContentMode::kMatching, TrainingContentMode::kWriteCode, TrainingContentMode::kReviewCode,
};

constexpr std::array<TrainingContentMode, 4> kLinuxModes{
    TrainingContentMode::kTheory,
    TrainingContentMode::kApi,
    TrainingContentMode::kCode,
    TrainingContentMode::kMatching,
};

const std::array<SubjectCatalogDefinition, 2> kSubjects{{
    {"cpp", "C++ Engineering", kTopicCatalog, kSkills, kCppModes, kMasteryPilotSkills},
    {"linux", "Linux", kLinuxTopics, kLinuxSkills, kLinuxModes, kLinuxMastery},
}};

}  // namespace

std::span<const SubjectCatalogDefinition> CardSubjectCatalogs() {
  return kSubjects;
}

const SubjectCatalogDefinition* FindSubjectCatalog(std::string_view subject_id) {
  for (const auto& subject : kSubjects) {
    if (subject.id == subject_id)
      return &subject;
  }
  return nullptr;
}

std::optional<std::string_view> SubjectTopicTitle(std::string_view subject_id, std::string_view topic_id) {
  const auto* subject = FindSubjectCatalog(subject_id);
  if (subject != nullptr) {
    for (const auto& topic : subject->topics) {
      if (topic.id == topic_id)
        return topic.title;
    }
  }
  return std::nullopt;
}

std::span<const SkillDefinition> SkillCatalog(std::string_view subject_id) {
  const auto* subject = FindSubjectCatalog(subject_id);
  return subject == nullptr ? std::span<const SkillDefinition>{} : subject->skills;
}

std::span<const std::string_view> MasteryPilotSkillIds(std::string_view subject_id) {
  const auto* subject = FindSubjectCatalog(subject_id);
  return subject == nullptr ? std::span<const std::string_view>{} : subject->mastery_skills;
}

bool IsMasteryPilotSkill(std::string_view id, std::string_view subject_id) {
  const auto skills = MasteryPilotSkillIds(subject_id);
  return std::ranges::find(skills, id) != skills.end();
}

const SkillDefinition* FindSkill(std::string_view id, std::string_view subject_id) {
  const auto* subject = FindSubjectCatalog(subject_id);
  if (subject == nullptr)
    return nullptr;
  // The catalog and its backing skill vectors have static storage duration.
  for (const auto& skill : subject->skills) {
    if (skill.id == id)
      return &skill;
  }
  return nullptr;
}

void ValidateSubjectCatalogs(std::span<const SubjectCatalogDefinition> catalogs) {
  std::unordered_set<std::string_view> subjects, global_topics, global_skills;
  for (const auto& subject : catalogs) {
    const bool empty = subject.topics.empty() || subject.skills.empty() || subject.modes.empty();
    if (!IsKnownSubjectId(subject.id) || subject.id == "system_design" || subject.title.empty() ||
        !subjects.insert(subject.id).second || empty) {
      throw std::logic_error("invalid card subject catalog: " + std::string(subject.id));
    }
    std::unordered_set<std::string_view> topics;
    for (const auto& topic : subject.topics) {
      if (topic.id.empty() || topic.title.empty() || !global_topics.insert(topic.id).second)
        throw std::logic_error("invalid or duplicate topic identity: " + std::string(topic.id));
      topics.insert(topic.id);
    }

    std::unordered_map<std::string_view, const SkillDefinition*> by_id;
    for (const auto& skill : subject.skills) {
      if (skill.id.empty() || skill.title.empty() || !topics.contains(skill.topic) ||
          !global_skills.insert(skill.id).second) {
        throw std::logic_error("invalid or duplicate skill identity: " + std::string(skill.id));
      }
      by_id.emplace(skill.id, &skill);
    }

    for (const auto& skill : subject.skills) {
      std::unordered_set<std::string_view> unique;
      for (const auto prerequisite : skill.prerequisites) {
        if (prerequisite == skill.id || !by_id.contains(prerequisite) || !unique.insert(prerequisite).second)
          throw std::logic_error("invalid subject prerequisite: " + std::string(prerequisite));
      }
    }

    enum class VisitState { kVisiting, kVisited };
    std::unordered_map<std::string_view, VisitState> state;
    const std::function<void(const SkillDefinition&)> visit = [&](const SkillDefinition& skill) {
      const auto current = state.find(skill.id);
      if (current != state.end()) {
        if (current->second == VisitState::kVisiting)
          throw std::logic_error("skill prerequisite cycle contains: " + std::string(skill.id));
        return;
      }
      state.emplace(skill.id, VisitState::kVisiting);
      for (const auto prerequisite : skill.prerequisites)
        visit(*by_id.at(prerequisite));
      state.insert_or_assign(skill.id, VisitState::kVisited);
    };
    for (const auto& skill : subject.skills)
      visit(skill);

    std::unordered_set<std::string_view> mastery;
    for (const auto id : subject.mastery_skills) {
      if (!by_id.contains(id) || !mastery.insert(id).second)
        throw std::logic_error("invalid subject mastery identity: " + std::string(id));
    }
    std::unordered_set<TrainingContentMode> modes;
    for (const auto mode : subject.modes) {
      switch (mode) {
        case TrainingContentMode::kTheory:
        case TrainingContentMode::kApi:
        case TrainingContentMode::kCode:
        case TrainingContentMode::kMatching:
        case TrainingContentMode::kWriteCode:
        case TrainingContentMode::kReviewCode:
          break;
        default:
          throw std::logic_error("unknown subject training mode");
      }
      if (!modes.insert(mode).second)
        throw std::logic_error("duplicate subject training mode");
    }
  }
}

void ValidateSkillCatalog() {
  ValidateSubjectCatalogs(CardSubjectCatalogs());
  if (kMasteryPilotSkills.size() < 15 || kMasteryPilotSkills.size() > 25)
    throw std::logic_error("mastery pilot must contain between 15 and 25 skills");
}
