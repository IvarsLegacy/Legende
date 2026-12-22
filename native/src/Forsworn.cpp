// Legende - Skyrim Reputation's Forsworn allegiance, natively (vendor/SkyrimReputation/Scripts-Source:
// sr_forswornallegiancecheck_scr, sr_forswornareacheck_scr, sr_factions_forsworn_tracker_*, sr_forsworn_*_pf).
//  - starts once MS02 ended with the escape (stage 100) and half a day passed or Madanach's letter arrived
//  - ally while Madanach lives and (Forsworn killed since then, in steps of 4, at most 5) + quest enemy points < 5
//  - "temp enemy": attacking / killing Forsworn, the Forsworn comment fragment, the SR quest trackers (T01, DA10,
//    Blind Cliff, Rebel's Cairn); it ends when the player leaves Forsworn land
//  - globals LegendeStimmen.esp 0x815..0x818 drive the copied Forsworn comments (LegendeStimmen5.esp)
#include "Plugin.h"

namespace LGD::Forsworn
{
	using namespace Legende;
	namespace
	{
		constexpr RE::FormID kMS02 = 0x040A5E, kMadanach = 0x019916;
		// SR_ForswornAreaCheck_Scr / SR_ForswornAllegianceStop_Scr (Skyrim.esm locations); first 10 = hagraven lairs
		constexpr RE::FormID kArea[] = { 0x019268, 0x019190, 0x019191, 0x019162, 0x019160, 0x0B239F, 0x018EED, 0x018EEC,
			0x01925F, 0x0192C4,  // hagraven lairs (LostValley, HagRock, HagsEnd, Deepwood, DeadCrone, CradleStone,
			                     // BlindCliff, Bleakwind, Karthspire, SerpentsBluff)
			0x01914F, 0x0A828B, 0x019170, 0x019151, 0x0B2395, 0x01916F, 0x019185, 0x018E39, 0x01F7D4 };
		constexpr int kHagLairs = 10;
		// SR_Factions_Forsworn_Tracker_*: quest, "stage above", "unless stage done"
		struct Tracker { RE::FormID quest; std::uint16_t above, unless; const char* key; };
		constexpr Tracker kTrackers[] = { { 0x023B6C, 70, 200, "t01" }, { 0x022F08, 80, 200, "da10" },
			{ 0x039B3B, 15, 100, "melka" }, { 0x0C1ACC, 20, 30, "redeagle" } };

		int g_applied = -2;     // relations last sent to Papyrus (1 ally, 0 enemy, -1 vanilla)
		bool g_tempEnemy = false;
		double g_lastMessage = -10;

		RE::TESGlobal* G(RE::FormID id)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESGlobal>(id, "LegendeStimmen.esp") : nullptr;
		}
		void SetG(RE::FormID id, float v) { if (auto g = G(id)) g->value = v; }

		void Relations(int mode)
		{
			if (g_applied == mode) return;
			g_applied = mode;
			SKSE::GetTaskInterface()->AddTask([mode] {
				auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (!vm) return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
				auto args = RE::MakeFunctionArguments(static_cast<std::int32_t>(mode));
				vm->DispatchStaticCall(RE::BSFixedString("LGD_Main"), RE::BSFixedString("SetForswornRelations"), args, cb);
				delete args;
			});
			spdlog::info("forsworn relations -> {}", mode == 1 ? "ally" : mode == 0 ? "enemy" : "vanilla");
		}

		bool IsForsworn(RE::Actor* a)
		{
			static auto fs = RE::TESForm::LookupByID<RE::TESFaction>(0x043599);
			static auto dogs = RE::TESForm::LookupByID<RE::TESFaction>(0x0E0CD8);
			return a && ((fs && a->IsInFaction(fs)) || (dogs && a->IsInFaction(dogs)));
		}

		int Area(RE::PlayerCharacter* pc)  // 0 outside, 1 Forsworn land, 2 uncleared hagraven lair
		{
			auto loc = pc->GetCurrentLocation();
			if (!loc) return 0;
			for (int i = 0; i < static_cast<int>(std::size(kArea)); ++i) {
				if (loc->GetFormID() != kArea[i]) continue;
				return (i < kHagLairs && !loc->IsCleared()) ? 2 : 1;
			}
			return 0;
		}

		int StatV(const char* k) { return Engine().Stat(k); }

		// SR ForswornKillCheck: Forsworn killed since MS02, 4 -> 1 ... 20 -> 5
		int KillPoints()
		{
			const int kills = StatV("forsworn_killed") - StatV("forsworn_kills_at_ms02");
			return std::min(5, std::max(0, kills / 4));
		}

		void StopForswornCombat()
		{
			auto pl = RE::ProcessLists::GetSingleton();
			if (!pl) return;
			for (auto& h : pl->highActorHandles) {
				auto a = h.get().get();
				if (a && !a->IsDead() && IsForsworn(a) && a->IsInCombat()) a->StopCombat();
			}
		}
	}

	bool Active() { return StatV("forsworn_ms02_day") > 0; }

	void SetTempEnemy(const char* why)
	{
		std::scoped_lock l(Lock());
		if (!Active() || g_tempEnemy) return;
		g_tempEnemy = true;
		SetG(0x816, 1);
		if (StatV("forsworn_ally") > 0) Relations(0);
		spdlog::info("forsworn temp enemy ({})", why);
	}

	// letter from Madanach arrived (SR_Note_MS02OnReceive_Scr): the alliance does not wait for the half day
	void LetterReceived() { std::scoped_lock l(Lock()); Engine().state.stats["forsworn_letter"] = 1; }

	// player hit or killed a Forsworn (SR assault package / kill counter quest)
	void OnPlayerAttacked(RE::Actor* victim, bool killed)
	{
		if (!IsForsworn(victim)) return;
		if (killed) { std::scoped_lock l(Lock()); Engine().AddStat("forsworn_killed", Now()); }
		if (StatV("forsworn_ally") > 0) SetTempEnemy(killed ? "kill" : "attack");
	}

	// game thread, every few seconds
	void Tick()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return;
		std::scoped_lock l(Lock());
		auto& c = Engine();
		if (!c.settings.factionsLetters) {
			if (Active() && g_applied != -1) Relations(-1);
			SetG(0x815, 0); SetG(0x816, 0); SetG(0x817, 0); SetG(0x818, 0);
			return;
		}
		auto ms02 = RE::TESForm::LookupByID<RE::TESQuest>(kMS02);
		const auto q = GameQuery();
		if (!Active()) {
			if (!ms02 || !q.stageDone("Skyrim.esm", "040A5E", 100)) return;
			c.state.stats["forsworn_ms02_day"] = std::max(1, static_cast<int>(Now() * 100.0));
			c.state.stats["forsworn_kills_at_ms02"] = c.Stat("forsworn_killed");
			spdlog::info("forsworn allegiance starts (MS02 escape)");
		}
		const bool delayDone = c.Stat("forsworn_letter") > 0 || Now() >= c.Stat("forsworn_ms02_day") / 100.0 + 0.5;
		if (!delayDone) return;
		auto mad = RE::TESForm::LookupByID<RE::TESObjectREFR>(kMadanach);
		const bool madAlive = mad && !mad->IsDead();
		const int enemyPoints = KillPoints() + c.Stat("flag:ForswornQuestEnemy");
		const bool ally = madAlive && enemyPoints < 5;
		// quest trackers (SR: only while allied)
		if (ally)
			for (auto& t : kTrackers) {
				const std::string key = std::string("forsworn_tracker_") + t.key;
				if (c.Stat(key)) continue;
				auto tq = RE::TESForm::LookupByID<RE::TESQuest>(t.quest);
				if (!tq || q.stageDone("Skyrim.esm", fmt::format("{:06X}", t.quest), t.unless)) continue;
				if (tq->GetCurrentStageID() > t.above) { c.state.stats[key] = 1; g_tempEnemy = true; SetG(0x816, 1); spdlog::info("forsworn tracker {}: temp enemy", t.key); }
			}
		const int area = Area(pc);
		if (area == 0 && g_tempEnemy) { g_tempEnemy = false; SetG(0x816, 0); spdlog::info("forsworn temp enemy ends (left Forsworn land)"); }
		SetG(0x817, area > 0 ? 1.0f : 0.0f);
		SetG(0x818, area == 2 ? 1.0f : 0.0f);
		SetG(0x815, ally ? 1.0f : 0.0f);
		if (ally != (c.Stat("forsworn_ally") > 0)) {
			c.state.stats["forsworn_ally"] = ally ? 1 : 0;
			Notify(ally ? "The Forsworn now regard you as an ally." : "The Forsworn are your enemies again.");
		}
		const int want = ally && !g_tempEnemy ? 1 : 0;
		if (want == 1 && g_applied != 1) StopForswornCombat();
		Relations(want);
		if (area == 2 && ally && Now() - g_lastMessage > 1.0) {  // SR_Forsworn_UnsafeAreaMessage
			g_lastMessage = Now();
			Notify("The hagravens here care nothing for your pact with the Forsworn.");
			spdlog::info("forsworn: uncleared hagraven lair warning");
		}
	}

	void OnLoad() { std::scoped_lock l(Lock()); g_applied = -2; g_tempEnemy = false; g_lastMessage = -10; }
}
