// Legende - translations of the texts built into the DLL (F1 menu, the Book of Legend's rows, notifications).
// 1.2.1 (request of a Spanish translator): Data/SKSE/Plugins/Legende/translation.json, one flat object
// { "English text": "translated text", ... }. A missing or empty entry keeps the English text, so a translation keeps
// working after an update (new texts stay English until translated). Keys starting with "_" are comments.
// Placeholders (%d, %s, %.1f, {} ...) must stay the same and in the same order, else the entry is skipped (logged):
// a wrong placeholder would crash the formatting. Template with every text: "Legende - translation template.json".
#include "Plugin.h"

#include <fstream>
#include <regex>
#include <nlohmann/json.hpp>

namespace LGD
{
	namespace
	{
		std::unordered_map<std::string, std::string> g_tr;  // filled once at plugin load, read-only after that

		std::vector<std::string> Placeholders(const std::string& s)
		{
			static const std::regex re(R"(%[-+ #0]*[0-9*]*(?:\.[0-9*]+)?[a-zA-Z%]|\{[^{}]*\})");
			std::vector<std::string> out;
			for (std::sregex_iterator it(s.begin(), s.end(), re), end; it != end; ++it) out.push_back(it->str());
			return out;
		}
	}

	void LoadTranslation()
	{
		g_tr.clear();
		std::ifstream f("Data/SKSE/Plugins/Legende/translation.json", std::ios::binary);
		if (!f) return;
		nlohmann::json j = nlohmann::json::parse(f, nullptr, false, true);
		if (!j.is_object()) { spdlog::warn("translation.json is not a JSON object - texts stay English"); return; }
		int skipped = 0;
		for (auto& [k, v] : j.items()) {
			if (k.empty() || k[0] == '_' || !v.is_string()) continue;
			auto t = v.get<std::string>();
			if (t.empty() || t == k) continue;
			if (Placeholders(k) != Placeholders(t)) {
				spdlog::warn("translation skipped (placeholders differ): \"{}\" -> \"{}\"", k, t);
				++skipped;
				continue;
			}
			g_tr.emplace(k, std::move(t));
		}
		spdlog::info("translation.json: {} texts translated{}", g_tr.size(), skipped ? fmt::format(", {} skipped", skipped) : "");
	}

	bool HasTranslation() { return !g_tr.empty(); }

	const char* Tr(const char* s)
	{
		if (!s || g_tr.empty()) return s;
		// ImGui labels carry their id after "##": translate the visible part, keep the id
		if (const char* id = std::strstr(s, "##"); id && id != s) {
			thread_local std::string buf;
			const std::string vis(s, id);
			auto it = g_tr.find(vis);
			if (it == g_tr.end()) return s;
			buf = it->second + id;
			return buf.c_str();
		}
		auto it = g_tr.find(s);
		return it == g_tr.end() ? s : it->second.c_str();
	}

	std::string Tr(const std::string& s)
	{
		if (g_tr.empty()) return s;
		const char* t = Tr(s.c_str());
		return t == s.c_str() ? s : std::string(t);
	}

	void TranslateJson(nlohmann::json& j, const char* key)
	{
		if (g_tr.empty()) return;
		if (j.is_string()) {
			// values the page or the DLL use as ids, not as text
			static const std::set<std::string> ids = { "action", "go", "icon", "id", "tab", "theme", "crest", "art", "key", "toggle" };
			if (key && ids.contains(key)) return;
			auto it = g_tr.find(j.get_ref<const std::string&>());
			if (it != g_tr.end()) j = it->second;
		} else if (j.is_object()) {
			for (auto& [k, v] : j.items()) TranslateJson(v, k.c_str());
		} else if (j.is_array()) {
			for (auto& v : j) TranslateJson(v, key);
		}
	}
}
