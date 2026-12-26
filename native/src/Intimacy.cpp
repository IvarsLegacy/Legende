// Legende - optional OStim / SexLab compatibility: love scenes with the player count for the reputation.
// Neither mod is a requirement: we only listen to the SKSE mod events they send anyway, so without them nothing happens.
//
// Sources (read 2026-12-17):
//  * OStim Standalone / NG (skse/src/GameAPI/GameEvents.cpp): "ostim_thread_end" is sent from C++ through
//    SKSE::GetModCallbackEventSource(), strArg = JSON {"actors":[{"formid":"14","mod":"Skyrim.esm"},..],"scene":..,
//    "metadata":[..],"originator":..}, numArg = thread id. formid is lowercase hex without 0x, light plugins: low 12 bits.
//  * SexLab (sslThreadModel.psc SetupThreadEvent): the thread quest calls SendModEvent("AnimationEnd", thread_id), i.e. an
//    SKSE mod callback event whose sender is the thread quest (script sslThreadController extends sslThreadModel). The
//    actors are the auto properties Positions (::Positions_var) and Victims (::Victims_var) of that script.
//
// What counts (only scenes with the player, partners must be grown-up people, ActorTypeNPC):
//  stats  intim_scenes, intim_partners (distinct), intim_male / intim_female (distinct partners), intim_races (distinct
//         race names), intim_affairs, affairs_known, intim_infidelity, intim_public, intim_spouse, faithful_spouse (0/1),
//         intim_assault
//  acts   affair_married (partner has a spouse, Skyrim's Spouse association 0x0142CA), affair_discovered (that, seen),
//         infidelity (the player has a living spouse in RelationshipMarriageFIN's alias LoveInterest and the
//         partner is someone else), public_indecency (seen by strangers - not followers, spouse, Heartbound partners -
//         and not in the player's own home; no affair), sexual_assault (SexLab: the player is not a
//         victim but there are victims). The player as a victim never counts against the player.
//  The betrayed spouse, if among the witnesses, gets LGD_SpouseBetrayed (LGD_Main: relationship rank to rival).
//
// Heartbound (optional, agreed with the Heartbound session 2026-12-17; Heartbound's native/src/Legende.cpp):
//  * "HB_StageChanged": sender = NPC, numArg = new stage 0..6, strArg = old stage. 6 = marriage, falling from >= 4 below 4 =
//    divorce_or_breakup. Not sent for the state of a freshly loaded save.
//  * "HB_Infidelity": sender = betrayed partner (stage >= 4), strArg = hex FormID of the other person, numArg 1 = seen.
//    Seen -> affair_discovered, unseen -> infidelity (secret). Sent for kisses, hugs and OStim; not for partners who share.
//  * HB_Core.AddJealousy(Actor, float): Heartbound detects jealousy for OStim itself, so Legende calls it only for SexLab
//    scenes, for witnesses who are Heartbound partners (stage >= 3, from Legende_SetPersonal). Vanilla spouses without a
//    Heartbound relation still get LGD_SpouseBetrayed.
//  Legende and Heartbound can report the same scene: each act counts at most once per 30 seconds.
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <format>

namespace LGD::Intimacy
{
	using namespace Legende;
	namespace
	{
		constexpr RE::FormID kSpouseAssoc = 0x0142CA, kPlayerMarriedFaction = 0x0C6472, kMarriageFIN = 0x021382;

		bool IsPerson(RE::Actor* a)
		{
			auto base = a ? a->GetActorBase() : nullptr;
			return base && !a->IsChild() && base->HasApplicableKeywordString("ActorTypeNPC");
		}

		struct SpouseInfo { bool married = false; RE::Actor* nearby = nullptr; };
		SpouseInfo SpouseOf(RE::Actor* a)  // the partner's own spouse (Skyrim relationship records), not the player
		{
			auto base = a ? a->GetActorBase() : nullptr;
			if (!base || !base->relationships) return {};
			for (auto r : *base->relationships) {
				if (!r || !r->assocType || r->assocType->GetFormID() != kSpouseAssoc) continue;
				auto other = r->npc1 == base ? r->npc2 : r->npc1;
				if (!other) continue;
				// find the loaded reference of that NPC near the player (needed only for witness checks)
				RE::Actor* found = nullptr;
				if (auto pl = RE::ProcessLists::GetSingleton())
					pl->ForEachHighActor([&](RE::Actor* x) {
						if (x && x->GetActorBase() == other) { found = x; return RE::BSContainer::ForEachResult::kStop; }
						return RE::BSContainer::ForEachResult::kContinue;
					});
				return { true, found };  // found = loaded spouse near the player, or none
			}
			return {};
		}

		// 1.2.2 (Nexus 25.12., "-4 infidelity after a scene with my one partner"): "married" was "RelationshipMarriageFIN is
		// running", and anyone outside PlayerMarriedFaction counted as cheating. The quest keeps running when the spouse is
		// dead or gone, and marriage mods do not always use that faction. Now: the spouse is the living actor in the quest's
		// alias 0 (LoveInterest, read from Skyrim.esm); no spouse there = not married.
		RE::Actor* PlayersSpouse()
		{
			auto q = RE::TESForm::LookupByID<RE::TESQuest>(kMarriageFIN);
			if (!q || !q->IsRunning()) return nullptr;
			for (auto al : q->aliases)
				if (al && al->aliasID == 0 && al->GetVMTypeID() == RE::BGSRefAlias::VMTYPEID)
					if (auto a = static_cast<RE::BGSRefAlias*>(al)->GetActorReference(); a && !a->IsDead()) return a;
			return nullptr;
		}

		// 1.2.2: your own home is not "public" (player house location, or an interior cell the player owns)
		bool PrivatePlace(RE::PlayerCharacter* pc)
		{
			if (auto loc = pc->GetCurrentLocation(); loc && loc->HasKeywordString("LocTypePlayerHouse")) return true;
			auto cell = pc->GetParentCell();
			if (!cell || !cell->IsInteriorCell()) return false;
			auto o = cell->GetOwner();
			return o && (o == pc->GetActorBase() || o->GetFormID() == 0x000DB1 /*PlayerFaction*/);
		}

		bool IsPlayersSpouse(RE::Actor* a)
		{
			auto f = RE::TESForm::LookupByID<RE::TESFaction>(kPlayerMarriedFaction);
			return f && a && a->IsInFaction(f);
		}

		bool g_heartbound = false;

		int HbStage(RE::FormID id)  // Lock() held; -1 = no Heartbound relation
		{
			auto& pc = PersonalCache();
			auto it = pc.find(id);
			return it == pc.end() ? -1 : it->second.stage;
		}

		bool Once(const std::string& act)  // Lock() held: the same act from Legende and Heartbound counts once
		{
			static std::unordered_map<std::string, std::chrono::steady_clock::time_point> last;
			const auto now = std::chrono::steady_clock::now();
			auto it = last.find(act);
			if (it != last.end() && now - it->second < std::chrono::seconds(30)) return false;
			last[act] = now;
			return true;
		}

		void AddJealousy(RE::Actor* partner, float amount)  // HB_Core.AddJealousy, game thread
		{
			auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			if (!vm || !partner) return;
			RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
			auto args = RE::MakeFunctionArguments(std::move(partner), std::move(amount));
			vm->DispatchStaticCall(RE::BSFixedString("HB_Core"), RE::BSFixedString("AddJealousy"), args, cb);
			delete args;  // the VM copies the arguments onto the new stack
		}

		// 1.2.3 (Nexus 26.12., "guards keep laughing at me for simply talking to women" with OStim Romance): every OStim
		// thread counted as a love scene, also a kiss or a hug. Now an OStim scene counts only if it was sexual. OStim has no
		// flag for that in "ostim_thread_end", so we watch the thread (data/SKSE/Plugins/OStim/action tags/sexual.json):
		//  * while an action tagged "sexual" runs, OStim puts its actors in OStimSexualMateFaction (OStim.esp 0xF8D);
		//  * OStatSexualMateFaction (0xF8E) is raised once per scene for everyone who took part in a sexual action;
		//  * an orgasm ("ostim_actor_orgasm") counts too.
		// Being naked alone does not: many players walk around naked, and a kiss stays a kiss (game test 26.12.).
		// Kissing, hugging, cuddling, holding hands are tagged "romantic"/"sensual"/"holding", not "sexual".
		// Without those factions (an old OStim) every scene counts as before.
		struct OThread { int rankAtStart = -2; bool sexual = false; const char* why = "-"; };
		std::unordered_map<int, OThread> g_othreads;  // game thread only (all access from AddTask)

		RE::TESFaction* OStimFaction(RE::FormID id)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESFaction>(id, "OStim.esp") : nullptr;
		}

		int SexStatRank(RE::PlayerCharacter* pc)
		{
			auto f = OStimFaction(0xF8E);
			return f && pc->IsInFaction(f) ? pc->GetFactionRank(f, true) : -2;
		}

		const char* SexualNow(RE::PlayerCharacter* pc)  // nullptr = not sexual right now
		{
			if (auto f = OStimFaction(0xF8D); f && pc->IsInFaction(f)) return "sexual action";
			return nullptr;
		}

		void OStimWatch(int thread, bool start, const std::string& scene = {})
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			auto [it, fresh] = g_othreads.try_emplace(thread);
			if (start || fresh) it->second.rankAtStart = SexStatRank(pc);
			auto f = OStimFaction(0xF8D);
			spdlog::debug("intimacy (OStim): thread {} {} {}: sexual faction {}, stat {}, body armor {}", thread, start ? "start" : "update", scene,
				f && pc->IsInFaction(f), SexStatRank(pc), pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) != nullptr);
			if (!it->second.sexual)
				if (auto why = SexualNow(pc)) { it->second.sexual = true; it->second.why = why; }
		}

		// true = count the scene. Called at "ostim_thread_end" before Scene().
		bool OStimWasSexual(int thread)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return true;
			if (!OStimFaction(0xF8D) || !OStimFaction(0xF8E)) return true;  // OStim without these factions: old behaviour
			auto it = g_othreads.find(thread);
			const OThread t = it == g_othreads.end() ? OThread{} : it->second;
			if (it != g_othreads.end()) g_othreads.erase(it);
			const int rank = SexStatRank(pc);
			const bool raised = rank > t.rankAtStart;
			spdlog::info("intimacy (OStim): thread {} sexual during scene {} ({}), stat {}->{}", thread, t.sexual, t.why, t.rankAtStart, rank);
			return t.sexual || raised;
		}

		void Mark(Core& c, const std::string& marker, const std::string& counter)
		{
			if (c.Stat(marker)) return;
			c.state.stats[marker] = 1;
			c.AddStat(counter, Now());
		}

		// game thread, Lock() not held
		void Scene(std::vector<RE::Actor*> actors, std::vector<RE::Actor*> victims, const char* source)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || std::find(actors.begin(), actors.end(), pc) == actors.end()) return;
			if (std::find(victims.begin(), victims.end(), pc) != victims.end()) {
				spdlog::info("intimacy ({}): player was the victim, not counted", source);
				return;
			}
			std::vector<RE::Actor*> partners;
			for (auto a : actors)
				if (a && a != pc && IsPerson(a)) partners.push_back(a);
			if (partners.empty()) { spdlog::info("intimacy ({}): no partner among {} actor(s), not counted", source, actors.size()); return; }

			// witnesses: anyone who detects the player, without the people in the scene
			auto wit = Witnesses(pc, 1500.0f);
			std::erase_if(wit, [&](std::uint32_t id) {
				return std::any_of(actors.begin(), actors.end(), [id](RE::Actor* a) { return a && a->GetFormID() == id; });
			});

			const Hold h = HoldOfRef(pc);
			RE::Actor* spouse = PlayersSpouse();
			const bool married = spouse != nullptr;
			const bool privatePlace = PrivatePlace(pc);
			bool affair = false, cheated = false, withSpouse = false;
			std::vector<RE::Actor*> betrayed, jealous;
			const bool sexlab = std::string_view(source) == "SexLab";
			std::scoped_lock l(Lock());
			auto& c = Engine();
			c.AddStat("intim_scenes", Now());
			for (auto p : partners) {
				auto base = p->GetActorBase();
				Mark(c, std::format("intim_partner:{:08X}", p->GetFormID()), "intim_partners");
				if (base->GetSex() == RE::SEX::kFemale) Mark(c, std::format("intim_female:{:08X}", p->GetFormID()), "intim_female");
				else Mark(c, std::format("intim_male:{:08X}", p->GetFormID()), "intim_male");
				if (auto race = p->GetRace(); race && race->GetFullName() && *race->GetFullName())
					Mark(c, std::string("intim_race:") + race->GetFullName(), "intim_races");
				if (p == spouse || IsPlayersSpouse(p)) { withSpouse = true; continue; }
				if (married) cheated = true;
				if (auto sp = SpouseOf(p); sp.married) {
					affair = true;
					if (sp.nearby && sp.nearby != pc && std::find(wit.begin(), wit.end(), sp.nearby->GetFormID()) != wit.end())
						betrayed.push_back(sp.nearby);
				}
			}
			// Heartbound partners: for OStim Heartbound reports itself (HB_Infidelity), for SexLab Legende does it
			bool hbSeen = false;
			if (sexlab && g_heartbound && Integr::On("Heartbound"))
				for (auto& [id, p] : PersonalCache()) {
					if (p.stage < 3 || std::any_of(actors.begin(), actors.end(), [id](RE::Actor* a) { return a && a->GetFormID() == id; })) continue;
					const bool saw = std::find(wit.begin(), wit.end(), id) != wit.end();
					if (p.stage >= 4) { cheated = true; hbSeen |= saw; }
					if (saw)
						if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) jealous.push_back(a);
				}
			std::erase_if(betrayed, [](RE::Actor* a) { return HbStage(a->GetFormID()) >= 3; });  // Heartbound handles them
			if (withSpouse) c.AddStat("intim_spouse", Now());
			if (affair) {
				c.AddStat("intim_affairs", Now());
				c.RecordAct("affair_married", Now(), h, wit);
				if (!wit.empty()) { c.AddStat("affairs_known", Now()); if (Once("affair_discovered")) c.RecordAct("affair_discovered", Now(), h, wit); }
			}
			if (hbSeen && Once("affair_discovered")) { c.AddStat("affairs_known", Now()); c.RecordAct("affair_discovered", Now(), h, wit); }
			if (cheated && Once("infidelity")) { c.AddStat("intim_infidelity", Now()); c.RecordAct("infidelity", Now(), h, wit); }
			// 1.2.2: "public" means strangers saw it - not your followers, your spouse or Heartbound partners, and nobody in your
			// own home (the witnesses above still count for affairs and jealousy)
			auto pub = wit;
			if (privatePlace) pub.clear();
			std::erase_if(pub, [&](std::uint32_t id) {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				return !a || a == spouse || a->IsPlayerTeammate() || IsPlayersSpouse(a) || HbStage(id) >= 3;
			});
			if (!pub.empty()) {
				c.AddStat("intim_public", Now());
				if (!affair) c.RecordAct("public_indecency", Now(), h, pub);
			}
			if (!victims.empty()) { c.AddStat("intim_assault", Now()); c.RecordAct("sexual_assault", Now(), h, wit); }
			c.state.stats["faithful_spouse"] = (married && c.Stat("intim_spouse") >= 10 && c.Stat("intim_infidelity") == 0) ? 1 : 0;
			for (auto sp : betrayed) SendEvent("LGD_SpouseBetrayed", 0, sp);
			for (auto a : jealous) SKSE::GetTaskInterface()->AddTask([a] { AddJealousy(a, 25.0f); });
			spdlog::info("intimacy ({}): {} partner(s), affair {}, infidelity {} (spouse {:08X}), witnesses {}, public {}{}, victims {}", source,
				partners.size(), affair, cheated, spouse ? spouse->GetFormID() : 0u, wit.size(), pub.size(), privatePlace ? " (own home)" : "",
				victims.size());
		}

		RE::Actor* FromJson(const nlohmann::json& a)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh || !a.is_object()) return nullptr;
			const auto mod = a.value("mod", std::string{});
			const auto id = static_cast<RE::FormID>(std::stoul(a.value("formid", std::string("0")), nullptr, 16));
			// 1.2.3: references created in game (FF......) have no plugin; OStim may still name one
			// (OStim writes them as {"formid":"643d","mod":""}: the low bits without the FF)
			RE::TESForm* f = nullptr;
			if (mod.empty()) {
				if (id < 0x01000000) f = RE::TESForm::LookupByID(id | 0xFF000000);
				if (!f || !f->As<RE::Actor>()) f = RE::TESForm::LookupByID(id);
			}
			else f = (id >> 24) == 0xFF ? RE::TESForm::LookupByID(id) : dh->LookupForm(id, mod);
			if (!f) spdlog::info("intimacy (OStim): actor not found: {}", a.dump());
			return f ? f->As<RE::Actor>() : nullptr;
		}

		std::vector<RE::Actor*> ActorArray(RE::BSScript::Object* obj, const char* var)
		{
			std::vector<RE::Actor*> out;
			auto v = obj ? obj->GetVariable(var) : nullptr;
			if (!v || !v->IsArray()) return out;
			auto arr = v->GetArray();
			if (!arr) return out;
			for (std::uint32_t i = 0; i < arr->size(); ++i)
				if (auto a = RE::BSScript::UnpackValue<RE::Actor*>(&(*arr)[i])) out.push_back(a);
			return out;
		}

		void SexLabEnd(RE::TESQuest* thread)
		{
			auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			auto policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
			if (!policy || !thread) return;
			const auto handle = policy->GetHandleForObject(static_cast<RE::VMTypeID>(RE::FormType::Quest), thread);
			RE::BSTSmartPointer<RE::BSScript::Object> obj;
			if (!vm->FindBoundObject(handle, "sslThreadController", obj) || !obj)
				if (!vm->FindBoundObject(handle, "sslThreadModel", obj) || !obj) return;
			Scene(ActorArray(obj.get(), "::Positions_var"), ActorArray(obj.get(), "::Victims_var"), "SexLab");
		}

		// game thread
		void StageChanged(RE::Actor* npc, int from, int to)
		{
			if (!npc || from == to) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			const auto wit = Witnesses(pc);
			const Hold h = HoldOfRef(pc);
			std::scoped_lock l(Lock());
			if (auto it = PersonalCache().find(npc->GetFormID()); it != PersonalCache().end()) it->second.stage = to;
			const char* act = to == 6 && from < 6 ? "marriage" : (from >= 4 && to < 4 ? "divorce_or_breakup" : nullptr);
			if (!act) return;
			Engine().SetAbout(Engine().RecordAct(act, Now(), h, wit), npc->GetFormID());
			spdlog::info("heartbound: {:08X} stage {} -> {}: {}", npc->GetFormID(), from, to, act);
		}

		// Heartbound 1.1 friendships: best friend vouches for you, friends tell good things, an ended friendship is a small stain
		void FriendChanged(RE::Actor* npc, const std::string& what, int level)
		{
			if (!npc) return;
			// "ended" carries the former level: a close or best friendship (2..3) that ends is a broken heart (agreed with Heartbound 23.12.:
			// Legende records it, Heartbound does not send heart_broken for it)
			const char* act = what == "best" ? "best_friend" : (what == "good" || what == "close") ? "friend_praise" :
				what == "ended" ? (level >= 2 ? "heart_broken" : "friendship_ended") : nullptr;
			if (!act) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto wit = Witnesses(pc);
			if (std::find(wit.begin(), wit.end(), npc->GetFormID()) == wit.end()) wit.push_back(npc->GetFormID());
			// the friend is the one who talks: the story starts in the friend's hold
			const Hold h = HoldOfRef(npc) != Hold::None ? HoldOfRef(npc) : HoldOfRef(pc);
			std::scoped_lock l(Lock());
			Engine().SetAbout(Engine().RecordAct(act, Now(), h, wit), npc->GetFormID());
			spdlog::info("heartbound: friend {:08X} {} (level {}): {}", npc->GetFormID(), what, level, act);
		}

		void Infidelity(RE::Actor* partner, RE::FormID other, bool seen)
		{
			if (!partner) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto wit = Witnesses(pc, 1500.0f);
			if (seen && std::find(wit.begin(), wit.end(), partner->GetFormID()) == wit.end()) wit.push_back(partner->GetFormID());
			std::erase(wit, other);
			const Hold h = HoldOfRef(pc);
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const char* act = seen ? "affair_discovered" : "infidelity";
			if (seen) c.AddStat("affairs_known", Now());
			c.AddStat("intim_infidelity", Now());
			c.state.stats["faithful_spouse"] = 0;
			if (Once(act)) c.SetAbout(c.RecordAct(act, Now(), h, seen ? wit : std::vector<std::uint32_t>{}), partner->GetFormID());
			spdlog::info("heartbound: infidelity, partner {:08X}, with {:08X}, seen {}", partner->GetFormID(), other, seen);
		}

		struct Sink : RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* ev, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (!ev) return RE::BSEventNotifyControl::kContinue;
				const std::string_view name = ev->eventName.c_str() ? ev->eventName.c_str() : "";
				if (name == "ostim_thread_end") {
					if (!Integr::On("OStim")) return RE::BSEventNotifyControl::kContinue;
					auto j = nlohmann::json::parse(ev->strArg.c_str() ? ev->strArg.c_str() : "", nullptr, false);
					if (j.is_discarded() || !j.contains("actors")) return RE::BSEventNotifyControl::kContinue;
					auto list = j["actors"];
					const int thread = static_cast<int>(ev->numArg);
					SKSE::GetTaskInterface()->AddTask([list, thread] {
						std::vector<RE::Actor*> actors;
						for (auto& a : list) if (auto x = FromJson(a)) actors.push_back(x);
						auto pc = RE::PlayerCharacter::GetSingleton();
						if (pc && std::find(actors.begin(), actors.end(), pc) != actors.end() && !OStimWasSexual(thread)) {
							spdlog::info("intimacy (OStim): no sexual action (kiss, hug, dance), not counted");
							return;
						}
						Scene(actors, {}, "OStim");
					});
				} else if (name == "ostim_thread_start" || name == "ostim_thread_scenechanged" || name == "ostim_thread_speedchanged") {
					if (!Integr::On("OStim")) return RE::BSEventNotifyControl::kContinue;
					const int thread = static_cast<int>(ev->numArg);
					const bool start = name == "ostim_thread_start";
					std::string scene = name == "ostim_thread_scenechanged" && ev->strArg.c_str() ? ev->strArg.c_str() : "";
					SKSE::GetTaskInterface()->AddTask([thread, start, scene] { OStimWatch(thread, start, scene); });
				} else if (name == "ostim_actor_orgasm") {
					if (!Integr::On("OStim")) return RE::BSEventNotifyControl::kContinue;
					const int thread = static_cast<int>(ev->numArg);
					SKSE::GetTaskInterface()->AddTask([thread] { OStimWatch(thread, false); g_othreads[thread].sexual = true; g_othreads[thread].why = "climax"; });
				} else if (name == "HB_StageChanged") {
					if (!Integr::On("Heartbound")) return RE::BSEventNotifyControl::kContinue;
					auto a = ev->sender ? ev->sender->As<RE::Actor>() : nullptr;
					const int to = static_cast<int>(ev->numArg), from = std::atoi(ev->strArg.c_str() ? ev->strArg.c_str() : "0");
					if (a) SKSE::GetTaskInterface()->AddTask([a, from, to] { StageChanged(a, from, to); });
				} else if (name == "HB_FriendChanged") {
					if (!Integr::On("Heartbound")) return RE::BSEventNotifyControl::kContinue;
					auto a = ev->sender ? ev->sender->As<RE::Actor>() : nullptr;
					std::string what = ev->strArg.c_str() ? ev->strArg.c_str() : "";
					const int level = static_cast<int>(ev->numArg);
					if (a) SKSE::GetTaskInterface()->AddTask([a, what, level] { FriendChanged(a, what, level); });
				} else if (name == "HB_Infidelity") {
					if (!Integr::On("Heartbound")) return RE::BSEventNotifyControl::kContinue;
					auto a = ev->sender ? ev->sender->As<RE::Actor>() : nullptr;
					const auto other = static_cast<RE::FormID>(std::strtoul(ev->strArg.c_str() ? ev->strArg.c_str() : "0", nullptr, 16));
					const bool seen = ev->numArg > 0.5f;
					if (a) SKSE::GetTaskInterface()->AddTask([a, other, seen] { Infidelity(a, other, seen); });
				} else if (name == "AnimationEnd") {
					if (!Integr::On("SexLab")) return RE::BSEventNotifyControl::kContinue;
					auto q = ev->sender ? ev->sender->As<RE::TESQuest>() : nullptr;
					if (!q) return RE::BSEventNotifyControl::kContinue;
					SKSE::GetTaskInterface()->AddTask([q] { SexLabEnd(q); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_sink;
	}

	void Init()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		const bool ostim = PluginLoaded(dh, "OStim.esp"), sexlab = PluginLoaded(dh, "SexLab.esm");
		g_heartbound = PluginLoaded(dh, "Herzensband.esp");
		if (!ostim && !sexlab && !g_heartbound) { spdlog::info("intimacy: no OStim, SexLab or Heartbound installed"); return; }
		if (auto src = SKSE::GetModCallbackEventSource()) src->AddEventSink(&g_sink);
		spdlog::info("intimacy: listening (OStim {}, SexLab {}, Heartbound {})", ostim, sexlab, g_heartbound);
	}
}
