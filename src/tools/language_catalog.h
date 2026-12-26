#pragma once
#include "project.h"
#include <string>
#include <vector>

struct LanguageInfo {
    const char* name;
    const char* packageExtension;
    const char* entry;
    const char* runtime;
    const char* example;
};

const std::vector<LanguageInfo>& LanguageCatalog();
const LanguageInfo* FindLanguage(const std::string& name);
const std::vector<LanguageInfo>& ExtendedLanguages();
const std::vector<std::string>& ProjectLanguages();
std::string LanguageLabel(const std::string& name);
std::string ValidateLanguageRuntime(const std::string& language,const std::string& runtime,bool three=false);
void WriteExtendedProject(const std::filesystem::path& root,const ProjectSettings& settings);
