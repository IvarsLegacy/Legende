// Legende - SKSE entry, Papyrus natives (script LGD_Core), exported C API for Heartbound
#include "Plugin.h"
#include "../include/LegendeAPI.h"
extern "C" __declspec(dllexport) std::uint32_t Legende_RecordActAbout(const char* id, float amount, std::uint32_t about);

#include <spdlog/sinks/basic_file_sink.h>

namespace LGD
{
	void ResetTransient();
}

namespace
{
	using namespace LGD;
	using namespace Legende;
	using SFT = RE::StaticFunctionTag;

	std::string Str(const RE::BSFixedString& s) { return s.c_str() ? s.c_str() : ""; }

	std::int32_t GetVersion(SFT*) { return kVersion; }
	float  GetMoral(SFT*) { std::scoped_lock l(Lock()); return Engine().Moral(); }
	float  GetFame(SFT*) { std::scoped_lock l(Lock()); return Engine().Fame(); }
	bool   IsOutcast(SFT*) { std::scoped_lock l(Lock()); return Engine().state.outcast; }
	std::int32_t GetOverlayPhase(SFT*) { std::scoped_lock l(Lock()); return Engine().OverlayPhase(); }
	float  GetStanding(SFT*, std::int32_t hold)
	{
		std::scoped_lock l(Lock());
		auto h = hold < 0 ? HoldOfRef(RE::PlayerCharacter::GetSingleton()) : static_cast<Hold>(hold);
		return Engine().HoldStanding(h, Now());
	}
	float GetAxis(SFT*, RE::BSFixedString name)
	{
		std::scoped_lock l(Lock());
		const auto a = Engine().TotalAxes();  // quest/deed axes + Skyrim Reputation stat terms
		auto n = Lower(Str(name));
		if (n == "aedric") return a.aedric;
		if (n == "daedric") return a.daedric;
		if (n == "law") return a.law;
		if (n == "crime") return a.crime;
		if (n == "dependability") return a.dependability;
		if (n == "ambition") return a.ambition;
		if (n == "fame") return a.fame;
		if (n == "ethos") return Engine().state.ethos;
		return 0;
	}
	std::int32_t GetLevel(SFT*, RE::Actor* a)
	{
		if (!a) return 0;
		std::scoped_lock l(Lock());
		return static_cast<std::int32_t>(Engine().Judge(ListenerOf(a), PersonalOf(a), PlayerAppearance(), Now()).level);
	}
	float GetOpinion(SFT*, RE::Actor* a)
	{
		if (!a) return 0;
		std::scoped_lock l(Lock());
		return Engine().Judge(ListenerOf(a), PersonalOf(a), PlayerAppearance(), Now()).score;
	}
	RE::BSFixedString GetAddress(SFT*, RE::Actor* a)
	{
		if (!a) return "";
		std::scoped_lock l(Lock());
		auto L = ListenerOf(a);
		auto j = Engine().Judge(L, PersonalOf(a), PlayerAppearance(), Now());
		if (Realm::PlayerRules(L.hold) && j.level != Level::Hated) return Tr("my Jarl");  // Realmforge: you rule this hold
		return Engine().AddressFor(j, L, Now()).c_str();
	}
	// what this NPC heard about you, as one line for dialogue/menu
	RE::BSFixedString GetHeadline(SFT*, RE::Actor* a)
	{
		if (!a) return "";
		std::scoped_lock l(Lock());
		auto j = Engine().Judge(ListenerOf(a), PersonalOf(a), PlayerAppearance(), Now());
		for (auto& d : Engine().state.deeds)
			if (d.id == j.headlineDeed) return UI::DeedLabel(Engine(), d).c_str();  // readable, like the chronicle
		return "";
	}
	float GetRelationshipMod(SFT*, RE::Actor* a, RE::BSFixedString key)
	{
		if (!a) return 0;
		std::scoped_lock l(Lock());
		auto L = ListenerOf(a);
		auto ap = PlayerAppearance();
		auto m = Engine().Relationship(Engine().Judge(L, PersonalOf(a), ap, Now()), L, ap);
		auto k = Lower(Str(key));
		if (k == "charm") return m.charm;
		if (k == "attraction") return m.attraction;
		if (k == "initiative") return m.initiativeMult;
		if (k == "firstaff") return m.firstAff;
		if (k == "firsttrust") return m.firstTrust;
		return m.weight;
	}
	// 1.3.0: Papyrus notifications through the translation table; "{}" in the text takes asArg (after translating)
	RE::BSFixedString Translate(SFT*, RE::BSFixedString asText, RE::BSFixedString asArg)
	{
		std::string t = Tr(std::string(asText.c_str()));
		if (auto i = t.find("{}"); i != std::string::npos) t.replace(i, 2, asArg.c_str());
		return t;
	}

	RE::BSFixedString GetTitle(SFT*)
	{
		std::scoped_lock l(Lock());
		for (auto& t : Engine().data.titles)
			if (t.id == Engine().state.activeTitle) return t.name.c_str();
		return "";
	}
	std::vector<RE::BSFixedString> GetUnlockedTitles(SFT*)
	{
		std::scoped_lock l(Lock());
		std::vector<RE::BSFixedString> out;
		for (auto& id : Engine().UnlockedTitles(Now())) out.emplace_back(id.c_str());
		return out;
	}
	bool SetTitle(SFT*, RE::BSFixedString id) { std::scoped_lock l(Lock()); return Engine().SetActiveTitle(Lower(Str(id)), Now()); }
	// returns the price paid, or -1 (reason is shown as notification)
	std::int32_t BuyTitle(SFT*, RE::BSFixedString id, std::int32_t gold)
	{
		std::scoped_lock l(Lock());
		int g = gold;
		std::string why;
		if (!Engine().BuyTitle(Lower(Str(id)), g, why)) { Notify("Title: " + why); return -1; }
		Engine().SetActiveTitle(Lower(Str(id)), Now());
		return gold - g;
	}
	std::int32_t RecordAct(SFT*, RE::BSFixedString id, float amount)
	{
		std::scoped_lock l(Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		return static_cast<std::int32_t>(Engine().RecordAct(Lower(Str(id)), Now(), HoldOfRef(pc), Witnesses(pc), amount));
	}
	// a deed in a given hold (Realmforge: sieges and court decisions happen away from the player). hold -1 = where the player is.
	// Witnesses are the people around the player when the player is in that hold, else nobody (then it travels as hearsay).
	std::uint32_t RecordActInHold(const std::string& id, float amount, std::int32_t hold, std::uint32_t about)
	{
		std::scoped_lock l(Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		const Hold here = pc ? HoldOfRef(pc) : Hold::None;
		const Hold h = hold < 0 ? here : (hold < static_cast<std::int32_t>(kHolds) ? static_cast<Hold>(hold) : Hold::None);
		std::vector<std::uint32_t> wit;
		if (pc && h == here && h != Hold::None) wit = Witnesses(pc);
		if (about && std::find(wit.begin(), wit.end(), about) == wit.end()) wit.push_back(about);
		const auto deed = Engine().RecordAct(Lower(id), Now(), h, wit, amount);
		if (deed && about) Engine().SetAbout(deed, about);
		spdlog::info("act {} in {} (amount {}, about {:08X}) -> deed {}", id, h < Hold::Count ? HoldCode(h) : "-", amount, about, deed);
		return deed;
	}
	std::int32_t RecordActIn(SFT*, RE::BSFixedString id, float amount, std::int32_t hold)
	{
		return static_cast<std::int32_t>(RecordActInHold(Str(id), amount, hold, 0));
	}
	void SetWarSide(SFT*, RE::BSFixedString war, RE::BSFixedString side) { std::scoped_lock l(Lock()); Engine().state.warSide[Lower(Str(war))] = Lower(Str(side)); }
	std::int32_t GetBehavior(SFT*, RE::Actor* a)
	{
		if (!a) return 0;
		auto dh = RE::TESDataHandler::GetSingleton();
		auto f = dh ? dh->LookupForm<RE::TESFaction>(0x801, kEsp) : nullptr;
		return f ? a->GetFactionRank(f, false) : 0;
	}
	void Refresh(SFT*) { SweepQuests(false); UpdateNearbyNPCs(); }
	void ForswornTempEnemy(SFT*) { Forsworn::SetTempEnemy("dialogue"); }
	// chronicle: newest deeds first, "day|name|brisanz|visibility"
	std::vector<RE::BSFixedString> GetChronicle(SFT*, std::int32_t max)
	{
		std::scoped_lock l(Lock());
		std::vector<RE::BSFixedString> out;
		auto& ds = Engine().state.deeds;
		for (auto it = ds.rbegin(); it != ds.rend() && static_cast<std::int32_t>(out.size()) < max; ++it) {
			out.emplace_back(std::format("{:.0f}|{}|{:.0f}|{}", it->day, UI::DeedLabel(Engine(), *it), it->news.brisanz, static_cast<int>(it->news.vis)).c_str());
		}
		return out;
	}

	// ETHOS natives (ETHOS_Statistics in ETHOS 1.2.0) and module switches
	std::int32_t GetStat(SFT*, std::int32_t id) { std::scoped_lock l(Lock()); return Engine().Stat(EthosStat(id)); }
	std::int32_t GetTotalKills(SFT*) { std::scoped_lock l(Lock()); return Engine().Stat(EthosStat(0)); }
	std::int32_t GetCounter(SFT*, RE::BSFixedString key) { std::scoped_lock l(Lock()); const auto k = Str(key); const int v = Engine().Stat(k); return v ? v : Engine().Stat(Lower(k)); }
	void ResetStats(SFT*) { std::scoped_lock l(Lock()); Engine().ResetEthosStats(); }
	RE::BSFixedString GetOverlayTexture(SFT*, RE::BSFixedString region, bool good) { return RE::BSFixedString(Ethos::OverlayTexture(Str(region), good)); }
	bool IsOverlayTexture(SFT*, RE::BSFixedString tex) { return Ethos::IsOverlayTexture(Str(tex)); }
	void SetGameStats(SFT*, std::int32_t itemsStolen, std::int32_t horsesStolen, std::int32_t pocketsPicked, std::int32_t murders)
	{
		std::scoped_lock l(Lock());
		Ethos::GameStats() = { itemsStolen, horsesStolen, pocketsPicked, murders, true };
	}
	// LGD_Main.PushStats: the Game.QueryStat values the DLL has no event for, in one batch. seed = event-counted stats,
	// taken once per save so that older saves keep their history (Core::SeedGameStat).
	void SetQueryStats(SFT*, std::vector<RE::BSFixedString> names, std::vector<std::int32_t> values, bool seed)
	{
		std::scoped_lock l(Lock());
		auto& c = Engine();
		const auto n = std::min(names.size(), values.size());
		int jailed = 0, bitten = 0;
		for (std::size_t i = 0; i < n; ++i) {
			const auto name = Str(names[i]);
			if (name.empty()) continue;
			if (seed) { c.SeedGameStat(name, values[i]); continue; }
			const int rise = c.SetGameStat(name, values[i]);
			if (name == "Days Jailed") jailed = rise;
			if (name == "Necks Bitten") bitten = rise;
		}
		if (seed) return;
		// SR_CheckCrimeStatus_Scr and the suspicion rules read the effective values (SR Improved: minus the Gray Cowl part)
		Ethos::GameStats() = { c.GameStat("Items Stolen"), c.GameStat("Horses Stolen"), c.GameStat("Pockets Picked"), c.GameStat("Murders"), true };
		LGD::SetBeastStats(c.GameStat("Necks Bitten"), c.GameStat("Mauls"), c.GameStat("Werewolf Transformations"));
		// a vampire fed: judged at the moment the victim was activated (Game.cpp NoteActivatedActor)
		if (bitten > 0) SKSE::GetTaskInterface()->AddTask([] { FeedingSeen(); });
		if (jailed > 0) {  // served a sentence: the jail act (news, law) once per stay
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto id = c.RecordAct("jail", Now(), HoldOfRef(pc), {}, static_cast<float>(jailed));
			spdlog::info("jailed {} days -> deed {}", jailed, id);
		}
	}
	std::int32_t BuyTitleIndex(SFT*, std::int32_t i) { return LGD::Herald::Buy(i); }
	// drinks (interface for Heartbound, see native/include/LegendeAPI.h)
	std::int32_t GiveDrink(SFT*, RE::Actor* giver, RE::Actor* receiver, RE::TESForm* drink) { return LGD::Drunk::GiveDrink(giver, receiver, drink ? drink->GetFormID() : 0); }
	std::int32_t GetDrunkLevel(SFT*, RE::Actor* a) { return LGD::Drunk::Level(a); }
	bool         IsAlcohol(SFT*, RE::TESForm* f) { return f && LGD::Drunk::IsAlcohol(f->GetFormID()); }
	void SetBeastStats(SFT*, std::int32_t necks, std::int32_t mauls, std::int32_t ww) { LGD::SetBeastStats(necks, mauls, ww); }
	void SetMoral(SFT*, float v) { Ethos::SetMoral(v); Ethos::ApplyLook(); }
	bool IsModuleOn(SFT*, RE::BSFixedString name)
	{
		std::scoped_lock l(Lock());
		auto& s = Engine().settings;
		auto n = Lower(Str(name));
		if (n == "transformation") return s.transformation;
		if (n == "outcast") return s.outcast;
		if (n == "moral") return s.moral;
		if (n == "rewards") return s.rewards;
		if (n == "statistics") return s.statistics;
		if (n == "greetings") return s.greetings;
		if (n == "npcbehavior") return s.npcBehavior;
		if (n == "news") return s.news;
		if (n == "standing") return s.standing;
		if (n == "titles") return s.titles;
		if (n == "vampirewerewolf") return s.vampireWerewolf;
		if (n == "gameeffects") return s.gameEffects;
		if (n == "factionsletters") return s.factionsLetters;
		if (n == "relationships") return s.relationships;
		if (n == "notifications") return s.notifications;
		return false;
	}

	// test entry: book commands, plus remark:<hex npc> (a passer-by remark now) and about:<act>:<hex npc> (Legende_RecordActAbout)
	void DebugBook(SFT*, RE::BSFixedString cmd)
	{
		const std::string c = Str(cmd);
		if (c.starts_with("remark:")) {
			const auto id = static_cast<RE::FormID>(std::strtoul(c.c_str() + 7, nullptr, 16));
			SKSE::GetTaskInterface()->AddTask([id] {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (!a || !pc) return;
				std::scoped_lock l(Lock());
				auto L = ListenerOf(a);
				auto J = Engine().Judge(L, PersonalOf(a), PlayerAppearance(), Now());
				Remarks::Force();
				Remarks::Passing(a, J, L, 100.0f);
			});
			return;
		}
		if (c.starts_with("say:")) {  // say:<hex npc>[:<distance>[:w]] - a passing remark in this person's Legende voice now (voice test)
			char* end = nullptr;
			const auto id = static_cast<RE::FormID>(std::strtoul(c.c_str() + 4, &end, 16));
			const float dist = end && *end == ':' ? std::strtof(end + 1, nullptr) : 150.0f;
			const bool whisper = c.ends_with(":w");  // say:<npc>:<distance>:w - as a whisper
			SKSE::GetTaskInterface()->AddTask([id, dist, whisper] { std::scoped_lock l(Lock()); Remarks::DebugSay(RE::TESForm::LookupByID<RE::Actor>(id), dist, whisper); });
			return;
		}
		if (c.starts_with("hear:")) {  // hear:<hex npc>[:<deed id>] - this NPC now knows the deed (default: the newest) as a witness
			const auto colon = c.find(':', 5);
			const auto npc = static_cast<std::uint32_t>(std::strtoul(c.substr(5, colon == std::string::npos ? std::string::npos : colon - 5).c_str(), nullptr, 16));
			const auto deed = colon == std::string::npos ? 0u : static_cast<std::uint32_t>(std::strtoul(c.c_str() + colon + 1, nullptr, 10));
			std::scoped_lock l(Lock());
			auto& ds = Engine().state.deeds;
			auto it = deed ? std::find_if(ds.begin(), ds.end(), [&](const Legende::Deed& d) { return d.id == deed; }) : (ds.empty() ? ds.end() : ds.end() - 1);
			if (it == ds.end() || !npc) { spdlog::info("debug hear: no such deed"); return; }
			if (std::find(it->witnesses.begin(), it->witnesses.end(), npc) == it->witnesses.end()) it->witnesses.push_back(npc);
			spdlog::info("debug hear: {:08X} knows deed {} ({})", npc, it->id, it->key);
			return;
		}
		if (c.starts_with("estdays:")) {  // estdays:<n> - settle n property days now (the game clock stays; test of raids, events, crates)
			const int n = std::clamp(std::atoi(c.c_str() + 8), 1, 60);
			SKSE::GetTaskInterface()->AddTask([n] {
				std::scoped_lock l(Lock());
				auto& s = Engine().state.stats;
				s["estate_day"] = static_cast<std::int32_t>(Now()) - n;
				Estates::Tick();
			});
			return;
		}
		if (c.starts_with("contract:")) {  // test: the courier brings a contract now (0 Jarl, 1 Companions, 2 Thieves Guild)
			const int issuer = std::atoi(c.c_str() + 9);
			SKSE::GetTaskInterface()->AddTask([issuer] { std::scoped_lock l(Lock()); Contracts::DebugOffer(issuer); });
			return;
		}
		if (c == "estdragon") {
			SKSE::GetTaskInterface()->AddTask([] {
				std::scoped_lock l(Lock());
				if (auto pc = RE::PlayerCharacter::GetSingleton()) Estates::OnDragonSlain(HoldOfRef(pc));
			});
			return;
		}
		if (c.starts_with("about:")) {
			const auto colon = c.find(':', 6);
			if (colon == std::string::npos) return;
			const std::string act = c.substr(6, colon - 6);
			const auto id = static_cast<std::uint32_t>(std::strtoul(c.c_str() + colon + 1, nullptr, 16));
			SKSE::GetTaskInterface()->AddTask([act, id] { Legende_RecordActAbout(act.c_str(), 1.0f, id); });
			return;
		}
		Book::Debug(c);
	}
	void DebugEstateMigrate(SFT*) { Estates::DebugRemigrate(); }
	// test 1.3.4: a "seen raising the dead" entry at the old price (-10, daedric 1.5) seen by this actor, then the fix again
	void DebugNecroOld(SFT*, RE::Actor* witness)
	{
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			Legende::Deed d;
			d.key = "necromancy_seen"; d.day = Now(); d.moral = -10; d.axes.daedric = 1.5f;
			if (auto* r = c.data.Act("necromancy_seen"); r && r->news) d.news = *r->news;
			if (witness) d.witnesses.push_back(witness->GetFormID());
			c.AddDeed(std::move(d));
			c.state.stats.erase("fix135_necromancy");
			spdlog::info("test: old necromancy entry added (witness {:X}), moral {:.1f}", witness ? witness->GetFormID() : 0u, c.Moral());
		}
		FixNecromancyDeeds();
	}
	// test 1.3.4 Isekai Hero without the mod: fake / tier / rebirth / state / see / forget / granted / pay / gift / own (IsekaiHero.cpp)
	std::int32_t DebugIsekai(SFT*, RE::BSFixedString what, std::int32_t a, std::int32_t b) { return Isekai::Debug(what.c_str(), a, b); }
	// test (1.3.4 dragon talk): title <id> | worn | greet (a = voiced NPC) | everyday | deed (a dragon slain, witnessed here) | headline | global
	std::int32_t DebugDragon(SFT*, RE::BSFixedString whatIn, RE::Actor* a)
	{
		std::string what = whatIn.c_str();
		std::ranges::transform(what, what.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
		std::scoped_lock l(Lock());
		auto& c = Engine();
		if (what.starts_with("title ")) { c.state.activeTitle = what.substr(6); c.state.ownedTitles.insert(c.state.activeTitle); return 1; }
		if (what == "deed") {  // a dragon slain, seen by the people loaded nearby
			auto pc = RE::PlayerCharacter::GetSingleton();
			std::vector<std::uint32_t> w;
			if (auto pl = RE::ProcessLists::GetSingleton())
				for (auto& h : pl->highActorHandles)
					if (auto x = h.get(); x && !x->IsDead() && w.size() < 24) w.push_back(x->GetFormID());
			Legende::KillInfo k;  // the same path as a real dragon kill (Events.cpp): the kill rule matches the race
			k.races = { "DragonRace" };
			k.where = HoldOfRef(pc);
			k.witnesses = w;
			return c.RecordKill(k, Now()) != 0 ? static_cast<std::int32_t>(w.size()) : -1;
		}
		if (what == "headline") return Herald::DebugHeadlineIsDragon();
		if (what == "global") { auto g = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESGlobal>(0xC88, "LegendeStimmen.esp"); return g ? static_cast<std::int32_t>(g->value) : -1; }
		return Remarks::DebugDragon(what, a);
	}
	void DebugMissiveP(SFT*, RE::TESQuest* q, bool done) { DebugMissive(q, done); }
	// test: set one of Legende's own counters (state.stats, the same keys GetCounter reads); 0 removes it
	// test: the same as Realmforge's RulerChanged message (LegendeAPI.h)
	void DebugRuler(SFT*, std::int32_t hold, std::int32_t kind) { Realm::SetRuler(hold, static_cast<std::uint32_t>(kind), 0); }
	void DebugSetCounter(SFT*, RE::BSFixedString key, std::int32_t value)
	{
		std::scoped_lock l(Lock());
		auto& st = Engine().state.stats;
		if (value) st[Str(key)] = value; else st.erase(Str(key));
		spdlog::info("debug counter {} = {}", Str(key), value);
		RequestUpdate(Upd::kAll);
	}
	// test: news as if it had happened some days ago (it spreads over days; a game time jump crashes this setup)
	void DebugAgeNews(SFT*, float days)
	{
		std::scoped_lock l(Lock());
		for (auto& d : Engine().state.deeds) { d.day -= days; d.spreadFrom -= days; }
		spdlog::info("debug: news aged by {} days", days);
		RequestUpdate(Upd::kAll);
	}
	// test: let an NPC start the gesture set of a reaction (Behavior number) as if it had chosen it; logged by Gestures::Play
	void DebugGesture(SFT*, RE::Actor* a, std::int32_t behavior)
	{
		if (!a || behavior <= 0 || behavior >= static_cast<std::int32_t>(Legende::Behavior::Count)) return;
		// Papyrus natives run on the script thread: animation events only from the main thread
		SKSE::GetTaskInterface()->AddTask([h = a->GetHandle(), behavior] {
			if (auto p = h.get()) Gestures::Start(p.get(), static_cast<Legende::Behavior>(behavior), ListenerOf(p.get()), 100.0f);
		});
	}
	// test (1.2.3): dump an actor's raw memory to find the engine's "don't move" / "restrained" fields
	void DebugDump(SFT*, RE::Actor* a, RE::BSFixedString tag)
	{
		if (!a) return;
		const auto* p = reinterpret_cast<const std::uint8_t*>(a);
		std::string hex;
		for (std::size_t i = 0; i < 0x2B0; ++i) hex += fmt::format("{:02x}", p[i]);
		spdlog::info("dump {} held {}: {}", tag.c_str(), HeldInPlace(a), hex);
	}
	// test: start a whole reaction on an NPC (reactor alias with its package, gestures, end after half an hour)
	void DebugReact(SFT*, RE::Actor* a, std::int32_t behavior)
	{
		if (!a || behavior <= 0 || behavior >= static_cast<std::int32_t>(Legende::Behavior::Count)) return;
		SKSE::GetTaskInterface()->AddTask([h = a->GetHandle(), behavior] {
			if (auto p = h.get()) DebugStartReaction(p.get(), static_cast<Legende::Behavior>(behavior));
		});
	}
	// test: evaluate a quest's dialogue conditions / a topic's info conditions on an NPC (speaker) towards the player;
	// every condition and its result goes to the log ("cond ...")
	void DebugConditions(SFT*, RE::Actor* a, RE::TESForm* f)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!a || !pc) return;
		if (!f) { spdlog::info("cond: no form given"); return; }
		auto items = [&](const RE::TESCondition& c, const std::string& what) {
			int i = 0;
			for (auto it = c.head; it; it = it->next, ++i) {
				RE::ConditionCheckParams p(a, pc);
				const bool ok = it->IsTrue(p);
				const auto& d = it->data;
				const float cmp = d.flags.global ? (d.comparisonValue.g ? d.comparisonValue.g->value : -999.0f) : d.comparisonValue.f;
				if (!ok) spdlog::info("cond {} #{}: function {} op {} value {} -> false", what, i, static_cast<int>(d.functionData.function.get()),
					static_cast<int>(d.flags.opCode), cmp);
			}
			spdlog::info("cond {}: {} items, all true: {}", what, i, c.IsTrue(a, pc));
		};
		if (auto q = f->As<RE::TESQuest>()) items(q->objConditions, fmt::format("quest {}", q->GetFormEditorID()));
		else if (auto t = f->As<RE::TESTopic>()) {
			static bool once = false;
			if (!once) {  // once per session: topics with no lines in the game, per plugin (lazy loading or dropped lines?)
				once = true;
				std::map<std::string, std::pair<int, int>> per;
				if (auto dh = RE::TESDataHandler::GetSingleton())
					for (auto tp : dh->GetFormArray<RE::TESTopic>()) {
						auto file = tp ? tp->GetFile(0) : nullptr;
						auto& e = per[file ? std::string(file->GetFilename()) : "?"];
						++e.first;
						if (tp->numTopicInfos == 0) ++e.second;
					}
				for (auto& [fn, e] : per)
					if (e.second > 0 || fn.starts_with("Legende") || fn == "Skyrim.esm" || fn.starts_with("Outfit"))
						spdlog::info("cond topics {}: {} topics, {} without lines", fn, e.first, e.second);
				// do the INFO forms of the voice plugins exist at all, and which topic do they hang on?
				std::map<std::string, int> infos;
				{
					auto [all, lock] = RE::TESForm::GetAllForms();
					RE::BSReadLockGuard g(lock);
					if (all)
						for (auto& [id, form] : *all) {
							if (!form || form->GetFormType() != RE::FormType::Info) continue;
							auto file = form->GetFile(0);
							std::string fn = file ? std::string(file->GetFilename()) : "?";
							if (!fn.starts_with("LegendeStimmen") && !fn.starts_with("Outfit")) continue;
							auto inf = static_cast<RE::TESTopicInfo*>(form);
							auto tp = inf->parentTopic;
							++infos[fmt::format("{} topic {:08X} {} (topic has {})", fn, tp ? tp->GetFormID() : 0u, tp ? tp->GetFormEditorID() : "-",
								tp ? tp->numTopicInfos : 0u)];
						}
				}
				for (auto& [k, n] : infos) spdlog::info("cond infos {}: {} forms", k, n);
				// hello topics: loaded or empty, by whether their quest runs (which rule decides when lines are there?)
				std::map<std::string, int> hello;
				int shown = 0;
				if (auto dh = RE::TESDataHandler::GetSingleton())
					for (auto tp : dh->GetFormArray<RE::TESTopic>()) {
						if (!tp || tp->data.subtype.get() != RE::DIALOGUE_DATA::Subtype::kHello) continue;
						auto file = tp->GetFile(0);
						std::string fn = file ? std::string(file->GetFilename()) : "?";
						const bool run = tp->ownerQuest && tp->ownerQuest->IsRunning();
						const bool sge = tp->ownerQuest && tp->ownerQuest->data.flags.any(RE::QuestFlag::kStartsEnabled);
						++hello[fmt::format("{} quest {} sge {} -> {}", fn.starts_with("LegendeStimmen") ? fn : "others", run ? "running" : "stopped",
							sge, tp->numTopicInfos ? "lines" : "empty")];
						if (sge && !tp->numTopicInfos && shown < 40) {
							++shown;
							spdlog::info("cond hello empty with sge quest: {:08X} {} ({}) quest {} flags {:X} type {} prio {}", tp->GetFormID(), tp->GetFormEditorID(), fn,
								tp->ownerQuest->GetFormEditorID(), static_cast<unsigned>(tp->ownerQuest->data.flags.underlying()),
								static_cast<int>(tp->ownerQuest->data.questType.get()), tp->ownerQuest->data.priority);
						}
						if (sge && tp->numTopicInfos && (fn.starts_with("Outfit") || fn.starts_with("Naked")) && shown < 44) {
							++shown;
							spdlog::info("cond hello loaded with sge quest: {:08X} {} ({}) quest {} flags {:X} type {} prio {}", tp->GetFormID(), tp->GetFormEditorID(), fn,
								tp->ownerQuest->GetFormEditorID(), static_cast<unsigned>(tp->ownerQuest->data.flags.underlying()),
								static_cast<int>(tp->ownerQuest->data.questType.get()), tp->ownerQuest->data.priority);
						}
					}
				for (auto& [k, n] : hello) spdlog::info("cond hello {}: {}", k, n);
			}
			spdlog::info("cond topic {:08X} {}: {} infos, first file offset {:X}, file {}, quest {:08X} branch {:08X} flags {:X} files {}", t->GetFormID(),
				t->GetFormEditorID(), t->numTopicInfos, t->firstFileOffset, t->GetFile(0) ? t->GetFile(0)->GetFilename() : "?",
				t->ownerQuest ? t->ownerQuest->GetFormID() : 0u, t->ownerBranch ? t->ownerBranch->GetFormID() : 0u, t->GetFormFlags(),
				t->sourceFiles.array ? t->sourceFiles.array->size() : 0u);
			for (std::uint32_t k = 0; k < t->numTopicInfos && k < 96; ++k)
				if (auto inf = t->topicInfos[k]) items(inf->objConditions, fmt::format("info {:08X}", inf->GetFormID()));
		}
		else if (auto inf = f->As<RE::TESTopicInfo>()) items(inf->objConditions, fmt::format("info {:08X}", inf->GetFormID()));
		else spdlog::info("cond: form {:08X} type {} not handled", f->GetFormID(), static_cast<int>(f->GetFormType()));
	}
	// test: the landscape texture under the player (LTEX form, its plugin, diffuse and normal map, material); also logged
	// test: every drawn shape of an actor (third person) with its lighting shader values - glossiness (specular power),
	// specular strength/colour, the lighting flags and the textures (user report: player's body turned matte)
	void DebugSkin(SFT*, RE::Actor* a)
	{
		if (!a) return;
		SKSE::GetTaskInterface()->AddTask([h = a->GetHandle()] {
			auto p = h.get();
			auto root = p ? p->Get3D(false) : nullptr;
			if (!root) { spdlog::info("skin: no 3D"); return; }
			RE::BSVisit::TraverseScenegraphGeometries(root, [](RE::BSGeometry* g) {
				auto prop = g->GetGeometryRuntimeData().shaderProperty.get();
				auto sp = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
				if (!sp) return RE::BSVisit::BSVisitControl::kContinue;
				auto m = static_cast<RE::BSLightingShaderMaterialBase*>(sp->material);
				using F = RE::BSShaderProperty::EShaderPropertyFlag;
				std::string tex;
				if (m && m->GetFeature() == RE::BSShaderMaterial::Feature::kFaceGenRGBTint) {
					auto t = static_cast<RE::BSLightingShaderMaterialFacegenTint*>(m);
					tex += fmt::format(" tint {:.3f}/{:.3f}/{:.3f}", t->tintColor.red, t->tintColor.green, t->tintColor.blue);
				}
				if (m && m->textureSet)
					for (int i = 0; i < 8; ++i) {
						auto t = m->textureSet->GetTexturePath(static_cast<RE::BSTextureSet::Texture>(i));
						tex += fmt::format(" t{}={}", i, t ? t : "");
					}
				spdlog::info("skin shape '{}' hidden {} feature {} gloss {:.2f} specScale {:.2f} specColor {:.2f}/{:.2f}/{:.2f} alpha {:.2f} "
				             "specular {} soft {} rim {} back {} msn {} facegenTint {}{}",
					g->name.c_str(), g->GetFlags().any(RE::NiAVObject::Flag::kHidden), m ? static_cast<int>(m->GetFeature()) : -1,
					m ? m->specularPower : -1.f, m ? m->specularColorScale : -1.f, m ? m->specularColor.red : -1.f, m ? m->specularColor.green : -1.f,
					m ? m->specularColor.blue : -1.f, m ? m->materialAlpha : -1.f,
					sp->flags.any(F::kSpecular), sp->flags.any(F::kSoftLighting), sp->flags.any(F::kRimLighting), sp->flags.any(F::kBackLighting),
					sp->flags.any(F::kModelSpaceNormals), sp->flags.any(F::kFaceGenRGBTint), tex);
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		});
	}
	// test: equip / unequip the way outfit mods do it natively (ActorEquipManager, apply now) - to compare with Papyrus
	// EquipItem/UnequipItem (queued), which leaves the COR body without its normal map
	void DebugEquipNative(SFT*, RE::Actor* a, RE::TESForm* item, bool equip)
	{
		if (!a || !item) return;
		SKSE::GetTaskInterface()->AddTask([h = a->GetHandle(), id = item->GetFormID(), equip] {
			auto p = h.get();
			auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
			auto mgr = RE::ActorEquipManager::GetSingleton();
			if (!p || !obj || !mgr) return;
			if (equip) mgr->EquipObject(p.get(), obj, nullptr, 1, nullptr, false, false, false, true);
			else mgr->UnequipObject(p.get(), obj, nullptr, 1, nullptr, false, false, false, true);
			spdlog::info("equip native {} {:08X}", equip ? "on" : "off", id);
		});
	}
	RE::BSFixedString DebugLandTexture(SFT*)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto tes = RE::TES::GetSingleton();
		if (!pc || !tes) return "";
		const auto pos = pc->GetPosition();
		auto lt = tes->GetLandTexture(pos);
		std::string out;
		if (!lt) out = "no landscape here (interior or on an object)";
		else {
			auto file = lt->GetFile(0);
			out = std::format("LTEX {:08X} ({}) {}", lt->GetFormID(), file ? file->GetFilename() : "?", lt->GetFormEditorID() ? lt->GetFormEditorID() : "");
			if (auto ts = lt->textureSet) {
				auto f2 = ts->GetFile(0);
				out += std::format(" | TXST {:08X} ({}) diffuse={} normal={}", ts->GetFormID(), f2 ? f2->GetFilename() : "?",
					ts->textures[0].textureName.c_str(), ts->textures[1].textureName.c_str());
			}
			if (auto m = lt->materialType) out += std::format(" | material {}", m->materialName.c_str());
		}
		out += std::format(" | at {:.0f} {:.0f} {:.0f}", pos.x, pos.y, pos.z);
		spdlog::info("land texture: {}", out);
		return out;
	}
	// test: the reference a quest alias points to (Papyrus test tools can not hand aliases around)
	RE::TESObjectREFR* DebugAliasRef(SFT*, RE::TESQuest* q, RE::BSFixedString name)
	{
		if (!q) return nullptr;
		for (auto a : q->aliases)
			if (a && _stricmp(a->aliasName.c_str(), name.c_str()) == 0)
				if (auto ra = skyrim_cast<RE::BGSRefAlias*>(a)) return ra->GetReference();
		return nullptr;
	}

	bool Register(RE::BSScript::IVirtualMachine* vm)
	{
		constexpr auto S = "LGD_Core";
		vm->RegisterFunction("GetVersion", S, GetVersion);
		vm->RegisterFunction("GetMoral", S, GetMoral);
		vm->RegisterFunction("GetFame", S, GetFame);
		vm->RegisterFunction("IsOutcast", S, IsOutcast);
		vm->RegisterFunction("GetOverlayPhase", S, GetOverlayPhase);
		vm->RegisterFunction("GetStanding", S, GetStanding);
		vm->RegisterFunction("GetAxis", S, GetAxis);
		vm->RegisterFunction("GetLevel", S, GetLevel);
		vm->RegisterFunction("GetOpinion", S, GetOpinion);
		vm->RegisterFunction("GetAddress", S, GetAddress);
		vm->RegisterFunction("GetHeadline", S, GetHeadline);
		vm->RegisterFunction("GetRelationshipMod", S, GetRelationshipMod);
		vm->RegisterFunction("GetTitle", S, GetTitle);
		vm->RegisterFunction("Translate", S, Translate);
		vm->RegisterFunction("GetUnlockedTitles", S, GetUnlockedTitles);
		vm->RegisterFunction("SetTitle", S, SetTitle);
		vm->RegisterFunction("BuyTitle", S, BuyTitle);
		vm->RegisterFunction("RecordAct", S, RecordAct);
		vm->RegisterFunction("RecordActIn", S, RecordActIn);
		vm->RegisterFunction("SetWarSide", S, SetWarSide);
		vm->RegisterFunction("GetBehavior", S, GetBehavior);
		vm->RegisterFunction("Refresh", S, Refresh);
		vm->RegisterFunction("ForswornTempEnemy", S, ForswornTempEnemy);
		vm->RegisterFunction("GetChronicle", S, GetChronicle);
		vm->RegisterFunction("GetStat", S, GetStat);
		vm->RegisterFunction("GetTotalKills", S, GetTotalKills);
		vm->RegisterFunction("GetCounter", S, GetCounter);
		vm->RegisterFunction("ResetStats", S, ResetStats);
		vm->RegisterFunction("GetOverlayTexture", S, GetOverlayTexture);
		vm->RegisterFunction("IsOverlayTexture", S, IsOverlayTexture);
		vm->RegisterFunction("SetGameStats", S, SetGameStats);
		vm->RegisterFunction("SetQueryStats", S, SetQueryStats);
		vm->RegisterFunction("SetMoral", S, SetMoral);
		vm->RegisterFunction("SetBeastStats", S, SetBeastStats);
		vm->RegisterFunction("BuyTitleIndex", S, BuyTitleIndex);
		vm->RegisterFunction("GiveDrink", S, GiveDrink);
		vm->RegisterFunction("GetDrunkLevel", S, GetDrunkLevel);
		vm->RegisterFunction("IsAlcohol", S, IsAlcohol);
		vm->RegisterFunction("IsModuleOn", S, IsModuleOn);
		vm->RegisterFunction("DebugBook", S, DebugBook);
		vm->RegisterFunction("DebugEstateMigrate", S, DebugEstateMigrate);
		vm->RegisterFunction("DebugNecroOld", S, DebugNecroOld);
		vm->RegisterFunction("DebugIsekai", S, DebugIsekai);
		vm->RegisterFunction("DebugDragon", S, DebugDragon);
		vm->RegisterFunction("DebugAliasRef", S, DebugAliasRef);
		vm->RegisterFunction("DebugMissive", S, DebugMissiveP);
		vm->RegisterFunction("DebugGesture", S, DebugGesture);
		vm->RegisterFunction("DebugSetCounter", S, DebugSetCounter);
		vm->RegisterFunction("DebugRuler", S, DebugRuler);
		vm->RegisterFunction("DebugAgeNews", S, DebugAgeNews);
		vm->RegisterFunction("DebugReact", S, DebugReact);
		vm->RegisterFunction("DebugDump", "LGD_TestOStim", DebugDump);  // test script only, not shipped
		vm->RegisterFunction("DebugConditions", S, DebugConditions);
		vm->RegisterFunction("DebugLandTexture", S, DebugLandTexture);
		vm->RegisterFunction("DebugSkin", S, DebugSkin);
		vm->RegisterFunction("DebugEquipNative", S, DebugEquipNative);
		return true;
	}

	// Nothing of Legende runs before the first save is loaded or a new game starts: no game event sinks, no ticker, no book
	// view (Prisma UI / Magelight UI). The start phase up to the main menu stays untouched (ILS reports, 24.12.).
	bool StartOnFirstGame()
	{
		static bool started = false;
		if (started) return false;
		started = true;
		RegisterEvents();
		StartTicker();
		Book::Init();
		spdlog::info("Legende started (first game load)");
		return true;
	}

	// "coc" from the main menu sends neither kPostLoadGame nor kNewGame: the first closing loading screen with the player
	// placed in a cell starts Legende then (before the main menu the player has no cell, so nothing happens there)
	struct FirstGameSink : RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* ev, RE::BSTEventSource<RE::MenuOpenCloseEvent>* src) override
		{
			if (ev && !ev->opening && ev->menuName == RE::LoadingMenu::MENU_NAME) {
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (pc && pc->GetParentCell()) {
					if (src) src->RemoveEventSink(this);
					if (StartOnFirstGame()) SettleAfterLoad();
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	} g_firstGame;

	void OnMessage(SKSE::MessagingInterface::Message* m)
	{
		if (m->type == SKSE::MessagingInterface::kPostLoad) {
			ConnectTranslationFramework();  // optional Polyglot - In-Game Translation Framework
		} else if (m->type == SKSE::MessagingInterface::kDataLoaded) {
			LoadSettings();
			LoadData();
			Integr::Init();
			Ethos::Init();
			Drunk::Init();
			Letters::Init();
			Intimacy::Init();
			Afdi::Init();
			Guild::Init();
			Isekai::Init();
			if (auto ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_firstGame);
			spdlog::info("Legende ready");
		} else if (m->type == SKSE::MessagingInterface::kPostLoadGame) {
			StartOnFirstGame();
			SettleAfterLoad();
			ResetTransient();
			Isekai::ResetTransient();
			SweepQuests(true);  // quests finished before installing Legende
			FixNecromancyDeeds();  // 1.3.4
			LogThanes();
			Ethos::OnGameStart();
			Book::GivePower(m->type == SKSE::MessagingInterface::kNewGame ? "new game" : "save loaded");
			Estates::OnLoad();
			Drunk::OnLoad();
			Forsworn::OnLoad();
		} else if (m->type == SKSE::MessagingInterface::kNewGame) {
			StartOnFirstGame();
			SettleAfterLoad();
			ResetTransient();
			Isekai::ResetTransient();
			Ethos::OnGameStart();
			Book::GivePower(m->type == SKSE::MessagingInterface::kNewGame ? "new game" : "save loaded");
			Estates::OnLoad();
			Drunk::OnLoad();
			Forsworn::OnLoad();
		}
	}

	void SetupLog()
	{
		auto dir = SKSE::log::log_directory();
		if (!dir) return;
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*dir / "Legende.log").string(), true);
		auto log = std::make_shared<spdlog::logger>("Legende", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		log->set_pattern("[%H:%M:%S] [%l] %v");
		spdlog::set_default_logger(std::move(log));
	}
}

// ---------------------------------------------------------------------- Realmforge: who rules each hold
namespace LGD::Realm
{
	namespace
	{
		std::array<std::atomic<std::uint8_t>, Legende::kHolds> g_kind{};  // LegendeAPI::RulerChanged::rulerKind
	}
	void SetRuler(std::int32_t hold, std::uint32_t kind, std::uint32_t jarl)
	{
		if (hold < 0 || hold >= static_cast<std::int32_t>(Legende::kHolds) || kind > 3) return;
		g_kind[hold] = static_cast<std::uint8_t>(kind);
		spdlog::info("realmforge: {} ruled by {} (jarl {:08X})", Legende::HoldCode(static_cast<Legende::Hold>(hold)),
			kind == 1 ? "the player" : kind == 2 ? "the Empire" : kind == 3 ? "the Stormcloaks" : "vanilla", jarl);
	}
	bool PlayerRules(Legende::Hold h) { return h < Legende::Hold::Count && g_kind[static_cast<std::size_t>(h)] == 1; }
	void Clear() { for (auto& k : g_kind) k = 0; }
}

// ---------------------------------------------------------------------- C API (GetProcAddress) for Heartbound and Realmforge
extern "C"
{
	// Realmforge: a deed in a given hold (hold -1 = where the player is; 0 WR 1 FK 2 RE 3 HA 4 HJ 5 PA 6 WI 7 EM 8 RI 9 SO)
	__declspec(dllexport) std::uint32_t Legende_RecordActIn(const char* id, float amount, std::int32_t hold, std::uint32_t about)
	{
		return id ? RecordActInHold(id, amount, hold, about) : 0;
	}
	// Realmforge: who rules a hold, as LegendeAPI::RulerChanged. A direct call: the SKSE message only reaches Legende from
	// plugins that load before LegendeCore (a listener with sender nullptr only covers those), Realmforge loads after it.
	__declspec(dllexport) void Legende_SetRuler(std::int32_t hold, std::uint32_t kind, std::uint32_t jarl)
	{
		LGD::Realm::SetRuler(hold, kind, jarl);
	}
	// standing in a hold, same scale as LGD_Core.GetStanding (hold -1 = where the player is)
	__declspec(dllexport) float Legende_GetStanding(std::int32_t hold)
	{
		std::scoped_lock l(LGD::Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		const auto h = hold < 0 ? (pc ? LGD::HoldOfRef(pc) : Legende::Hold::None) : static_cast<Legende::Hold>(hold);
		if (h >= Legende::Hold::Count) return 0.0f;
		return LGD::Engine().HoldStanding(h, LGD::Now());
	}
	// Heartbound pushes its personal relation so that own experience can outweigh hearsay.
	__declspec(dllexport) void Legende_SetPersonal(std::uint32_t npc, float aff, float trust, float hoursTogether, std::int32_t stage)
	{
		std::scoped_lock l(Lock());
		PersonalCache()[npc] = { aff, trust, hoursTogether, stage };
	}
	// out[0]=charm add, [1]=attraction add, [2]=initiative mult, [3]=first affection, [4]=first trust, [5]=weight
	__declspec(dllexport) bool Legende_GetRelationshipMod(std::uint32_t npc, float* out)
	{
		if (!out) return false;
		auto a = RE::TESForm::LookupByID<RE::Actor>(npc);
		if (!a) return false;
		std::scoped_lock l(Lock());
		auto L = ListenerOf(a);
		auto ap = PlayerAppearance();
		auto m = Engine().Relationship(Engine().Judge(L, PersonalOf(a), ap, Now()), L, ap);
		out[0] = m.charm; out[1] = m.attraction; out[2] = m.initiativeMult; out[3] = m.firstAff; out[4] = m.firstTrust; out[5] = m.weight;
		return true;
	}
	// same as Legende_GetRelationshipMod, plus out[6] = friendliness (reputation as a friend, -10..10); count = size of out
	__declspec(dllexport) bool Legende_GetRelationshipMod2(std::uint32_t npc, float* out, std::int32_t count)
	{
		if (!out || count < 6) return false;
		auto a = RE::TESForm::LookupByID<RE::Actor>(npc);
		if (!a) return false;
		std::scoped_lock l(Lock());
		auto L = ListenerOf(a);
		auto ap = PlayerAppearance();
		auto m = Engine().Relationship(Engine().Judge(L, PersonalOf(a), ap, Now()), L, ap);
		out[0] = m.charm; out[1] = m.attraction; out[2] = m.initiativeMult; out[3] = m.firstAff; out[4] = m.firstTrust; out[5] = m.weight;
		if (count > 6) out[6] = m.friendliness;
		return true;
	}
	// relationship stories this NPC knows (seen or heard), strongest first; returns how many were written (LegendeAPI::Story)
	__declspec(dllexport) std::int32_t Legende_GetHeardStories(std::uint32_t npc, LegendeAPI::Story* out, std::int32_t max)
	{
		if (!out || max <= 0) return 0;
		auto a = RE::TESForm::LookupByID<RE::Actor>(npc);
		if (!a) return 0;
		std::scoped_lock l(Lock());
		const auto stories = Engine().StoriesHeard(ListenerOf(a), Now());
		std::int32_t n = 0;
		for (auto& s : stories) {
			if (n >= max) break;
			LegendeAPI::Story& o = out[n++];
			o = {};
			o.deedId = s.deedId;
			strncpy_s(o.act, s.act.c_str(), _TRUNCATE);
			o.strength = s.strength;
			o.day = static_cast<float>(s.day);
			o.about = s.about;
			o.witnessed = s.witnessed ? 1 : 0;
		}
		return n;
	}
	__declspec(dllexport) float Legende_GetMoral() { std::scoped_lock l(Lock()); return Engine().Moral(); }
	__declspec(dllexport) float Legende_GetFame() { std::scoped_lock l(Lock()); return Engine().Fame(); }
	// relationship events from Heartbound become deeds (marriage, affair_discovered, divorce_or_breakup)
	__declspec(dllexport) std::uint32_t Legende_RecordAct(const char* id, float amount)
	{
		if (!id) return 0;
		std::scoped_lock l(Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		return Engine().RecordAct(id, Now(), HoldOfRef(pc), Witnesses(pc), amount);
	}
	// the same, remembering whom it concerns (partner_mistreated, friend_betrayed, ...): Legende_GetHeardStories reports it as "about"
	__declspec(dllexport) std::uint32_t Legende_RecordActAbout(const char* id, float amount, std::uint32_t about)
	{
		if (!id) return 0;
		std::scoped_lock l(Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto wit = Witnesses(pc);
		if (about && std::find(wit.begin(), wit.end(), about) == wit.end()) wit.push_back(about);  // she knows what happened to her
		const auto deed = Engine().RecordAct(id, Now(), HoldOfRef(pc), wit, amount);
		Engine().SetAbout(deed, about);
		spdlog::info("heartbound: {} about {:08X} -> deed {}", id, about, deed);
		return deed;
	}
}

#ifndef LEGENDE_BUILD17  // the 1.7 beta build (native/build17) gets this from the library's plugin rule
using namespace std::literals;
// one DLL for SE 1.5.97 and AE 1.6.x: all game addresses come from the Address Library (no fixed offsets),
// version-dependent structs go through CommonLibSSE-NG's runtime accessors. VR is not supported.
SKSEPluginInfo(
	.Version = { 1, 3, 0, 0 },
	.Name = "LegendeCore"sv,
	.Author = "LencevioX"sv,
	.SupportEmail = ""sv,
	.StructCompatibility = SKSE::StructCompatibility::Independent,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary
)
#endif

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* skse)
{
	if (skse->IsEditor() || REL::Module::IsVR()) return false;
	SKSE::Init(skse);
	SetupLog();
	// each DLL only on the game it was built for: the 1.7 beta build is untested on 1.5.97/1.6, the normal one on 1.7
	{
		const auto ver = REL::Module::get().version();
#ifdef LEGENDE_BUILD17
		if (ver < REL::Version(1, 7, 0, 0)) {
			spdlog::error("This is the Skyrim 1.7 beta DLL, but the game is {}. Install the normal SE/AE file of Legende instead. Legende stays off.", ver.string());
			return false;
		}
#else
		if (ver >= REL::Version(1, 7, 0, 0)) {
			spdlog::error("This DLL is for Skyrim 1.5.97 and 1.6.x, but the game is {}. Install the Skyrim 1.7 beta file of Legende instead. Legende stays off.", ver.string());
			return false;
		}
#endif
	}
	LGD::LoadTranslation();  // before the menus register their names
	auto serial = SKSE::GetSerializationInterface();
	serial->SetUniqueID('LGND');
	serial->SetSaveCallback(OnSave);
	serial->SetLoadCallback(OnLoad);
	serial->SetRevertCallback(OnRevert);
	SKSE::GetPapyrusInterface()->Register(Register);
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	// messages from other plugins (Heartbound): LegendeAPI.h
	SKSE::GetMessagingInterface()->RegisterListener(nullptr, [](SKSE::MessagingInterface::Message* m) {
		LGD::Isekai::OnMessage(m);  // 1.3.4: Isekai Hero's kStateChanged (sender IsekaiHeroSKSE; checked inside)
		if (m && m->type == LegendeAPI::kRulerChanged && m->data && m->dataLen >= sizeof(LegendeAPI::RulerChanged)) {
			const auto r = *static_cast<const LegendeAPI::RulerChanged*>(m->data);
			LGD::Realm::SetRuler(r.hold, r.rulerKind, r.jarl);
			return;
		}
		if (!m || m->type != LegendeAPI::kGiveDrink || !m->data || m->dataLen < sizeof(LegendeAPI::GiveDrink)) return;
		const auto g = *static_cast<const LegendeAPI::GiveDrink*>(m->data);
		SKSE::GetTaskInterface()->AddTask([g] {
			LGD::Drunk::GiveDrink(RE::TESForm::LookupByID<RE::Actor>(g.giver), RE::TESForm::LookupByID<RE::Actor>(g.receiver), g.drink);
		});
	});
	spdlog::info("Legende 1.3.4 loaded (API {}, game {})", kVersion, REL::Module::get().version().string());
	return true;
}
