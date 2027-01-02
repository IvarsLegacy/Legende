// Remarks: what people say about the player, shown as a subtitle line on the HUD (Speaker: text) and spoken in the
// speaker's voice where data/voices.json has one.
// Lines come from data/remarks.json. Reactions (Game.cpp) and passers-by call in here; rate limits keep it rare.
// Voiced where a voice exists (data/voices.json): a speaker of a listed voice type also says the line out loud
// (Sound\Legende\Voice\<folder>\<id>.xwm, played at the speaker, quieter with distance). Everyone else: subtitle only.
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>
#include <unordered_set>

using json = nlohmann::json;
using namespace Legende;

namespace LGD::Remarks
{
	namespace
	{
		using Lines = std::vector<std::string>;
		std::map<std::string, Lines> g_behavior, g_passing, g_title, g_stories, g_dark, g_new, g_jarl;
		struct Picked { std::string text, voice; };  // voice: id of the recorded line ("" = none)
		struct VoiceSet
		{
			std::string                                  folder;
			std::vector<RE::FormID>                      types;
			std::unordered_map<std::string, std::string> lines;  // id -> text
			std::unordered_set<std::string>              files;  // ids with a sound file
		};
		std::vector<VoiceSet>               g_voices;
		std::array<RE::BSSoundHandle, 4>    g_sounds{};
		std::size_t                         g_nextSound = 0;
		float  g_near = 400.0f, g_every = 9.0f, g_perNpc = 240.0f, g_passChance = 0.45f, g_storyChance = 0.55f;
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

		bool PlayerFemale()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			return pc && pc->GetActorBase() && pc->GetActorBase()->IsFemale();
		}

		bool NamesPlayer(const std::string& l)
		{
			for (auto k : { "{he}", "{his}", "{him}", "{He}", "{His}", "{man}", "{lad}" })
				if (l.find(k) != std::string::npos) return true;
			return false;
		}

		std::string Fill(std::string s, const std::string& title, const std::string& partner)
		{
			const bool f = PlayerFemale();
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

		bool DragonTalk(const std::string& l)
		{
			std::string s = l;
			std::ranges::transform(s, s.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
			for (auto w : { "dragon", "dovah", "alduin", "thu'um", "greybeard", "miraak" })
				if (s.find(w) != std::string::npos) return true;
			return false;
		}

		// a line from the set; lines naming {partner} or {title} only when there is one. The voice id is the line's place
		// in remarks.json (tools/voices/male_eventoned.py names the recordings the same way); names said at runtime have none.
		std::optional<Picked> PickLine(const char* group, const std::map<std::string, Lines>& m, const std::string& key, const std::string& title = {},
			const std::string& partner = {})
		{
			auto it = m.find(key);
			if (it == m.end()) return std::nullopt;
			std::vector<std::size_t> ok;
			for (std::size_t i = 0; i < it->second.size(); ++i) {
				auto& l = it->second[i];
				if (!Engine().settings.dragonTalk && DragonTalk(l)) continue;  // 1.3.4: "Heard he slew another dragon." (Alternate Start)
				if ((partner.empty() ? l.find("{partner}") == std::string::npos : true) && (title.empty() ? l.find("{title}") == std::string::npos : true)) ok.push_back(i);
			}
			if (ok.empty()) return std::nullopt;
			const std::size_t i = ok[std::uniform_int_distribution<std::size_t>(0, ok.size() - 1)(g_rng)];
			const std::string& l = it->second[i];
			Picked p{ Fill(l, title, partner), {} };
			if (l.find("{title}") == std::string::npos && l.find("{partner}") == std::string::npos) {
				std::string k = key;
				std::erase(k, ' ');
				p.voice = std::format("{}_{}_{}", group, k, i + 1);
				if (NamesPlayer(l)) p.voice += PlayerFemale() ? "_f" : "_m";
			}
			return p;
		}

		const VoiceSet* VoiceOf(RE::Actor* a)
		{
			auto base = a ? a->GetActorBase() : nullptr;
			auto vt = base ? base->voiceType : nullptr;
			if (!vt) return nullptr;
			for (auto& v : g_voices)
				if (std::ranges::find(v.types, vt->GetFormID()) != v.types.end()) return &v;
			return nullptr;
		}

		// a recorded greeting of the worn title (titlegreet_<id>_<n>[_m|_f]), for speakers with a voice
		std::optional<Picked> TitleGreet(RE::Actor* a, Core& c)
		{
			auto v = VoiceOf(a);
			if (!v || !c.settings.titles || c.state.activeTitle.empty()) return std::nullopt;
			for (auto& t : c.data.titles)
				if (t.id == c.state.activeTitle && t.dragon && !c.settings.dragonTalk) return std::nullopt;  // 1.3.4: no "Hail, Dragonborn!"
			const int n = std::uniform_int_distribution<int>(1, 2)(g_rng);
			for (auto id : { std::format("titlegreet_{}_{}_{}", c.state.activeTitle, n, PlayerFemale() ? "f" : "m"), std::format("titlegreet_{}_{}", c.state.activeTitle, n) })
				if (auto it = v->lines.find(id); it != v->lines.end() && v->files.contains(id)) return Picked{ it->second, id };
			return std::nullopt;
		}

		float VolumeAt(float dist)
		{
			constexpr float kFull = 150.0f;  // vanilla greeting distance
			if (dist <= kFull) return 1.0f;
			return 1.0f - 0.8f * std::min(1.0f, (dist - kFull) / std::max(1.0f, g_near - kFull));
		}

		void Speak(RE::Actor* a, const std::string& id, float dist, bool whisper)
		{
			auto v = VoiceOf(a);
			auto am = RE::BSAudioManager::GetSingleton();
			if (!v || id.empty() || !v->files.contains(id) || !am) return;
			auto& h = g_sounds[g_nextSound++ % g_sounds.size()];
			if (h.IsValid()) h.Stop();
			RE::BSResource::ID rid;
			const std::string path = std::format("Sound\\Legende\\Voice\\{}\\{}.xwm", v->folder, id);
			rid.GenerateFromPath(path.c_str());
			am->GetSoundHandleByFile(h, rid, 26u, 1u);  // = BuildSoundDataFromFile (66402, 67664); flags and priority as Delicious' voices
			if (!h.IsValid()) { spdlog::warn("remarks: sound {} could not be built", path); return; }
			// the engine's 3D falloff is hardly audible for these sounds (Delicious, 11.12.): set the volume by distance.
			// 1.2.1 (Nexus 25.12., "NPCs talk to me from meters away"): full only up to greeting distance, then down to
			// a fifth at the edge (near, 400 units); before it was 700 units and never under a third.
			// 1.2.1 (Nexus 25.12., "the whispered gossip is louder than people talking in the room"): our lines are mastered
			// 1.5 to 3 LU louder than Bethesda's (measured), so 0.7 overall; a whisper is half of that; the player's setting on top
			float vol = VolumeAt(dist) * 0.7f * (whisper ? 0.5f : 1.0f) * std::clamp(Engine().settings.remarkVolume, 0.0f, 1.0f);
			if (vol < 0.01f) return;
			h.SetVolume(vol);
			if (auto n = a->Get3D()) h.SetObjectToFollow(n);
			h.Play();
			spdlog::info("remarks: {} says {} (volume {:.2f}, distance {:.0f})", a->GetDisplayFullName() ? a->GetDisplayFullName() : "?", id, vol, dist);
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
				if (t.id == c.state.activeTitle) return t.dragon && !c.settings.dragonTalk ? std::string() : UI::TitleName(t.name);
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
		std::optional<Picked> StoryLine(RE::Actor* a, const Listener& l, double now, float minStrength)
		{
			auto& c = Engine();
			// 1.3.3 (Nexus 30.12., "the npc I had an OStim scene with tells the whole town"): a lover keeps the bedroom stories
			// to themselves - they were there, it is not gossip to them
			const bool lover = FormerLover(l.formId);
			for (auto& s : c.StoriesHeard(l, now)) {
				if (s.strength < minStrength || s.about == l.formId) continue;  // she does not gossip about herself
				if (lover && (s.act == "affair_married" || s.act == "affair_discovered" || s.act == "infidelity" || s.act == "public_indecency")) continue;
				if (auto line = PickLine("stories", g_stories, s.act, {}, NameOf(s.about))) return line;
			}
			for (auto& r : AllDarkRumours(l.hold, now)) {
				if (r.strength < minStrength) break;
				if (r.kind == "deed") {  // a deed: only if this person heard that one
					auto it = std::find_if(c.state.deeds.begin(), c.state.deeds.end(), [&](const Deed& d) { return d.id == r.deedId; });
					if (it == c.state.deeds.end() || !c.HasHeard(*it, l, now)) continue;
				}
				if (auto line = PickLine("dark", g_dark, r.kind)) return line;
			}
			(void)a;
			return std::nullopt;
		}
	}

	// test (1.3.4, dragon talk): caller holds Lock()
	int DebugDragon(const std::string& what, RE::Actor* a)
	{
		auto& c = Engine();
		if (what == "worn") return WornTitle(c).empty() ? 0 : 1;
		if (what == "greet") {
			if (a) return TitleGreet(a, c) ? 1 : 0;
			int voiced = 0, n = 0;  // every person loaded nearby with a recorded voice
			if (auto pl = RE::ProcessLists::GetSingleton())
				for (auto& h : pl->highActorHandles)
					if (auto x = h.get(); x && VoiceOf(x.get())) {
						++voiced;
						for (int k = 0; k < 4; ++k) n += TitleGreet(x.get(), c) ? 1 : 0;
					}
			spdlog::info("dragon test: {} voiced people nearby, {} title greetings", voiced, n);
			return voiced ? n : -1;
		}
		if (what == "everyday") {
			int n = 0;
			for (int i = 0; i < 300; ++i)
				if (auto l = PickLine("new", g_new, "everyday"); l && DragonTalk(l->text)) ++n;
			return n;
		}
		return -1;
	}

	void Load(const std::string& dataFolder)
	{
		std::ifstream f(dataFolder + "/remarks.json");
		if (!f) { spdlog::info("remarks: no remarks.json"); return; }
		auto j = json::parse(f, nullptr, false);
		if (j.is_discarded()) { spdlog::warn("remarks: remarks.json does not parse"); return; }
		g_near = j.value("near", 400.0f);
		g_every = j.value("every", 9.0f);
		g_perNpc = j.value("perNpc", 240.0f);
		g_passChance = j.value("passChance", 0.45f);
		g_storyChance = j.value("storyChance", 0.55f);
		ReadMap(j, "behavior", g_behavior);
		ReadMap(j, "passing", g_passing);
		ReadMap(j, "title", g_title);
		ReadMap(j, "stories", g_stories);
		ReadMap(j, "dark", g_dark);
		ReadMap(j, "new", g_new);
		ReadMap(j, "jarl", g_jarl);  // Realmforge: people of a hold the player rules
		spdlog::info("remarks: {} reaction sets, {} passing, {} title tones, {} stories, {} dark", g_behavior.size(), g_passing.size(), g_title.size(), g_stories.size(), g_dark.size());
		// recorded lines: data/voices.json names them, Data\Sound\Legende\Voice\<folder> holds the files
		g_voices.clear();
		std::ifstream vf(dataFolder + "/voices.json");
		auto vj = vf ? json::parse(vf, nullptr, false) : json();
		if (vj.is_object() && vj.contains("voices") && vj["voices"].is_array())
			for (auto& e : vj["voices"]) {
				VoiceSet v;
				v.folder = e.value("folder", std::string());
				for (auto& s : e.value("voiceTypes", json::array()))
					if (s.is_string()) v.types.push_back(static_cast<RE::FormID>(std::stoul(s.get<std::string>(), nullptr, 16)));
				if (e.contains("lines") && e["lines"].is_object())
					for (auto& [id, txt] : e["lines"].items())
						if (txt.is_string()) v.lines[id] = txt.get<std::string>();
				std::error_code ec;
				for (auto& fe : std::filesystem::directory_iterator(std::filesystem::path("Data/Sound/Legende/Voice") / v.folder, ec))
					if (fe.path().extension() == ".xwm") v.files.insert(fe.path().stem().string());
				spdlog::info("remarks: voice {} - {} lines, {} sound files", v.folder, v.lines.size(), v.files.size());
				if (!v.folder.empty()) g_voices.push_back(std::move(v));
			}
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
		std::optional<Picked> line;
		bool whisper = false;
		if (b == Behavior::Whisper || b == Behavior::Suspicion || b == Behavior::Mock) {
			line = StoryLine(a, l, now, 0.15f);
			whisper = line.has_value();
		}
		auto& c = Engine();
		const bool greets = b == Behavior::Admire || b == Behavior::Bow || b == Behavior::Salute || b == Behavior::Wave || b == Behavior::Kneel;
		if (!line && greets && Realm::PlayerRules(l.hold) && std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.6f)
			line = PickLine("jarl", g_jarl, "all");  // Realmforge: you rule this hold
		const std::string title = WornTitle(c);
		if (!line && !title.empty() && (b == Behavior::Admire || b == Behavior::Bow || b == Behavior::Salute || b == Behavior::Wave || b == Behavior::Kneel) &&
			std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.5f) {
			line = TitleGreet(a, c);
			if (!line) line = PickLine("title", g_title, WornTone(c), title);
			if (!line) line = PickLine("title", g_title, "*", title);
		}
		if (!line) line = PickLine("behavior", g_behavior, BehaviorName(b));
		if (!line) return;
		g_lastAny = Seconds();
		g_lastNpc[a->GetFormID()] = g_lastAny;
		Show(a->GetDisplayFullName() ? a->GetDisplayFullName() : "", line->text, whisper || b == Behavior::Whisper);
		Speak(a, line->voice, dist, whisper || b == Behavior::Whisper);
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
		std::optional<Picked> line;
		bool whisper = false;
		if (force || std::uniform_real_distribution<float>(0, 1)(g_rng) < g_storyChance) {
			line = StoryLine(a, l, now, force ? 0.05f : 0.3f);
			whisper = line.has_value();
		}
		if (!line && j.level != Level::Hated && Realm::PlayerRules(l.hold) && std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.5f)
			line = PickLine("jarl", g_jarl, "all");  // Realmforge: you rule this hold
		const std::string title = WornTitle(c);
		const bool knows = j.familiarity > 2.0f || j.level == Level::Liked || j.level == Level::Admired || j.level == Level::Worshipped;
		if (!line && !title.empty() && knows && j.level != Level::Hated && std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.5f) {
			line = TitleGreet(a, c);
			if (!line) line = PickLine("title", g_title, WornTone(c), title);
			if (!line) line = PickLine("title", g_title, "*", title);
		}
		// what the player has done lately: property, contracts, the masked outlaw (remarks.json "new")
		if (!line && knows && j.level != Level::Hated && std::uniform_real_distribution<float>(0, 1)(g_rng) < 0.3f) {
			std::vector<std::string> keys;
			if (Estates::OwnedIn(Hold::All) > 0) keys.emplace_back("property");
			if (c.Stat("contracts_done") > 0) keys.emplace_back("contract");
			if (c.Stat("act:outlaw_unmasked") > 0) keys.emplace_back("outlaw");
			if (c.Stat("ag_rank") >= 4 && Integr::On("AdventurersGuild")) keys.emplace_back("guild");  // 1.3.3: Adventurers Guild rank B or higher
			if (c.Stat("isekai_rank") >= 4 && Integr::On("IsekaiHero")) keys.emplace_back("isekai");  // 1.3.4: Isekai Hero System Rank B or higher
			keys.emplace_back("everyday");
			line = PickLine("new", g_new, keys[std::uniform_int_distribution<std::size_t>(0, keys.size() - 1)(g_rng)]);
		}
		if (!line) line = PickLine("passing", g_passing, Gestures::LevelKey(j.level));
		g_lastNpc[a->GetFormID()] = Seconds();
		if (!line) return;
		g_lastAny = Seconds();
		Show(a->GetDisplayFullName() ? a->GetDisplayFullName() : "", line->text, whisper);
		Speak(a, line->voice, dist, whisper);
	}

	void Force() { g_force = true; }

	void DebugSay(RE::Actor* a, float dist, bool whisper)
	{
		if (!a) return;
		if (dist > g_near) { spdlog::info("remarks test: too far ({:.0f} > {:.0f}), nobody speaks", dist, g_near); return; }
		auto line = PickLine("passing", g_passing, "Liked");
		if (!line) { spdlog::info("remarks test: no line"); return; }
		if (!VoiceOf(a)) { spdlog::info("remarks test: {} has no Legende voice", a->GetDisplayFullName() ? a->GetDisplayFullName() : "?"); return; }
		Speak(a, line->voice, dist, whisper);
	}

	void Clear()
	{
		g_lastNpc.clear();
		g_lastAny = -1000.0;
		++g_seq;
	}
}
