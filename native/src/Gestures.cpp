// Legende - gestures, facial expressions and small "passing" reactions (data/gestures.json).
// The events are Skyrim.esm IDLE animation events: Open/Dynamic Animation Replacer mods that replace those idles
// show their own animation automatically. Everything here runs on the main thread (inside the ticker task, or an
// SKSE task for the test calls), never during a loading screen (Animate).
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <random>

namespace LGD::Gestures
{
	using namespace Legende;
	namespace
	{
		struct Item
		{
			std::string ev, who, needsFile;
			bool        loop = false, offset = false;
			int         times = 1;    // short gestures (wave, bow: ~1-2 s) are played again so they can be seen
			float       gap = 2.2f;   // seconds between the plays
			float       holdFor = 0;   // loop poses: seconds to hold, then get up and go on with 'repeat' (0 = until the end)
			float       len = 4.0f;   // how long the animation runs (seconds): the next gesture of a reaction follows after it
		};
		struct Set
		{
			std::vector<Item> start, repeat, stop;
			float             every = 0, reach = 1200, exprStrength = 0;
			// a reaction is a little scene, not one gesture (User 21.12.: "reagieren bedeutet nicht Hallo und dann sind sie weg"):
			// it lasts at least 'hold' seconds and up to 'max' while the player stays within 'near'; between two gestures only
			// a short 'pause' (like the crowd at the vanilla parade, CS_ParadeScript: applause again and again)
			float             hold = 30, maxSec = 90, pause = 1.5f;
			int               expr = -1;
			bool              lookAt = true, approach = false;  // approach: start gesture once the NPC came close
		};
		struct Running
		{
			Behavior b = Behavior::None;
			double   lastGesture = 0;  // real seconds
			double   started = 0, busyUntil = 0, lastNear = 0, loopUntil = 0;
			bool     loop = false, offset = false, pending = false;
			const Item* refused = nullptr;  // last gesture the graph refused: pick another one next time
		};

		std::array<Set, static_cast<std::size_t>(Behavior::Count)> g_sets;
		std::unordered_map<std::string, std::vector<Item>>         g_passing;  // judgement level name -> gestures
		std::unordered_map<std::string, std::vector<Item>>         g_seated;   // positive / negative / fear -> chair gestures
		float  g_passNear = 450, g_passEvery = 120, g_passChance = 0.35f;
		std::unordered_map<RE::FormID, Running> g_running;
		std::unordered_map<RE::FormID, double>  g_lastPassing;
		std::atomic<std::uint32_t>              g_gen{ 0 };  // raised by Clear (save loaded / reverted): delayed work from before is dropped

		// every animation event goes through here: never while a loading screen is up (the behavior graphs are being built
		// then, Havok updates them on its own threads) and only on an actor whose 3D is there
		// after a save is loaded (or a new game) no gestures until the player is in another cell than the one the game was
		// loaded into: walking through a door is a calmer moment than the first seconds after loading straight into a cell
		bool          g_armed = true;
		RE::FormID    g_loadCell = 0;
		bool Armed()
		{
			if (g_armed) return true;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto cell = pc ? pc->GetParentCell() : nullptr;
			if (!cell) return false;
			if (!g_loadCell || cell->GetFormID() == g_loadCell) return false;  // NoteLoadCell has not run yet / still there
			g_armed = true;
			spdlog::info("gestures on again (cell changed since loading)");
			return true;
		}

		bool Animate(RE::Actor* a, const char* ev)
		{
			auto ui = RE::UI::GetSingleton();
			if (!a || !ui || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || !a->Is3DLoaded() || a->IsDisabled() || !Armed()) return false;
			return a->NotifyAnimationGraph(RE::BSFixedString(ev));
		}
		std::mt19937                            g_rng{ std::random_device{}() };

		double Seconds()
		{
			using namespace std::chrono;
			return duration<double>(steady_clock::now().time_since_epoch()).count();
		}

		int ExprIndex(const std::string& e)
		{
			// BSFaceGenAnimationData expression slots (same numbers as Papyrus SetExpressionOverride / console mfg)
			static const std::pair<const char*, int> k[] = { { "anger", 0 }, { "fear", 1 }, { "happy", 2 }, { "sad", 3 },
				{ "surprise", 4 }, { "puzzled", 5 }, { "disgust", 6 } };
			for (auto& [n, i] : k)
				if (e == n) return i;
			return -1;
		}

		std::vector<Item> ReadItems(const nlohmann::json& a, const std::filesystem::path& data)
		{
			std::vector<Item> out;
			if (!a.is_array()) return out;
			for (auto& j : a) {
				Item it;
				it.ev = j.value("ev", "");
				it.who = j.value("who", "any");
				it.needsFile = j.value("needsFile", "");
				it.loop = j.value("loop", false);
				it.offset = j.value("offset", false);
				it.times = std::clamp(j.value("times", 1), 1, 5);
				it.gap = std::clamp(j.value("gap", 2.2f), 0.5f, 10.0f);
				it.len = std::clamp(j.value("len", 4.0f), 0.5f, 30.0f);
				it.holdFor = std::clamp(j.value("holdFor", 0.0f), 0.0f, 120.0f);
				if (it.ev.empty()) continue;
				if (!it.needsFile.empty() && !std::filesystem::exists(data / it.needsFile)) {
					spdlog::info("gesture {} skipped: {} not installed", it.ev, it.needsFile);
					continue;
				}
				out.push_back(std::move(it));
			}
			return out;
		}

		bool Fits(const Item& it, RE::Actor* a, const Listener& l)
		{
			const auto& w = it.who;
			if (w.empty() || w == "any") return true;
			const bool female = a->GetActorBase() && a->GetActorBase()->IsFemale();
			if (w == "male") return !female;
			if (w == "female") return female;
			if (w == "guard") return l.role == Role::Guard;
			if (w == "priest") return l.role == Role::Priest;
			if (w == "noble") return l.role == Role::Courtier || l.role == Role::Jarl;
			if (w == "child") return l.isChild;
			if (w == "adult") return !l.isChild;
			if (w == "bold") return l.boldness >= 0.5f;
			if (w == "timid") return l.boldness < 0.5f;
			return true;
		}

		const Item* Pick(const std::vector<Item>& v, RE::Actor* a, const Listener& l, const Item* avoid = nullptr)
		{
			std::vector<const Item*> ok;
			for (auto& it : v)
				if (Fits(it, a, l)) ok.push_back(&it);
			if (avoid && ok.size() > 1) std::erase(ok, avoid);
			if (ok.empty()) return nullptr;
			return ok[std::uniform_int_distribution<std::size_t>(0, ok.size() - 1)(g_rng)];
		}

		bool CanGesture(RE::Actor* a)
		{
			if (!a || a->IsDead() || !a->Is3DLoaded() || a->IsInCombat()) return false;
			if (a->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return false;  // sitting, sleeping, at furniture
			if (a->IsOnMount() || a->IsInKillMove()) return false;
			if (HeldInPlace(a)) return false;  // 1.2.3: in an OStim scene, held by Heartbound or another mod
			if (IsHerald(a)) return false;  // 1.3.0: the herald only cries the news
			return true;
		}

		// IDLE record by editor id (TESIdleForm keeps its editor id; built once from the data handler)
		RE::TESIdleForm* IdleForm(const std::string& ev)
		{
			static std::unordered_map<std::string, RE::TESIdleForm*> cache;
			static bool                                              built = false;
			if (!built) {
				built = true;
				// IDLE records are not in TESDataHandler's form arrays (21.12.: 0 found there): walk the global form map
				auto [forms, lock] = RE::TESForm::GetAllForms();
				RE::BSReadLockGuard guard{ lock.get() };
				if (forms)
					for (auto& [id, form] : *forms) {
						auto idle = form ? form->As<RE::TESIdleForm>() : nullptr;
						if (!idle) continue;
						if (auto e = idle->GetFormEditorID(); e && *e) cache.emplace(e, idle);
						if (!idle->animEventName.empty()) cache.emplace(idle->animEventName.c_str(), idle);  // editor id wins
					}
				spdlog::info("gestures: {} idle records indexed", cache.size());
			}
			auto f = cache.find(ev);
			return f == cache.end() ? nullptr : f->second;
		}

		// Sichttest 21.12.: a bare animation event (NotifyAnimationGraph) is "accepted" for IdleWave / IdleSilentBow, but an NPC
		// that runs a package (approach, sandbox, walking up) drops it at once - nothing visible. PlayIdle goes through the AI
		// process like the game's own idles, so the package waits until the idle is done. Same IDLE record, so OAR/DAR
		// replacers still apply. Bare event only when there is no IDLE record (FNIS/OpenAnimation events).
		bool PlayIdleOrEvent(RE::Actor* a, const std::string& ev, const char*& how)
		{
			auto ui = RE::UI::GetSingleton();
			if (!a || !ui || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || !a->Is3DLoaded() || a->IsDisabled() || !Armed()) return false;
			if (auto idle = IdleForm(ev)) {
				if (auto proc = a->GetActorRuntimeData().currentProcess; proc && proc->PlayIdle(a, idle, nullptr)) {
					how = "idle";
					return true;
				}
			}
			// PlayIdle refuses some (21.12.: IdleKneelingEnter, IdlePray, IdleCowerEnter, IdleSilentBow) - the bare event
			// played kneeling visibly, so fall back to it
			how = "event";
			return a->NotifyAnimationGraph(RE::BSFixedString(ev));
		}

		// plays a short gesture once more after 'gap' seconds, 'left' times; dropped when a save was loaded meanwhile,
		// or when the NPC is busy now (combat, furniture, walking)
		void TurnToPlayer(RE::Actor* a);
		void PlayAgain(RE::ActorHandle h, std::string ev, int left, float gap)
		{
			const std::uint32_t gen = g_gen.load();
			std::thread([h, ev = std::move(ev), left, gap, gen] {
				std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(gap * 1000)));
				if (gen != g_gen.load()) return;
				SKSE::GetTaskInterface()->AddTask([h, ev, left, gap, gen] {
					if (gen != g_gen.load()) return;
					auto p = h.get();
					auto a = p.get();
					if (!a || !CanGesture(a) || a->IsMoving()) return;
					TurnToPlayer(a);  // the package may have turned them away meanwhile (in-game 23.12.: applause with the back to you)
					const char* how = "";
					const bool  ok = PlayIdleOrEvent(a, ev, how);
					spdlog::info("gesture {} -> {} again ({}, {})", a->GetDisplayFullName(), ev, ok ? "ok" : "not accepted", how);
					if (ok && left > 1) PlayAgain(h, ev, left - 1, gap);
				});
			}).detach();
		}

		// turn to the player before a gesture: the animation plays in the direction the NPC faces, and someone praying or
		// kneeling with the back to you (User 21.12.: "vom Spieler weggedreht") is no reaction to you. Only standing NPCs,
		// only when more than 35 degrees off; the start of the pose hides the turn
		void TurnToPlayer(RE::Actor* a)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !a || a->IsMoving() || a->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return;
			const auto d = pc->GetPosition() - a->GetPosition();
			if (d.x * d.x + d.y * d.y < 1.0f) return;
			float want = std::atan2(d.x, d.y);  // Skyrim: 0 = north (+y), clockwise
			float diff = want - a->data.angle.z;
			while (diff > RE::NI_PI) diff -= RE::NI_TWO_PI;
			while (diff < -RE::NI_PI) diff += RE::NI_TWO_PI;
			if (std::abs(diff) < 0.61f) return;
			if (want < 0) want += RE::NI_TWO_PI;
			a->SetHeading(want);
		}

		bool Play(RE::Actor* a, const Item& it)
		{
			TurnToPlayer(a);
			const char* how = "";
			const bool  ok = PlayIdleOrEvent(a, it.ev, how);
			spdlog::info("gesture {} -> {} ({}, {})", a->GetDisplayFullName(), it.ev, ok ? "ok" : "not accepted", how);
			if (ok && it.times > 1 && !it.loop) PlayAgain(a->GetHandle(), it.ev, it.times - 1, it.gap);
			return ok;
		}

		void Face(RE::Actor* a, const Set& s)
		{
			if (s.expr < 0) return;
			if (auto fg = a->GetFaceGenAnimationData()) {
				fg->exprOverride = false;
				fg->SetExpressionOverride(static_cast<std::uint32_t>(s.expr), std::clamp(s.exprStrength, 0.0f, 1.0f));
				fg->exprOverride = true;
			}
		}

		void ClearFace(RE::Actor* a)
		{
			if (auto fg = a->GetFaceGenAnimationData()) {
				fg->ClearExpressionOverride();
				fg->exprOverride = false;
			}
		}
	}

	void Load(const std::string& dataFolder)
	{
		const std::filesystem::path file = std::filesystem::path(dataFolder) / "gestures.json";
		std::ifstream f(file);
		auto j = nlohmann::json::parse(f, nullptr, false);
		if (j.is_discarded() || !j.contains("behaviors")) {
			spdlog::warn("gestures.json missing or broken - NPCs react without gestures");
			return;
		}
		const std::filesystem::path data = "Data";
		int n = 0;
		for (int b = 1; b < static_cast<int>(Behavior::Count); ++b) {
			const char* name = BehaviorName(static_cast<Behavior>(b));
			if (!j["behaviors"].contains(name)) continue;
			auto& s = j["behaviors"][name];
			Set set;
			set.start = ReadItems(s.value("start", nlohmann::json::array()), data);
			set.repeat = ReadItems(s.value("repeat", nlohmann::json::array()), data);
			set.stop = ReadItems(s.value("stop", nlohmann::json::array()), data);
			set.every = s.value("every", 0.0f);
			set.hold = s.value("hold", 30.0f);
			set.maxSec = std::max(set.hold, s.value("max", 90.0f));
			set.pause = s.value("pause", 1.5f);
			set.reach = s.value("near", 1200.0f);
			set.expr = ExprIndex(s.value("expr", ""));
			set.exprStrength = s.value("exprStrength", 0.0f);
			set.lookAt = s.value("lookAt", true);
			set.approach = s.value("approach", false);
			n += static_cast<int>(set.start.size() + set.repeat.size() + set.stop.size());
			g_sets[b] = std::move(set);
		}
		g_seated.clear();
		if (j.contains("seated") && j["seated"].is_object())
			for (auto& [k, v] : j["seated"].items())
				if (v.is_array()) g_seated[k] = ReadItems(v, data);
		if (j.contains("passing")) {
			auto& p = j["passing"];
			g_passNear = p.value("near", 450.0f);
			g_passEvery = p.value("every", 120.0f);
			g_passChance = p.value("chance", 0.35f);
			for (auto& [k, v] : p.items())
				if (v.is_array()) g_passing[k] = ReadItems(v, data);
		}
		spdlog::info("gestures: {} gesture entries, {} passing sets", n, g_passing.size());
	}

	namespace
	{
		const char* SeatedKey(Behavior b)
		{
			switch (b) {
			case Behavior::Fear: case Behavior::StepAside: case Behavior::Pray: case Behavior::Worry: return "fear";
			case Behavior::Whisper: case Behavior::Mock: case Behavior::Contempt: case Behavior::ThrowRotten:
			case Behavior::Suspicion: case Behavior::Hostile: case Behavior::Mob: return "negative";
			default: return "positive";
			}
		}

		void PlayStart(RE::Actor* a, Running& r, const Set& s, const Listener& l)
		{
			r.pending = false;
			// Sichttest 21.12.: in an inn most guests sit, and they got no gesture at all. Seated: chair gestures
			// (arms crossed, looking down, a nod), head tracking and face as usual
			if (a->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting && a->Is3DLoaded() && !a->IsInCombat()) {
				if (auto f = g_seated.find(SeatedKey(r.b)); f != g_seated.end())
					if (auto it = Pick(f->second, a, l)) Play(a, *it);
				return;
			}
			if (!CanGesture(a)) {
				spdlog::info("gesture {} skipped (busy: combat {}, sitting/furniture {}, 3D {}, held in place {})", a->GetDisplayFullName(), a->IsInCombat(),
					a->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal, a->Is3DLoaded(), HeldInPlace(a));
				return;
			}
			if (auto it = Pick(s.start, a, l); it && Play(a, *it)) {
				r.loop = it->loop;
				r.offset = it->offset;
				r.busyUntil = Seconds() + it->len;
				r.loopUntil = it->loop && it->holdFor > 0 ? Seconds() + it->holdFor : 0;
			}
		}
	}

	void Start(RE::Actor* a, Behavior b, const Listener& l, float distToPlayer, bool stay)
	{
		if (!a || b == Behavior::None) return;
		auto& r = g_running[a->GetFormID()];
		r = Running{};
		r.b = b;
		r.lastGesture = Seconds();
		r.started = r.lastNear = r.lastGesture;
		r.lastGesture = 0;  // from here: the random part of the pause after the current gesture
		const auto& s = g_sets[static_cast<std::size_t>(b)];
		Face(a, s);
		if (s.approach && !stay && distToPlayer > 400.0f) { r.pending = true; return; }  // bow / kneel / beg when they reached you
		PlayStart(a, r, s, l);
	}

	void Stop(RE::Actor* a)
	{
		if (!a) return;
		auto f = g_running.find(a->GetFormID());
		if (f == g_running.end()) return;
		const auto& s = g_sets[static_cast<std::size_t>(f->second.b)];
		if (a->Is3DLoaded() && !HeldInPlace(a)) {  // 1.2.3: never play a stop idle into another mod's animation
			if (f->second.offset) Animate(a, "OffsetStop");
			if (f->second.loop) {
				if (!s.stop.empty()) Animate(a, s.stop.front().ev.c_str());
				else Animate(a, "IdleForceDefaultState");
			}
			ClearFace(a);
		}
		g_running.erase(f);
	}

	// called for every reacting NPC each tick: repeats gestures while the player is near
	void Repeat(RE::Actor* a, const Listener& l, float distToPlayer)
	{
		auto f = g_running.find(a->GetFormID());
		if (f == g_running.end()) return;
		auto& r = f->second;
		const auto& s = g_sets[static_cast<std::size_t>(r.b)];
		const double t = Seconds();
		if (distToPlayer <= s.reach) r.lastNear = t;
		if (r.pending) {
			if (distToPlayer <= 400.0f && !a->IsMoving()) PlayStart(a, r, s, l);
			return;
		}
		if (r.loop) {  // a held pose (kneeling, praying, cowering)
			if (r.loopUntil <= 0 || t < r.loopUntil) { Face(a, s); return; }
			// held long enough: get up, then the reaction goes on with its other gestures (kneel - rise - bow - applaud)
			Animate(a, s.stop.empty() ? "IdleForceDefaultState" : s.stop.front().ev.c_str());
			spdlog::info("gesture {} gets up after {:.0f} s", a->GetDisplayFullName(), t - r.started);
			r.loop = false;
			r.loopUntil = 0;
			r.busyUntil = t + 2.0;
			r.lastGesture = 0.5;
			return;
		}
		const auto& list = s.repeat.empty() ? s.start : s.repeat;
		if (list.empty() || distToPlayer > s.reach) return;
		if (t < r.busyUntil + r.lastGesture) return;  // still in the gesture or its short pause
		if (!CanGesture(a) || a->IsMoving()) return;   // no clapping while walking after you
		if (r.offset) {  // arms still crossed: uncross first, the graph refuses an idle in the same moment
			Animate(a, "OffsetStop");
			r.offset = false;
			r.busyUntil = t + 0.8;
			r.lastGesture = 0;
			return;
		}
		if (auto it = Pick(list, a, l, r.refused)) {
			if (Play(a, *it)) {
				r.refused = nullptr;
				if (it->loop) { r.loop = true; r.offset = it->offset; r.loopUntil = it->holdFor > 0 ? t + it->holdFor : 0; }
				r.busyUntil = t + it->len;
				r.lastGesture = std::uniform_real_distribution<double>(0.2, std::max(0.3, static_cast<double>(s.pause)))(g_rng);
			} else {
				r.busyUntil = t;  // refused (mid-step, another idle): try another gesture in a second
				r.lastGesture = 1.0;
				r.refused = it;
			}
		}
		Face(a, s);  // dialogue resets the face; keep it
	}

	// the reaction has run its course: at least 'hold' seconds, then it ends once the player has been out of reach for a
	// few seconds, and at the latest after 'max' seconds
	bool Finished(RE::Actor* a)
	{
		auto f = g_running.find(a->GetFormID());
		if (f == g_running.end()) return true;
		const auto& r = f->second;
		const auto& s = g_sets[static_cast<std::size_t>(r.b)];
		const double t = Seconds(), age = t - r.started;
		if (age >= s.maxSec) return true;
		return age >= s.hold && t - r.lastNear > 6.0;
	}

	// NPCs without a running reaction: a small nod, wave or scowl as you walk by
	void Passing(RE::Actor* a, Level level, const Listener& l, float distToPlayer)
	{
		if (distToPlayer > g_passNear || g_running.contains(a->GetFormID())) return;
		auto set = g_passing.find(LevelKey(level));
		if (set == g_passing.end() || set->second.empty()) return;
		const double t = Seconds();
		auto& last = g_lastPassing[a->GetFormID()];
		if (last > 0 && t - last < g_passEvery) return;
		last = t;
		if (std::uniform_real_distribution<float>(0, 1)(g_rng) > g_passChance) return;
		if (!CanGesture(a) || a->IsRunning()) return;
		if (auto it = Pick(set->second, a, l)) {
			Play(a, *it);
			if (it->offset) {  // short arm-cross: release it again after a few seconds
				RE::ActorHandle h = a->GetHandle();
				const std::uint32_t gen = g_gen.load();
				std::thread([h, gen] {
					std::this_thread::sleep_for(std::chrono::seconds(6));
					if (gen != g_gen.load()) return;  // a save was loaded meanwhile: the handle may name a rebuilt actor
					SKSE::GetTaskInterface()->AddTask([h, gen] {
						if (gen != g_gen.load()) return;
						if (auto p = h.get()) Animate(p.get(), "OffsetStop");
					});
				}).detach();
			}
		}
	}

	const char* LevelKey(Level l)
	{
		static const char* k[] = { "Unknown", "Newcomer", "Neutral", "Disliked", "Liked", "Hated", "Admired", "Feared", "Worshipped" };
		return k[static_cast<int>(l)];
	}

	void Forget(RE::FormID id)
	{
		g_running.erase(id);
		g_lastPassing.erase(id);
	}

	void Clear()
	{
		++g_gen;
		g_armed = false;  // Clear runs when a save is loaded / the game reverted: wait for the first cell change (NoteLoadCell)
		g_loadCell = 0;
		g_running.clear();
		g_lastPassing.clear();
	}

	void NoteLoadCell()
	{
		if (g_armed || g_loadCell) return;
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto cell = pc ? pc->GetParentCell() : nullptr;
		if (!cell) return;
		g_loadCell = cell->GetFormID();
		spdlog::debug("gestures wait for a cell change (loaded in {:08X})", g_loadCell);
	}
}
