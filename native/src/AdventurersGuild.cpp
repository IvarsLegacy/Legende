// Legende 1.3.3 - Adventurers Guild (Nexus mods/193777, GPL-3.0, github.com/urtubesrclogged/skyrim-adventurers-guild), optional.
//
// The guild's SKSE plugin sends SKSE mod events (src/plugin/src/Guild.cpp, GuildCard.cpp, LeaderBoard.cpp, read 2026-12-30,
// version 2.0.0). Legende only listens; nothing is polled and nothing is written back into the guild:
//  * "AG_Registered"  strArg = rank letter, numArg = rank 0..5 (E D C B A S). Registration places an experienced character
//    as high as C, so the registration can already be a rank story.
//  * "AG_RankChanged" same arguments. Sent for a promotion, but also when the MCM recalculates the rank from the level or the
//    console sets it (up or down). So only a rank above the highest one ever recorded is a story (stat ag_rank = highest
//    rank + 1): reloading, a recalculation or a demotion and promotion again never tell the same story twice.
//  * "AG_HoldStamped" strArg = capital city, numArg = hold index (Whiterun, Solitude, Windhelm, Riften, Markarth, Falkreath,
//    Morthal, Dawnstar, Winterhold). Once per hold (stat ag_stamp:<hold>); the story starts in that hold.
//  * "AG_LeaderBoard_PassedRival": the player's party ranks above the Golden Hand, once for good.
// Not used, on purpose (no double counting): "AG_MissiveCompleted" (Missives jobs already count through Legende's Missives
// link, and Jarl bounties through the game's own quests), "AG_DungeonCleared" / "AG_ReportsSubmitted" (Legende counts cleared
// dungeons itself), "AG_NotableKill" (Legende counts kills itself).
// Prices: a hold's crest stamp gives the guild's own discount there (perk, while the global AdventurersGuild.esp 0xCF4 is 1).
// While it is active Legende halves its own price band, as for Economy Overhaul, so the two do not stack (Effects.cpp).

#include "Plugin.h"

#include <array>
#include <atomic>
#include <chrono>
#include <format>
#include <thread>

namespace LGD::Guild
{
	using namespace Legende;

	namespace
	{
		constexpr const char* kPlugin = "AdventurersGuild.esp";
		constexpr std::array<const char*, 6> kRankDeed = { "ag_registered", "ag_rank_d", "ag_rank_c", "ag_rank_b", "ag_rank_a", "ag_rank_s" };
		constexpr std::array<Hold, 9> kHold = { Hold::WR, Hold::HA, Hold::EM, Hold::RI, Hold::RE, Hold::FK, Hold::HJ, Hold::PA, Hold::WI };
		RE::TESGlobal* g_stampGlobal = nullptr;

		// game thread
		void Rank(int rank, bool registered)
		{
			if (!Integr::On("AdventurersGuild") || rank < 0 || rank >= static_cast<int>(kRankDeed.size())) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			const auto wit = Witnesses(pc, 1500.0f);
			const Hold h = HoldOfRef(pc);
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const int best = c.Stat("ag_rank") - 1;  // -1 = nothing recorded yet
			if (rank <= best) {
				spdlog::info("adventurers guild: rank {} ({}), not above the highest recorded ({}), no story", rank, registered ? "registered" : "changed", best);
				return;
			}
			c.state.stats["ag_rank"] = rank + 1;
			// a rank E registration is the small "ag_registered"; a promotion to E can not happen
			const auto id = c.RecordAct(kRankDeed[rank], Now(), h, wit);
			spdlog::info("adventurers guild: {} at rank {} -> {} (deed {})", registered ? "registered" : "promoted", rank, kRankDeed[rank], id);
		}

		void Stamp(int hold)
		{
			if (!Integr::On("AdventurersGuild") || hold < 0 || hold >= static_cast<int>(kHold.size())) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			const auto wit = Witnesses(pc, 1500.0f);
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const auto key = std::format("ag_stamp:{}", hold);
			if (c.Stat(key) > 0) return;
			c.state.stats[key] = 1;
			const auto id = c.RecordAct("ag_hold_stamp", Now(), kHold[hold], wit);
			spdlog::info("adventurers guild: crest stamp of hold {} ({}) (deed {})", hold, HoldCode(kHold[hold]), id);
		}

		void Rival()
		{
			if (!Integr::On("AdventurersGuild")) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			const auto wit = Witnesses(pc, 1500.0f);
			const Hold h = HoldOfRef(pc);
			std::scoped_lock l(Lock());
			auto& c = Engine();
			if (c.Stat("ag_rival_passed") > 0) return;
			c.state.stats["ag_rival_passed"] = 1;
			const auto id = c.RecordAct("ag_rival_passed", Now(), h, wit);
			spdlog::info("adventurers guild: party passed the Golden Hand (deed {})", id);
		}

		struct Sink : RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* ev, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (!ev || !ev->eventName.c_str()) return RE::BSEventNotifyControl::kContinue;
				const std::string_view name = ev->eventName.c_str();
				if (!name.starts_with("AG_")) return RE::BSEventNotifyControl::kContinue;
				const int n = static_cast<int>(ev->numArg + 0.5f);
				if (name == "AG_Registered" || name == "AG_RankChanged") {
					const bool reg = name == "AG_Registered";
					SKSE::GetTaskInterface()->AddTask([n, reg] { Rank(n, reg); });
				} else if (name == "AG_HoldStamped") {
					SKSE::GetTaskInterface()->AddTask([n] { Stamp(n); });
					FollowStamp();  // the stamp's discount follows on the guild's next beat
				} else if (name == "AG_LeaderBoard_PassedRival") {
					SKSE::GetTaskInterface()->AddTask([] { Rival(); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_sink;
	}

	static std::atomic<bool> g_priced = false;  // what the last price pass (Effects.cpp) saw
	bool StampDiscount()
	{
		const bool on = g_stampGlobal && g_stampGlobal->value >= 0.5f && Integr::On("AdventurersGuild");
		g_priced = on;
		return on;
	}

	// The guild sets its stamp global on its own beat, a few seconds after the player arrives somewhere (game test 31.12.: in
	// Riverwood it went to 1 while Legende had already looked at the new cell and saw 0, so the band was never halved).
	// After a cell load or a crest stamp Legende looks again a few times; only a change asks for a new price pass.
	void FollowStamp()
	{
		if (!g_stampGlobal) return;
		static std::atomic<unsigned> gen = 0;
		const unsigned my = ++gen;
		std::thread([my] {
			for (int wait : { 2, 3, 5, 10 }) {
				std::this_thread::sleep_for(std::chrono::seconds(wait));
				if (gen != my) return;  // a newer arrival watches now
				const bool now = g_stampGlobal->value >= 0.5f && Integr::On("AdventurersGuild");
				if (now != g_priced.load()) RequestUpdate(Upd::kEffects);
			}
		}).detach();
	}

	void Init()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!PluginLoaded(dh, kPlugin)) return;
		g_stampGlobal = dh->LookupForm<RE::TESGlobal>(0xCF4, kPlugin);
		if (auto src = SKSE::GetModCallbackEventSource()) src->AddEventSink(&g_sink);
		spdlog::info("adventurers guild: listening (ranks, crest stamps, leader board; stamp discount global {})", g_stampGlobal != nullptr);
	}
}
