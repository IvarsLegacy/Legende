// Legende - ETHOS takeover, DLL side (from ETHOS 1.2.0, C:\SkyrimMods\projects\ETHOS\src):
//  - theft monitor (events/theftmonitor.cpp): stolen items per kind, a theft counts when that number goes up
//  - own kill rules from INI files (alignment/alignmentini.cpp): [RaceRules] [KeywordRules] [FactionRules]
//  - gold rewards for kills (reward/rewardsystem.cpp)
//  - overlay textures per body part (overlay/overlaytextures.cpp, Overlays.ini)
//  - applying the transformation through Papyrus LGD_Overlays (overlay/overlaysystem.cpp)
//  - engine statistics (Game.QueryStat) that Skyrim Reputation's crime rules use, pushed by Papyrus
#include "Plugin.h"

#include <atomic>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace LGD::Ethos
{
	using namespace Legende;

	namespace
	{
		RE::TESGlobal* G(RE::FormID local)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESGlobal>(local, kEsp) : nullptr;
		}
		bool GOn(RE::FormID local) { auto g = G(local); return !g || g->value != 0.0f; }

		std::string LowerS(std::string s)
		{
			std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}
		std::string Trim(std::string s)
		{
			auto sp = [](unsigned char c) { return std::isspace(c) != 0; };
			while (!s.empty() && sp(s.front())) s.erase(s.begin());
			while (!s.empty() && sp(s.back())) s.pop_back();
			return s;
		}

		// ---------------------------------------------------------------- theft monitor
		std::mutex                                   g_theftLock;
		std::unordered_map<RE::FormID, std::int32_t> g_stolen;  // base object -> stolen items carried

		bool IsStolen(RE::ExtraDataList* x, RE::PlayerCharacter* pc)
		{
			if (!x || !x->HasType(RE::ExtraDataType::kOwnership)) return false;
			auto owner = x->GetOwner();
			if (!owner || owner == pc || owner == pc->GetActorBase()) return false;
			if (auto f = owner->As<RE::TESFaction>(); f && pc->IsInFaction(f)) return false;
			return true;
		}

		std::int32_t CountStolenOf(RE::PlayerCharacter* pc, RE::FormID base)
		{
			auto changes = pc->GetInventoryChanges();
			if (!changes || !changes->entryList) return 0;
			std::int32_t total = 0;
			for (auto& e : *changes->entryList) {
				if (!e || !e->object || !e->extraLists) continue;
				if (base != 0 && e->object->GetFormID() != base) continue;
				for (auto& x : *e->extraLists) {
					if (!IsStolen(x, pc)) continue;
					auto n = x->GetCount();
					total += n > 0 ? n : 1;
				}
			}
			return total;
		}

		// 1.3.0 (Nexus 28.12., "a stolen item stored in my own chest costs Moral again every time I take it out, down to -500"):
		// the monitor only compared the stolen count in the player's inventory, so putting an item away and taking it back
		// looked like a new theft. Now a gain only counts when taking it is a theft in the game's own eyes.
		bool ForeignOwner(RE::TESForm* owner, RE::PlayerCharacter* pc)
		{
			if (!owner || owner == pc || owner == pc->GetActorBase()) return false;
			if (auto f = owner->As<RE::TESFaction>(); f && pc->IsInFaction(f)) return false;
			return true;
		}
		std::unordered_map<RE::FormID, std::int32_t> g_dropped;  // base object -> stolen items the player dropped this session

		// Was this gain a theft? Pickpocketing, or taking from a container that belongs to someone else (ContainerMenu
		// "steal" mode, or the container's own owner when another mod such as QuickLoot moves the item without the menu).
		// Taking back from your own or an unowned chest, a follower, a merchant (BarterMenu) or a script is not.
		bool GainIsTheft(std::uint32_t from, RE::PlayerCharacter* pc)
		{
			if (from == 0) return true;  // from the world: dropped items are settled by g_dropped
			auto src = RE::TESForm::LookupByID<RE::TESObjectREFR>(from);
			if (!src) return false;
			auto ui = RE::UI::GetSingleton();
			const bool menu = ui && ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME);
			const auto mode = menu ? RE::ContainerMenu::GetContainerMode() : RE::ContainerMenu::ContainerMode::kLoot;
			if (src->As<RE::Actor>()) return menu && mode == RE::ContainerMenu::ContainerMode::kPickpocket;
			if (menu && mode == RE::ContainerMenu::ContainerMode::kSteal) return true;
			if (menu || (ui && ui->IsMenuOpen(RE::BarterMenu::MENU_NAME))) return false;
			auto owner = src->GetOwner();
			if (!owner) if (auto cell = src->GetParentCell()) owner = cell->GetOwner();
			return ForeignOwner(owner, pc);
		}

		struct TheftSink : RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* ev, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!ev || ev->baseObj == 0) return RE::BSEventNotifyControl::kContinue;
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (!pc) return RE::BSEventNotifyControl::kContinue;
				const bool gained = ev->newContainer == pc->GetFormID(), lost = ev->oldContainer == pc->GetFormID();
				if (!gained && !lost) return RE::BSEventNotifyControl::kContinue;
				try {
					const auto now = CountStolenOf(pc, ev->baseObj);
					std::int32_t added = 0;
					{
						std::scoped_lock l(g_theftLock);
						auto& known = g_stolen[ev->baseObj];
						if (gained && now > known) added = now - known;
						if (lost && ev->newContainer == 0 && now < known) g_dropped[ev->baseObj] += known - now;
						known = now;
						if (added > 0 && ev->oldContainer == 0) {  // picking a dropped stolen item back up is not a new theft
							auto it = g_dropped.find(ev->baseObj);
							if (it != g_dropped.end()) {
								const auto back = (std::min)(added, it->second);
								added -= back;
								if ((it->second -= back) <= 0) g_dropped.erase(it);
							}
						}
					}
					if (added > 0 && !GainIsTheft(ev->oldContainer, pc)) {
						spdlog::info("theft monitor: {} stolen x{} taken back from {:08X}, not a new theft", ev->baseObj, added, ev->oldContainer);
						added = 0;
					}
					if (added <= 0) return RE::BSEventNotifyControl::kContinue;
					auto w = Witnesses(pc);
					std::scoped_lock l(Lock());
					if (!Engine().settings.moral) return RE::BSEventNotifyControl::kContinue;
					auto before = Engine().Moral();
					Engine().RecordTheft(added, Now(), HoldOfRef(pc), w);
					auto after = Engine().Moral();
					auto item = RE::TESForm::LookupByID(ev->baseObj);
					spdlog::info("theft: {} x{} (witnesses {}), moral {:.0f}", item ? item->GetName() : "?", added, w.size(), after);
					if (std::fabs(after - before) >= 1.0f) Notify(TrF("Moral {:+.0f}", after - before));
				} catch (const std::exception& e) { spdlog::error("theft sink: {}", e.what()); }
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_theft;

		// ---------------------------------------------------------------- INI kill rules
		struct IniRule { int kind; RE::TESForm* form; int points; };  // 1 race, 2 keyword, 3 faction
		std::vector<IniRule> g_rules;

		void LoadRuleFile(const std::filesystem::path& p)
		{
			std::ifstream f(p);
			std::string line;
			int section = 0, n = 0;
			while (std::getline(f, line)) {
				line = Trim(line);
				if (line.empty() || line[0] == '#' || line[0] == ';') continue;
				if (line == "[RaceRules]") { section = 1; continue; }
				if (line == "[KeywordRules]") { section = 2; continue; }
				if (line == "[FactionRules]") { section = 3; continue; }
				auto eq = line.find('=');
				if (!section || eq == std::string::npos) continue;
				auto id = Trim(line.substr(0, eq));
				int pts = 0;
				try { pts = std::stoi(Trim(line.substr(eq + 1))); } catch (...) { spdlog::warn("{}: bad value in '{}'", p.filename().string(), line); continue; }
				// forms.json first (factions/keywords keep no editor id at runtime), then the engine's editor id table
				auto form = Form(id);
				if (!form) form = RE::TESForm::LookupByEditorID(id);
				const bool ok = form && ((section == 1 && form->Is(RE::FormType::Race)) || (section == 2 && form->Is(RE::FormType::Keyword)) || (section == 3 && form->Is(RE::FormType::Faction)));
				if (!ok) { spdlog::warn("{}: '{}' not found or wrong type", p.filename().string(), id); continue; }
				g_rules.push_back({ section, form, pts });
				++n;
			}
			spdlog::info("kill rules {}: {} entries", p.string(), n);
		}

		void LoadRules()
		{
			g_rules.clear();
			for (auto dir : { "Data/SKSE/Plugins/Legende/Alignment/", "Data/SKSE/Plugins/ETHOS/Alignment/" }) {
				std::error_code ec;
				if (!std::filesystem::exists(dir, ec)) continue;
				std::vector<std::filesystem::path> files;
				for (auto& e : std::filesystem::directory_iterator(dir, ec))
					if (e.is_regular_file() && LowerS(e.path().extension().string()) == ".ini") files.push_back(e.path());
				std::ranges::sort(files);
				for (auto& p : files) LoadRuleFile(p);
			}
		}

		bool HasKeywordAnyLevel(RE::Actor* a, RE::BGSKeyword* k)
		{
			if (a->HasKeyword(k)) return true;
			auto base = a->GetActorBase();
			if (base && base->HasKeyword(k)) return true;
			auto race = base ? base->GetRace() : nullptr;
			return race && race->HasKeyword(k);
		}

		// ---------------------------------------------------------------- overlay textures (Overlays.ini)
		constexpr const char* kRegions[4] = { "Face", "Body", "Hands", "Feet" };
		constexpr const char* kDefaultGood = "textures\\Legende\\overlays\\symbol.dds";
		constexpr const char* kDefaultEvil = "textures\\Legende\\overlays\\vains.dds";
		std::array<std::string, 4> g_texGood, g_texEvil;
		bool                       g_texLoaded = false;

		std::string Normalize(std::string p)
		{
			std::ranges::replace(p, '/', '\\');
			p = Trim(p);
			while (!p.empty() && p.front() == '\\') p.erase(p.begin());
			if (LowerS(p).rfind("data\\", 0) == 0) p.erase(0, 5);
			return p;
		}
		bool Exists(const std::string& rel)
		{
			RE::BSResourceNiBinaryStream s(rel);
			return s.good();
		}
		std::string Resolve(const std::string& entry)
		{
			if (entry.empty()) return {};
			auto p = Normalize(entry);
			if (LowerS(p).rfind("textures\\", 0) == 0) return Exists(p) ? p : std::string{};
			return Exists("textures\\" + p) ? "textures\\" + p : std::string{};
		}

		void LoadTextures()
		{
			std::string ini = "Data/SKSE/Plugins/Legende/Overlays.ini";
			if (!std::filesystem::exists(ini)) ini = "Data/SKSE/Plugins/ETHOS/Overlays.ini";
			const auto full = std::filesystem::absolute(ini).string();
			for (int side = 0; side < 2; ++side) {
				const bool good = side == 0;
				auto& out = good ? g_texGood : g_texEvil;
				for (int i = 0; i < 4; ++i) {
					char buf[512]{};
					GetPrivateProfileStringA(good ? "Good" : "Evil", kRegions[i], "", buf, sizeof(buf), full.c_str());
					auto chosen = Resolve(buf);
					if (buf[0] && chosen.empty()) spdlog::warn("Overlays.ini [{}] {} = '{}' not found, using default", good ? "Good" : "Evil", kRegions[i], buf);
					if (chosen.empty()) {
						auto autoTex = std::string("textures\\Legende\\overlays\\") + (good ? "good_" : "evil_") + LowerS(kRegions[i]) + ".dds";
						if (Exists(autoTex)) chosen = autoTex;
					}
					if (chosen.empty()) chosen = good ? kDefaultGood : kDefaultEvil;
					out[i] = chosen;
				}
			}
			g_texLoaded = true;
			spdlog::info("overlay textures loaded from {}", ini);
		}

		// ---------------------------------------------------------------- engine stats, look, settings
		GameStatsT g_game;
		float      g_lastLookMoral = 99999.0f;
		bool       g_lastLookOutcast = false;
		bool       g_iniRewards = true, g_statsWasOn = true;
		bool       g_ethosInstalled = false;
	}

	GameStatsT& GameStats() { return g_game; }

	std::string OverlayTexture(const std::string& region, bool good)
	{
		int i = -1;
		for (int k = 0; k < 4; ++k)
			if (LowerS(region) == LowerS(kRegions[k])) i = k;
		if (!g_texLoaded || i < 0) return good ? kDefaultGood : kDefaultEvil;
		return good ? g_texGood[i] : g_texEvil[i];
	}

	bool IsOverlayTexture(const std::string& tex)
	{
		if (tex.empty()) return false;
		auto t = LowerS(Normalize(tex));
		if (t == LowerS(kDefaultGood) || t == LowerS(kDefaultEvil)) return true;
		for (int i = 0; i < 4; ++i)
			if (t == LowerS(g_texGood[i]) || t == LowerS(g_texEvil[i])) return true;
		return false;
	}

	float IniRulePoints(RE::Actor* victim)
	{
		if (!victim) return 0;
		auto base = victim->GetActorBase();
		float pts = 0;
		for (auto& r : g_rules) {
			if (!r.form) continue;  // a rule whose form is missing (plugin removed) must never reach the engine as null
			if (r.kind == 1 && base && base->GetRace() == r.form) pts += r.points;
			else if (r.kind == 2) { if (auto k = r.form->As<RE::BGSKeyword>(); k && HasKeywordAnyLevel(victim, k)) pts += r.points; }
			else if (r.kind == 3) { if (auto f = r.form->As<RE::TESFaction>(); f && victim->IsInFaction(f)) pts += r.points; }
		}
		return pts;
	}

	// MCM / menu switches in Legende.esp next to the INI modules (INI = is the module there at all, global = on/off in game)
	void SyncSettings()
	{
		auto& s = Engine().settings;
		s.rewards = g_iniRewards && GOn(kGRewards);
		const bool stats = GOn(kGStatistics);
		if (g_statsWasOn && !stats) {
			Engine().ResetEthosStats();  // ETHOS: switching statistics off clears them
			spdlog::info("statistics switched off -> cleared");
		}
		g_statsWasOn = stats;
		s.statistics = stats;
	}

	void AfterKill(bool guard, float moralDelta)
	{
		int kind = guard ? 2 : moralDelta > 0 ? 0 : moralDelta < 0 ? 1 : -1;
		if (kind < 0) return;
		int gold = Engine().KillReward(kind);
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F);
		if (gold <= 0 || !pc || !coin) return;
		pc->AddObjectToContainer(coin, nullptr, gold, nullptr);
		spdlog::info("kill reward {} gold", gold);
	}

	// ETHOS OverlaySystem: Papyrus does the whole look (overlays, eyes, aura, halo/horns, outcast factions) in one Apply
	// One LGD_Overlays.Apply at a time: many deeds in a row (moral moves by every point) used to start several Apply stacks
	// that rewrote the same NiOverride nodes on the player at once (crashes 19.12. evening, 0xC0000409 while deeds came
	// in quickly). A change during a running Apply is caught up once it has finished, with the newest value.
	namespace
	{
		std::atomic<bool> g_applyBusy{ false }, g_applyAgain{ false };
		struct ApplyDone : RE::BSScript::IStackCallbackFunctor
		{
			void operator()(RE::BSScript::Variable) override
			{
				g_applyBusy = false;
				if (g_applyAgain.exchange(false)) ApplyLook();
			}
			void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
		};
	}

	void ApplyLook()
	{
		if (g_applyBusy.exchange(true)) { g_applyAgain = true; return; }
		{
			std::scoped_lock l(Lock());
			g_lastLookMoral = Engine().Moral();
			g_lastLookOutcast = Engine().state.outcast;
		}
		SKSE::GetTaskInterface()->AddTask([] {
			auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			if (!vm) { g_applyBusy = false; return; }
			RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new ApplyDone());
			auto args = RE::MakeFunctionArguments();
			if (!vm->DispatchStaticCall(RE::BSFixedString("LGD_Overlays"), RE::BSFixedString("Apply"), args, cb)) g_applyBusy = false;
			delete args;  // the VM copies the arguments onto the new stack
		});
	}

	void SetMoral(float v)
	{
		std::scoped_lock l(Lock());
		auto& c = Engine();
		c.state.ethos = std::clamp(v, -500.0f, 500.0f) - c.TotalAxes().MoralScore() * c.settings.axisToMoral;
		c.UpdateOutcast();
	}

	void Tick(std::uint64_t tick)
	{
		bool apply = false;
		{
			std::scoped_lock l(Lock());
			SyncSettings();
			Engine().UpdateOutcast();
			apply = std::fabs(Engine().Moral() - g_lastLookMoral) >= 1.0f || Engine().state.outcast != g_lastLookOutcast;
		}
		if (apply) ApplyLook();
		(void)tick;  // the 30 s QueryStat pull lives in Events.cpp Housekeeping
	}

	void OnGameStart()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		{
			std::scoped_lock l(g_theftLock);
			g_stolen.clear();
			g_dropped.clear();
			int kinds = 0;
			if (auto changes = pc ? pc->GetInventoryChanges() : nullptr; changes && changes->entryList)
				for (auto& e : *changes->entryList) {
					if (!e || !e->object) continue;
					if (auto n = CountStolenOf(pc, e->object->GetFormID()); n > 0) { g_stolen[e->object->GetFormID()] = n; ++kinds; }
				}
			spdlog::info("theft monitor: stolen item kinds carried {}", kinds);
		}
		g_game = {};
		g_lastLookMoral = 99999.0f;  // the next update re-applies the look (the first one runs 5 s after loading, Events.cpp)
		{
			std::scoped_lock l(Lock());
			g_statsWasOn = GOn(kGStatistics);
		}
		SendEvent("LGD_PullStats", 0, nullptr);
		if (g_ethosInstalled && Integr::Enabled("ETHOS")) Notify("Legende: ETHOS is installed. Legende has its own morality system, so please disable ETHOS, or morality counts twice.");
	}

	// Halo and horns are armor pieces: undressing (OStim, SexLab) would take them off and they would pop back later.
	// Both mods skip items with their "no strip" keyword - added here at runtime, so neither becomes a master of Legende.esp.
	void KeepOverlaysOnUndress()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh) return;
		const std::pair<const char*, RE::FormID> keys[] = { { "OStim.esp", 0x000DB1 }, { "SexLab.esm", 0x02F16E } };  // OStimNoStrip, SexLabNoStrip
		for (RE::FormID id : { RE::FormID(0x850), RE::FormID(0x854) }) {  // horns, halo (ETHOS 0x810 / 0x814 + 0x40)
			auto armor = dh->LookupForm<RE::TESObjectARMO>(id, kEsp);
			if (!armor) continue;
			for (auto& [plugin, kid] : keys) {
				if (!dh->LookupModByName(plugin)) continue;
				auto kw = dh->LookupForm<RE::BGSKeyword>(kid, plugin);
				if (kw && !armor->HasKeyword(kw)) armor->AddKeyword(kw);
				if (kw) spdlog::info("{} kept on when undressing ({})", armor->GetName(), kw->GetFormEditorID());
			}
		}
	}

	void Init()
	{
		KeepOverlaysOnUndress();
		{
			std::scoped_lock l(Lock());
			g_iniRewards = Engine().settings.rewards;
		}
		LoadRules();
		LoadTextures();
		if (auto src = RE::ScriptEventSourceHolder::GetSingleton()) src->AddEventSink<RE::TESContainerChangedEvent>(&g_theft);
		auto dh = RE::TESDataHandler::GetSingleton();
		g_ethosInstalled = PluginLoaded(dh, "ETHOS.esp") || std::filesystem::exists("Data/SKSE/Plugins/ETHOS.dll");
		if (g_ethosInstalled) spdlog::warn("ETHOS is installed next to Legende - moral would be counted twice");
		RegisterMenu();
		spdlog::info("Morality ready ({} kill rules from INI)", g_rules.size());
	}
}
