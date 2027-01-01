// Legende - event sinks (death, quest stages, combat, cells, greetings ...) and event-driven updates instead of polling
#include "Plugin.h"

#include <atomic>
#include <chrono>
#include <set>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace LGD
{
	using namespace Legende;

	namespace
	{
		using Ctl = RE::BSEventNotifyControl;
		std::unordered_map<RE::FormID, double> g_aggressors;  // actors that attacked the player first (day)
		// the game stands still while the console is open: a death typed there ("kill") is only reported once it closes
		std::atomic<std::int64_t> g_consoleClosedMs{ 0 };
		std::int64_t SteadyMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
		std::unordered_map<RE::FormID, std::int32_t> g_guardBountyAtFight;  // a guard's hold bounty when he started fighting you or a follower

		std::int32_t CrimeGold(RE::Actor* a)
		{
			auto f = a ? a->GetCrimeFaction() : nullptr;
			return f ? f->GetCrimeGold() : -1;
		}
		std::array<std::int32_t, kHolds>       g_lastBounty{};
		std::array<bool, kHolds>               g_murderBounty{};  // the open bounty contains a murder (1000)
		bool                                   g_bountyInit = false;
		std::atomic<bool>                      g_tickerRunning{ false };
		std::atomic<std::int64_t>              g_crimeWatchUntil{ 0 };  // steady-clock ms: bounty checks run until then
		void WatchCrime()
		{
			using namespace std::chrono;
			g_crimeWatchUntil = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count() + 10000;
			RequestUpdate(Upd::kCrime);
		}
		bool CrimeWatched()
		{
			using namespace std::chrono;
			return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count() < g_crimeWatchUntil;
		}

		bool ByPlayer(RE::TESObjectREFR* killer)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!killer || !pc) return false;
			if (killer == pc) return true;
			auto a = killer->As<RE::Actor>();
			if (!a) return false;
			if (a->IsPlayerTeammate()) return true;
			auto cmd = a->GetCommandingActor();
			return cmd && cmd.get() == pc;
		}

		// Evaluates a kill one frame after the death event, outside the event dispatch, so Legende never works inside the moment of death
		// (other mods react to the same death from their own threads).
		void EvaluateKill(RE::ObjectRefHandle victimHandle, RE::ObjectRefHandle killerHandle, std::int32_t bountyAtDeath)
		{
			try {
				auto victimRef = victimHandle.get();
				auto victim = victimRef ? victimRef->As<RE::Actor>() : nullptr;
				auto killerRef = killerHandle.get();
				if (!victim || !ByPlayer(killerRef.get())) return;
				Forsworn::OnPlayerAttacked(victim, true);
				auto base = victim->GetActorBase();
				if (!base || base->IsEssential() || base->IsProtected() || victim->IsPlayerTeammate()) return;
				auto pc = RE::PlayerCharacter::GetSingleton();
				KillInfo k;
				k.victimId = victim->GetFormID();
				k.isGuard = victim->IsGuard();
				k.isNPC = base->HasApplicableKeywordString("ActorTypeNPC");
				{
					std::scoped_lock l(Lock());
					k.wasHostileBeforeCombat = g_aggressors.contains(k.victimId);
				}
				// a guard who started fighting you or your followers while you owed nothing in his hold: friendly fire, a follower's
				// brawl or another mod's mix-up, not murder. With a bounty the fight is the law catching up with you; a bounty that
				// grew during the fight (assault) means you hit first. Only the murder bounty of this very kill may have come on top
				// (the game books it before this runs; in-game 23.12.). Core allows it once a day.
				if (k.isGuard) {
					std::int32_t atFight = -1;
					{
						std::scoped_lock l(Lock());
						if (auto it = g_guardBountyAtFight.find(k.victimId); it != g_guardBountyAtFight.end()) atFight = it->second;
					}
					std::int32_t murderGold = 1000;
					if (auto gs = RE::GameSettingCollection::GetSingleton())
						if (auto s = gs->GetSetting("iCrimeGoldMurder")) murderGold = s->GetInteger();
					const auto added = bountyAtDeath - atFight;
					k.wasHostileBeforeCombat = atFight == 0 && (added == 0 || added == murderGold);
					spdlog::info("guard {:08X}: bounty at fight {}, at death {} -> {}", k.victimId, atFight, bountyAtDeath,
						k.wasHostileBeforeCombat ? "self-defence" : "murder");
				}
				// fallback like ETHOS: an actor hostile at death counts as hostile unless it is a guard
				if (!k.wasHostileBeforeCombat && !k.isGuard && victim->IsHostileToActor(pc)) k.wasHostileBeforeCombat = true;
				if (auto race = victim->GetRace(); race && race->GetFormEditorID()) k.races.emplace_back(race->GetFormEditorID());
				for (auto& kr : Engine().data.kills)
					for (auto& fe : kr.factions)
						if (auto f = FormAs<RE::TESFaction>(fe); f && victim->IsInFaction(f)) k.factions.push_back(fe);
				// ETHOS statistics factions (forms.json: factions keep no editor id at runtime)
				for (auto& fe : EthosStatFactions())
					if (auto f = FormAs<RE::TESFaction>(fe); f && victim->IsInFaction(f) && std::ranges::find(k.factions, fe) == k.factions.end()) k.factions.push_back(fe);
				k.hostileAtDeath = victim->IsHostileToActor(pc);
				k.iniRulePoints = Ethos::IniRulePoints(victim);
				k.where = HoldOfRef(victim);
				k.witnesses = Witnesses(victim);
				const char* nm = victim->GetDisplayFullName();
				const std::string name = nm && *nm ? nm : "?";
				float delta = 0.0f;
				std::uint32_t id = 0;
				{
					std::scoped_lock l(Lock());
					Ethos::SyncSettings();
					auto before = Engine().Moral();
					id = Engine().RecordKill(k, Now());
					auto after = Engine().Moral();
					delta = after - before;
					Ethos::AfterKill(k.isGuard, delta);
				}
				spdlog::info("kill {} ({}) -> deed {}, moral {:+.0f}, witnesses {}", name, k.races.empty() ? "?" : k.races[0], id, delta, k.witnesses.size());
				if (std::fabs(delta) >= 1.0f) {
					// shown well after the death: other mods pop up their own HUD widgets right at the kill
					// (a bestiary entry, from its own thread) and a HUD message at the same moment crashed the game
					const auto text = std::format("Moral {:+.0f}", delta);
					std::thread([text] {
						std::this_thread::sleep_for(std::chrono::milliseconds(4000));
						SKSE::GetTaskInterface()->AddTask([text] { Notify(text); });
					}).detach();
				}
			} catch (const std::exception& e) { spdlog::error("kill evaluation: {}", e.what()); }
		}

		struct DeathSink : RE::BSTEventSink<RE::TESDeathEvent>
		{
			Ctl ProcessEvent(const RE::TESDeathEvent* ev, RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				// only remember who died and who killed, then leave the event at once
				if (!ev || !ev->dead || !ev->actorDying) return Ctl::kContinue;
				// 1.3.4: a mine is for sale once its enemies are dead, however they died (no deed, so the filters below do not apply)
				const auto deadId = ev->actorDying->GetFormID();
				SKSE::GetTaskInterface()->AddTask([deadId] { Estates::OnEnemyDeath(deadId); });
				if (g_ignoreDeaths) return Ctl::kContinue;
				// a kill typed into the console ("kill" to end a stuck fight or a bug) is no deed. The game is paused while the
				// console is open, so its deaths arrive right after it closes (in-game 23.12.: up to 2 s later).
				if (auto ui = RE::UI::GetSingleton(); (ui && ui->IsMenuOpen(RE::Console::MENU_NAME)) || SteadyMs() - g_consoleClosedMs.load() < 5000) {
					spdlog::info("death of {:08X} by console command: ignored", ev->actorDying->GetFormID());
					return Ctl::kContinue;
				}
				WatchCrime();
				const auto victim = ev->actorDying->GetHandle();
				const auto killer = ev->actorKiller ? ev->actorKiller->GetHandle() : RE::ObjectRefHandle();
				auto dying = ev->actorDying->As<RE::Actor>();
				const auto bounty = dying && dying->IsGuard() ? CrimeGold(dying) : -1;
				SKSE::GetTaskInterface()->AddTask([victim, killer, bounty] { EvaluateKill(victim, killer, bounty); });
				return Ctl::kContinue;
			}
		} g_death;

		// Missives (notice board jobs, _M_Quest<Hold><Type>): repeatable, so they are deeds, not quests. Done = stage 100
		// (or the quest completing), failed = stage 105. The hold comes from the name.
		void Missive(RE::TESQuest* q, bool done)
		{
			if (!q || !q->GetFormEditorID() || !Integr::On("Missives")) return;
			const std::string e = q->GetFormEditorID();
			if (!e.starts_with("_M_Quest")) return;
			static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> last;  // stage 100 and "completed" come together
			const auto t = std::chrono::steady_clock::now();
			if (auto it = last.find(q->GetFormID()); it != last.end() && t - it->second < std::chrono::seconds(30)) return;
			last[q->GetFormID()] = t;
			static const std::pair<const char*, const char*> holds[] = { { "Eastmarch", "EM" }, { "Falkreath", "FK" }, { "Haafingar", "HA" },
				{ "Hjaalmarch", "HJ" }, { "Pale", "PA" }, { "Reach", "RE" }, { "Rift", "RI" }, { "Whiterun", "WR" }, { "Winterhold", "WI" } };
			const std::string rest = e.substr(8);
			Hold h = HoldOfRef(RE::PlayerCharacter::GetSingleton());
			std::string type = rest;
			for (auto& [n, c] : holds)
				if (rest.starts_with(n)) { h = HoldFromCode(c); type = rest.substr(std::strlen(n)); break; }
			const char* act = !done ? "missive_failed" : (type.starts_with("Kill") || type.starts_with("Track")) ? "missive_hunt" : "missive_errand";
			std::scoped_lock l(Lock());
			auto id = Engine().RecordAct(act, Now(), h, {});
			spdlog::info("missive {} ({}) -> {} (deed {})", e, done ? "done" : "failed", act, id);
		}

		struct QuestSink : RE::BSTEventSink<RE::TESQuestStageEvent>
		{
			Ctl ProcessEvent(const RE::TESQuestStageEvent* ev, RE::BSTEventSource<RE::TESQuestStageEvent>*) override
			{
				if (!ev) return Ctl::kContinue;
				const auto fid = ev->formID;
				const auto stage = ev->stage;
				// the stage event arrives before the stage fragment ran: check a moment later on the main thread
				RequestUpdate(Upd::kHouse);  // courier letters and other mods' purchases hang on quest stages
				SKSE::GetTaskInterface()->AddTask([fid, stage] {
					try {
						auto q = RE::TESForm::LookupByID<RE::TESQuest>(fid);
						if (!q || !q->GetFormEditorID()) return;
						if (stage == 100 || stage == 105) Missive(q, stage == 100);
						std::scoped_lock l(Lock());
						NoteStage(fid, stage);
						auto qd = Engine().data.Quest(q->GetFormEditorID());
						if (!qd || (!qd->plugin.empty() && !Integr::PluginOn(qd->plugin))) return;  // unknown, or its mod switched off
						auto pc = RE::PlayerCharacter::GetSingleton();
						if (auto id = Engine().CheckQuest(q->GetFormEditorID(), GameQuery(), Now(), HoldOfRef(pc))) {
							auto def = Engine().data.Quest(q->GetFormEditorID());
							spdlog::info("quest {} stage {} -> deed {}", q->GetFormEditorID(), stage, id);
							Notify("Legende: " + (def ? def->name : std::string(q->GetFormEditorID())));
						}
					} catch (const std::exception& e) { spdlog::error("quest sink: {}", e.what()); }
				});
				return Ctl::kContinue;
			}
		} g_quest;

		struct CombatSink : RE::BSTEventSink<RE::TESCombatEvent>
		{
			Ctl ProcessEvent(const RE::TESCombatEvent* ev, RE::BSTEventSource<RE::TESCombatEvent>*) override
			{
				if (!ev || !ev->actor || !ev->targetActor) return Ctl::kContinue;
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (ev->newState != RE::ACTOR_COMBAT_STATE::kCombat) return Ctl::kContinue;
				// against the player or a follower: a guard brawling with your follower is a fight, not a victim (player report 23.12.)
				auto tgt = ev->targetActor->As<RE::Actor>();
				if (ev->targetActor.get() != pc && !(tgt && (tgt->IsPlayerTeammate() || (tgt->GetCommandingActor() && tgt->GetCommandingActor().get() == pc))))
					return Ctl::kContinue;
				WatchCrime();
				// whoever starts combat against the player before the player hurt them is an aggressor
				std::scoped_lock l(Lock());
				g_aggressors[ev->actor->GetFormID()] = Now();
				if (auto g = ev->actor->As<RE::Actor>(); g && g->IsGuard() && !g_guardBountyAtFight.contains(g->GetFormID()))
					g_guardBountyAtFight[g->GetFormID()] = CrimeGold(g);
				if (g_guardBountyAtFight.size() > 200) g_guardBountyAtFight.clear();
				if (g_aggressors.size() > 500)
					std::erase_if(g_aggressors, [now = Now()](auto& p) { return now - p.second > 1.0; });
				return Ctl::kContinue;
			}
		} g_combat;

		// ------------------------------------------------------------------ engine statistics counted by the DLL
		// The game's own stat events (the sources behind Game.QueryStat / achievements). Counted into core "game:<QueryStat
		// name>"; LGD_Main seeds them once per save from QueryStat (LGD_Core.SetQueryStats seed), so older saves keep
		// their history. Not counted under the Gray Cowl (Core::AddGameStat), like SR Improved's SRTStatTracker.
		using Clock = std::chrono::steady_clock;
		Clock::time_point g_pickpocketAt{};   // last pickpocket container menu (open or close)
		Clock::time_point g_cannibalAt{};
		Clock::time_point g_necroAt{};
		std::set<RE::FormID> g_necroRaised;  // each corpse counts once
		// scripted soul traps (GIST soul trap and the like) swap an empty gem for a filled one with AddItem and send no
		// SoulsTrapped event (and no Souls Trapped stat): a filled gem out of nowhere right after the player's kill counts
		Clock::time_point g_playerKillAt{}, g_soulEventAt{};
		bool              g_playerKillNpc = false;

		bool IsPlayer(const RE::TESObjectREFR* r) { return r && r == RE::PlayerCharacter::GetSingleton(); }
		bool HasActorType(RE::Actor* a, const char* kw)
		{
			auto base = a ? a->GetActorBase() : nullptr;
			return base && base->HasApplicableKeywordString(kw);  // ActorType* keywords sit on the race
		}

		struct QuestStatusSink : RE::BSTEventSink<RE::QuestStatus::Event>
		{
			Ctl ProcessEvent(const RE::QuestStatus::Event* ev, RE::BSTEventSource<RE::QuestStatus::Event>*) override
			{
				if (!ev || !ev->quest || ev->status != RE::QuestStatus::kCompleted) return Ctl::kContinue;
				RequestUpdate(Upd::kQuests | Upd::kHouse);  // completed without a stage event too (CompleteQuest from a dialogue fragment)
				{ auto q = ev->quest; SKSE::GetTaskInterface()->AddTask([q] { Missive(q, true); }); }
				using T = RE::QUEST_DATA::Type;
				const auto type = ev->quest->GetType();
				if (type == T::kNone || type == T::kMiscellaneous) return Ctl::kContinue;  // misc: "Misc Objectives Completed" (QueryStat)
				std::scoped_lock l(Lock());
				auto& c = Engine();
				const std::string key = fmt::format("qc:{:08X}", ev->quest->GetFormID());
				if (c.state.stats.contains(key)) return Ctl::kContinue;
				c.state.stats[key] = 1;
				const double now = Now();
				c.AddGameStat("Quests Completed", now);
				const char* guild = type == T::kThievesGuild ? "Thieves' Guild Quests Completed" :
				                    type == T::kDarkBrotherhood ? "The Dark Brotherhood Quests Completed" :
				                    type == T::kCompanionsQuest ? "The Companions Quests Completed" :
				                    type == T::kMagesGuild ? "College of Winterhold Quests Completed" :
				                    type == T::kCivilWar ? "Civil War Quests Completed" : nullptr;
				if (guild) c.AddGameStat(guild, now);
				return Ctl::kContinue;
			}
		} g_questStatus;

		struct LocationDiscoverySink : RE::BSTEventSink<RE::LocationDiscovery::Event>
		{
			Ctl ProcessEvent(const RE::LocationDiscovery::Event* ev, RE::BSTEventSource<RE::LocationDiscovery::Event>*) override
			{
				if (!ev) return Ctl::kContinue;
				std::scoped_lock l(Lock());
				Engine().AddGameStat("Locations Discovered", Now());
				return Ctl::kContinue;
			}
		} g_discovery;

		struct LocationClearedSink : RE::BSTEventSink<RE::LocationCleared::Event>
		{
			Ctl ProcessEvent(const RE::LocationCleared::Event* ev, RE::BSTEventSource<RE::LocationCleared::Event>*) override
			{
				if (!ev) return Ctl::kContinue;
				std::scoped_lock l(Lock());
				Engine().AddGameStat("Dungeons Cleared", Now());
				if (auto pc = RE::PlayerCharacter::GetSingleton()) Estates::OnCleared(HoldOfRef(pc));  // safer roads for your property there
				return Ctl::kContinue;
			}
		} g_cleared;

		struct ActorKillSink : RE::BSTEventSink<RE::ActorKill::Event>
		{
			Ctl ProcessEvent(const RE::ActorKill::Event* ev, RE::BSTEventSource<RE::ActorKill::Event>*) override
			{
				if (!ev || !ev->victim || g_ignoreDeaths || !IsPlayer(ev->killer)) return Ctl::kContinue;
				const bool npc = HasActorType(ev->victim, "ActorTypeNPC"), undead = HasActorType(ev->victim, "ActorTypeUndead"),
				           daedra = HasActorType(ev->victim, "ActorTypeDaedra");
				g_playerKillAt = Clock::now();
				g_playerKillNpc = npc;
				if (HasActorType(ev->victim, "ActorTypeDragon")) {  // a dragon boom for your property in this hold (1.1)
					std::scoped_lock l(Lock());
					if (auto pc = RE::PlayerCharacter::GetSingleton()) Estates::OnDragonSlain(HoldOfRef(pc));
				}
				if (!npc && !undead && !daedra) return Ctl::kContinue;
				std::scoped_lock l(Lock());
				const double now = Now();
				if (npc) Engine().AddGameStat("People Killed", now);
				if (undead) Engine().AddGameStat("Undead Killed", now);
				if (daedra) Engine().AddGameStat("Daedra Killed", now);
				return Ctl::kContinue;
			}
		} g_actorKill;

		struct BooksReadSink : RE::BSTEventSink<RE::BooksRead::Event>
		{
			Ctl ProcessEvent(const RE::BooksRead::Event* ev, RE::BSTEventSource<RE::BooksRead::Event>*) override
			{
				if (!ev) return Ctl::kContinue;
				std::scoped_lock l(Lock());
				Engine().AddGameStat("Books Read", Now());
				return Ctl::kContinue;
			}
		} g_books;

		// SR Improved OnSoulTrapped: a black soul = the victim is a person (ActorTypeNPC), the trapper the player
		struct SoulsTrappedSink : RE::BSTEventSink<RE::SoulsTrapped::Event>
		{
			Ctl ProcessEvent(const RE::SoulsTrapped::Event* ev, RE::BSTEventSource<RE::SoulsTrapped::Event>*) override
			{
				if (!ev || !IsPlayer(ev->trapper)) return Ctl::kContinue;
				g_soulEventAt = Clock::now();
				const bool black = ev->target && HasActorType(ev->target, "ActorTypeNPC");
				std::scoped_lock l(Lock());
				Engine().AddGameStat("Souls Trapped", Now());
				if (black) {
					Engine().AddGameStat("BlackSoulTraps", Now());
					spdlog::info("black soul trapped: {}", ev->target->GetDisplayFullName());
				}
				return Ctl::kContinue;
			}
		} g_souls;

		// shout_in_town: the player shouts in a city, town or inn (Tamriel Renown checks the location keywords)
		bool InTown(RE::PlayerCharacter* pc)
		{
			auto loc = pc->GetCurrentLocation();
			if (!loc || loc->HasKeywordString("LocTypeDungeon")) return false;
			for (int depth = 0; loc && depth < 2; ++depth, loc = loc->parentLoc)  // the house / shop counts for its town
				if (loc->HasKeywordString("LocTypeCity") || loc->HasKeywordString("LocTypeTown") || loc->HasKeywordString("LocTypeInn")) return true;
			return false;
		}

		struct ShoutSink : RE::BSTEventSink<RE::ShoutAttack::Event>
		{
			Ctl ProcessEvent(const RE::ShoutAttack::Event* ev, RE::BSTEventSource<RE::ShoutAttack::Event>*) override
			{
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (!ev || !pc || PlayerInBeastForm() || !InTown(pc)) return Ctl::kContinue;  // howls: transformed_seen covers those
				std::scoped_lock l(Lock());
				auto id = Engine().RecordAct("shout_in_town", Now(), HoldOfRef(pc), Witnesses(pc));
				spdlog::info("shout in town -> deed {}", id);
				return Ctl::kContinue;
			}
		} g_shout;

		// 1.3.4 (Nexus 01.01.: "seen raising the dead" by the draugr I fought): a witness is a person (ActorTypeNPC) who is
		// not fighting the player: no draugr, skeletons or animals, no bandit or necromancer in the fight, no follower or thrall
		bool NecroWitness(RE::Actor* a, RE::PlayerCharacter* pc)
		{
			if (!a || !pc || a->IsPlayerTeammate() || a->IsCommandedActor()) return false;
			if (!a->HasKeywordString("ActorTypeNPC") || a->HasKeywordString("ActorTypeUndead")) return false;
			if (a->IsHostileToActor(pc)) return false;
			return true;
		}

		// the player raised a corpse (any Reanimate effect: Raise Zombie, Dead Thrall, mod spells). Casting alone is nothing;
		// it is a deed only when someone awake sees it (Skyrim Reputation counted the necromancy people saw).
		void OnReanimate(RE::TESObjectREFR* corpse, RE::FormID effect)
		{
			auto mgef = RE::TESForm::LookupByID<RE::EffectSetting>(effect);
			if (!mgef || mgef->GetArchetype() != RE::EffectArchetypes::ArchetypeID::kReanimate) return;
			const auto t = Clock::now();
			if (t - g_necroAt < std::chrono::seconds(20) || g_necroRaised.contains(corpse->GetFormID())) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto w = Witnesses(pc, 2000.0f);
			std::erase(w, corpse->GetFormID());
			std::erase_if(w, [pc](std::uint32_t id) { return !NecroWitness(RE::TESForm::LookupByID<RE::Actor>(id), pc); });
			if (w.empty()) return;
			g_necroAt = t;
			g_necroRaised.insert(corpse->GetFormID());
			std::scoped_lock l(Lock());
			auto id = Engine().RecordAct("necromancy_seen", Now(), HoldOfRef(pc), w);
			spdlog::info("necromancy seen by {} ({}) -> deed {}", w.size(), mgef->GetName(), id);
		}

		// SR Improved OnMagicEffectApplyEx(DA11AbFortifyHealRate): the player ate a corpse (Namira's ring)
		struct MagicApplySink : RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
		{
			Ctl ProcessEvent(const RE::TESMagicEffectApplyEvent* ev, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
			{
				if (ev && IsPlayer(ev->caster.get()) && ev->target && !IsPlayer(ev->target.get())) {
					OnReanimate(ev->target.get(), ev->magicEffect);
					return Ctl::kContinue;
				}
				if (!ev || !IsPlayer(ev->target.get())) return Ctl::kContinue;
				Drunk::OnEffectApplied(ev->magicEffect);  // Heartbound's drunk levels
				static RE::FormID cannibal = [] { auto f = Form("DA11AbFortifyHealRate"); return f ? f->GetFormID() : 0u; }();
				if (!cannibal || ev->magicEffect != cannibal) return Ctl::kContinue;
				const auto t = Clock::now();
				if (t - g_cannibalAt < std::chrono::seconds(20)) return Ctl::kContinue;  // one meal, several effect applications
				g_cannibalAt = t;
				auto pc = RE::PlayerCharacter::GetSingleton();
				std::scoped_lock l(Lock());
				Engine().AddGameStat("CannibalFeeds", Now());
				auto id = Engine().RecordAct("cannibalism_seen", Now(), HoldOfRef(pc), Witnesses(pc));
				spdlog::info("cannibalism -> deed {}", id);
				return Ctl::kContinue;
			}
		} g_magicApply;

		void ScriptedSoulTrap(RE::FormID item)
		{
			const auto t = Clock::now();
			if (t - g_playerKillAt > std::chrono::seconds(6) || t - g_soulEventAt < std::chrono::seconds(6)) return;
			auto gem = RE::TESForm::LookupByID<RE::TESSoulGem>(item);
			if (!gem || gem->GetContainedSoul() == RE::SOUL_LEVEL::kNone) return;
			g_playerKillAt = {};  // one soul per kill
			std::scoped_lock l(Lock());
			Engine().AddGameStat("Souls Trapped", Now());
			if (g_playerKillNpc) Engine().AddGameStat("BlackSoulTraps", Now());
			spdlog::info("soul trapped (scripted soul trap): {}{}", gem->GetName(), g_playerKillNpc ? ", black soul" : "");
		}

		// gold handed over in dialogue: temple donation (priest), beggar's coin, a paid bard song.
		// Not while bartering, training or in a container/gift menu, and only to the NPC the player is talking to.
		struct GoldGivenSink : RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
			Ctl ProcessEvent(const RE::TESContainerChangedEvent* ev, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (ev && ev->newContainer == 0x14 && ev->oldContainer != 0x14) WatchCrime();  // theft, pickpocketing
				if (ev && ev->newContainer == 0x14 && ev->oldContainer == 0 && ev->itemCount > 0) ScriptedSoulTrap(ev->baseObj);
				if (ev && ev->newContainer == 0x14 && ev->itemCount > 0)  // a key or deed of another mod's house / shop (ModLinks "item")
					if (auto f = RE::TESForm::LookupByID(ev->baseObj); f && (f->Is(RE::FormType::KeyMaster) || f->Is(RE::FormType::Book)))
						RequestUpdate(Upd::kHouse);
				if (!ev || ev->baseObj != 0x0000000F || ev->oldContainer != 0x14 || ev->itemCount <= 0) return Ctl::kContinue;
				auto ui = RE::UI::GetSingleton();
				auto mtm = RE::MenuTopicManager::GetSingleton();
				if (!ui || !mtm || !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) return Ctl::kContinue;
				for (auto m : { RE::BarterMenu::MENU_NAME, RE::TrainingMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME, RE::GiftMenu::MENU_NAME })
					if (ui->IsMenuOpen(m)) return Ctl::kContinue;
				auto ref = mtm->speaker.get();
				auto speaker = ref ? ref->As<RE::Actor>() : nullptr;
				if (!speaker || (ev->newContainer != 0 && ev->newContainer != speaker->GetFormID())) return Ctl::kContinue;
				auto in = [&](const char* f) { auto fac = FormAs<RE::TESFaction>(f); return fac && speaker->IsInFaction(fac); };
				const char* act = in("JobPriestFaction") ? "temple_donation" : in("FavorJobsBeggarsFaction") ? "beggar_gift" : in("JobBardFaction") ? "bard_song" : nullptr;
				if (!act) return Ctl::kContinue;
				auto pc = RE::PlayerCharacter::GetSingleton();
				std::scoped_lock l(Lock());
				auto id = Engine().RecordAct(act, Now(), HoldOfRef(pc), Witnesses(pc), static_cast<float>(ev->itemCount));
				spdlog::info("{} gold to {} -> {} (deed {})", ev->itemCount, speaker->GetDisplayFullName(), act, id);
				return Ctl::kContinue;
			}
		} g_goldGiven;

		// the player hits a Forsworn (SR_Forsworn_Assault_PF: an allied Forsworn turns on the player)
		struct HitSink : RE::BSTEventSink<RE::TESHitEvent>
		{
			Ctl ProcessEvent(const RE::TESHitEvent* ev, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (!ev || !ev->target || !IsPlayer(ev->cause.get())) return Ctl::kContinue;
				WatchCrime();  // assault
				if (auto a = ev->target->As<RE::Actor>(); a && !a->IsDead()) Forsworn::OnPlayerAttacked(a, false);
				return Ctl::kContinue;
			}
		} g_hit;

		// 1.2.2 (Nexus 25.12., "NPCs who wanted to greet you get pulled into your house / along on fast travel"): the reactors
		// run a follow-the-player package, and the game takes followers along through a load door. Ending the reactions when
		// the loading screen opens was too late - the game had already picked who comes along. Now they end the moment the
		// player uses a load door (and when the map opens, before a fast travel).
		struct ActivateSink : RE::BSTEventSink<RE::TESActivateEvent>
		{
			Ctl ProcessEvent(const RE::TESActivateEvent* ev, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (!ev || !ev->objectActivated || !ev->actionRef || !ev->actionRef->IsPlayerRef()) return Ctl::kContinue;
				auto door = ev->objectActivated.get();
				auto base = door ? door->GetBaseObject() : nullptr;
				if (base && base->Is(RE::FormType::Door) && door->extraList.HasType(RE::ExtraDataType::kTeleport)) EndAllReactions();
				// a vampire's feeding starts like this: note who and who watches (Game.cpp FeedingSeen)
				if (auto a = door ? door->As<RE::Actor>() : nullptr; a && !a->IsDead()) NoteActivatedActor(a);
				return Ctl::kContinue;
			}
		} g_activate;


		// pickpocketing: remember when the pickpocket menu was open, so a +25 bounty right after is "caught", not theft
		struct MenuSink : RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
			Ctl ProcessEvent(const RE::MenuOpenCloseEvent* ev, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!ev) return Ctl::kContinue;
				if (!ev->opening && ev->menuName == RE::Console::MENU_NAME) g_consoleClosedMs = SteadyMs();
				if (ev->opening && ev->menuName == RE::ContainerMenu::MENU_NAME &&
					RE::ContainerMenu::GetContainerMode() == RE::ContainerMenu::ContainerMode::kPickpocket) g_pickpocketAt = Clock::now();
				if (ev->opening) {
					if (ev->menuName == RE::LoadingMenu::MENU_NAME || ev->menuName == RE::SleepWaitMenu::MENU_NAME || ev->menuName == RE::MapMenu::MENU_NAME)
						SKSE::GetTaskInterface()->AddTask([] { EndAllReactions(); });
					return Ctl::kContinue;
				}
				RequestUpdate(0);  // work left waiting while a menu paused the game runs now (nothing if none waits)
				// closing a menu where things happen: dialogue (bribes, bounty paid, houses), trade, loot, sleep, level up ...
				const auto& n = ev->menuName;
				// after every loading screen (doors, coc, fast travel), not only after loading a save: 5 s without Legende work,
				// no gestures on NPCs whose 3D other mods are still finishing (crash 21.12. 22:54: skee64 BodyMorph on an OBody
				// thread 1.5 s after a coc into Whiterun, while NPCs started reacting)
				if (n == RE::LoadingMenu::MENU_NAME) SettleAfterLoad();
				else if (n == RE::SleepWaitMenu::MENU_NAME) RequestUpdate(Upd::kAll);
				else if (n == RE::DialogueMenu::MENU_NAME || n == RE::BarterMenu::MENU_NAME || n == RE::ContainerMenu::MENU_NAME ||
					n == RE::LockpickingMenu::MENU_NAME || n == RE::GiftMenu::MENU_NAME || n == RE::TrainingMenu::MENU_NAME ||
					n == RE::StatsMenu::MENU_NAME || n == RE::LevelUpMenu::MENU_NAME || n == RE::TweenMenu::MENU_NAME ||
					n == RE::BookMenu::MENU_NAME || n == RE::InventoryMenu::MENU_NAME || n == RE::MagicMenu::MENU_NAME)
					RequestUpdate(Upd::kEffects | Upd::kStats | Upd::kCrime | Upd::kHouse | Upd::kLook);
				return Ctl::kContinue;
			}
		} g_menu;

		// an actor whose 3D just loaded is left alone for 5 s: in that moment OBody / RaceMenu (skee) are still putting its body
		// together on their own threads. Judging it at once let it start a reaction (package, idle, look-at) right then -
		// three crashes 21.12. 22:54 / 23:04 / 23:15 in skee64 BodyMorph, each a second after NPCs had started reacting
		std::mutex                                     g_lateLock;
		std::vector<std::pair<RE::FormID, double>>     g_late;
		std::unordered_map<RE::FormID, double>         g_loadedAt;
		bool                                           g_lateRunning = false;
		double LateClock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
		void RequestActorLater(RE::FormID id)
		{
			std::scoped_lock l(g_lateLock);
			const double t = LateClock();
			g_loadedAt[id] = t;
			if (g_late.size() < 256) g_late.emplace_back(id, t);
			if (g_lateRunning) return;
			g_lateRunning = true;
			std::thread([] {
				while (true) {
					std::this_thread::sleep_for(std::chrono::seconds(1));
					std::vector<RE::FormID> ready;
					{
						std::scoped_lock l(g_lateLock);
						const double now = LateClock();
						std::erase_if(g_late, [&](auto& p) { if (now - p.second >= 5.0) { ready.push_back(p.first); return true; } return false; });
						std::erase_if(g_loadedAt, [&](auto& kv) { return now - kv.second > 10.0; });
						if (g_late.empty()) g_lateRunning = false;
					}
					for (auto id : ready) RequestActor(id);
					std::scoped_lock l(g_lateLock);
					if (!g_lateRunning) return;
				}
			}).detach();
		}

		// an actor comes into the loaded area near you: judge it once
		struct LoadedSink : RE::BSTEventSink<RE::TESObjectLoadedEvent>
		{
			Ctl ProcessEvent(const RE::TESObjectLoadedEvent* ev, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
			{
				if (!ev || !ev->loaded || ev->formID == 0x14) return Ctl::kContinue;
				auto f = RE::TESForm::LookupByID(ev->formID);
				if (f && f->Is(RE::FormType::ActorCharacter)) { InvalidateListener(ev->formID); RequestActorLater(ev->formID); }
				return Ctl::kContinue;
			}
		} g_loaded;

		struct CellSink : RE::BSTEventSink<RE::TESCellFullyLoadedEvent>
		{
			Ctl ProcessEvent(const RE::TESCellFullyLoadedEvent*, RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override
			{
				RequestUpdate(Upd::kNearby | Upd::kEffects | Upd::kSuspicion | Upd::kHerald | Upd::kForsworn);
				Guild::FollowStamp();  // the guild's stamp discount is set a few seconds after arriving
				return Ctl::kContinue;
			}
		} g_cell;

		struct LocationSink : RE::BSTEventSink<RE::TESActorLocationChangeEvent>
		{
			Ctl ProcessEvent(const RE::TESActorLocationChangeEvent* ev, RE::BSTEventSource<RE::TESActorLocationChangeEvent>*) override
			{
				if (ev && IsPlayer(ev->actor.get())) RequestUpdate(Upd::kAll);
				return Ctl::kContinue;
			}
		} g_location;

		// an NPC greets or talks: the game has already decided you are close - time for a nod, a scowl or a reaction
		struct TopicSink : RE::BSTEventSink<RE::TESTopicInfoEvent>
		{
			Ctl ProcessEvent(const RE::TESTopicInfoEvent* ev, RE::BSTEventSource<RE::TESTopicInfoEvent>*) override
			{
				if (ev && ev->type == RE::TESTopicInfoEvent::TopicInfoEventType::kTopicBegin && ev->speakerRef && !IsPlayer(ev->speakerRef.get())) {
					RequestActor(ev->speakerRef->GetFormID());
					ModLinks::OnTopic(ev->topicInfoFormID, ev->speakerRef.get());  // Immersive Speechcraft: mugging, begging, gifts ...
					// one of Legende's voiced reputation lines (LegendeStimmen*.esp, SR's greetings): note who said which
					if (auto info = RE::TESForm::LookupByID(ev->topicInfoFormID); info && info->GetFile(0)) {
						const std::string_view file = info->GetFile(0)->GetFilename();
						if (file.starts_with("LegendeStimmen")) {
							// 1.3.2: kind of line and distance to the player (Idle lines must be near since the Nexus report)
							auto ti = info->As<RE::TESTopicInfo>();
							auto tp = ti ? ti->parentTopic : nullptr;
							const int sub = tp ? static_cast<int>(tp->data.subtype.get()) : -1;
							auto pc = RE::PlayerCharacter::GetSingleton();
							const float dist = pc ? ev->speakerRef->GetPosition().GetDistance(pc->GetPosition()) : -1.0f;
							spdlog::info("voiced line: {} says {:08X} ({}), {} at {:.0f} units", ev->speakerRef->GetDisplayFullName(), ev->topicInfoFormID, file,
								sub == static_cast<int>(RE::DIALOGUE_DATA::Subtype::kIdle) ? "idle" : sub == static_cast<int>(RE::DIALOGUE_DATA::Subtype::kHello) ? "hello" : "other", dist);
						}
						else
							spdlog::debug("topic: {} says {:08X} ({})", ev->speakerRef->GetDisplayFullName(), ev->topicInfoFormID, file);
					}
				}
				return Ctl::kContinue;
			}
		} g_topic;

		struct EquipSink : RE::BSTEventSink<RE::TESEquipEvent>
		{
			Ctl ProcessEvent(const RE::TESEquipEvent* ev, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				if (ev && IsPlayer(ev->actor.get())) {
					RequestUpdate(Upd::kEffects | Upd::kNearby);  // hood, Gray Cowl, look
					if (ShadowMask::Loaded())  // ShadowMask writes its status about 1.2 s after the change
						std::thread([] {
							std::this_thread::sleep_for(std::chrono::milliseconds(2500));
							SKSE::GetTaskInterface()->AddTask([] { ShadowMask::Refresh(); });
						}).detach();
				}
				return Ctl::kContinue;
			}
		} g_equip;

		struct RaceSink : RE::BSTEventSink<RE::TESSwitchRaceCompleteEvent>
		{
			Ctl ProcessEvent(const RE::TESSwitchRaceCompleteEvent* ev, RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) override
			{
				if (ev && IsPlayer(ev->subject.get())) RequestUpdate(Upd::kSuspicion | Upd::kEffects | Upd::kNearby);  // werewolf, vampire lord
				return Ctl::kContinue;
			}
		} g_race;

		// bounty changes tell us about witnessed crimes (Tamriel Renown approach)
		void PollCrime()
		{
			static const char* fac[kHolds] = { "CrimeFactionWhiterun", "CrimeFactionFalkreath", "CrimeFactionReach", "CrimeFactionHaafingar", "CrimeFactionHjaalmarch",
				"CrimeFactionPale", "CrimeFactionWinterhold", "CrimeFactionEastmarch", "CrimeFactionRift", "DLC2CrimeRavenRockFaction" };
			static std::array<RE::TESFaction*, kHolds> cached{};
			static bool resolved = false;
			if (!resolved) { for (std::size_t i = 0; i < kHolds; ++i) cached[i] = FormAs<RE::TESFaction>(fac[i]); resolved = true; }
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			std::scoped_lock l(Lock());
			for (std::size_t i = 0; i < kHolds; ++i) {
				auto f = cached[i];
				if (!f) continue;
				const std::int32_t b = f->GetCrimeGold();
				const std::int32_t d = b - g_lastBounty[i];
				g_lastBounty[i] = b;
				if (!g_bountyInit) g_murderBounty[i] = b >= 1000;  // after loading: an open bounty of 1000+ has a murder on it
				if (!g_bountyInit || d == 0) continue;
				const auto h = static_cast<Hold>(i);
				auto w = Witnesses(pc);
				if (d < 0) {
					Engine().RecordAct("bounty_paid", Now(), h, w);
					// Skyrim Reputation SR_MurderArrCounterQST: one "murder arrest" each time the player is arrested
					// (pays or goes to jail) while a murder is on the bounty
					if (g_murderBounty[i] && b == 0) {
						Engine().AddStat("murder_arrests", Now());
						spdlog::info("murder arrest in {}", HoldCode(h));
					}
					if (b == 0) g_murderBounty[i] = false;
					continue;
				}
				if (d >= 1000 && PlayerInBeastForm()) {  // SR crime type 6: someone saw the transformation
					NoteTransformationSeen();
					Engine().RecordAct("transformed_seen", Now(), h, w);
					continue;
				}
				if (d >= 1000) { g_murderBounty[i] = true; continue; }  // murder: counted by the death event
				// a failed pickpocket costs 25 gold of bounty; right after the pickpocket menu that is being caught, not theft
				const bool caught = d == 25 && Clock::now() - g_pickpocketAt < std::chrono::seconds(10);
				const char* act = caught ? "pickpocket_caught" : d == 5 ? "trespass" : d == 40 ? "assault" : d == 100 ? "prison_escape" : "theft";
				auto id = Engine().RecordAct(act, Now(), h, w, static_cast<float>(d));
				spdlog::info("crime in {}: +{} bounty -> {} (deed {})", HoldCode(h), d, act, id);
			}
			g_bountyInit = true;
		}
	}

	void RegisterEvents()
	{
		auto src = RE::ScriptEventSourceHolder::GetSingleton();
		if (!src) return;
		src->AddEventSink<RE::TESDeathEvent>(&g_death);
		src->AddEventSink<RE::TESQuestStageEvent>(&g_quest);
		src->AddEventSink<RE::TESCombatEvent>(&g_combat);
		src->AddEventSink<RE::TESMagicEffectApplyEvent>(&g_magicApply);
		src->AddEventSink<RE::TESContainerChangedEvent>(&g_goldGiven);
		src->AddEventSink<RE::TESHitEvent>(&g_hit);
		src->AddEventSink<RE::TESActivateEvent>(&g_activate);
		if (auto s = RE::QuestStatus::GetEventSource()) s->AddEventSink(&g_questStatus);
		if (auto s = RE::LocationDiscovery::GetEventSource()) s->AddEventSink(&g_discovery);
		if (auto s = RE::LocationCleared::GetEventSource()) s->AddEventSink(&g_cleared);
		if (auto s = RE::ActorKill::GetEventSource()) s->AddEventSink(&g_actorKill);
		if (auto s = RE::BooksRead::GetEventSource()) s->AddEventSink(&g_books);
		if (auto s = RE::SoulsTrapped::GetEventSource()) s->AddEventSink(&g_souls);
		if (auto s = RE::ShoutAttack::GetEventSource()) s->AddEventSink(&g_shout);
		if (auto ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menu);
		src->AddEventSink<RE::TESObjectLoadedEvent>(&g_loaded);
		src->AddEventSink<RE::TESCellFullyLoadedEvent>(&g_cell);
		src->AddEventSink<RE::TESActorLocationChangeEvent>(&g_location);
		src->AddEventSink<RE::TESTopicInfoEvent>(&g_topic);
		src->AddEventSink<RE::TESEquipEvent>(&g_equip);
		src->AddEventSink<RE::TESSwitchRaceCompleteEvent>(&g_race);
		{
			std::scoped_lock l(Lock());
			Engine().onChanged = [] { RequestUpdate(Upd::kNearby | Upd::kEffects | Upd::kLook | Upd::kSuspicion | Upd::kForsworn); };
		}
		spdlog::info("event sinks registered");
	}

	void ResetTransient()
	{
		std::scoped_lock l(Lock());
		g_aggressors.clear();
		g_guardBountyAtFight.clear();
		g_lastBounty.fill(0);
		g_murderBounty.fill(false);
		g_bountyInit = false;
	}

	// ------------------------------------------------------------------ scheduling without polling
	// Work is queued by events (RequestUpdate / RequestActor) and done once on the next frame. Two timers remain:
	//  - a short one (2 s) that only does anything while something is going on: an NPC reaction, a binge, a herald's gate near;
	//  - housekeeping every 30 s with cheap bookkeeping only (bounties, rents, letters, old news). No NPC scans in either.
	namespace
	{
		std::atomic<unsigned> g_dirty{ 0 };
		std::atomic<bool>     g_queued{ false };
		std::mutex            g_actorsLock;
		std::vector<RE::FormID> g_actors;
		std::atomic<bool>       g_busy{ false };    // short timer needed
		std::mutex              g_busyMutex;
		std::condition_variable g_busyCv;
		void SetBusy(bool b)
		{
			{ std::scoped_lock lk(g_busyMutex); g_busy = b; }
			if (b) g_busyCv.notify_one();
		}
		std::chrono::steady_clock::time_point g_lastPull{};

		// after a save is loaded (or a new game) Legende does nothing for a few seconds: the actors' behavior graphs and 3D
		// are still being set up then and Havok updates them on its own threads. No overlay, equip, spawn, package or
		// reaction in that moment; the work waits (dirty) and runs afterwards.
		std::atomic<double> g_settleUntil{ 0.0 };
		double SettleClock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

		bool GameReady()
		{
			auto ui = RE::UI::GetSingleton();
			auto pc = RE::PlayerCharacter::GetSingleton();
			return pc && pc->Is3DLoaded() && !(ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME))) && SettleClock() >= g_settleUntil.load();
		}


		void Queue();
		std::atomic<bool> g_retry{ false };
		std::atomic<int>  g_retries{ 0 };  // looks while a load finishes (player 3D can take many seconds after a fast travel)
		int               g_lastRetries = 0;

		void RunQueued()
		{
			g_queued = false;
			if (!GameReady()) {  // stays dirty
				// paused by a menu: its closing brings it back (any menu, see the menu sink). Still loading (the loading
				// menu's close event comes before the player's 3D is there): look again every second until it ran, at
				// most 30 times - not a timer, it ends when it ran. Once only was too short after fast travel / coc.
				auto ui = RE::UI::GetSingleton();
				const bool menuPause = ui && ui->GameIsPaused() && !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME);
				if (g_retries == 0 || g_retries == 29)
					spdlog::debug("update waits: paused {} loading {} player 3D {}", ui && ui->GameIsPaused(), ui && ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME),
						RE::PlayerCharacter::GetSingleton() && RE::PlayerCharacter::GetSingleton()->Is3DLoaded());
				if (!menuPause && g_retries < 30 && !g_retry.exchange(true)) {
					++g_retries;
					std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(1)); g_retry = false; Queue(); }).detach();
				}
				return;
			}
			g_lastRetries = g_retries.load();
			g_retries = 0;
			const unsigned d = g_dirty.exchange(0);
			if (!d) { std::scoped_lock l(g_actorsLock); if (g_actors.empty()) return; }
			if (g_lastRetries > 1) spdlog::info("update {:#x} ran after {} s of loading", d, g_lastRetries);
			std::vector<RE::FormID> actors;
			{ std::scoped_lock l(g_actorsLock); actors.swap(g_actors); }
			try {
				if (d & Upd::kCrime) PollCrime();
				if (d & Upd::kLook) Ethos::Tick(1);  // settings, outcast, ETHOS look when the moral moved
				if (d & Upd::kSuspicion) UpdateSuspicion();
				if (d & Upd::kEffects) ApplyEffects();
				if (d & Upd::kForsworn) Forsworn::Tick();
				Gestures::NoteLoadCell();
				if (d & Upd::kHerald) Herald::Tick();
				if (d & Upd::kHouse) {  // income, courier letters, other mods' purchases, old news fading
					{ std::scoped_lock l(Lock()); Estates::Tick(); }
					{ std::scoped_lock l(Lock()); Contracts::Tick(); }
					ShadowMask::Refresh();  // mask, disguise, cover blown, unmasking (only with ShadowMask installed)
					Letters::Tick();
					ModLinks::Tick();
					std::scoped_lock l(Lock());
					Engine().Prune(Now());
					Engine().UpdateOutcast();
				}
				if (d & Upd::kQuests) SweepQuests(false);  // safety net on arriving somewhere; the stage events do the real work
				if (d & Upd::kNearby) { UpdateNearbyNPCs(); Drunk::Tick(); }  // arrived somewhere drunk: are people watching?
				else if (!actors.empty()) UpdateNearbyNPCs(&actors);
				// Game.QueryStat has no event: read after the menus where these stats change (dialogue: bribes, persuasion,
				// bounty paid; loading: jail, travel; sleep / wait) - at most once every 3 s when several close in a row
				if ((d & Upd::kStats) && std::chrono::steady_clock::now() - g_lastPull > std::chrono::seconds(3)) {
					g_lastPull = std::chrono::steady_clock::now();
					SendEvent("LGD_PullStats", 0, nullptr);  // Game.QueryStat values (bribes, persuasion, jail ...)
				}
			} catch (const std::exception& e) { spdlog::error("update: {}", e.what()); }
			SetBusy(ReactionsRunning() || Herald::Near() || CrimeWatched());
		}

		void Queue()
		{
			if (g_queued.exchange(true)) return;
			if (auto t = SKSE::GetTaskInterface()) t->AddTask([] { RunQueued(); });
			else g_queued = false;
		}
	}

	void DebugMissive(RE::TESQuest* q, bool done) { Missive(q, done); }

	void RequestUpdate(unsigned what) { g_dirty |= what; Queue(); }
	// 1.3.4, once per save: "seen raising the dead" from before cost 16 each, and enemies in the fight counted as witnesses.
	// Entries nobody peaceful saw (or whose witnesses are gone: draugr and bandits in dungeons are not kept) lose their
	// cost and stay a secret; the others now cost what NecromancyPenalty says.
	void FixNecromancyDeeds()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return;
		std::scoped_lock l(Lock());
		auto& c = Engine();
		if (c.state.stats.contains("fix135_necromancy")) return;
		c.state.stats["fix135_necromancy"] = 1;
		int cleared = 0, rescaled = 0;
		float before = c.Moral();
		for (auto& d : c.state.deeds) {
			if (d.key != "necromancy_seen" || d.moral > -9.99f) continue;  // only entries at the old price (-10 moral, +1.5 daedric)
			bool seen = false;
			for (auto id : d.witnesses) if (NecroWitness(RE::TESForm::LookupByID<RE::Actor>(id), pc)) seen = true;
			float m = 0; Axes ax{};
			if (seen) c.NecromancyCost(m, ax);
			else { d.witnesses.clear(); d.news.vis = Vis::Secret; }
			c.state.ethos = std::clamp(c.state.ethos + (m - d.moral), -500.0f, 500.0f);
			c.state.axes += ax;
			c.state.axes += d.axes * -1.0f;
			d.moral = m; d.axes = ax;
			(seen ? rescaled : cleared)++;
		}
		if (cleared + rescaled) spdlog::info("1.3.4 necromancy fix: {} entries without a peaceful witness cleared, {} rescaled, moral {:.0f} -> {:.0f}", cleared, rescaled, before, c.Moral());
	}

	void SettleAfterLoad()
	{
		g_settleUntil = SettleClock() + 5.0;
		g_dirty |= Upd::kAll;  // everything once after the pause (the retry look in RunQueued brings it back)
		Queue();
	}
	void WakeTicker() { SetBusy(true); }

	bool LoadedRecently(RE::FormID id)
	{
		std::scoped_lock l(g_lateLock);
		auto f = g_loadedAt.find(id);
		return f != g_loadedAt.end() && LateClock() - f->second < 5.0;
	}

	void RequestActor(RE::FormID id)
	{
		{ std::scoped_lock l(g_actorsLock); if (g_actors.size() < 64) g_actors.push_back(id); }
		Queue();
	}

	// The only timer left, and it sleeps unless one of three short-lived things is going on, none of which the game
	// reports as an event: a reaction that ends after its time (applause, fleeing ...), the 10 s after a crime in which the
	// bounty is read (the game has no bounty event), and a herald within 6000 units (the game has no "player came within
	// 1400" event; he cries every 75 s). Everything else is driven by game events (see RegisterEvents).
	void StartTicker()
	{
		if (g_tickerRunning.exchange(true)) return;
		std::thread([] {
			while (true) {
				{
					std::unique_lock lk(g_busyMutex);
					g_busyCv.wait(lk, [] { return g_busy.load(); });
				}
				// half a second, so the gestures of a reaction follow each other without gaps (21.12.); herald and crime
				// watch keep their 2 s
				std::this_thread::sleep_for(std::chrono::milliseconds(500));
				static int n = 0;
				const bool slow = (++n % 4) == 0;
				SKSE::GetTaskInterface()->AddTask([slow] {
					try {
						if (!GameReady()) return;  // paused: the next event or closing menu brings it back
						TickReactions();
						if (slow && Herald::Near()) Herald::Tick();
						if (slow && CrimeWatched()) PollCrime();
						SetBusy(ReactionsRunning() || Herald::Near() || CrimeWatched());
					} catch (const std::exception& e) { spdlog::error("tick: {}", e.what()); }
				});
			}
		}).detach();
	}
}
