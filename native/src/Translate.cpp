// Legende - translations of the texts built into the DLL (F1 menu, the Book of Legend's rows, notifications).
// 1.2.1 (request of a Spanish translator): Data/SKSE/Plugins/Legende/translation.json, one flat object
// { "English text": "translated text", ... }. A missing or empty entry keeps the English text. Keys starting with "_"
// are comments. Community translations (e.g. Spanish, Nexus 205026, with DSD for the plugin texts) use this file.
// 1.3.0: Polyglot - In-Game Translation Framework (optional, PolyglotAPI.h, MIT): Legende registers at kPostLoad and
// gets its language from the framework's menu; files Data/SKSE/Plugins/Polyglot/Legende/<LANG>.json|txt.
// Per text (user decision 27.12.): translation.json first (an external translation always wins, also on ENGLISH),
// then the framework's table, then English. Without the framework, or with it OFF: exactly as 1.2.x.
// Placeholders: printf forms and fmt "{}" must stay the same and in the same order (a wrong one would crash the
// formatting), named ones ({n}, {he}, {0}) may move; {male|female} choices are translated words, not placeholders.
// Tables are never freed: the menu draws on the render thread and may still hold a pointer from an old table.
#include "Plugin.h"
#include "PolyglotAPI.h"

#include <atomic>
#include <deque>
#include <fstream>
#include <mutex>
#include <regex>
#include <set>
#include <nlohmann/json.hpp>

namespace LGD
{
	namespace
	{
		using Table = std::unordered_map<std::string, std::string>;
		const Table              g_empty;
		std::atomic<const Table*> g_tr{ &g_empty };       // the active table, swapped on the main thread
		std::deque<std::pair<std::string, Table>> g_tables;  // every table loaded so far (kept alive)
		std::mutex               g_loadLock;
		std::string              g_lang = "ENGLISH";

		const Table& T() { return *g_tr.load(std::memory_order_acquire); }

		// ordered: printf forms and plain fmt {} / {:spec}; named: {n}, {he}, {0} ... (any order)
		void Placeholders(const std::string& s, std::vector<std::string>& ordered, std::multiset<std::string>& named)
		{
			static const std::regex re(R"(%[-+#0]*[0-9*]*(?:\.[0-9*]+)?[a-zA-Z%]|\{[^{}]*\})");  // no space flag: "20 % less" is text
			for (std::sregex_iterator it(s.begin(), s.end(), re), end; it != end; ++it) {
				const std::string p = it->str();
				if (p[0] == '{' && p.find('|') != std::string::npos) continue;  // {male|female}: words, translated
				if (p[0] == '%' || p == "{}" || p.starts_with("{:")) ordered.push_back(p);
				else named.insert(p);
			}
			// a fmt text ({} ...) has no printf forms: "{} % believed" is a literal percent sign, not "% b"
			if (std::any_of(ordered.begin(), ordered.end(), [](const std::string& p) { return p[0] == '{'; }))
				std::erase_if(ordered, [](const std::string& p) { return p[0] == '%'; });
		}
		bool SamePlaceholders(const std::string& a, const std::string& b)
		{
			std::vector<std::string> oa, ob;
			std::multiset<std::string> na, nb;
			Placeholders(a, oa, na);
			Placeholders(b, ob, nb);
			return oa == ob && na == nb;
		}

		std::string Utf16ToUtf8(const std::u16string& w)
		{
			std::string o;
			for (size_t i = 0; i < w.size(); ++i) {
				std::uint32_t c = w[i];
				if (c >= 0xD800 && c < 0xDC00 && i + 1 < w.size()) c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00);
				if (c < 0x80) o += static_cast<char>(c);
				else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
				else if (c < 0x10000) { o += static_cast<char>(0xE0 | (c >> 12)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
				else { o += static_cast<char>(0xF0 | (c >> 18)); o += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
			}
			return o;
		}

		std::string ReadText(const std::filesystem::path& p)
		{
			std::ifstream f(p, std::ios::binary);
			std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
			if (s.size() >= 2 && static_cast<unsigned char>(s[0]) == 0xFF && static_cast<unsigned char>(s[1]) == 0xFE) {
				std::u16string w((s.size() - 2) / 2, u'\0');
				std::memcpy(w.data(), s.data() + 2, w.size() * 2);
				return Utf16ToUtf8(w);
			}
			if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) s.erase(0, 3);
			return s;
		}

		void Add(Table& t, const std::string& k, std::string v, int& skipped)
		{
			if (k.empty() || k[0] == '_' || v.empty() || v == k) return;
			if (!SamePlaceholders(k, v)) {
				spdlog::warn("translation skipped (placeholders differ): \"{}\" -> \"{}\"", k, v);
				++skipped;
				return;
			}
			t.insert_or_assign(k, std::move(v));
		}

		// false if the file is missing or unreadable
		bool LoadFile(const std::filesystem::path& p, Table& t)
		{
			std::error_code ec;
			if (!std::filesystem::exists(p, ec)) return false;
			int skipped = 0;
			const std::string text = ReadText(p);
			if (p.extension() == ".txt") {
				auto unesc = [](std::string x) { for (size_t i; (i = x.find("\\n")) != std::string::npos;) x.replace(i, 2, "\n"); return x; };
				size_t pos = 0;
				while (pos <= text.size()) {
					size_t e = text.find('\n', pos);
					std::string line = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
					pos = e == std::string::npos ? text.size() + 1 : e + 1;
					if (!line.empty() && line.back() == '\r') line.pop_back();
					if (line.empty() || line[0] == '#') continue;
					const size_t tab = line.find('\t');
					if (tab == std::string::npos) continue;
					Add(t, unesc(line.substr(0, tab)), unesc(line.substr(tab + 1)), skipped);
				}
			} else {
				nlohmann::json j = nlohmann::json::parse(text, nullptr, false, true);
				if (!j.is_object()) { spdlog::warn("{} is not a JSON object - skipped", p.filename().string()); return false; }
				for (auto& [k, v] : j.items())
					if (v.is_string()) Add(t, k, v.get<std::string>(), skipped);
			}
			spdlog::info("translation {}: {} texts{}", p.filename().string(), t.size(), skipped ? fmt::format(", {} skipped", skipped) : "");
			return true;
		}

		const Table* g_legacy = nullptr;           // translation.json (loaded once at plugin load)
		bool         g_legacyLoaded = false;
		Polyglot::IV1* g_tf = nullptr;

		const Table* Legacy()
		{
			if (!g_legacyLoaded) {
				g_legacyLoaded = true;
				Table t;
				if (LoadFile("Data/SKSE/Plugins/Legende/translation.json", t)) {
					g_tables.emplace_back("translation.json", std::move(t));
					g_legacy = &g_tables.back().second;
				}
			}
			return g_legacy;
		}

		// the framework's table for a language, checked again and merged under translation.json (kept forever)
		const Table* FrameworkTable(const std::string& lang)
		{
			const std::string key = "TF:" + lang;
			for (auto& [l, tb] : g_tables) if (l == key) return &tb;
			Table t;
			int skipped = 0;
			if (const char* js = g_tf->GetTableJson("Legende"); js && *js) {
				nlohmann::json j = nlohmann::json::parse(js, nullptr, false);
				if (j.is_object())
					for (auto& [k, v] : j.items())
						if (v.is_string()) Add(t, k, v.get<std::string>(), skipped);
			}
			if (t.empty()) return nullptr;
			if (auto lg = Legacy()) for (auto& [k, v] : *lg) t.insert_or_assign(k, v);  // the external file wins
			g_tables.emplace_back(key, std::move(t));
			return &g_tables.back().second;
		}

		void Activate(const Table* t, const std::string& lang)
		{
			const Table* now = t ? t : &g_empty;
			if (g_tr.exchange(now, std::memory_order_acq_rel) == now && lang == g_lang) return;
			g_lang = lang;
			spdlog::info("language: Legende shows {} ({} texts)", t ? lang : std::string("English"), t ? t->size() : 0);
		}

		// framework callback, main thread: once right after Register and on every change (also OFF / back on)
		void OnLanguage(const char*, const char* language, void*)
		{
			std::scoped_lock l(g_loadLock);
			std::string lang = language && *language ? language : "OFF";  // compare case-insensitively ("off", "german")
			std::transform(lang.begin(), lang.end(), lang.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
			const Table* t = nullptr;
			std::string shown = lang;
			if (lang != "OFF" && lang != "ENGLISH") t = FrameworkTable(lang);
			if (!t && (t = Legacy())) shown = "translation.json";
			else if (t && Legacy()) shown = "translation.json + " + lang;
			Activate(t, shown);
			Book::Redraw();
		}
	}

	void LoadTranslation()
	{
		std::scoped_lock l(g_loadLock);
		Activate(Legacy(), "translation.json");
	}

	void ConnectTranslationFramework()
	{
		g_tf = Polyglot::Get();
		if (!g_tf) { spdlog::info("Polyglot not installed - translation.json or English as before"); return; }
		// the F1 menu's tab names are registered once at game start (SKSE Menu Framework); the rest switches live
		if (!g_tf->Register("Legende", "Legende", "F1 menu tab names", OnLanguage, nullptr))
			spdlog::warn("Polyglot: registering Legende failed");
		else {
			spdlog::info("Polyglot {}: Legende registered", g_tf->Version());
			if (Legacy()) g_tf->SetExternalNote("Legende", "translation.json (installed translation) has priority");
		}
	}

	bool HasTranslation() { return !T().empty(); }

	const char* Tr(const char* s)
	{
		const Table& tr = T();
		if (!s || tr.empty()) return s;
		// ImGui labels carry their id after "##": translate the visible part, keep the id
		if (const char* id = std::strstr(s, "##"); id && id != s) {
			thread_local std::string buf;
			const std::string vis(s, id);
			auto it = tr.find(vis);
			if (it == tr.end()) return s;
			buf = it->second + id;
			return buf.c_str();
		}
		auto it = tr.find(s);
		return it == tr.end() ? s : it->second.c_str();
	}

	std::string Tr(const std::string& s)
	{
		if (T().empty()) return s;
		const char* t = Tr(s.c_str());
		return t == s.c_str() ? s : std::string(t);
	}

	void TranslateJson(nlohmann::json& j, const char* key)
	{
		const Table& tr = T();
		if (tr.empty()) return;
		if (j.is_string()) {
			// values the page or the DLL use as ids, not as text
			static const std::set<std::string> ids = { "action", "go", "icon", "id", "tab", "theme", "crest", "art", "key", "toggle", "lvl", "t" };
			if (key && ids.contains(key)) return;
			auto it = tr.find(j.get_ref<const std::string&>());
			if (it != tr.end()) j = it->second;
		} else if (j.is_object()) {
			for (auto& [k, v] : j.items()) TranslateJson(v, k.c_str());
		} else if (j.is_array()) {
			for (auto& v : j) TranslateJson(v, key);
		}
	}
}
