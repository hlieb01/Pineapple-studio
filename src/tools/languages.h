#pragma once
#include "project.h"
std::string MarkupName(const ProjectSettings& settings);
std::filesystem::path MarkupFile(const ProjectSettings& settings);
std::string FormatMarkup(std::string html,const ProjectSettings& settings);
bool ExtraLanguage(const std::string& language);
void WriteLanguageProject(const std::filesystem::path& root,const ProjectSettings& settings);
