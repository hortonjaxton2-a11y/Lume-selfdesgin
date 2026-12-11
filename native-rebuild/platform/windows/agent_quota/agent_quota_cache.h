#pragma once
#include "platform/windows/agent_quota/agent_quota_model.h"
#include "vendor/nlohmann/json.hpp"
#include <ctime>
#include <functional>

namespace lume::agent_quota {
using Json = nlohmann::json;
Json ReadJson(const std::filesystem::path&);
const Json& Field(const Json&, const char*);
std::string String(const Json&);
std::optional<double> Number(const Json&);
std::optional<double> Epoch(const Json&);
inline double Now(){return static_cast<double>(std::time(nullptr));}
void FetchQuotas(const std::filesystem::path& profile,bool force,const std::function<bool()>& active);
}
