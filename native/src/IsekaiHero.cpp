// Legende 1.3.4 - Isekai Hero (Nexus mods/185548, MIT, github.com/dstNr/isekai-hero-skyrim), optional.
//
// Read from the mod's source (version 2.0.0, read 2027-01-01): include/IsekaiHeroAPI.h (vendored in native/include),
// src/ModAPI.cpp, src/System.cpp, src/Progression.cpp, src/Quests.cpp. Nothing of the mod is patched; without it this file
// does nothing (the link is off without IsekaiHero.esp, and RequestInterface returns nullptr without its DLL).
//
// What the mod tells other plugins:
//  * "IsekaiHero_RebirthComplete" (SKSE mod event, strArg = blessing name, numArg = tier 0 NORMAL / 1 HERO / 2 ASCENDED),
//    once per rebirth: the first boot and every Reboot from the System panel. Sent the frame after ApplyBlessing.
//  * SKSE message kStateChanged from "IsekaiHeroSKSE" {active, tier, rank, systemPoints}, only when one of them moved.
//    A DORMANT blessing that wakes at level 25 / 80 shows up here as a tier change (no mod event for it).
//  * Interface V1: IsActive, GetTier, GetRank, GrantSystemPoints(amount, source) (queued to the main thread, any thread).
//
// What Legende does with it:
//  1. The gift is not fame. HERO / ASCENDED raise every skill to 50 / 100 in one frame ("only if lower"). Legende's
//     Skyrim Reputation terms read skill levels (WarriorSkill, ArcaneMastery, Restoration: srstats.json), so a reborn
//     character would be dependable, ambitious and pious before doing anything. Each jump the System causes is measured
//     (skill now minus skill just before it) and kept per skill ("isekai_gift:<skill>"); the terms read the skill minus
//     that gift. A Reboot that hands the old body back (skills lower again) takes the gift back the same way, so the
//     bookkeeping follows whatever the System does. Measured per change, never assumed from the tier: SHATTERED and
//     CUSTOM blessings that hand nothing over give no gift.
//  2. What the System makes of you becomes known, once each: a gift that changes your body (the veteran's skill of a
//     stranger, then the power no mortal should have) and every System Rank above the highest one recorded (D..S, like
//     the Adventurers Guild ranks, only smaller: the rank is partly made of quests and level that Legende counts itself).
//     Rank S earns the title "Otherworlder"; rank B and up gives people something to say as you pass.
//  3. The System pays for renown: System Points for every title earned by deeds (not bought titles, not nicknames) and
//     for every 100 fame, multiplied like everything the System pays (NORMAL x1, HERO x2, ASCENDED x4). Legende.ini
//     [IsekaiHero] PointsPerTitle / PointsPerFame, 0 = off. Quests, kills and guild work are NOT paid: Isekai Hero pays
//     those itself (no double payment).

#include "Plugin.h"
#include "../include/IsekaiHeroAPI.h"

#include <SimpleIni.h>
#include <array>
#include <chrono>
#include <format>

namespace LGD::Isekai
{
	using namespace Legende;

	namespace
	{
		constexpr const char* kPlugin = "IsekaiHero.esp";
		constexpr const char* kSender = "IsekaiHeroSKSE";
		constexpr const char* kIni = "Data/SKSE/Plugins/Legende/Legende.ini";
		constexpr std::array<const char*, 6> kRankDeed = { "", "isekai_rank_d", "isekai_rank_c", "isekai_rank_b", "isekai_rank_a", "isekai_rank_s" };

		// the skills Legende's reputation terms read (Effects.cpp UpdateSkills, srstats.json)
		constexpr std::array<std::pair<const char*, RE::ActorValue>, 12> kSkills = { {
			{ "LightArmor", RE::ActorValue::kLightArmor }, { "HeavyArmor", RE::ActorValue::kHeavyArmor }, { "Block", RE::ActorValue::kBlock },
			{ "Marksman", RE::ActorValue::kArchery }, { "OneHanded", RE::ActorValue::kOneHanded }, { "TwoHanded", RE::ActorValue::kTwoHanded },
			{ "Illusion", RE::ActorValue::kIllusion }, { "Destruction", RE::ActorValue::kDestruction }, { "Alteration", RE::ActorValue::kAlteration },
			{ "Conjuration", RE::ActorValue::kConjuration }, { "Restoration", RE::ActorValue::kRestoration }, { "Enchanting", RE::ActorValue::kEnchanting } } };
		using Values = std::array<int, kSkills.size()>;

		IsekaiHeroAPI::IVIsekaiHero1* g_api = nullptr;
		bool g_listening = false;
		int  g_perTitle = 3, g_perFame = 5;

		// the last two skill readings Legende took (Effects.cpp, on its own updates); the older one is what the skills were
		// before the System's jump when Legende happened to read in between the jump and the System's message
		Values g_cur{}, g_prev{};
		bool   g_have = false;
		bool   g_sawAsleep = false;  // this session saw the System not yet booted: its first "active" is a rebirth happening now
		std::chrono::steady_clock::time_point g_curAt{};

		// test double (DebugIsekai): Legende's side in a game without the mod
		struct Fake final : IsekaiHeroAPI::IVIsekaiHero1
		{
			bool active = true; std::uint8_t tier = 0, rank = 0; std::int32_t points = 0, granted = 0;
			bool IsActive() override { return active; }
			std::uint8_t GetTier() override { return tier; }
			const char* GetTierName() override { return tier == 2 ? "ASCENDED" : tier == 1 ? "HERO" : "NORMAL"; }
			std::int32_t GetSystemPoints() override { return points; }
			std::uint8_t GetRank() override { return rank; }
			bool HasNode(std::uint32_t) override { return false; }
			std::int32_t GetNodeRank(std::uint32_t) override { return 0; }
			void GrantSystemPoints(std::int32_t n, const char*) override { granted += n; points += n; }
		} g_fake;
		bool g_test = false;

		bool On() { return g_test || (g_api && Integr::On("IsekaiHero")); }

		Values Read(RE::PlayerCharacter* pc)
		{
			Values v{};
			auto avo = pc ? pc->AsActorValueOwner() : nullptr;
			if (avo)
				for (std::size_t i = 0; i < kSkills.size(); ++i) v[i] = static_cast<int>(avo->GetBaseActorValue(kSkills[i].second));
			return v;
		}

		// a new character's skills: 15, plus the race's boosts (when Legende never read the skills before the System woke)
		Values RaceStart(RE::PlayerCharacter* pc)
		{
			Values v{};
			v.fill(15);
			if (auto race = pc ? pc->GetRace() : nullptr)
				for (auto& b : race->data.skillBoosts)
					for (std::size_t i = 0; i < kSkills.size(); ++i)
						if (b.skill.get() == kSkills[i].second) v[i] += b.bonus;
			return v;
		}

		int Gift(const Core& c, std::size_t i) { return c.Stat(std::string("isekai_gift:") + kSkills[i].first); }
		int GiftSum(const Core& c)
		{
			int s = 0;
			for (std::size_t i = 0; i < kSkills.size(); ++i) s += Gift(c, i);
			return s;
		}

		void Story(Core& c, const char* id, RE::PlayerCharacter* pc)
		{
			const auto wit = Witnesses(pc, 1500.0f);
			const auto deed = c.RecordAct(id, Now(), HoldOfRef(pc), wit);
			spdlog::info("isekai hero: story {} (deed {}, {} witnesses)", id, deed, wit.size());
		}

		// Lock held. The System just changed the player (rebirth, reboot, dormant awakening): measure what it changed.
		// fresh: the first rebirth of this character (nothing recorded yet). Only then may a missing reading be replaced by
		// the race's starting skills; later (a reboot right after loading, before Legende read anything) nothing is guessed.
		void Measure(Core& c, int tier, const char* why, bool fresh)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			const Values now = Read(pc);
			Values before;
			const char* from;
			if (!g_have && !fresh) {
				g_cur = g_prev = now; g_have = true; g_curAt = std::chrono::steady_clock::now();
				spdlog::info("isekai hero: {} (tier {}) before Legende read the skills since loading: nothing measured", why, tier);
				return;
			}
			if (!g_have) { before = RaceStart(pc); from = "race start"; }
			else if (g_cur == now && std::chrono::steady_clock::now() - g_curAt < std::chrono::seconds(5)) { before = g_prev; from = "reading before the jump"; }
			else { before = g_cur; from = "last reading"; }
			const int sum0 = GiftSum(c);
			for (std::size_t i = 0; i < kSkills.size(); ++i) {
				const auto key = std::string("isekai_gift:") + kSkills[i].first;
				const int g = std::clamp(Gift(c, i) + now[i] - before[i], 0, std::max(0, now[i]));
				if (g) c.state.stats[key] = g; else c.state.stats.erase(key);
			}
			g_cur = g_prev = now;
			g_have = true;
			g_curAt = std::chrono::steady_clock::now();
			const int sum1 = GiftSum(c);
			spdlog::info("isekai hero: {} (tier {}), skills measured against the {}: gift {} -> {} skill points", why, tier, from, sum0, sum1);
			// a gift that visibly changes the body is talked about, once per tier (HERO, then ASCENDED)
			if (tier >= 1 && sum1 >= sum0 + 30 && c.Stat("isekai_gift_story") < tier) {
				c.state.stats["isekai_gift_story"] = tier;
				Story(c, tier >= 2 ? "isekai_ascended" : "isekai_hero", pc);
			}
			RequestUpdate(Upd::kEffects);
		}

		// game thread
		void OnRebirth(int tier)
		{
			if (!On()) return;
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const bool fresh = c.Stat("isekai_tier") == 0;
			c.state.stats["isekai_tier"] = tier + 1;
			Measure(c, tier, "rebirth", fresh);
		}

		// game thread
		void OnState(IsekaiHeroAPI::StateChanged s)
		{
			if (!On()) return;
			if (!s.active) { g_sawAsleep = true; return; }
			auto pc = RE::PlayerCharacter::GetSingleton();
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const int tier = s.tier, known = c.Stat("isekai_tier") - 1;  // -1: never seen
			if (known < 0 && g_sawAsleep) {
				// the System boots right now (its mod event may come a moment later; Measure is the same either way)
				c.state.stats["isekai_tier"] = tier + 1;
				Measure(c, tier, "boot", true);
			} else if (known < 0 && pc) {
				// Legende added to a game where the System is long awake: the gift can only be recognised by its shape,
				// every skill at the tier's level (50 / 100). SHATTERED or a build without the grant does not look like that.
				const int level = tier >= 2 ? 100 : tier == 1 ? 50 : 0;
				const Values now = Read(pc), start = RaceStart(pc);
				if (level && std::all_of(now.begin(), now.end(), [&](int v) { return v >= level; })) {
					for (std::size_t i = 0; i < kSkills.size(); ++i)
						if (const int g = std::max(0, level - start[i])) c.state.stats[std::string("isekai_gift:") + kSkills[i].first] = g;
					g_cur = g_prev = now; g_have = true; g_curAt = std::chrono::steady_clock::now();
					c.state.stats["isekai_gift_story"] = tier;  // old news by now
					spdlog::info("isekai hero: first seen at tier {}, every skill at {}: gift of {} skill points assumed", tier, level, GiftSum(c));
					RequestUpdate(Upd::kEffects);
				} else spdlog::info("isekai hero: first seen at tier {}, no gift recognisable", tier);
				c.state.stats["isekai_tier"] = tier + 1;
			} else if (tier != known) {
				c.state.stats["isekai_tier"] = tier + 1;
				Measure(c, tier, "tier change", false);
			}
			// System Rank: only above the highest ever recorded (a respec lowers it, a recalculation can move it back)
			const int best = c.Stat("isekai_rank") - 1;
			if (s.rank > best && s.rank < kRankDeed.size()) {
				c.state.stats["isekai_rank"] = s.rank + 1;
				if (s.rank >= 1 && pc) Story(c, kRankDeed[s.rank], pc);
				else spdlog::info("isekai hero: System Rank {} recorded", s.rank);
			}
		}

		struct Sink : RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* ev, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (!ev || !ev->eventName.c_str() || std::string_view(ev->eventName.c_str()) != "IsekaiHero_RebirthComplete") return RE::BSEventNotifyControl::kContinue;
				const int tier = std::clamp(static_cast<int>(ev->numArg + 0.5f), 0, 2);
				SKSE::GetTaskInterface()->AddTask([tier] { OnRebirth(tier); });
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_sink;

		IsekaiHeroAPI::IVIsekaiHero1* Api() { return g_test ? &g_fake : g_api; }
	}

	void Init()
	{
		CSimpleIniA ini;
		ini.SetUnicode();
		ini.LoadFile(kIni);
		g_perTitle = std::clamp(static_cast<int>(ini.GetLongValue("IsekaiHero", "PointsPerTitle", 3)), 0, 50);
		g_perFame = std::clamp(static_cast<int>(ini.GetLongValue("IsekaiHero", "PointsPerFame", 5)), 0, 50);
		if (!PluginLoaded(RE::TESDataHandler::GetSingleton(), kPlugin)) return;
		g_api = IsekaiHeroAPI::RequestInterface();
		if (!g_api) { spdlog::warn("isekai hero: {} is loaded but IsekaiHeroSKSE.dll gave no interface, link off", kPlugin); return; }
		if (!g_listening)
			if (auto src = SKSE::GetModCallbackEventSource()) { src->AddEventSink(&g_sink); g_listening = true; }
		spdlog::info("isekai hero: linked (gift measured, System Rank stories, {} points a title, {} per 100 fame)", g_perTitle, g_perFame);
	}

	void OnMessage(const SKSE::MessagingInterface::Message* m)
	{
		if (!m || !m->sender || std::string_view(m->sender) != kSender) return;
		if (m->type != static_cast<std::uint32_t>(IsekaiHeroAPI::MessageType::kStateChanged) || !m->data || m->dataLen < sizeof(IsekaiHeroAPI::StateChanged)) return;
		const auto s = *static_cast<const IsekaiHeroAPI::StateChanged*>(m->data);
		SKSE::GetTaskInterface()->AddTask([s] { OnState(s); });
	}

	// Effects.cpp, Lock held: the skill level the reputation terms read, and the readings Measure compares against
	int OwnSkill(const Core& c, std::size_t i, int raw)
	{
		return i < kSkills.size() ? std::max(0, raw - Gift(c, i)) : raw;
	}

	void SeeSkills(const std::array<int, 12>& raw)
	{
		if (g_have && raw == g_cur) return;
		if (g_have) g_prev = g_cur; else g_prev = raw;
		g_cur = raw;
		g_have = true;
		g_curAt = std::chrono::steady_clock::now();
	}

	void ResetTransient() { g_have = false; g_sawAsleep = false; }

	// Effects.cpp, game thread, Lock held: System Points for renown the System does not see by itself
	void PayRenown(Core& c, double now)
	{
		auto api = Api();
		if (!On() || !api || !api->IsActive() || (!g_perTitle && !g_perFame)) return;
		int points = 0, titles = 0, steps = 0;
		if (g_perTitle)
			for (auto& id : c.UnlockedTitles(now)) {
				auto t = std::find_if(c.data.titles.begin(), c.data.titles.end(), [&](const TitleDef& x) { return x.id == id; });
				if (t == c.data.titles.end() || t->kind != "earned" || id.starts_with("isekai_")) continue;
				const auto key = "isekai_paid:" + id;
				if (c.Stat(key)) continue;
				c.state.stats[key] = 1;
				points += g_perTitle;
				++titles;
			}
		if (g_perFame) {
			const int step = std::clamp(static_cast<int>(c.Fame() / 100.0f), 0, 10), paid = c.Stat("isekai_fame_paid");
			if (step > paid) { steps = step - paid; points += steps * g_perFame; c.state.stats["isekai_fame_paid"] = step; }
		}
		if (!points) return;
		const int scale = api->GetTier() >= 2 ? 4 : api->GetTier() == 1 ? 2 : 1;  // the System's own reward scale
		points *= scale;
		api->GrantSystemPoints(points, "Legende");
		spdlog::info("isekai hero: {} System Points for renown ({} titles, {} fame steps, x{})", points, titles, steps, scale);
		Notify(TrF("The System takes note of your renown: +{} System Points.", points));
	}

	// test natives (LGD_Core.DebugIsekai): Legende's half of the link in a game without the mod
	int Debug(const std::string& whatIn, int a, int b)
	{
		// Papyrus strings come from the game's case-insensitive string pool ("gift" can arrive as "Gift")
		std::string what = whatIn;
		std::transform(what.begin(), what.end(), what.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
		auto pc = RE::PlayerCharacter::GetSingleton();
		static Values saved{};
		if (what == "save") { if (pc) saved = Read(pc); return 1; }
		if (what == "setall") {  // like ApplyBlessing: every skill raised to a in one frame (a < 0: back to the saved body)
			auto avo = pc ? pc->AsActorValueOwner() : nullptr;
			if (!avo) return 0;
			for (std::size_t i = 0; i < kSkills.size(); ++i) {
				const float want = a < 0 ? static_cast<float>(saved[i]) : std::max(static_cast<float>(a), avo->GetBaseActorValue(kSkills[i].second));
				avo->SetBaseActorValue(kSkills[i].second, want);
			}
			return 1;
		}
		if (what == "fake") {
			g_test = a != 0; g_fake = Fake{}; g_fake.tier = static_cast<std::uint8_t>(b);
			if (g_test && !g_listening)  // without the mod Init never listened: the test listens the same way
				if (auto src = SKSE::GetModCallbackEventSource()) { src->AddEventSink(&g_sink); g_listening = true; }
			return 1;
		}
		if (what == "tier") { g_fake.tier = static_cast<std::uint8_t>(a); return a; }
		if (what == "rebirth") {  // the real mod event, through SKSE's event source
			g_fake.tier = static_cast<std::uint8_t>(a);
			SKSE::ModCallbackEvent ev{ "IsekaiHero_RebirthComplete", a >= 2 ? "ASCENDED" : a == 1 ? "HERO" : "NORMAL", static_cast<float>(a), nullptr };
			if (auto src = SKSE::GetModCallbackEventSource()) src->SendEvent(&ev);
			return 1;
		}
		if (what == "state") {  // as if the message came from IsekaiHeroSKSE
			g_fake.tier = static_cast<std::uint8_t>(a); g_fake.rank = static_cast<std::uint8_t>(b);
			IsekaiHeroAPI::StateChanged s{ true, g_fake.tier, g_fake.rank, g_fake.points };
			SKSE::MessagingInterface::Message m{ kSender, static_cast<std::uint32_t>(IsekaiHeroAPI::MessageType::kStateChanged), sizeof(s), &s };
			OnMessage(&m);
			return 1;
		}
		if (what == "see") { if (pc) { std::scoped_lock l(Lock()); SeeSkills(Read(pc)); } return 1; }
		if (what == "forget") { g_have = false; return 1; }
		if (what == "asleep") { IsekaiHeroAPI::StateChanged s{ false, 0, 0, 0 }; SKSE::MessagingInterface::Message m{ kSender, 1, sizeof(s), &s }; OnMessage(&m); return 1; }
		if (what == "reset") {  // a character the System never saw
			std::scoped_lock l(Lock());
			std::erase_if(Engine().state.stats, [](const auto& kv) { return kv.first.starts_with("isekai_"); });
			g_have = false; g_sawAsleep = false;
			return 1;
		}
		if (what == "granted") return g_fake.granted;
		if (what == "pay") { std::scoped_lock l(Lock()); PayRenown(Engine(), Now()); return g_fake.granted; }
		std::scoped_lock l(Lock());
		auto& c = Engine();
		if (what == "gift") return GiftSum(c);
		if (what == "own") { const auto i = static_cast<std::size_t>(std::clamp(a, 0, 11)); return c.Stat(std::string("skill:") + kSkills[i].first); }
		return -1;
	}
}
