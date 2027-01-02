// Legende - game adapter: forms, holds, listeners, witnesses, quest queries, settings, data, NPC updates
#include "Plugin.h"

#include <SimpleIni.h>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>

namespace LGD
{
	using namespace Legende;

	namespace
	{
		Legende::Core                                       g_core;
		std::unordered_map<std::string, RE::TESForm*>       g_forms;
		std::unordered_map<RE::FormID, std::set<std::uint16_t>> g_stages;
		std::unordered_map<RE::FormID, Personal>            g_personal;
		std::array<RE::FormID, kHolds>                      g_holdLoc{};

		struct Reaction { double since = -1, last = -1; Behavior b = Behavior::None; };
		std::unordered_map<RE::FormID, Reaction>            g_react;
		std::unordered_map<RE::FormID, Listener>            g_listeners;  // role, factions, personality: read once per actor, not every update

		const std::string kDir = "Data/SKSE/Plugins/Legende/";

		RE::TESForm* LookupHex(const std::string& plugin, const std::string& hex)
		{
			if (plugin.empty() || hex.empty()) return nullptr;
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm(static_cast<RE::FormID>(std::stoul(hex, nullptr, 16)), plugin) : nullptr;
		}
		RE::TESFaction* EspFaction(RE::FormID local)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESFaction>(local, kEsp) : nullptr;
		}
		RE::TESGlobal* EspGlobal(RE::FormID local)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESGlobal>(local, kEsp) : nullptr;
		}
	}

	std::recursive_mutex& Lock() { static std::recursive_mutex m; return m; }
	Legende::Core& Engine() { return g_core; }
	double Now() { auto c = RE::Calendar::GetSingleton(); return c ? c->GetDaysPassed() : 0.0; }
	std::unordered_map<RE::FormID, Personal>& PersonalCache() { return g_personal; }

	RE::TESForm* Form(const std::string& e)
	{
		auto it = g_forms.find(e);
		return it == g_forms.end() ? nullptr : it->second;
	}

	// SKSE mod event to Papyrus (same pattern as Heartbound SendEvent)
	void SendEvent(const char* name, float num, RE::TESForm* sender)
	{
		auto src = SKSE::GetModCallbackEventSource();
		if (!src) return;
		const std::string n = name;
		SKSE::GetTaskInterface()->AddTask([n, num, sender, src] {
			SKSE::ModCallbackEvent ev{ n.c_str(), "", num, sender };
			src->SendEvent(&ev);
		});
	}

	bool g_ignoreDeaths = false;

	void Notify(const std::string& text)
	{
		if (!g_core.settings.notifications || text.empty()) return;
		// the vanilla notification queue (same path as Debug.Notification), never a direct HUD message
		using Fn = void(const char*, const char*, bool);
		static REL::Relocation<Fn> debugNotification{ RELOCATION_ID(52050, 52933) };  // DebugNotification (SE, AE)
		debugNotification(Tr(text.c_str()), nullptr, false);
	}

	// ------------------------------------------------------------------ settings & data
	void SaveRacism(float v)
	{
		CSimpleIniA ini;
		ini.SetUnicode();
		const auto file = kDir + "Legende.ini";
		ini.LoadFile(file.c_str());
		ini.SetDoubleValue("Tuning", "RacePrejudice", v);
		if (ini.SaveFile(file.c_str()) < 0) spdlog::warn("could not write {}", file);
		else spdlog::info("race prejudice = {}", v);
	}

	void SaveRemarkVolume(float v)
	{
		CSimpleIniA ini;
		ini.SetUnicode();
		const auto file = kDir + "Legende.ini";
		ini.LoadFile(file.c_str());
		ini.SetLongValue("Tuning", "RemarkVolume", std::lround(v * 100.0f));
		if (ini.SaveFile(file.c_str()) < 0) spdlog::warn("could not write {}", file);
		else spdlog::info("remark volume = {:.0f} %", v * 100.0f);
	}

	void SaveModuleSetting(const std::string& key, bool on)
	{
		CSimpleIniA ini;
		ini.SetUnicode();
		const auto file = kDir + "Legende.ini";
		ini.LoadFile(file.c_str());
		ini.SetBoolValue("Modules", key.c_str(), on);
		if (ini.SaveFile(file.c_str()) < 0) spdlog::warn("could not write {}", file);
		else spdlog::info("module {} = {}", key, on);
		if (key == "Greetings" || key == "DragonbornComments")  // 1.3.4: the voiced lines' switch globals at once, not at the next scan of people nearby
			if (auto t = SKSE::GetTaskInterface()) t->AddTask([] {
				std::scoped_lock l(Lock());
				if (auto pc = RE::PlayerCharacter::GetSingleton()) MirrorGreetingGlobals(pc);
			});
	}

	void LoadSettings()
	{
		CSimpleIniA ini;
		ini.SetUnicode();
		auto& s = g_core.settings;
		if (ini.LoadFile((kDir + "Legende.ini").c_str()) < 0) {
			spdlog::warn("Legende.ini not found, using defaults");
			return;
		}
		auto B = [&](const char* k, bool& v) { v = ini.GetBoolValue("Modules", k, v); };
		B("Moral", s.moral); B("Transformation", s.transformation); B("Outcast", s.outcast); B("News", s.news);
		B("Standing", s.standing); B("Greetings", s.greetings); B("Titles", s.titles); B("GameEffects", s.gameEffects);
		B("FactionsLetters", s.factionsLetters); B("VampireWerewolf", s.vampireWerewolf); B("NPCBehavior", s.npcBehavior); B("RumourAttacks", s.rumourAttacks);
		B("Remarks", s.remarks); B("EstateRaids", s.estateRaids); B("Contracts", s.contracts);
		B("Relationships", s.relationships); B("Rewards", s.rewards); B("Notifications", s.notifications);
		B("DragonbornComments", s.dragonTalk);
		g_ignoreDeaths = ini.GetBoolValue("Debug", "IgnoreDeaths", false);
		if (ini.GetBoolValue("Debug", "Verbose", false)) {  // test runs: why people react or not (Game.cpp nearby counters)
			spdlog::default_logger()->set_level(spdlog::level::debug);
			spdlog::default_logger()->flush_on(spdlog::level::debug);
			spdlog::info("debug: verbose log");
		}
		if (g_ignoreDeaths) spdlog::warn("debug: deaths are ignored (Legende.ini [Debug] IgnoreDeaths)");
		s.axisToMoral = static_cast<float>(ini.GetDoubleValue("Tuning", "AxisToMoral", s.axisToMoral));
		s.fameScale = static_cast<float>(ini.GetDoubleValue("Tuning", "FameScale", s.fameScale));
		s.necromancyPenalty = std::clamp(static_cast<float>(ini.GetDoubleValue("Tuning", "NecromancyPenalty", s.necromancyPenalty)), 0.0f, 50.0f);
		s.racism = std::clamp(static_cast<float>(ini.GetDoubleValue("Tuning", "RacePrejudice", s.racism)), 0.0f, 3.0f);
		s.remarkVolume = std::clamp(static_cast<float>(ini.GetDoubleValue("Tuning", "RemarkVolume", 100.0)) / 100.0f, 0.0f, 1.0f);
		spdlog::info("settings loaded (behavior={}, relationships={}, outcast={})", s.npcBehavior, s.relationships, s.outcast);
	}

	void LoadData()
	{
		auto err = g_core.data.LoadFolder(kDir + "data");
		if (!err.empty()) spdlog::error("data: {}", err);
		Gestures::Load(kDir + "data");
		Remarks::Load(kDir + "data");
		Herald::Load(kDir + "data");
		Letters::Load(kDir + "data");
		ModLinks::Load(kDir + "data");
		Estates::Load(kDir + "data");
		spdlog::info("data: {} quests, {} kill rules, {} acts, {} titles", g_core.data.quests.size(), g_core.data.kills.size(), g_core.data.acts.size(), g_core.data.titles.size());

		std::ifstream f(kDir + "data/forms.json");
		if (f) {
			auto j = nlohmann::json::parse(f, nullptr, false);
			if (!j.is_discarded())
				for (auto& [edid, v] : j["forms"].items())
					if (auto form = LookupHex(v.value("plugin", ""), v.value("id", ""))) g_forms[edid] = form;
		}
		static const char* holdLoc[kHolds] = { "WhiterunHoldLocation", "FalkreathHoldLocation", "ReachHoldLocation", "HaafingarHoldLocation", "HjaalmarchHoldLocation",
			"PaleHoldLocation", "WinterholdHoldLocation", "EastmarchHoldLocation", "RiftHoldLocation", "DLC2SolstheimLocation" };
		for (std::size_t i = 0; i < kHolds; ++i)
			if (auto l = Form(holdLoc[i])) g_holdLoc[i] = l->GetFormID();
		spdlog::info("forms resolved: {}", g_forms.size());
	}

	// ------------------------------------------------------------------ holds
	Hold HoldOf(const RE::BGSLocation* loc)
	{
		for (int depth = 0; loc && depth < 12; ++depth, loc = loc->parentLoc)
			for (std::size_t i = 0; i < kHolds; ++i)
				if (g_holdLoc[i] && loc->GetFormID() == g_holdLoc[i]) return static_cast<Hold>(i);
		return Hold::None;
	}
	Hold HoldOfRef(const RE::TESObjectREFR* r)
	{
		if (!r) return Hold::None;
		auto h = HoldOf(r->GetCurrentLocation());
		if (h == Hold::None) {
			if (auto a = r->As<RE::Actor>()) h = HoldOf(a->GetEditorLocation());
		}
		return h;
	}

	// ------------------------------------------------------------------ listeners
	static Listener ListenerFresh(RE::Actor* a)
	{
		Listener l;
		if (!a) return l;
		l.formId = a->GetFormID();
		l.hold = HoldOfRef(a);
		auto in = [&](const char* e) { auto f = FormAs<RE::TESFaction>(e); return f && a->IsInFaction(f); };
		l.isChild = a->IsChild();
		if (l.isChild) l.role = Role::Child;
		else if (a->IsGuard()) l.role = Role::Guard;
		else if (in("JobJarlFaction")) l.role = Role::Jarl;
		else if (in("JobStewardFaction") || in("JobHousecarlFaction") || in("JobCourtWizardFaction")) l.role = Role::Courtier;
		else if (in("JobInnkeeperFaction") || in("JobInnServer")) l.role = Role::Innkeeper;
		else if (in("JobBardFaction")) l.role = Role::Bard;
		else if (in("JobPriestFaction")) l.role = Role::Priest;
		else if (in("JobMerchantFaction") || in("JobBlacksmithFaction") || in("JobApothecaryFaction") || in("JobFletcherFaction") || in("JobFenceFaction") || a->GetVendorFaction()) l.role = Role::Merchant;
		else if (in("FavorJobsBeggarsFaction")) l.role = Role::Beggar;
		else if (in("JobFarmerFaction")) l.role = Role::Farmer;
		else if (in("JobMinerFaction")) l.role = Role::Miner;

		auto morality = a->AsActorValueOwner()->GetActorValue(RE::ActorValue::kMorality);       // 0 any crime .. 3 no crime
		auto confidence = a->AsActorValueOwner()->GetActorValue(RE::ActorValue::kConfidence);   // 0 cowardly .. 4 foolhardy
		l.goodness = std::clamp(morality / 3.0f - 0.3f, -1.0f, 1.0f);
		l.boldness = std::clamp(confidence / 4.0f, 0.0f, 1.0f);

		static const std::pair<const char*, std::uint32_t> fac[] = {
			{ "ForswornFaction", kFacForsworn }, { "ThalmorFaction", kFacThalmor }, { "ThievesGuildFaction", kFacThieves },
			{ "DarkBrotherhoodFaction", kFacDarkBrotherhood }, { "DLC1VampireFaction", kFacVampire }, { "VampireFaction", kFacVampire },
			{ "DLC1DawnguardFaction", kFacDawnguard }, { "SilverHandFaction", kFacSilverHand }, { "VigilantOfStendarrFaction", kFacVigilant },
			{ "CompanionsFaction", kFacCompanions }, { "CollegeofWinterholdFaction", kFacCollege }, { "BanditFaction", kFacBandit },
			{ "CWImperialFaction", kFacImperial }, { "CWSonsFaction", kFacStormcloak }
		};
		for (auto& [e, flag] : fac)
			if (in(e)) l.factions |= flag;
		if (a->IsGuard()) l.factions |= kFacGuard;
		if (l.factions & (kFacBandit | kFacForsworn | kFacDarkBrotherhood | kFacVampire)) l.goodness = std::min(l.goodness, -0.6f);
		if (l.factions & kFacImperial) l.side = WarSide::Imperial;
		if (l.factions & kFacStormcloak) l.side = WarSide::Stormcloak;

		l.faith = l.role == Role::Priest ? 2.0f : 1.0f;
		if (l.factions & kFacVigilant) l.faith = 2.5f;
		if (auto race = a->GetRace(); race && race->GetFormEditorID() && std::string_view(race->GetFormEditorID()) == "DarkElfRace") l.faith = 0.4f;
		if (l.factions & kFacForsworn) l.faith = 0.2f;

		// same personality as Heartbound (Model.cpp GetTraits: Mix(formId * 2654435761 + 77) % 8, identical Mix);
		// Heartbound's hand-made special NPCs override this there - the bridge will push those later
		l.pers = static_cast<Pers>(Mix(static_cast<std::uint64_t>(l.formId) * 2654435761ull + 77) % static_cast<std::uint64_t>(Pers::Count));
		return l;
	}

	// cached: about 35 faction checks per actor run once; the hold is taken fresh (people travel)
	Listener ListenerOf(RE::Actor* a)
	{
		if (!a) return {};
		std::scoped_lock l(Lock());
		auto it = g_listeners.find(a->GetFormID());
		if (it == g_listeners.end()) it = g_listeners.emplace(a->GetFormID(), ListenerFresh(a)).first;
		it->second.hold = HoldOfRef(a);
		return it->second;
	}
	void InvalidateListener(RE::FormID id) { std::scoped_lock l(Lock()); g_listeners.erase(id); }

	bool FormerLover(RE::FormID id)
	{
		std::scoped_lock l(Lock());
		return id && Engine().Stat(std::format("intim_partner:{:08X}", id)) > 0;
	}

	PersonalRelation PersonalOf(RE::Actor* a)
	{
		PersonalRelation p;
		if (!a) return p;
		std::scoped_lock l(Lock());
		auto it = g_personal.find(a->GetFormID());
		if (it != g_personal.end()) {
			p.exists = true;
			p.aff = it->second.aff; p.trust = it->second.trust; p.hoursTogether = it->second.hours; p.stage = it->second.stage;
		} else if (a->IsPlayerTeammate() || FormerLover(a->GetFormID())) {
			// followers know you, even without Heartbound. 1.3.3 (Nexus 30.12.): so does someone you shared a love scene
			// with - before, they were a stranger again as soon as they stopped following you
			p.exists = true; p.aff = 40; p.trust = 50; p.hoursTogether = 20; p.stage = 2;
		}
		return p;
	}

	Appearance PlayerAppearance()
	{
		Appearance ap;
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return ap;
		float m = g_core.Moral();
		ap.ethosPhase = g_core.OverlayPhase();
		if (g_core.settings.transformation) {
			ap.halo = m >= 480;
			ap.horns = m <= -480;
			ap.glowingEyes = std::fabs(m) >= 380;
		}
		// Tamriel Renown IsPlayerHooded: helmet or hood/head clothing in the head, hair or long-hair slot
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
		for (auto slot : { Slot::kHead, Slot::kHair, Slot::kLongHair })
			if (auto a = pc->GetWornArmor(slot); a && (a->HasKeywordString("ArmorHelmet") || a->HasKeywordString("ClothingHead")))
				ap.hooded = true;
		if (ShadowMask::Masked() || ShadowMask::Disguised()) ap.hooded = true;  // ShadowMask: strangers do not know you under it
		// Gray Cowl of Nocturnal: the three plugins SR Improved checks
		for (auto slot : { Slot::kHead, Slot::kHair, Slot::kLongHair })
			if (auto head = pc->GetWornArmor(slot); head)
			for (auto [plugin, id] : { std::pair{ "Gray Fox Cowl.esm", 0x017AE5u }, std::pair{ "Sneak Tools.esp", 0x077779u }, std::pair{ "ccbgssse020-graycowl.esl", 0xD62u } })
				if (auto dh = RE::TESDataHandler::GetSingleton(); dh && dh->LookupForm(id, plugin) == head) ap.grayCowl = true;
		if (auto race = pc->GetRace(); race && race->GetFormEditorID()) {
			std::string_view r = race->GetFormEditorID();
			ap.beastForm = r == "WerewolfBeastRace" || r == "DLC1VampireBeastRace" || r == "DLC2WerebearBeastRace";
		}
		return ap;
	}

	std::vector<std::uint32_t> Witnesses(RE::TESObjectREFR* around, float radius)
	{
		std::vector<std::uint32_t> out;
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto pl = RE::ProcessLists::GetSingleton();
		if (!pc || !pl || !around) return out;
		const auto pos = around->GetPosition();
		pl->ForEachHighActor([&](RE::Actor* a) {
			if (!a || a == pc || a == around || a->IsDead() || out.size() >= 24) return RE::BSContainer::ForEachResult::kContinue;
			if (a->GetPosition().GetDistance(pos) > radius) return RE::BSContainer::ForEachResult::kContinue;
			if (a->RequestDetectionLevel(pc) > 0) out.push_back(a->GetFormID());
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return out;
	}

	// 1.2.2 (Nexus 25.12., "-27 for being seen feeding, alone in Hilde's house"): the game sends no event when a vampire
	// feeds (Papyrus Game.IncrementStat sends no TESTrackedStatsEvent, tested 26.12.), and the stat pull comes up to 30 s
	// later, maybe outside among people. Feeding always starts with activating the victim, so every person the player
	// activates is noted with the witnesses of that moment, without that person; the pull then judges that moment.
	namespace
	{
		struct Bite { RE::FormID victim = 0; std::string name; std::vector<std::uint32_t> witnesses; std::chrono::steady_clock::time_point at{}; };
		Bite g_bite;
	}

	void NoteActivatedActor(RE::Actor* a)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!a || !pc || a == pc) return;
		auto w = Witnesses(pc, 1500.0f);
		std::erase(w, a->GetFormID());
		const char* nm = a->GetDisplayFullName();
		g_bite = { a->GetFormID(), nm && *nm ? nm : "?", std::move(w), std::chrono::steady_clock::now() };
	}

	void FeedingSeen()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return;
		std::vector<std::uint32_t> w;
		std::string victim = "?";
		const char* when = "now";
		if (g_bite.victim && std::chrono::steady_clock::now() - g_bite.at < std::chrono::seconds(120)) {
			w = g_bite.witnesses;
			victim = g_bite.name;
			when = "at the bite";
			g_bite = {};
		} else {  // no person activated just before (another mod's feeding): the people around now, minus the nearest one
			RE::Actor* closest = nullptr;
			float best = 250.0f;
			if (auto pl = RE::ProcessLists::GetSingleton())
				pl->ForEachHighActor([&](RE::Actor* a) {
					if (a && a != pc) if (const float d = a->GetPosition().GetDistance(pc->GetPosition()); d < best) { best = d; closest = a; }
					return RE::BSContainer::ForEachResult::kContinue;
				});
			w = Witnesses(pc, 1500.0f);
			if (closest) { std::erase(w, closest->GetFormID()); victim = closest->GetDisplayFullName(); }
		}
		spdlog::info("vampire feeding ({}): victim {}, witnesses {}", when, victim, w.size());
		if (w.empty()) return;
		std::scoped_lock l(Lock());
		Engine().AddStat("susp:vl_seen", Now());
		auto id = Engine().RecordAct("vampire_feeding_seen", Now(), HoldOfRef(pc), w);
		spdlog::info("vampire feeding seen by {} -> deed {}", w.size(), id);
	}

	// ------------------------------------------------------------------ quests
	void NoteStage(RE::FormID q, std::uint16_t s) { g_stages[q].insert(s); }
	bool StageSeen(RE::FormID q, std::uint16_t s)
	{
		auto it = g_stages.find(q);
		return it != g_stages.end() && it->second.contains(s);
	}

	Legende::GameQuery GameQuery()
	{
		Legende::GameQuery q;
		q.stageDone = [](const std::string& plugin, const std::string& id, int stage) {
			auto quest = LookupHex(plugin, id);
			auto tq = quest ? quest->As<RE::TESQuest>() : nullptr;
			if (!tq) return false;
			const auto s = static_cast<std::uint16_t>(stage);
			if (StageSeen(tq->GetFormID(), s)) return true;
			// the engine's own answer, exactly what Papyrus Quest.IsStageDone (used by Skyrim Reputation) returns:
			// evaluate the condition function GetStageDone(quest, stage) == 1 on the player
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return false;
			RE::TESConditionItem item;
			item.data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetStageDone;
			item.data.functionData.params[0] = tq;
			item.data.functionData.params[1] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(stage));
			item.data.comparisonValue.f = 1.0f;
			item.data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
			item.data.object = RE::CONDITIONITEMOBJECT::kSelf;
			item.next = nullptr;
			RE::ConditionCheckParams cp(pc, pc);
			return item(cp);
		};
		q.questCompleted = [](const std::string& plugin, const std::string& id) {
			auto quest = LookupHex(plugin, id);
			auto tq = quest ? quest->As<RE::TESQuest>() : nullptr;
			return tq && tq->IsCompleted();
		};
		q.isDead = [](const std::string& plugin, const std::string& id) {
			auto f = LookupHex(plugin, id);
			auto r = f ? f->As<RE::TESObjectREFR>() : nullptr;
			return r && r->IsDead();
		};
		q.global = [](const std::string& plugin, const std::string& id, const std::string&) {
			auto f = LookupHex(plugin, id);
			auto g = f ? f->As<RE::TESGlobal>() : nullptr;
			return g ? g->value : 0.0f;
		};
		q.var = [](const std::string& name) -> std::string {
			if (name == "DLC1PlayingVampireLine") return g_core.state.warSide["dlc1"] == "vampire" ? "true" : "false";
			if (name == "VampireState") {
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto race = pc ? pc->GetRace() : nullptr;
				return race && race->HasKeywordString("Vampire") ? "1" : "0";
			}
			return {};
		};
		return q;
	}

	void LogThanes()
	{
		std::string t;
		for (std::size_t i = 0; i < kHolds; ++i)
			if (IsThaneOf(static_cast<Hold>(i))) { if (!t.empty()) t += ", "; t += UI::HoldLabel(static_cast<Hold>(i)); }
		spdlog::info("thane of: {}", t.empty() ? "none" : t);
	}

	void SweepQuests(bool retro)
	{
		std::scoped_lock l(Lock());
		auto q = GameQuery();
		const double now = Now();
		for (auto& def : g_core.data.quests) {
			if (!def.plugin.empty() && !Integr::PluginOn(def.plugin)) continue;  // another mod's quest: mod missing or switched off
			// quests finished before Legende was installed count as old news (two months ago)
			// a mod quest without a fixed origin counts in the hold the player is in
			if (auto id = g_core.CheckQuest(def.edid, q, retro ? std::max(0.0, now - 60.0) : now, HoldOfRef(RE::PlayerCharacter::GetSingleton()))) {
				spdlog::info("quest {} counted (deed {}){}", def.edid, id, retro ? " [retro]" : "");
				if (!retro) Notify("Legende: " + def.name);
				if (def.edid == "MQ104" || def.edid.rfind("Favor25", 0) == 0 || def.edid == "FreeformRiftenThane") LogThanes();
			}
		}
	}

	// thane of a hold: the favor quests (same list Skyrim Reputation's sr_thanecheck_scr2 uses)
	// 1.2.3 (Nexus 26.12., "the Jarl makes me Thane of Whiterun after Dragon Rising, but it still says 0/9"): Balgruuf names
	// you Thane at the end of Dragon Rising (MQ104 stage 160) and Favor253 is never finished that way. Skyrim Reputation
	// sets its Whiterun thane flag for either one (sr_rqc_scr_mq104 / sr_rqc_scr_favor253), so do we.
	bool IsThaneOf(Hold h)
	{
		static const std::pair<const char*, Hold> thane[] = {
			{ "mq104", Hold::WR }, { "favor250", Hold::RE }, { "favor252", Hold::HA }, { "favor253", Hold::WR }, { "favor254", Hold::EM }, { "favor255", Hold::HJ },
			{ "favor256", Hold::PA }, { "favor257", Hold::WI }, { "favor258", Hold::FK }, { "freeformriftenthane", Hold::RI } };
		for (auto& [q, hh] : thane)
			if (hh == h && g_core.state.questsDone.contains(q)) return true;
		return false;
	}

	// ------------------------------------------------------------------ nearby NPCs: judgement faction + behaviour
	// Event driven (Events.cpp): an actor loading near you, an NPC greeting you, a new cell, a deed or title of yours.
	// Factions are only written when the value really changes.
	namespace
	{
		constexpr float kComeOverRange = 700.0f;  // 1.2.2: was everyone up to 3000 units (40 m)
		// reactions whose package walks the NPC towards the player (Legende.esp: approach, follow, applaud near you, shadow)
		bool Towards(Behavior b)
		{
			return b != Behavior::Fear && b != Behavior::StepAside && b != Behavior::Hostile && b != Behavior::Mob && b != Behavior::Pray;
		}
		// 1.2.2 (Nexus 25.12., "people sprint from the market and guards abandon their posts just to wave"): only people close by
		// (about 10 m) come over, at walking pace (Legende.esp). Guards, traders, innkeepers, the jarl's court, quest people and
		// anyone further away greet you from where they are; nobody follows you from afar.
		bool StaysPut(RE::Actor* a, const Legende::Listener& L, float dist, bool essential)
		{
			using Legende::Role;
			return essential || a->IsGuard() || L.role == Role::Guard || L.role == Role::Merchant || L.role == Role::Innkeeper ||
				L.role == Role::Jarl || L.role == Role::Courtier || dist > kComeOverRange;
		}

		void SetRank(RE::Actor* a, RE::TESFaction* f, int rank)
		{
			if (f && a->GetFactionRank(f, false) != rank) a->AddToFaction(f, static_cast<std::int8_t>(rank));
		}
	}

	void UpdateNearbyNPCs(const std::vector<RE::FormID>* only)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto pl = RE::ProcessLists::GetSingleton();
		auto fJudge = EspFaction(0x800), fBehave = EspFaction(0x801);
		if (!pc || !pl) return;
		std::scoped_lock l(Lock());
		const double now = Now();
		const auto ap = PlayerAppearance();
		const auto ppos = pc->GetPosition();
		auto mtm = RE::MenuTopicManager::GetSingleton();
		auto speaker = mtm ? mtm->speaker.get() : nullptr;

		int active = 0, movers = 0;
		for (auto& [id, r] : g_react)
			if (r.b != Behavior::None && (now - r.since) * 24.0 < 0.5) { ++active; if (Legende::IsMover(r.b)) ++movers; }

		// rumour attacks: strongest dark story per hold (computed once), at most one attack a day per place, never in an inn
		std::array<float, kHolds + 1> darkCache; darkCache.fill(-1.0f);
		auto darkIn = [&](Hold h) {
			const std::size_t i = h < Hold::Count ? static_cast<std::size_t>(h) : kHolds;
			if (darkCache[i] < 0) { auto v = AllDarkRumours(h, now); darkCache[i] = v.empty() ? 0.0f : v.front().strength; }
			return darkCache[i];
		};
		auto ploc = pc->GetCurrentLocation();
		bool inInn = false;
		for (auto l2 = ploc; l2 && !inInn; l2 = l2->parentLoc) inInn = l2->HasKeywordString("LocTypeInn");
		if (auto cell = pc->GetParentCell(); cell && cell->GetFormEditorID() && std::string_view(cell->GetFormEditorID()).find("Inn") != std::string_view::npos) inInn = true;
		const std::string attackKey = fmt::format("rumour_attack_day:{:X}", ploc ? ploc->GetFormID() : (pc->GetParentCell() ? pc->GetParentCell()->GetFormID() : 0));
		bool rumourOk = g_core.settings.rumourAttacks && !inInn && g_core.Stat(attackKey) != static_cast<std::int32_t>(std::floor(now)) + 1;

		float hp = pc->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth);
		float hpMax = pc->AsActorValueOwner()->GetPermanentActorValue(RE::ActorValue::kHealth);

		int nSkip = 0, nFar = 0, nKw = 0, nBusy = 0, nNone = 0, nAct = 0;
		auto one = [&](RE::Actor* a) {
			if (!a || a == pc || a->IsDead() || !a->Is3DLoaded() || a->IsPlayerTeammate() || a->IsHostileToActor(pc)) { ++nSkip; return; }
			if (LoadedRecently(a->GetFormID())) { ++nSkip; return; }  // body still being built by OBody / RaceMenu
			if (IsHerald(a)) { ++nSkip; return; }  // 1.3.0: the herald has his own job (crying the news), no crowd gestures
			const float dist = a->GetPosition().GetDistance(ppos);
			if (dist > 3000.0f) { ++nFar; return; }
			if (!a->GetActorBase() || !a->GetActorBase()->HasApplicableKeywordString("ActorTypeNPC")) { ++nKw; return; }
			auto L = ListenerOf(a);
			auto J = g_core.Judge(L, PersonalOf(a), ap, now);
			SetRank(a, fJudge, static_cast<int>(J.level));
			auto& R = g_react[a->GetFormID()];
			if (R.b != Behavior::None) { ++nBusy; return; }  // a running reaction is looked after by TickReactions
			BehaviorContext c;
			c.now = now;
			c.playerInCombat = pc->IsInCombat();
			c.npcInCombat = a->IsInCombat();
			c.npcInDialogue = speaker && speaker.get() == a;
			// quest people (essential) used to be left out entirely - in a city that is most named people, so a crowd stayed
			// small (user 23.12.). Now: not while a scene runs with them; standing gestures only (Core: npcEssential)
			c.npcInScene = a->GetCurrentScene() != nullptr || HeldInPlace(a);  // 1.2.3: OStim / Heartbound hold them
			c.npcEssential = a->IsEssential();
			c.playerBadlyHurt = hpMax > 0 && hp / hpMax < 0.3f;
			c.activeReactors = active;
			c.activeMovers = movers;
			c.npcLastReaction = R.last;
			c.playerOutcast = g_core.state.outcast;
			c.playerThaneHere = IsThaneOf(L.hold) || Realm::PlayerRules(L.hold);  // the guards salute their Jarl too (Realmforge)
			c.playerGold = ActorGold(pc);
			c.darkRumour = darkIn(L.hold);
			c.rumourAttackOk = rumourOk;
			auto b = g_core.ChooseBehavior(J, L, ap, c);
			// quest people never run off, step away or attack - that would pull them out of their packages
			if (c.npcEssential && (Legende::IsMover(b) || b == Behavior::Fear || b == Behavior::StepAside || b == Behavior::Mob)) b = Behavior::None;
			const bool stay = StaysPut(a, L, dist, c.npcEssential);
			if (stay && (b == Behavior::FanFollow || b == Behavior::ChildFollow || b == Behavior::Worry)) b = Behavior::None;
			if (c.darkRumour >= 0.4f && L.boldness > 0.7f && L.goodness > 0)
				spdlog::debug("rumour check: {} level {} busy {} ok {} -> {}", a->GetDisplayFullName(), static_cast<int>(J.level), c.npcQuestBusy, c.rumourAttackOk, BehaviorName(b));
			if (b == Behavior::Mob && !c.playerOutcast) {  // a rumour attack: one a day per place
				rumourOk = false;
				g_core.state.stats[attackKey] = static_cast<std::int32_t>(std::floor(now)) + 1;
				g_core.AddStat("rumour_attacks", now);
				Notify(TrF("{} has heard what people say about you, and believes it.", a->GetDisplayFullName()));
				spdlog::info("rumour attack: {} (rumour strength {:.2f})", a->GetDisplayFullName(), c.darkRumour);
			}
			(b != Behavior::None ? nAct : nNone)++;
			if (b != Behavior::None) {
				R = { now, now, b };
				++active;
				if (Legende::IsMover(b)) ++movers;
				SetRank(a, fBehave, static_cast<int>(b));
				// +100: no package towards the player (LGD_React.psc), only the gesture where they stand
				SendEvent("LGD_React", static_cast<float>(b) + (stay && Towards(b) ? 100.0f : 0.0f), a);
				Gestures::Start(a, b, L, dist, stay);
				Remarks::React(a, b, J, L, dist);
				spdlog::info("{} reacts: {} ({}), distance {:.0f}{}", a->GetDisplayFullName(), BehaviorName(b), LevelName(J.level), dist,
					stay && Towards(b) ? ", stays where they are" : "");
			} else if (!c.npcInDialogue && !c.npcInCombat && !c.playerInCombat) {
				Gestures::Passing(a, J.level, L, dist);
				Remarks::Passing(a, J, L, dist);
			}
		};
		if (only) {
			for (auto id : *only) one(RE::TESForm::LookupByID<RE::Actor>(id));
			return;
		}
		pl->ForEachHighActor([&](RE::Actor* a) { one(a); return RE::BSContainer::ForEachResult::kContinue; });
		spdlog::debug("nearby: skipped {} far {} not npc {} busy {} none {} react {}; combat {}", nSkip, nFar, nKw, nBusy, nNone, nAct, pc->IsInCombat());

		// mirror values into ESP globals for dialogue conditions
		if (auto g = EspGlobal(0x803)) g->value = g_core.Moral();
		if (auto g = EspGlobal(0x804)) g->value = g_core.Fame();
		if (auto g = EspGlobal(0x805)) g->value = g_core.state.outcast ? 1.0f : 0.0f;
		if (auto g = EspGlobal(0x806)) g->value = g_core.HoldStanding(HoldOfRef(pc), now);
		if (auto g = EspGlobal(0x807)) g->value = static_cast<float>(g_core.OverlayPhase());
		MirrorGreetingGlobals(pc);
	}

	// running reactions only (applause, following, fleeing ...): repeat gestures, end when Gestures::Finished says so.
	// Events.cpp runs this on a short timer only while ReactionsRunning() is true.
	bool ReactionsRunning()
	{
		std::scoped_lock l(Lock());
		for (auto& [id, r] : g_react)
			if (r.b != Behavior::None) return true;
		return false;
	}

	void DebugStartReaction(RE::Actor* a, Behavior b)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!a || !pc || b == Behavior::None) return;
		{
			std::scoped_lock l(Lock());
			const double now = Now();
			g_react[a->GetFormID()] = { now, now, b };
			SetRank(a, EspFaction(0x801), static_cast<int>(b));
			auto L = ListenerOf(a);
			Remarks::Force();
			Remarks::React(a, b, g_core.Judge(L, PersonalOf(a), PlayerAppearance(), now), L, 100.0f);
		}
		// the same come-over rule as a real reaction (1.2.2), so a test sees what a player would
		const float dist = a->GetPosition().GetDistance(pc->GetPosition());
		auto base = a->GetActorBase();
		const bool stay = StaysPut(a, ListenerOf(a), dist, base && base->IsEssential());
		SendEvent("LGD_React", static_cast<float>(b) + (stay && Towards(b) ? 100.0f : 0.0f), a);
		Gestures::Start(a, b, ListenerOf(a), dist, stay);
		spdlog::info("{} reacts: {} (test start), distance {:.0f}{}", a->GetDisplayFullName(), BehaviorName(b), dist, stay && Towards(b) ? ", stays where they are" : "");
		WakeTicker();
	}

	// a loading screen or the wait / sleep menu opens: every reaction ends now. The reactors' follow-the-player packages
	// made the game carry them along through a coc and move them to the player after waiting, so their 3D was rebuilt
	// together with the player's while OBody / RaceMenu set bodies (crashes 21.12. 22:54 and 23:04, skee64 BodyMorph)
	void EndAllReactions()
	{
		auto fBehave = EspFaction(0x801);
		std::scoped_lock l(Lock());
		int n = 0;
		for (auto& [id, R] : g_react) {
			if (R.b == Behavior::None) continue;
			R.b = Behavior::None;
			++n;
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) {
				SetRank(a, fBehave, 0);  // the reactor packages test this rank: false from now on
				Gestures::Stop(a);
				if (a->Is3DLoaded()) a->EvaluatePackage();  // drop the follow package before the menu runs, not when Papyrus gets to it
				SendEvent("LGD_ReactEnd", 0, a);
			}
		}
		if (n) spdlog::info("{} reactions ended (loading screen / waiting)", n);
	}

	void TickReactions()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto fBehave = EspFaction(0x801);
		if (!pc) return;
		std::scoped_lock l(Lock());
		const double now = Now();
		const auto ppos = pc->GetPosition();
		for (auto& [id, R] : g_react) {
			if (R.b == Behavior::None) continue;
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			const bool gone = !a || a->IsDead() || !a->Is3DLoaded();
			const bool held = !gone && HeldInPlace(a);  // 1.2.3: another mod took them (OStim scene, Heartbound talk): let go
			if (held) spdlog::info("{}: reaction ended, held in place by another mod", a->GetDisplayFullName());
			if (gone || held || Gestures::Finished(a) || (now - R.since) * 24.0 >= 2.0) {  // scene over; safety net 2 game hours
				R.b = Behavior::None;
				if (a) {
					SetRank(a, fBehave, 0);
					Gestures::Stop(a);
					SendEvent("LGD_ReactEnd", 0, a);
				}
				continue;
			}
			Gestures::Repeat(a, ListenerOf(a), a->GetPosition().GetDistance(ppos));
		}
	}

	// ------------------------------------------------------------------ LegendeStimmen.esp (Skyrim Reputation greetings)
	// The copied greeting lines test Skyrim Reputation's own state globals. We fill them from Legende with SR's rules
	// (vendor/SkyrimReputation/Scripts-Source: sr_rqc_scr SetLawCrimeGlobal..., sr_checkcrimestatus_scr, sr_thanecheck_scr2).
	namespace
	{
		RE::TESGlobal* VoiceGlobal(RE::FormID local)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESGlobal>(local, "LegendeStimmen.esp") : nullptr;
		}
		void SetVoice(RE::FormID local, float v)
		{
			if (auto g = VoiceGlobal(local)) g->value = v;
		}
		// SR: 1..3 = high/medium/low of the first axis, 6..4 = high/medium/low of the second, 0 = neutral
		float AxisPair(float a, float b)
		{
			constexpr float kLarge = 2.3f, kMedium = 1.7f, kSmall = 1.1f;
			if (a > kLarge * b) return 1;
			if (a > kMedium * b) return 2;
			if (a > kSmall * b) return 3;
			if (b > kLarge * a) return 6;
			if (b > kMedium * a) return 5;
			if (b > kSmall * a) return 4;
			return 0;
		}
		int Stat(const char* key)
		{
			auto it = g_core.state.stats.find(key);
			return it == g_core.state.stats.end() ? 0 : it->second;
		}
		bool Done(const char* edid) { return g_core.state.questsDone.contains(edid); }
	}

	void MirrorGreetingGlobals(RE::PlayerCharacter* pc)
	{
		if (!VoiceGlobal(0x800)) return;  // LegendeStimmen.esp not installed
		SetVoice(0x800, g_core.settings.greetings ? 1.0f : 0.0f);
		const auto ax = g_core.TotalAxes();
		SetVoice(0x801, AxisPair(ax.law, ax.crime));
		SetVoice(0x802, AxisPair(ax.aedric, ax.daedric));
		SetVoice(0x803, AxisPair(ax.dependability, ax.ambition));
		// crime status, SR_CheckCrimeStatus_Scr:
		//  petty   = petty crimes seen >= 5  or  QueryStat(Items Stolen + Horses Stolen + Pockets Picked) >= 300
		//  violent = murders seen / 2 >= 1  or  assaults seen >= 3  or  QueryStat(Murders) >= 10
		//  murderer = murders seen / 2 >= 2
		// "seen" = a bounty was added (theft and pickpocketing, trespass, assault); murder arrests = a bounty with a murder on it
		// was paid or served (Events.cpp PollCrime). SR's time decay (CrimePettySeenDec...) only lowers the crime AXIS score,
		// not these counts - Legende's memory decay does that part. The engine statistics come from
		// Papyrus Game.QueryStat (LGD_Main.OnPullStats); until they arrived the ETHOS theft monitor's own count stands in.
		const auto& gs = Ethos::GameStats();
		const int pettySeen = Stat("act:theft") + Stat("act:trespass");
		const int totalTheft = gs.known ? gs.itemsStolen + gs.horsesStolen + gs.pocketsPicked : Stat("items_stolen");
		const int murders = gs.known ? gs.murders : Stat("murders");
		const float murderCheck = Stat("murders_witnessed") / 2.0f + Stat("murder_arrests");  // SR: MurdersSeen / 2 + MurderArrests
		SetVoice(0x804, (pettySeen >= 5 || totalTheft >= 300) ? 1.0f : 0.0f);
		SetVoice(0x805, (murderCheck >= 1.0f || Stat("act:assault") >= 3 || murders >= 10) ? 1.0f : 0.0f);
		SetVoice(0x806, murderCheck >= 2.0f ? 1.0f : 0.0f);
		// thane / thieves guild influence / local fame in the hold the player is in
		const auto here = HoldOfRef(pc);
		static const std::pair<const char*, Hold> guild[] = {
			{ "tgtq01", Hold::RE }, { "tgtq02", Hold::HA }, { "tgtq03", Hold::WR }, { "tgtq04", Hold::EM }, { "tg04", Hold::RI } };
		bool isThane = IsThaneOf(here), tg = false;
		for (auto& [q, h] : guild) tg |= (h == here && Done(q));
		if (here == Hold::RI && !tg) {  // TG04 is not a scored quest: ask the engine
			auto tg04 = RE::TESForm::LookupByID<RE::TESQuest>(0x00021550);
			tg = tg04 && tg04->IsCompleted();
		}
		SetVoice(0x807, isThane ? 1.0f : 0.0f);
		SetVoice(0x808, tg ? 1.0f : 0.0f);
		SetVoice(0x809, (here != Hold::None && g_core.HoldStanding(here, Now()) >= 40.0f) ? 1.0f : 0.0f);
		// vampire / werewolf suspicion and werewolf stage (Suspicion.cpp, SR rules)
		SetVoice(0x80A, static_cast<float>(Verdacht().vampire));
		SetVoice(0x80B, static_cast<float>(Verdacht().werewolf));
		SetVoice(0x80C, static_cast<float>(Verdacht().werewolfStage));
		// titles SR gave as ability keywords
		SetVoice(0x80D, Done("mg08") ? 1.0f : 0.0f);
		SetVoice(0x80E, Done("c06") ? 1.0f : 0.0f);
		SetVoice(0x80F, (Done("tg09") || Done("tg08b")) ? 1.0f : 0.0f);
		SetVoice(0x810, Done("mq305") ? 1.0f : 0.0f);
		SetVoice(0x811, (Done("db10") || Done("db11")) ? 1.0f : 0.0f);
		bool beastBlood = false;
		if (auto power = RE::TESForm::LookupByID<RE::SpellItem>(0x00092C48))  // WerewolfChange (Beast Form)
			beastBlood = pc->HasSpell(power);
		SetVoice(0x812, beastBlood ? 1.0f : 0.0f);
		SetVoice(0x813, AxisPair(ax.aedric, ax.daedric) >= 5 ? 1.0f : 0.0f);
		// Thalmor enemy (SR Improved rule, Suspicion.cpp) for the Thalmor comments in LegendeStimmen5.esp
		SetVoice(0x814, Stat("thalmor_hostile") > 0 ? 1.0f : 0.0f);
		// 1.3.4 (Nexus, Alternate Start): Skyrim Reputation's own "Dragonborn comments" switch; EspBuilder puts every line that
		// takes you for the Dragonborn or Alduin's bane, or talks of dragons, behind it (LGDG_MCM_DragonbornComments)
		SetVoice(0xC88, g_core.settings.dragonTalk ? 1.0f : 0.0f);
	}

	// ------------------------------------------------------------------ serialization
	namespace
	{
		constexpr std::uint32_t kRecCore = 'CORE', kRecStages = 'STGS', kRecPersonal = 'PERS';
	}
	void OnSave(SKSE::SerializationInterface* s)
	{
		std::scoped_lock l(Lock());
		auto buf = g_core.Save();
		if (s->OpenRecord(kRecCore, Legende::Core::kSaveVersion)) {
			auto n = static_cast<std::uint32_t>(buf.size());
			s->WriteRecordData(n);
			s->WriteRecordData(buf.data(), n);
		}
		if (s->OpenRecord(kRecStages, 1)) {
			auto n = static_cast<std::uint32_t>(g_stages.size());
			s->WriteRecordData(n);
			for (auto& [q, set] : g_stages) {
				s->WriteRecordData(q);
				auto c = static_cast<std::uint32_t>(set.size());
				s->WriteRecordData(c);
				for (auto st : set) s->WriteRecordData(st);
			}
		}
		spdlog::info("saved: {} bytes core, {} quests with stages", buf.size(), g_stages.size());
	}
	void OnLoad(SKSE::SerializationInterface* s)
	{
		std::scoped_lock l(Lock());
		std::uint32_t type, version, length;
		while (s->GetNextRecordInfo(type, version, length)) {
			if (type == kRecCore) {
				std::uint32_t n = 0;
				s->ReadRecordData(n);
				std::vector<std::uint8_t> buf(n);
				s->ReadRecordData(buf.data(), n);
				std::string err;
				if (!g_core.Load(buf, err)) spdlog::error("core load failed: {}", err);
			} else if (type == kRecStages) {
				std::uint32_t n = 0;
				s->ReadRecordData(n);
				for (std::uint32_t i = 0; i < n; ++i) {
					RE::FormID q = 0, nq = 0;
					std::uint32_t c = 0;
					s->ReadRecordData(q);
					s->ReadRecordData(c);
					std::set<std::uint16_t> set;
					for (std::uint32_t k = 0; k < c; ++k) { std::uint16_t st = 0; s->ReadRecordData(st); set.insert(st); }
					if (s->ResolveFormID(q, nq)) g_stages[nq] = std::move(set);
				}
			}
		}
		spdlog::info("loaded: {} deeds, fame {:.0f}, moral {:.0f}", g_core.state.deeds.size(), g_core.state.fame, g_core.Moral());
	}
	void OnRevert(SKSE::SerializationInterface*)
	{
		std::scoped_lock l(Lock());
		g_core.Reset();
		Realm::Clear();
		g_stages.clear();
		g_react.clear();
		g_listeners.clear();
		Gestures::Clear();
		Remarks::Clear();
		ResetSuspicionRuntime();
		g_personal.clear();
	}
}
