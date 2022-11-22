#include "src/trace_processor/importers/common/deobfuscation_mapping_table.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"

namespace perfetto {
namespace trace_processor {

bool DeobfuscationMappingTable::AddClassTranslation(
    const PackageId& package,
    std::string obfuscated_class_name,
    std::string deobfuscated_class_name,
    base::FlatHashMap<std::string, std::string>
        obfuscated_to_deobfuscated_members) {
  if (PERFETTO_UNLIKELY(!default_package_id_)) {
    default_package_id_ = package;
  }

  ObfuscatedClassesToMembers& classes_to_members =
      class_per_package_translation_[package];
  return classes_to_members
      .Insert(std::move(obfuscated_class_name),
              ClassTranslation{std::move(deobfuscated_class_name),
                               std::move(obfuscated_to_deobfuscated_members)})
      .second;
}

base::Optional<base::StringView> DeobfuscationMappingTable::TranslateClass(
    const std::string& obfuscated_class_name) const {
  if (PERFETTO_UNLIKELY(!default_package_id_.has_value())) {
    return base::nullopt;
  }
  return TranslateClass(default_package_id_.value(), obfuscated_class_name);
}

base::Optional<base::StringView> DeobfuscationMappingTable::TranslateClass(
    const PackageId& package,
    const std::string& obfuscated_class_name) const {
  const ObfuscatedClassesToMembers* classes_translation_ptr =
      class_per_package_translation_.Find(package);
  if (classes_translation_ptr == nullptr) {
    return base::nullopt;
  }
  const ClassTranslation* class_translation_ptr =
      classes_translation_ptr->Find(obfuscated_class_name);
  if (class_translation_ptr == nullptr) {
    return base::nullopt;
  }
  return base::StringView(class_translation_ptr->deobfuscated_class_name);
}

base::Optional<base::StringView> DeobfuscationMappingTable::TranslateMember(
    const PackageId& package,
    const std::string& obfuscated_class_name,
    const std::string& obfuscated_member) const {
  const ObfuscatedClassesToMembers* classes_translation_ptr =
      class_per_package_translation_.Find(package);
  if (classes_translation_ptr == nullptr) {
    return base::nullopt;
  }

  const ClassTranslation* class_translation_ptr =
      classes_translation_ptr->Find(obfuscated_class_name);
  if (class_translation_ptr == nullptr) {
    return base::nullopt;
  }

  const std::string* member_translation_ptr =
      class_translation_ptr->members.Find(obfuscated_member);
  if (member_translation_ptr == nullptr) {
    return base::nullopt;
  }
  return base::StringView(*member_translation_ptr);
}

}  // namespace trace_processor
}  // namespace perfetto
