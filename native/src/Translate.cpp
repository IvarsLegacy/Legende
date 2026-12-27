// Legende - translations of the texts built into the DLL (F1 menu, the Book of Legend's rows, notifications).
// 1.2.1 (request of a Spanish translator): one flat object { "English text": "translated text", ... }. A missing or
// empty entry keeps the English text, so a translation keeps working after an update. Keys starting with "_" are
// comments or control keys (_name, _by).
// 1.3.0: the shared translation system of MCM Replacer, Heartbound and Legende (Skyrim-Slot\Gemeinsame-Uebersetzung.md):
//   files     Data/SKSE/Plugins/Legende/Translations/<LANG>.txt (English<TAB>translation, UTF-8 or UTF-16 with BOM)
//             or <LANG>.json; .txt wins. The old Legende/translation.json stays as a fallback for AUTO.
//   setting   <My Games>/Skyrim Special Edition/SKSE/Language.txt (SharedLanguage.h): AUTO, ENGLISH or a language.
//             AUTO: Translations/language.txt, then the game's sLanguage. An installed old translation.json
//             (community translations) wins text by text in every mode, then the <LANG> file, then English;
//             ENGLISH and OFF (shared system switched off) only drop the <LANG> file (user decision 27.12.).
//   switching MCM Replacer sends SKSE message 'LANG' on the main thread; Legende swaps its table and redraws.
// Placeholders: printf forms and fmt "{}" must stay the same and in the same order (a wrong one would crash the
// formatting), named ones ({n}, {he}, {0}) may move; {male|female} choices are translated words, not placeholders.
// Tables are never freed: the menu draws on the render thread and may still hold a pointer from the old table.
#include "Plugin.h"
#include "SharedLanguage.h"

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
			static const std::regex re(R"(%[-+ #0]*[0-9*]*(?:\.[0-9*]+)?[a-zA-Z%]|\{[^{}]*\})");
			for (std::sregex_iterator it(s.begin(), s.end(), re), end; it != end; ++it) {
				const std::string p = it->str();
				if (p[0] == '{' && p.find('|') != std::string::npos) continue;  // {male|female}: words, translated
				if (p[0] == '%' || p == "{}" || p.starts_with("{:")) ordered.push_back(p);
				else named.insert(p);
			}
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

		const std::filesystem::path kDir = "Data/SKSE/Plugins/Legende/Translations";

		// the table for a language (loaded once); nullptr when Legende has no file for it
		const Table* TableFor(const std::string& lang)
		{
			for (auto& [l, t] : g_tables) if (l == lang) return &t;
			Table t;
			bool ok = false;
			if (lang == "LEGACY") ok = LoadFile("Data/SKSE/Plugins/Legende/translation.json", t);
			else {
				std::string lower = lang;
				std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				for (const auto& name : { lang, lower })
					if (!ok) ok = LoadFile(kDir / (name + ".txt"), t);
				for (const auto& name : { lang, lower })
					if (!ok) ok = LoadFile(kDir / (name + ".json"), t);
			}
			if (!ok) return nullptr;
			g_tables.emplace_back(lang, std::move(t));
			return &g_tables.back().second;
		}

		std::string GameLanguage()
		{
			if (auto ini = RE::INISettingCollection::GetSingleton())
				if (auto s = ini->GetSetting("sLanguage:General"); s && s->GetType() == RE::Setting::Type::kString && s->GetString())
					return SharedLanguage::Normalize(s->GetString());
			return "";
		}
	}

	// setting: "AUTO", "ENGLISH" or a language; resolves it, loads the table and makes it active
	void ApplyLanguage(const std::string& setting)
	{
		std::scoped_lock l(g_loadLock);
		const std::string s = SharedLanguage::Normalize(setting);
		std::string lang = "ENGLISH";
		const Table* t = nullptr;
		// user decision 27.12. (spec 0b): an installed external translation wins, text by text, in every mode.
		// Per text: old translation.json (community translations, e.g. Spanish Nexus 205026), then
		// Translations/<LANG> of the shared system, then English. ENGLISH and OFF only switch the <LANG> file off.
		const Table* legacy = TableFor("LEGACY");
		const Table* own = nullptr;
		if (s == SharedLanguage::kEnglish || s == SharedLanguage::kOff) {
		} else if (s != SharedLanguage::kAuto) {
			if ((own = TableFor(s))) lang = s;
		} else {
			std::vector<std::string> tries;
			{ std::ifstream f(kDir / "language.txt", std::ios::binary); std::string w; if (f && std::getline(f, w)) tries.push_back(SharedLanguage::Normalize(w)); }
			if (auto g = GameLanguage(); !g.empty()) tries.push_back(g);
			for (auto& c : tries)
				if (c != SharedLanguage::kAuto && c != SharedLanguage::kEnglish && (own = TableFor(c))) { lang = c; break; }
		}
		if (own && legacy) {
			const std::string key = "MERGED:" + lang;
			for (auto& [l, tb] : g_tables) if (l == key) t = &tb;
			if (!t) {
				Table m = *own;
				for (auto& [k, v] : *legacy) m.insert_or_assign(k, v);
				g_tables.emplace_back(key, std::move(m));
				t = &g_tables.back().second;
			}
			lang = "translation.json + " + lang;
		} else if (own) {
			t = own;
		} else if (legacy) {
			t = legacy;
			lang = "translation.json";
		}
		const Table* now = t ? t : &g_empty;
		if (g_tr.exchange(now, std::memory_order_acq_rel) == now && lang == g_lang) return;  // nothing changed
		g_lang = lang;
		spdlog::info("language: setting {}, Legende shows {} ({} texts)", s, t ? lang : std::string("English"), t ? t->size() : 0);
	}

	void LoadTranslation() { ApplyLanguage(SharedLanguage::ReadSetting()); }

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
			static const std::set<std::string> ids = { "action", "go", "icon", "id", "tab", "theme", "crest", "art", "key", "toggle" };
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
