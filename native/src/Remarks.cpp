// Unvoiced remarks: what people say about the player, shown as a subtitle line on the HUD (Speaker: text).
// Lines come from data/remarks.json. Reactions (Game.cpp) and passers-by call in here; rate limits keep it rare.
// Voicing follows in January (ROADMAP phase 11); until then the text is the remark.
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <fstream>
#include <random>
#include <thread>

using json = nlohmann::json;
using namespace Legende;

namespace LGD::Remarks
{
	namespace
	{
		using Lines = std::vector<std::string>;
		std::map<std::string, Lines> g_behavior, g_passing, g_title, g_stories, g_dark;
		float  g_near = 700.0f, g_every = 9.0f, g_perNpc = 240.0f, g_passChance = 0.45f, g_storyChance = 0.55f;
		double g_lastAny = -1000.0;
		std::unordered_map<RE::FormID, double> g_lastNpc;
		std::atomic<std::uint32_t> g_seq{ 0 };
		std::mt19937 g_rng{ std::random_device{}() };
		bool g_force = false;  // test (DebugBook remark:): the next call speaks for sure

		double Seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

		void ReadMap(const json& j, const char* key, std::map<std::string, Lines>& out)
		{
			out.clear();
			if (!j.contains(key) || !j[key].is_object()) return;
			for (auto& [k, v] : j[key].items())
				if (v.is_array())
					for (auto& s : v)
						if (s.is_string()) out[k].push_back(s.get<std::string>());
		}

		void Replace(std::string& s, std::string_view from, const std::string& to)
		{
			for (std::size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size())) s.replace(p, from.size(), to);
		}

		std::string Fill(std::string s, const std::string& title, const std::string& partner)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			const bool f = pc && pc->GetActorBase() && pc->GetActorBase()->IsFemale();
			Replace(s, "{He}", f ? "She" : "He");
			Replace(s, "{His}", f ? "Her" : "His");
			Replace(s, "{he}", f ? "she" : "he");
			Replace(s, "{his}", f ? "her" : "his");
			Replace(s, "{him}", f ? "her" : "him");
			Replace(s, "{man}", f ? "woman" : "man");
			Replace(s, "{lad}", f ? "lass" : "lad");
			Replace(s, "{title}", title);
			Replace(s, "{partner}", partner);
			if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
			return s;
		}

		// a line from the set; lines naming {partner} or {title} only when there is one
		std::optional<std::string> PickLine(const std::map<std::string, Lines>& m, const std::string& key, const std::string& title = {}, const std::string& partner = {})
		{
			auto it = m.find(key);
			if (it == m.end()) return std::nullopt;
			Lines ok;
			for (auto& l : it->second)
				if ((partner.empty() ? l.find("{partner}") == std::string::npos : true) && (title.empty() ? l.find("{title}") == std::string::npos : true)) ok.push_back(l);
			if (ok.empty()) return std::nullopt;
			return Fill(ok[std::uniform_int_distribution<std::size_t>(0, ok.size() - 1)(g_rng)], title, partner);
		}

		std::string NameOf(std::uint32_t id)
		{
			if (!id) return {};
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) return a->GetDisplayFullName() ? a->GetDisplayFullName() : "";
			if (auto n = RE::TESForm::LookupByID<RE::TESNPC>(id)) return n->GetFullName() ? n->GetFullName() : "";
			return {};
		}

		std::string WornTitle(Core& c)
		{
			if (!c.settings.titles || c.state.activeTitle.empty()) return {};
			for (auto& t : c.data.titles)
				if (t.id == c.state.activeTitle) return UI::TitleName(t.name);
			return {};
		}
		std::string WornTone(Core& c)
		{
			for (auto& t : c.data.titles)
				if (t.id == c.state.activeTitle) return t.tone;
			return {};
		}

		bool Quiet()
		{
			auto ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) return true;
			auto pc = RE::PlayerCharacter::GetSingleton();
			return !pc || pc->IsInCombat();
		}

		bool Ready(RE::Actor* a, float dist)
		{
			if (!Engine().settings.remarks || !a || dist > g_near || Quiet()) return false;
			if (g_force) return true;
			const double t = Seconds();
			if (t - g_lastAny < g_every) return false;
			if (auto it = g_lastNpc.find(a->GetFormID()); it != g_lastNpc.end() && t - it->second < g_perNpc) return false;
			return true;
		}

		// relationship story or dark rumour this person knows: whispered
		std::optional<std::string> StoryLine(RE::Actor* a, const Listener& l, double now, float minStrength)
		{
			auto& c = Engine();
			for (auto& s : c.StoriesHeard(l, now)) {
				if (s.strength < minStrength || s.about == l.formId) continue;  // she does not gossip about herself
				if (auto line = PickLine(g_stories, s.act, {}, NameOf(s.about))) return line;
			}
			for (auto& r : AllDarkRumours(l.hold, now)) {
				if (r.strength < minStrength) break;
				if (r.kind == "deed") {  // a deed: only if this person heard that one
					auto it = std::find_if(c.state.deeds.begin(), c.state.deeds.end(), [&](const Deed& d) { return d.id == r.deedId; });
					if (it == c.state.deeds.end() || !c.HasHeard(*it, l, now)) continue;
				}
				if (auto line = PickLine(g_dark, r.kind)) return line;
			}
			(void)a;
			return std::nullopt;
		}
	}

	void Load(const std::string& dataFolder)
	{
		std::ifstream f(dataFolder + "/remarks.json");
		if (!f) { spdlog::info("remarks: no remarks.json"); return; }
		auto j = json::parse(f, nullptr, false);
		if (j.is_discarded()) { spdlog::warn("remarks: remarks.json does not parse"); return; }
		g_near = j.value("near", 700.0f);
		g_every = j.value("every", 9.0f);
		g_perNpc = j.value("perNpc", 240.0f);
		g_passChance = j.value("passChance", 0.45f);
		g_storyChance = j.value("storyChance", 0.55f);
		ReadMap(j, "behavior", g_behavior);
		ReadMap(j, "passing", g_passing);
		ReadMap(j, "title", g_title);
		ReadMap(j, "stories", g_stories);
		ReadMap(j, "dark", g_dark);
		spdlog::info("remarks: {} reaction sets, {} passing, {} title tones, {} stories, {} dark", g_behavior.size(), g_passing.size(), g_title.size(), g_stories.size(), g_dark.size());
	}

	void Show(const std::string& speaker, const std::string& text, bool whisper)
	{
		const std::string line = speaker.empty() ? text : speaker + (whisper ? " (whispering): " : ": ") + text;
		const std::uint32_t seq = ++g_seq;
		const float secs = std::clamp(2.5f + static_cast<float>(text.size()) / 16.0f, 3.0f, 7.0f);
		SKSE::GetTaskInterface()->AddUITask([line] {
			auto ui = RE::UI::GetSingleton();
			auto hud = ui ? ui->GetMenu(RE::HUDMenu::MENU_NAME) : nullptr;
			if (!hud || !hud->uiMovie) return;
			RE::GFxValue arg;
			arg.SetString(line.c_str());
			hud->uiMovie->Invoke("_root.HUDMovieBaseInstance.ShowSubtitle", nullptr, &arg, 1);
		});
		std::thread([seq, secs] {
			std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(secs * 1000)));
			if (seq != g_seq.load()) return;  // a newer line replaced it
			SKSE::GetTaskInterface()->AddUITask([seq] {
				if (seq != g_seq.load()) return;
				auto ui = RE::UI::GetSingleton();
				auto hud = ui ? ui->GetMenu(RE::HUDMenu::MENU_NAME) : nullptr;
				if (hud && hud->uiMovie) hud->uiMovie->Invoke("_root.HUDMovieBaseInstance.HideSubtitle", nullptr, nullptr, 0);
			});
		}).detach();
		spdlog::info("remark: {}", line);
	}

	// game thread, under Lock(): someone starts a reaction (Game.cpp)
	void React(RE::Actor* a, Behavior b, const Judgement& j, const Listener& l, float dist)
	{
		if (!Ready(a, dist)) return;
		g_force = false;
		const double now = Now();
		std::optional<std::string> line;
		bool whisper = false;
		if (b == Behavior::Whisper || b == Behavior::Suspicion || b == Behavior::Mock) {
			line = StoryLine(a, l, now, 0.15f);
			whisper = line.has_value();
		}
		auto& c = Engine();
		const std::string title = WornTitle(c);
		if (!line && !title.empty() && (b == Behavior::Admire || b == Behavior::Bow || b == Behavior::Salute || b == Behavior::Wave || b == Behavior::Kneel) &&
			std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.5f) {
			line = PickLine(g_title, WornTone(c), title);
			if (!line) line = PickLine(g_title, "*", title);
		}
		if (!line) line = PickLine(g_behavior, BehaviorName(b));
		if (!line) return;
		g_lastAny = Seconds();
		g_lastNpc[a->GetFormID()] = g_lastAny;
		Show(a->GetDisplayFullName() ? a->GetDisplayFullName() : "", *line, whisper || b == Behavior::Whisper);
		(void)j;
	}

	// game thread, under Lock(): someone near the player without a reaction (Game.cpp)
	void Passing(RE::Actor* a, const Judgement& j, const Listener& l, float dist)
	{
		if (!Ready(a, dist)) return;
		const bool force = std::exchange(g_force, false);
		if (!force && std::uniform_real_distribution<float>(0, 1)(g_rng) > g_passChance) {
			g_lastNpc[a->GetFormID()] = Seconds();  // asked once: this person stays quiet for a while
			return;
		}
		const double now = Now();
		auto& c = Engine();
		std::optional<std::string> line;
		bool whisper = false;
		if (force || std::uniform_real_distribution<float>(0, 1)(g_rng) < g_storyChance) {
			line = StoryLine(a, l, now, force ? 0.05f : 0.3f);
			whisper = line.has_value();
		}
		const std::string title = WornTitle(c);
		const bool knows = j.familiarity > 2.0f || j.level == Level::Liked || j.level == Level::Admired || j.level == Level::Worshipped;
		if (!line && !title.empty() && knows && j.level != Level::Hated && std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.5f) {
			line = PickLine(g_title, WornTone(c), title);
			if (!line) line = PickLine(g_title, "*", title);
		}
		if (!line) line = PickLine(g_passing, Gestures::LevelKey(j.level));
		g_lastNpc[a->GetFormID()] = Seconds();
		if (!line) return;
		g_lastAny = Seconds();
		Show(a->GetDisplayFullName() ? a->GetDisplayFullName() : "", *line, whisper);
	}

	void Force() { g_force = true; }

	void Clear()
	{
		g_lastNpc.clear();
		g_lastAny = -1000.0;
		++g_seq;
	}
}
