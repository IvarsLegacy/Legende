#include "Legende/Legende.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace Legende
{
	// editor ids from the game keep the case of the plugin that defined them ("skeletonRace" in Skyrim.esm): compare without case
	static bool SameId(std::string_view a, std::string_view b)
	{
		return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
			return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
	}
	static bool HasId(const std::vector<std::string>& v, std::string_view id)
	{
		return std::any_of(v.begin(), v.end(), [&](const std::string& x) { return SameId(x, id); });
	}
	std::uint64_t Mix(std::uint64_t x)
	{
		x += 0x9E3779B97F4A7C15ull;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
		return x ^ (x >> 31);
	}
	namespace
	{
		double Unit(std::uint64_t a, std::uint64_t b) { return static_cast<double>(Mix((a << 32) ^ b) >> 11) / 9007199254740992.0; }
		bool   HasTopic(const Deed& d, const char* t) { return std::find(d.news.topics.begin(), d.news.topics.end(), t) != d.news.topics.end(); }
		bool   IsViolent(const Deed& d)
		{
			static const char* v[] = { "murder", "cannibalism", "violence", "prison_break", "priest_murder", "emperor", "assassins" };
			for (auto t : v)
				if (HasTopic(d, t)) return true;
			return false;
		}
	}

	const char* LevelName(Level l)
	{
		static const char* n[] = { "Unbekannt", "Neuling", "Neutral", "Unbeliebt", "Beliebt", "Gehasst", "Bewundert", "Gefuerchtet", "Verehrt" };
		return n[static_cast<int>(l)];
	}
	const char* BehaviorName(Behavior b)
	{
		static const char* n[] = { "None", "Admire", "FanFollow", "ChildFollow", "Curious", "Whisper", "Mock", "Contempt", "ThrowRotten", "Fear", "StepAside", "Suspicion", "Hostile", "Mob", "Worry",
		                            "Bow", "Kneel", "Wave", "Salute", "Pray", "Beg", "Bless" };
		static_assert(std::size(n) == static_cast<std::size_t>(Behavior::Count));
		return n[static_cast<int>(b)];
	}

	// ======================================================================= moral
	namespace
	{
		float* AxisRef(Axes& a, const std::string& n)
		{
			if (n == "fame") return &a.fame;
			if (n == "aedric") return &a.aedric;
			if (n == "daedric") return &a.daedric;
			if (n == "law") return &a.law;
			if (n == "crime") return &a.crime;
			if (n == "dependability") return &a.dependability;
			if (n == "ambition") return &a.ambition;
			return nullptr;
		}
	}

	// Skyrim Reputation Improved sr_rqc_scr SetTotal<Axis>Score, the statistic terms: min(stat, Max) / Nom (* Mult)
	Axes Core::StatAxes() const
	{
		Axes a;
		const auto& S = data.srStats;
		for (auto& r : S.rules) {
			float v = 0;
			for (auto& [stat, w] : r.terms)
				v += w * static_cast<float>(stat.rfind("game:", 0) == 0 ? GameStat(stat.substr(5)) : Stat(stat));
			v /= r.div;
			if (r.truncate) v = std::trunc(v);
			if (v <= 0) continue;  // SR: "Displayed > 0", else 0
			if (r.cap > 0) v = std::min(v, static_cast<float>(r.cap));
			if (r.racism) v *= settings.racism;
			if (auto p = AxisRef(a, r.axis)) *p += v * r.mult / r.nom * r.sign;
		}
		for (auto& [axis, m] : S.axisMult)
			if (auto p = AxisRef(a, axis)) *p *= m;
		return a;
	}

	Axes Core::TotalAxes() const
	{
		Axes t = state.axes;
		const Axes d = StatAxes();
		t += d;
		// SR subtracts Days Jailed / Fines Paid from the crime total and clamps it at 0
		if (d.crime < 0) t.crime = std::max(t.crime, std::min(state.axes.crime, 0.0f));
		return t;
	}

	float Core::Fame() const { return std::clamp(state.fame + StatAxes().fame * kStatFamePoints * settings.fameScale, 0.0f, 1000.0f); }

	float Core::Moral() const { return std::clamp(state.ethos + TotalAxes().MoralScore() * settings.axisToMoral, -500.0f, 500.0f); }

	int Core::OverlayPhase() const
	{
		float m = Moral(), a = std::fabs(m);
		if (a < 100) return 0;
		int p = std::min(8, static_cast<int>((a - 100) / 50) + 1);
		return m < 0 ? -p : p;
	}

	bool Core::UpdateOutcast()
	{
		if (!settings.outcast) { bool was = state.outcast; state.outcast = false; return was; }
		float m = Moral();
		if (!state.outcast && m <= -400) { state.outcast = true; return true; }
		if (state.outcast && m > -350) { state.outcast = false; return true; }
		return false;
	}

	// ======================================================================= recording
	void Core::Count(const std::string& stat, double now, int add)
	{
		auto& v = state.stats[stat];
		v = static_cast<std::int32_t>(std::min<std::int64_t>(INT32_MAX, static_cast<std::int64_t>(v) + add));
		for (auto& t : data.titles) {
			if (t.kind != "nickname") continue;
			auto it = t.stats.find(stat);
			if (it != t.stats.end() && v >= it->second) state.nicknameLastTrigger[t.id] = now;
		}
	}

	// ETHOS StatisticsSystem::RegisterKill with the tables of StatisticsDefinitions.cpp. One difference: a kill counts
	// once per statistic (ETHOS counted a draugr twice when both its faction and its race matched).
	namespace
	{
		struct StatDef { int stat; const char* edid; };
		constexpr StatDef kStatFactions[] = {
			{ 2, "BanditFaction" }, { 3, "ForswornFaction" }, { 4, "VampireFaction" }, { 5, "WarlockFaction" },
			{ 6, "NecromancerFaction" }, { 9, "DraugrFaction" }, { 10, "SkeletonFaction" } };
		constexpr StatDef kStatRaces[] = {
			{ 9, "DraugrRace" }, { 9, "DraugrMagicRace" }, { 9, "DLC2HulkingDraugrRace" },
			{ 10, "SkeletonRace" }, { 10, "RigidSkeletonRace" }, { 10, "SkeletonNecroRace" }, { 10, "SkeletonNecroPriestRace" }, { 10, "DLC1BlackSkeletonRace" },
			{ 11, "DragonPriestRace" },
			{ 11, "DLC2AcolyteDragonPriestRace" },
			{ 12, "FalmerRace" }, { 12, "FalmerFrozenVampRace" },
			{ 13, "ChaurusRace" }, { 13, "ChaurusReaperRace" }, { 13, "DLC1ChaurusHunterRace" },
			{ 14, "FrostbiteSpiderRace" }, { 14, "FrostbiteSpiderRaceGiant" }, { 14, "FrostbiteSpiderRaceLarge" }, { 14, "DLC2ExpSpiderBaseRace" },
			{ 15, "TrollRace" }, { 15, "TrollFrostRace" }, { 15, "DLC1TrollFrostRaceArmored" },
			{ 16, "GiantRace" },
			{ 17, "SabreCatRace" }, { 17, "SabreCatSnowyRace" }, { 17, "DLC1SabreCatGlowRace" },
			{ 18, "IceWraithRace" },
			{ 19, "SprigganRace" }, { 19, "SprigganMatronRace" }, { 19, "SprigganEarthMotherRace" },
			{ 20, "HagravenRace" },
			{ 21, "DremoraRace" }, { 21, "DLC2DremoraRace" },
			{ 22, "AtronachFlameRace" }, { 22, "AtronachFrostRace" }, { 22, "AtronachStormRace" },
			{ 23, "DragonRace" }, { 23, "AlduinRace" }, { 23, "UndeadDragonRace" }, { 23, "DLC1UndeadDragonRace" }, { 23, "DLC2SpectralDragonRace" },
			{ 24, "WerewolfBeastRace" }, { 24, "DLC2WerebearBeastRace" },
			{ 13, "DLC2AshHopperRace" }, { 13, "DLC2AshGuardianRace" },
			{ 12, "DLC2SeekerRace" }, { 12, "DLC2LurkerRace" },
			{ 16, "DLC2NetchRace" }, { 16, "DLC2NetchCalfRace" },
			{ 25, "DLC2BoarRace" },
			{ 26, "ChickenRace" }, { 27, "DogRace" }, { 28, "FoxRace" }, { 29, "DeerRace" }, { 29, "ElkRace" },
			{ 30, "GoatRace" }, { 30, "GoatDomesticsRace" }, { 31, "CowRace" }, { 32, "HorseRace" } };
	}

	const std::vector<std::string>& EthosStatFactions()
	{
		static const std::vector<std::string> v = [] {
			std::vector<std::string> r;
			for (auto& d : kStatFactions) r.emplace_back(d.edid);
			return r;
		}();
		return v;
	}

	void Core::CountKillStats(const KillInfo& k, double now)
	{
		if (!settings.statistics) return;
		std::set<int> hit;
		bool hostileHumanoid = false, animal = false;
		if (k.isGuard) { hit.insert(7); hostileHumanoid = true; }
		for (auto& d : kStatFactions)
			if (HasId(k.factions, d.edid)) {
				hit.insert(d.stat);
				if (d.stat >= 2 && d.stat <= 7) hostileHumanoid = true;
			}
		for (auto& d : kStatRaces)
			if (HasId(k.races, d.edid)) {
				hit.insert(d.stat);
				if (d.stat >= 26) animal = true;
			}
		if (animal) hit.insert(25);
		if (k.isNPC && !k.hostileAtDeath && !hostileHumanoid) hit.insert(8);  // civilians
		Count(EthosStat(0), now);
		for (int s : hit) Count(EthosStat(s), now);
	}

	std::int32_t Core::Stat(const std::string& key) const
	{
		auto it = state.stats.find(key);
		return it == state.stats.end() ? 0 : it->second;
	}

	void Core::ResetEthosStats()
	{
		std::erase_if(state.stats, [](auto& p) { return p.first.rfind("ethos:", 0) == 0; });
	}

	// ---------------------------------------------------------------- engine statistics (SR stat terms)
	void Core::AddGameStat(const std::string& name, double now, int add)
	{
		if (disguised && !data.srStats.keptUnderCowl.contains(name)) return;  // SR Improved: the Gray Fox did it
		Count("game:" + name, now, add);
	}

	int Core::SetGameStat(const std::string& name, int value)
	{
		const std::string key = "game:" + name, base = "game_base:" + name;
		auto it = state.stats.find(key);
		const int rise = it == state.stats.end() ? 0 : std::max(0, value - it->second);
		state.stats[key] = value;
		if (!data.srStats.keptUnderCowl.contains(name)) {
			// SRTStatTracker: CowlEquipped remembers the stat, CowlUnequipped adds the difference to Unknown<stat>
			auto b = state.stats.find(base);
			if (disguised && b == state.stats.end()) state.stats[base] = value;
			else if (!disguised && b != state.stats.end()) {
				state.stats["game_hidden:" + name] += std::max(0, value - b->second);
				state.stats.erase(b);
			}
		}
		return rise;
	}

	void Core::SeedGameStat(const std::string& name, int value)
	{
		const std::string seeded = "game_seeded:" + name;
		if (state.stats.contains(seeded)) return;
		auto& v = state.stats["game:" + name];
		v = std::max(v, value);
		state.stats[seeded] = 1;
	}

	std::int32_t Core::GameStat(const std::string& name) const
	{
		std::int32_t v = Stat("game:" + name) - Stat("game_hidden:" + name);
		if (auto b = state.stats.find("game_base:" + name); b != state.stats.end()) v -= std::max(0, Stat("game:" + name) - b->second);
		return std::max(0, v);
	}

	float Core::ThalmorEnemyScore() const
	{
		const auto& S = data.srStats;
		return Stat("thalmor_killed") * S.thalmorKillMult + Stat("flag:ThalmorQuestEnemy") * S.thalmorQuestMult;
	}

	// ETHOS RewardSystem: good kills pay 1..5 gold, evil kills 50..250, guards double (tier = |moral| / 100, 1..5)
	int Core::KillReward(int kind) const
	{
		if (!settings.rewards) return 0;
		const float m = std::clamp(state.ethos, -500.0f, 500.0f);  // ETHOS_Value
		auto tier = [](float v) { return std::clamp(static_cast<int>(v / 100.0f), 1, 5); };
		switch (kind) {
		case 0: return tier(m);
		case 1: return tier(std::fabs(m)) * 50;
		case 2: return tier(std::fabs(m)) * 100;
		default: return 0;
		}
	}

	// ETHOS TheftMonitor -> AlignmentSystem::ProcessTheft: -3 per theft, however many items. Counted with or without witnesses;
	// a theft that is seen also raises the bounty, which records the "theft" act (news, law axis, value-based extra).
	std::uint32_t Core::RecordTheft(int items, double now, Hold where, const std::vector<std::uint32_t>& witnesses)
	{
		if (items <= 0) return 0;
		Count("thefts", now);
		Count("items_stolen", now, items);
		Count(EthosStat(1), now);  // TheftsCommitted
		Deed d;
		d.key = "stolen_goods";
		d.day = now;
		d.witnesses = witnesses;
		d.moral = -3.0f;
		d.news.origin = where;
		return AddDeed(std::move(d));
	}

	bool Core::CapReached(const std::string& key, double now, int cap)
	{
		if (cap <= 0) return false;
		auto& [day, n] = state.dailyCount[key];
		if (std::floor(day) != std::floor(now)) { day = now; n = 0; }
		return ++n > cap;
	}

	void Core::GainFame(const Deed& d)
	{
		float vis = data.world.visFactor[static_cast<int>(d.news.vis)];
		float gain = 0.5f * d.news.brisanz * (0.4f + 0.3f * d.news.reach) * vis + d.axes.fame * 2.0f;
		if (gain <= 0) return;
		gain *= std::max(0.05f, 1.0f - state.fame / 1200.0f);
		state.fame = std::clamp(state.fame + gain * settings.fameScale, 0.0f, 1000.0f);
	}

	int Core::UnmaskOutlaw(double now, Hold where, const std::vector<std::uint32_t>& witnesses)
	{
		int n = 0;
		for (auto it = state.stats.begin(); it != state.stats.end();) {
			if (it->first.rfind("outlaw_deed:", 0) != 0) { ++it; continue; }
			const auto id = static_cast<std::uint32_t>(std::strtoul(it->first.c_str() + 12, nullptr, 10));
			for (auto& d : state.deeds)
				if (d.id == id) {
					d.news.vis = static_cast<Vis>(std::clamp(it->second - 1, 0, 2));
					GainFame(d);
					++n;
				}
			it = state.stats.erase(it);
		}
		RecordAct("outlaw_unmasked", now, where, witnesses, static_cast<float>(n));
		return n;
	}

	std::uint32_t Core::AddDeed(Deed d)
	{
		struct Changed { Core* c; ~Changed() { if (c->onChanged) c->onChanged(); } } changed{ this };
		d.id = state.nextDeedId++;
		d.fameAtTime = Fame();
		if (d.spreadFrom == 0) d.spreadFrom = d.day;
		if (d.witnesses.size() > 24) d.witnesses.resize(24);
		if (disguised) {
			// Skyrim Reputation Improved: under the Gray Cowl SR's counters stop. The soul (ETHOS moral) still pays,
			// but reputation and fame go to the Gray Fox, and the story only reaches people as a secret.
			if (settings.moral) state.ethos = std::clamp(state.ethos + d.moral, -500.0f, 500.0f);
			if (maskedOutlaw && d.news.isNews()) {  // ShadowMask: remembered, so an unmasking can hand it back to the player
				state.stats["outlaw_deed:" + std::to_string(d.id)] = static_cast<int>(d.news.vis) + 1;
				Count("outlaw_deeds", d.day);
			} else
				Count("grayfox_deeds", d.day);
			if (d.news.isNews()) d.news.vis = Vis::Secret;
			UpdateOutcast();
			auto id = d.id;
			if (d.news.isNews()) state.deeds.push_back(std::move(d));
			return id;
		}
		if (settings.moral) {
			state.ethos = std::clamp(state.ethos + d.moral, -500.0f, 500.0f);  // ETHOS clamps the stored value
			state.axes += d.axes;
		}
		if (d.news.isNews()) GainFame(d);
		UpdateOutcast();
		auto id = d.id;
		if (d.news.isNews()) state.deeds.push_back(std::move(d));
		return id;
	}

	bool Core::EvalCond(const Condition& c, const GameQuery& q, const QuestDef& self) const
	{
		using K = Condition::Kind;
		auto plugin = c.plugin.empty() ? self.plugin : c.plugin;
		auto id = c.formId.empty() ? self.formId : c.formId;
		switch (c.kind) {
		case K::Completed: return q.questCompleted && q.questCompleted(self.plugin, self.formId);
		case K::StageDone: return q.stageDone && q.stageDone(plugin, id, c.stage);
		case K::Dead: return q.isDead && q.isDead(c.plugin, c.formId) == c.flag;
		case K::Global: {
			float v = q.global ? q.global(c.plugin, c.formId, c.name) : 0.0f, w = std::stof(c.value);
			return c.op == ">=" ? v >= w : v == w;
		}
		case K::Var: {
			auto v = q.var ? q.var(c.name) : std::string();
			if (c.op == ">=") {
				try { return std::stof(v) >= std::stof(c.value); } catch (...) { return false; }
			}
			return Lower(v) == Lower(c.value);
		}
		case K::Not: {
			for (auto& s : c.sub)
				if (!EvalCond(s, q, self)) return true;
			return false;
		}
		case K::Any: {
			for (auto& s : c.sub)
				if (EvalCond(s, q, self)) return true;
			return false;
		}
		default: return false;
		}
	}

	std::uint32_t Core::CheckQuest(const std::string& edid, const GameQuery& q, double now, Hold where)
	{
		auto* def = data.Quest(edid);
		if (!def || state.questsDone.contains(Lower(edid))) return 0;
		for (auto& b : def->branches) {
			bool ok = !b.when.empty();
			for (auto& c : b.when)
				if (!EvalCond(c, q, *def)) { ok = false; break; }
			if (!ok) continue;
			state.questsDone.insert(Lower(edid));
			Deed d;
			d.key = def->edid;
			d.day = now;
			d.news = def->news;
			if (d.news.origin == Hold::None) d.news.origin = where;
			d.axes = b.axes;
			// SR Increment<X>(n) / Decrement<X>(n) on side counters: flag "X" counts 1, "X:n" counts n (may be negative)
			for (auto& f : b.flags) {
				const auto colon = f.find(':');
				if (colon == std::string::npos) Count("flag:" + f, now);
				else Count("flag:" + f.substr(0, colon), now, std::stoi(f.substr(colon + 1)));
			}
			Count("quests", now);
			if (HasTopic(d, "daedra")) Count("daedric_quests", now);
			if (def->edid == "DLC1VQ03Vampire") state.warSide["dlc1"] = "vampire";
			if (def->edid == "DLC1VQ03Hunter") state.warSide["dlc1"] = "dawnguard";
			return AddDeed(std::move(d));
		}
		return 0;
	}

	constexpr float kGuardSelfDefenceMoral = -10.0f;  // killing a guard is never quite clean

	std::uint32_t Core::RecordKill(const KillInfo& k, double now)
	{
		Count("kills", now);
		CountKillStats(k, now);
		// SR SR_ThalmorKillCounterQST -> KillsThalmor (stops under the Gray Cowl, like all SR counters in Improved)
		if (!disguised && HasId(k.factions, "ThalmorFaction")) Count("thalmor_killed", now);
		const KillRule* rule = nullptr;
		for (auto& r : data.kills) {
			if (r.isGuard) { if (k.isGuard) { rule = &r; break; } continue; }
			if (r.isCivilian) { if (k.isNPC && !k.wasHostileBeforeCombat && !k.isGuard) { rule = &r; break; } continue; }
			auto hit = [](const std::vector<std::string>& a, const std::vector<std::string>& b) {
				for (auto& x : a)
					if (HasId(b, x)) return true;
				return false;
			};
			if (hit(r.factions, k.factions) || hit(r.races, k.races)) { rule = &r; break; }
		}
		Deed d;
		d.day = now;
		d.witnesses = k.witnesses;
		d.moral = k.iniRulePoints;
		if (rule) {
			d.key = rule->id;
			Count("kill:" + rule->id, now);
			if (rule->id == "guard") Count("guards_killed", now);
			// a guard who attacked you or a follower while you had no bounty (k.wasHostileBeforeCombat for guards, see the DLL):
			// self-defence, a small moral cost and no murder news. Only once a day: frenzy spells or picking fights through
			// a follower must not make guards free game, every further one is murder again.
			const bool selfDefence = rule->id == "guard" && k.wasHostileBeforeCombat && !CapReached("guard_selfdefence", now, 1);
			if (selfDefence) Count("guards_selfdefence", now);
			if ((rule->id == "guard" && !selfDefence) || (rule->id == "civilian" && !k.wasHostileBeforeCombat)) {
				Count("murders", now);
				if (!k.witnesses.empty()) Count("murders_witnessed", now);
			}
			if (rule->id == "dragon") Count("dragons", now);
			if (rule->id == "pet_livestock") {
				Count("livestock_killed", now);
				if (HasId(k.races, "ChickenRace")) Count("chickens", now);
			}
			if (selfDefence) {
				d.moral += kGuardSelfDefenceMoral;
			} else if (!CapReached("kill:" + rule->id, now, rule->dailyCap)) {
				d.moral += rule->moral;
				d.axes = rule->axes;
			}
			if (rule->news && settings.news && !selfDefence) {
				d.news = *rule->news;
				d.news.origin = k.where;
				if (rule->id == "dragon") {
					int n = std::max(0, state.stats["dragons"] - 1);
					d.news.brisanz = std::max(20.0f, d.news.brisanz * std::pow(0.85f, static_cast<float>(n)));
				}
				if (d.news.witnessedOnly && k.witnesses.empty()) d.news.vis = Vis::Secret;
			}
		} else {
			d.key = "kill";
		}
		if (d.moral == 0 && !d.news.isNews() && d.axes.MoralScore() == 0 && d.axes.fame == 0) return 0;
		return AddDeed(std::move(d));
	}

	// 1.3.4 (Nexus 01.01.: "-16 per raising tanks standing, a dragon gives +17"): the whole cost is one INI number
	// (default 6), a third of it at most as the daedric axis (faith), the rest as ETHOS moral
	void Core::NecromancyCost(float& moral, Axes& axes) const
	{
		const float p = std::max(0.0f, settings.necromancyPenalty);
		const float k = std::max(0.1f, settings.axisToMoral);
		axes = Axes{};
		axes.daedric = std::min(0.5f, p / 3.0f / k);
		moral = -(p - axes.daedric * k);
	}

	std::uint32_t Core::RecordAct(const std::string& actId, double now, Hold where, const std::vector<std::uint32_t>& witnesses, float amount, const Axes* axes)
	{
		auto* r = data.Act(actId);
		if (!r) return 0;
		Count("act:" + actId, now);
		if (actId == "theft" && !witnesses.empty()) Count("thefts_witnessed", now);
		if (actId == "beggar_gift") Count("beggar_gifts", now);
		if (actId == "temple_donation") Count("temple_donations_gold", now, static_cast<int>(amount));
		if (actId == "bard_song") Count("bard_songs_paid", now);
		if (actId == "shout_in_town") Count("shouts_in_town", now);
		if (actId == "drunk_in_public") Count("drunk_in_public", now);
		if (actId == "drink_given") Count("drinks_given", now);
		if (actId == "marriage") Count("married", now);
		Deed d;
		d.key = actId;
		d.day = now;
		d.witnesses = witnesses;
		if (!CapReached("act:" + actId, now, r->dailyCap)) {
			d.moral = r->moral;
			if (actId == "temple_donation") d.moral = std::min(25.0f, amount / 100.0f);
			// the -3 of the theft itself comes from RecordTheft (ETHOS); being caught only adds weight for valuable loot
			if (actId == "theft") d.moral = -std::min(12.0f, std::floor(amount / 200.0f));
			d.axes = axes ? *axes : r->axes;
			if (actId == "necromancy_seen") NecromancyCost(d.moral, d.axes);
		}
		if (r->news && settings.news) {
			d.news = *r->news;
			d.news.origin = where;
			if (d.news.witnessedOnly && witnesses.empty()) d.news.vis = Vis::Secret;
		}
		if (d.moral == 0 && !d.news.isNews() && d.axes.MoralScore() == 0 && d.axes.fame == 0) return 0;
		return AddDeed(std::move(d));
	}

	void Core::WitnessSecret(std::uint32_t deedId, std::uint32_t witness, double now)
	{
		for (auto& d : state.deeds) {
			if (d.id != deedId) continue;
			if (std::find(d.witnesses.begin(), d.witnesses.end(), witness) == d.witnesses.end() && d.witnesses.size() < 24) d.witnesses.push_back(witness);
			// three people who know a secret do not keep it: it becomes a rumor from now on
			if (d.news.vis == Vis::Secret && d.witnesses.size() >= 3 && !d.surfaced) {
				d.surfaced = true;
				d.news.vis = Vis::Rumor;
				d.spreadFrom = now;
				GainFame(d);
			}
			return;
		}
	}

	// ======================================================================= knowledge
	float Core::Coverage(const Deed& d, Hold h, double now) const
	{
		float vis = data.world.visFactor[static_cast<int>(d.news.vis)];
		if (vis <= 0 || h >= Hold::Count || d.news.origin == Hold::None) return 0;
		double t = now - d.spreadFrom;
		if (t < 0) return 0;
		float B = d.news.brisanz * (1.0f + d.fameAtTime / 1000.0f * 0.6f);
		int   tempo = B >= 70 ? 0 : B >= 35 ? 1 : 2;
		int   hops = 0;
		float strength = 1;
		if (d.news.origin != Hold::All) {
			auto o = static_cast<std::size_t>(d.news.origin);
			hops = data.world.hops[o][static_cast<std::size_t>(h)];
			int maxh = data.world.reachMaxHops[std::min<int>(d.news.reach, 4)];
			if (hops > maxh) {
				float hub = std::max(data.world.hub[o], data.world.hub[static_cast<std::size_t>(h)]);
				if (hops == maxh + 1 && B * hub >= 80) strength = 0.25f;
				else return 0;
			}
			if (d.news.reach == 0) strength *= 0.6f;  // local talk: the rest of the hold hears less
		}
		// love life and friendships: nobody cares about a nobody's heart (user, 23.12.). Below fame 80 only witnesses know,
		// up to 300 the talk grows; other holds only care from fame 250
		if (IsRelationshipDeed(d)) {
			strength *= std::clamp((d.fameAtTime - 80.0f) / 220.0f, 0.0f, 1.0f);
			if (strength <= 0 || (hops > 0 && d.fameAtTime < 250.0f)) return 0;
		}
		double arrival = hops * data.world.daysPerHop[tempo];
		if (t < arrival) return 0;
		double sat = data.world.saturation[tempo] * (1.0 + hops * 0.5);
		float cov = static_cast<float>(1.0 - std::exp(-(t - arrival) / sat));
		float penetration = std::min(1.0f, 0.25f + B / 80.0f);
		return cov * strength * penetration * vis;
	}

	bool Core::HasHeard(const Deed& d, const Listener& l, double now) const
	{
		if (std::find(d.witnesses.begin(), d.witnesses.end(), l.formId) != d.witnesses.end()) return true;
		if (!settings.news) return false;
		float c = Coverage(d, l.hold, now);
		if (c <= 0) return false;
		float role = data.world.roleMult[static_cast<std::size_t>(l.role)];
		for (auto& t : d.news.topics)
			if (auto it = data.topics.find(t); it != data.topics.end() && it->second.roleRel[static_cast<std::size_t>(l.role)] > 0)
				role *= it->second.roleRel[static_cast<std::size_t>(l.role)];
		if (l.isChild) role *= 0.6f;
		float p = std::clamp(c * role * data.world.listenerBase * 1.8f, 0.0f, 1.0f);
		return Unit(l.formId, d.id) < p;
	}

	float Core::Weight(const Deed& d, double now) const
	{
		double age = std::max(0.0, now - d.day);
		float  w = static_cast<float>(std::pow(0.5, age / std::max(1.0f, d.news.halfLifeDays)));
		if (d.news.brisanz >= 85) w = std::max(w, 0.35f);  // legends do not fade
		return w;
	}

	float Core::Relevance(const Deed& d, const Listener& l) const
	{
		float r = 1;
		bool  any = false;
		for (auto& t : d.news.topics) {
			auto it = data.topics.find(t);
			if (it == data.topics.end()) continue;
			float hr = l.hold < Hold::Count && it->second.holdRel[static_cast<std::size_t>(l.hold)] > 0 ? it->second.holdRel[static_cast<std::size_t>(l.hold)] : it->second.starRel;
			r = any ? std::max(r, hr) : hr;
			any = true;
		}
		if (d.news.origin < Hold::Count && l.hold < Hold::Count) {
			int hops = data.world.hops[static_cast<std::size_t>(d.news.origin)][static_cast<std::size_t>(l.hold)];
			r /= (1.0f + 0.25f * hops);  // far-away news matters less ... unless the topic says otherwise (above)
		}
		return r;
	}

	float Core::Valence(const Deed& d, const Listener& l) const
	{
		const auto& a = d.axes;
		float v = d.moral + settings.axisToMoral * ((a.aedric - a.daedric) * l.faith + (a.law - a.crime) + 0.5f * (a.dependability - a.ambition));
		if (l.goodness < 0) v *= (1.0f + 1.5f * l.goodness);  // evil listeners: indifferent at -0.67, inverted below
		float mag = std::max(std::fabs(v), d.news.brisanz / 10.0f);
		for (auto& t : d.news.topics) {
			auto it = data.topics.find(t);
			if (it == data.topics.end()) continue;
			for (auto& [flag, stance] : it->second.factionStance)
				if (l.factions & flag) return stance * mag;
			if (it->second.stance) return it->second.stance * mag;
			if (it->second.byWarSide) {
				WarSide player = it->second.side;
				if (player == WarSide::None) {
					auto ws = state.warSide.find("civilwar");
					if (ws != state.warSide.end()) player = ws->second == "imperial" ? WarSide::Imperial : WarSide::Stormcloak;
				}
				WarSide listener = l.side != WarSide::None ? l.side : (l.hold < Hold::Count ? data.world.side[static_cast<std::size_t>(l.hold)] : WarSide::None);
				if (player != WarSide::None && listener != WarSide::None) return (player == listener ? 1.0f : -1.0f) * (std::fabs(v) + d.news.brisanz / 5.0f);
			}
		}
		return v;
	}

	// ======================================================================= rumours
	namespace
	{
		std::string HoldName(Hold h)
		{
			static const char* k[] = { "Whiterun", "Falkreath", "the Reach", "Haafingar", "Hjaalmarch", "the Pale", "Winterhold", "Eastmarch", "the Rift", "Solstheim" };
			return h < Hold::Count ? k[static_cast<std::size_t>(h)] : "Skyrim";
		}
	}
	int Core::RumourPrice(int tier) { return tier >= 3 ? 1000 : tier == 2 ? 400 : 150; }
	int Core::RumourChance(int tier, Role spreader, bool capital)
	{
		int p = tier >= 3 ? 85 : tier == 2 ? 60 : 35;
		p += spreader == Role::Bard ? 10 : spreader == Role::Innkeeper ? 5 : 0;  // a bard's song travels, an innkeeper hears everyone
		if (capital) p += 5;
		return std::min(p, 95);
	}
	int Core::RumourCaughtChance(Role spreader) { return spreader == Role::Bard ? 8 : spreader == Role::Innkeeper ? 10 : 15; }

	std::vector<DarkRumour> Core::DarkRumours(Hold h, double now) const
	{
		std::vector<DarkRumour> out;
		if (h >= Hold::Count) return out;
		for (auto& d : state.deeds) {
			bool dark = false;
			for (auto& t : d.news.topics)
				if (auto it = data.topics.find(t); it != data.topics.end() && it->second.dark) dark = true;
			if (!dark || d.moral + d.axes.MoralScore() * settings.axisToMoral > 0) continue;  // slaying a vampire is no dark story
			const float cov = Coverage(d, h, now);
			if (cov < 0.3f) continue;
			const float s = std::clamp(cov * std::min(1.0f, d.news.brisanz / 50.0f) * Weight(d, now), 0.0f, 1.0f);
			if (s > 0.05f) out.push_back({ "deed", d.id, s });
		}
		std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.strength > b.strength; });
		return out;
	}

	std::vector<PendingRumour> Core::PendingRumours() const
	{
		std::vector<PendingRumour> out;
		for (auto& [k, v] : state.stats) {
			if (!k.starts_with("rumour:") || !k.ends_with(":due")) continue;
			PendingRumour p;
			p.target = k.substr(7, k.size() - 11);
			p.due = v / 100.0;
			p.hold = static_cast<Hold>(Stat("rumour:" + p.target + ":hold"));
			p.tier = Stat("rumour:" + p.target + ":tier");
			p.chance = Stat("rumour:" + p.target + ":pct");
			out.push_back(p);
		}
		return out;
	}

	bool Core::StartRumour(const std::string& target, int tier, Role spreader, Hold h, bool capital, double now, std::string& why)
	{
		if (h >= Hold::Count) { why = "Nobody here to spread it."; return false; }
		const bool known = target == "vampire" || target == "werewolf" || target == "praise" ||
			(target.starts_with("deed:") && std::any_of(state.deeds.begin(), state.deeds.end(), [&](auto& d) { return "deed:" + std::to_string(d.id) == target; }));
		if (!known) { why = "There is no such story."; return false; }
		if (Stat("rumour:" + target + ":due")) { why = "That story is already on its way."; return false; }
		tier = std::clamp(tier, 1, 3);
		const int chance = RumourChance(tier, spreader, capital);
		const int caught = RumourCaughtChance(spreader);
		state.stats["rumour:" + target + ":due"] = static_cast<std::int32_t>((now + 1.0) * 100.0);  // word gets round within a day
		state.stats["rumour:" + target + ":hold"] = static_cast<std::int32_t>(h);
		state.stats["rumour:" + target + ":tier"] = tier;
		state.stats["rumour:" + target + ":pct"] = chance;
		state.stats["rumour:" + target + ":caught"] = caught;
		Count("rumours_paid", now);
		Count("rumours_gold", now, RumourPrice(tier));
		return true;
	}

	std::vector<std::string> Core::SettleRumours(double now)
	{
		std::vector<std::string> msgs;
		for (auto& p : PendingRumours()) {
			if (now < p.due) continue;
			const std::string k = "rumour:" + p.target;
			const int caught = Stat(k + ":caught");
			for (auto s : { ":due", ":hold", ":tier", ":pct", ":caught" }) state.stats.erase(k + s);
			const std::string where = HoldName(p.hold);
			const auto seed = static_cast<std::uint64_t>(std::hash<std::string>{}(p.target));
			if (Unit(seed ^ 0xC0FFEEu, static_cast<std::uint64_t>(p.due * 100.0)) * 100.0 < caught) {
				RecordAct("bought_reputation", now, p.hold, {});
				Count("rumours_caught", now);
				msgs.push_back("Someone saw you paying for stories in " + where + ". Now that is the story.");
				continue;
			}
			if (Unit(seed, static_cast<std::uint64_t>(p.due * 100.0)) * 100.0 >= p.chance) {
				msgs.push_back("Nobody in " + where + " believed the story you paid for.");
				continue;
			}
			Count("rumours_believed", now);
			if (p.target == "vampire" || p.target == "werewolf") {
				state.stats["susp_counter:" + p.target] += p.tier == 3 ? 45 : p.tier == 2 ? 30 : 20;  // Suspicion.cpp subtracts it
				msgs.push_back(std::string("Your story took hold in ") + where + ": fewer people believe you are a " + p.target + ".");
			} else if (p.target == "praise") {
				if (auto id = RecordAct("rumour_praise", now, p.hold, {}))
					for (auto& d : state.deeds)
						if (d.id == id) d.news.brisanz = p.tier == 3 ? 45.0f : p.tier == 2 ? 30.0f : 18.0f;
				msgs.push_back("Good words about you are going round in " + where + ".");
			} else {
				for (auto& d : state.deeds)
					if ("deed:" + std::to_string(d.id) == p.target) d.news.brisanz *= p.tier == 3 ? 0.3f : p.tier == 2 ? 0.5f : 0.7f;
				msgs.push_back("Your version of the story took hold in " + where + ". People doubt what they heard.");
			}
		}
		return msgs;
	}

	// ======================================================================= opinions
	float Core::HoldStanding(Hold h, double now) const
	{
		if (!settings.standing || h >= Hold::Count) return 0;
		Listener rep;
		rep.hold = h;
		rep.side = data.world.side[static_cast<std::size_t>(h)];
		double sum = 0;
		for (auto& d : state.deeds) {
			float c = Coverage(d, h, now);
			if (c <= 0) continue;
			sum += Valence(d, rep) * Relevance(d, rep) * Weight(d, now) * c * (d.news.brisanz / 50.0f + 0.2f);
		}
		return static_cast<float>(100.0 * std::tanh(sum / 80.0));
	}

	Level Core::LevelFrom(float P, float N, float F, float fear) const
	{
		if (F < 0.5f) return Level::Unknown;
		if (F < 2.0f) return Level::Newcomer;
		float r = (P + 0.5f) / (N + 0.5f);
		if (r >= 2.2f) return F >= 12 ? Level::Worshipped : F >= 5 ? Level::Admired : Level::Liked;
		if (r <= 1 / 2.2f) return fear >= 0.5f ? Level::Feared : F >= 5 ? Level::Hated : Level::Disliked;
		if (r >= 1.7f) return Level::Liked;
		if (r <= 1 / 1.7f) return Level::Disliked;
		return Level::Neutral;
	}

	Judgement Core::Judge(const Listener& l, const PersonalRelation& p, const Appearance& a, double now) const
	{
		Judgement j;
		float     P = 0, N = 0, F = 0, fear = 0, best = 0;
		bool      recognized = !(a.hooded && !p.exists) && l.canSeePlayerFace && !a.grayCowl;
		for (auto& d : state.deeds) {
			if (!HasHeard(d, l, now)) continue;
			bool witnessed = std::find(d.witnesses.begin(), d.witnesses.end(), l.formId) != d.witnesses.end();
			float imp = (d.news.brisanz / 50.0f + 0.2f) * Relevance(d, l) * Weight(d, now) * (witnessed ? 2.0f : 1.0f);
			if (!recognized && !witnessed) imp *= 0.3f;  // they heard of the hero, but do not know that it is you
			float v = Valence(d, l);
			if (v > 0) P += v * imp / 10.0f;
			else N += -v * imp / 10.0f;
			F += imp * (1.0f + d.news.brisanz / 100.0f);
			if (v < 0 && IsViolent(d)) fear += std::min(1.0f, -v / 100.0f) * imp * 0.5f;
			if (imp * (std::fabs(v) + d.news.brisanz) > best) { best = imp * (std::fabs(v) + d.news.brisanz); j.headlineDeed = d.id; }
			++j.deedsKnown;
		}
		// what they see right now (ETHOS transformation and more)
		if (settings.transformation) {
			int ph = OverlayPhase();
			if (l.goodness < 0) ph = -ph / 2;  // the wicked are not impressed by holiness, and like a dark aura
			if (ph > 0) P += ph * 0.4f; else N += -ph * 0.4f;
			if (ph != 0) F += 0.5f;
			if (a.halo) { P += 4; F += 1.5f; }
			if (a.horns) { if (l.goodness >= 0) N += 4; else P += 2; fear += 0.3f; F += 1.5f; }
			if (a.glowingEyes && ph < 0) fear += 0.15f;
		}
		if (a.bloody) { fear += 0.1f; N += 0.5f; }
		if (a.beastForm) { fear = 1; N += 10; F += 3; }
		N += a.dirt * 1.5f;
		fear = std::clamp(fear * (1.2f - l.boldness), 0.0f, 1.0f);

		j.reputation = (P - N) / (P + N + 3.0f);
		if (p.exists) {
			j.acquaintance = std::clamp(std::fabs(p.aff) / 40.0f + p.hoursTogether / 30.0f + p.stage * 0.15f + p.trust / 200.0f, 0.0f, 1.0f);
			float personal = std::clamp(p.aff / 60.0f, -1.0f, 1.0f);
			j.score = j.reputation * (1 - j.acquaintance) + personal * j.acquaintance;
			float k = j.acquaintance;
			P = P * (1 - k) + std::max(0.0f, personal) * 10 * k;
			N = N * (1 - k) + std::max(0.0f, -personal) * 10 * k;
			F = F + k * 10;
			fear *= (1 - 0.7f * k);  // people who know you are less afraid
		} else {
			j.score = j.reputation;
		}
		j.familiarity = F;
		j.fear = fear;
		j.level = LevelFrom(P, N, F, fear);
		return j;
	}

	RelationshipMod Core::Relationship(const Judgement& j, const Listener& l, const Appearance& a) const
	{
		RelationshipMod m;
		if (!settings.relationships) return m;
		m.weight = 1.0f - j.acquaintance;
		float famous = std::min(1.0f, j.familiarity / 12.0f);
		bool  liked = j.level == Level::Liked || j.level == Level::Admired || j.level == Level::Worshipped;
		m.charm = j.score * 10.0f + (liked ? famous * 6.0f : 0.0f);
		m.attraction = j.score * 8.0f;
		switch (l.pers) {
		case Pers::Proud: m.charm += famous * 4; break;                   // likes being seen with someone famous
		case Pers::Bold: m.attraction += famous * 4 + j.fear * 4; break; // danger is exciting
		case Pers::Passionate: m.attraction += std::fabs(j.score) * 4; break;
		case Pers::Devoted:
		case Pers::Romantic: m.attraction += (j.score > 0 ? j.score * 4 : j.score * 6); break;
		case Pers::Shy: break;
		default: break;
		}
		if (a.halo) m.attraction += l.goodness > 0 ? 6.0f : -4.0f;
		if (a.horns) m.attraction += l.goodness > 0.3f ? -10.0f : (l.goodness < 0 ? 5.0f : -3.0f);
		m.initiativeMult = 1.0f;
		if (j.level == Level::Admired) m.initiativeMult = 1.4f;
		if (j.level == Level::Worshipped) m.initiativeMult = 1.7f;
		if (j.level == Level::Feared) m.initiativeMult = 0.3f;
		if (j.level == Level::Hated) m.initiativeMult = 0.2f;
		if (l.pers == Pers::Shy && famous > 0.5f) m.initiativeMult *= 0.6f;  // too intimidated to approach the legend
		if (l.pers == Pers::Bold || l.pers == Pers::Infatuated) m.initiativeMult *= 1.2f;
		m.firstAff = j.score * 25.0f;
		m.firstTrust = std::max(0.0f, j.score) * 15.0f - (j.level == Level::Feared ? 10.0f : 0.0f);
		m.charm *= m.weight;
		m.attraction *= m.weight;
		m.firstAff *= m.weight;
		m.firstTrust *= m.weight;
		m.initiativeMult = 1.0f + (m.initiativeMult - 1.0f) * m.weight;
		// as a friend: decent people like a good name, rogues like a bad one in a mate (Heartbound out[6])
		const bool rogue = (l.factions & (kFacThieves | kFacBandit | kFacDarkBrotherhood | kFacForsworn)) != 0 || l.goodness < -0.2f;
		float fr = rogue ? (j.score >= 0 ? j.score * 4.0f : -j.score * 6.0f) : j.score * 10.0f;
		if (liked) fr += famous * 4.0f;                     // everyone wants to be the legend's friend
		if (j.level == Level::Feared && !rogue) fr -= 4.0f;
		m.friendliness = std::clamp(fr * m.weight, -10.0f, 10.0f);
		return m;
	}

	// ======================================================================= relationship stories
	bool Core::IsRelationshipDeed(const Deed& d)
	{
		for (auto& t : d.news.topics)
			if (t == "love" || t == "betrayal" || t == "friendship") return true;
		return false;
	}

	void Core::SetAbout(std::uint32_t deedId, std::uint32_t who)
	{
		if (deedId && who) state.stats["about:" + std::to_string(deedId)] = static_cast<std::int32_t>(who);
	}

	std::uint32_t Core::About(std::uint32_t deedId) const
	{
		auto it = state.stats.find("about:" + std::to_string(deedId));
		return it == state.stats.end() ? 0u : static_cast<std::uint32_t>(it->second);
	}

	std::vector<DarkRumour> Core::Gossip(Hold h, double now) const
	{
		std::vector<DarkRumour> out;
		if (h >= Hold::Count || !settings.relationships) return out;
		for (auto& d : state.deeds) {
			if (!IsRelationshipDeed(d) || d.moral + d.axes.MoralScore() * settings.axisToMoral >= 0) continue;
			const float cov = Coverage(d, h, now);
			const float s = std::clamp(cov * std::min(1.0f, d.news.brisanz / 25.0f) * Weight(d, now), 0.0f, 1.0f);
			if (cov >= 0.15f && s > 0.05f) out.push_back({ "deed", d.id, s });
		}
		std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.strength > b.strength; });
		return out;
	}

	std::vector<HeardStory> Core::StoriesHeard(const Listener& l, double now) const
	{
		std::vector<HeardStory> out;
		if (!settings.relationships) return out;
		for (auto& d : state.deeds) {
			if (!IsRelationshipDeed(d) || !HasHeard(d, l, now)) continue;
			HeardStory s;
			s.deedId = d.id;
			s.act = d.key;
			s.day = d.day;
			s.about = About(d.id);
			s.witnessed = std::find(d.witnesses.begin(), d.witnesses.end(), l.formId) != d.witnesses.end();
			const float w = Weight(d, now);
			// hearsay: how far it is round in this hold and how juicy it still is (a counter-rumour lowers brisanz)
			s.strength = s.witnessed ? w : std::clamp(w * std::min(1.0f, Coverage(d, l.hold, now) * 2.0f) * std::min(1.0f, d.news.brisanz / 25.0f), 0.0f, 1.0f);
			if (s.about && s.about == l.formId) s.strength = std::max(s.strength, 0.5f * w);  // it is about her: she takes it to heart
			if (s.strength >= 0.05f) out.push_back(std::move(s));
		}
		std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.strength > b.strength; });
		return out;
	}

	Behavior Core::ChooseBehavior(const Judgement& j, const Listener& l, const Appearance& a, const BehaviorContext& c) const
	{
		if (!settings.npcBehavior) return Behavior::None;
		if (c.playerInCombat || c.npcInCombat || c.npcInDialogue || c.npcInScene || c.npcQuestBusy) return Behavior::None;
		if (c.npcLastReaction >= 0 && (c.now - c.npcLastReaction) * 24.0 < c.cooldownHours) return Behavior::None;
		bool  crowdFull = c.activeReactors >= c.maxReactors;
		const bool moversFull = crowdFull || c.npcEssential || c.activeMovers >= c.maxMovers;  // following / coming over / attacking: at most 4
		double roll = Unit(l.formId, static_cast<std::uint64_t>(c.now * 24.0));
		float famous = std::min(1.0f, j.familiarity / 12.0f);

		if (c.playerBadlyHurt && j.score > 0.3f && !l.isChild) return moversFull ? Behavior::None : Behavior::Worry;
		if (a.beastForm) return Behavior::Fear;
		if (l.isChild) {
			if (j.level == Level::Admired || j.level == Level::Worshipped) return roll < 0.6 && !moversFull ? Behavior::ChildFollow : Behavior::Curious;
			if (j.level == Level::Feared || j.level == Level::Hated || a.horns) return Behavior::Fear;
			if (j.level == Level::Liked && roll < 0.3) return Behavior::Curious;
			return Behavior::None;
		}
		if (c.playerOutcast && l.role == Role::Guard) return Behavior::Hostile;
		if (c.playerOutcast && l.goodness > 0 && l.boldness > 0.7f && !moversFull) return Behavior::Mob;
		// dark rumours (vampire, werewolf, murder ...): now and then a bold, decent person takes matters into their own hands.
		// Never guards (they have the law), traders, nobles, priests or beggars; never someone who admires the player.
		if (c.darkRumour >= 0.4f && c.rumourAttackOk && !moversFull && l.goodness > 0 && l.boldness > 0.7f &&
			l.role != Role::Guard && l.role != Role::Merchant && l.role != Role::Innkeeper && l.role != Role::Jarl && l.role != Role::Courtier &&
			l.role != Role::Priest && l.role != Role::Beggar && l.role != Role::Bard && j.level != Level::Admired && j.level != Level::Worshipped &&
			Unit(l.formId ^ 0x51EDu, static_cast<std::uint64_t>(c.now * 24.0)) < 0.15 * c.darkRumour)
			return Behavior::Mob;
		if (crowdFull) return Behavior::None;
		// a very evil soul frightens people (Effects fleeChance, moral -300 .. -500: up to 60 %; user 23.12.): whoever knows what
		// you are, or sees the dark marks on you, runs. Not guards, not bold people, not those who like you.
		if (settings.gameEffects && !c.npcEssential && l.role != Role::Guard && l.boldness <= 0.7f && j.level != Level::Liked && j.level != Level::Admired &&
			j.level != Level::Worshipped) {
			const float m = Moral();
			const bool knows = j.level != Level::Unknown && j.level != Level::Newcomer;
			const bool sees = a.horns || a.glowingEyes || a.ethosPhase <= -4;
			const float flee = m <= -300 ? std::min(0.6f, (-m - 300.0f) / 200.0f * 0.6f) : 0.0f;
			if (flee > 0 && (knows || sees) && Unit(l.formId ^ 0xF1EEu, static_cast<std::uint64_t>(c.now * 24.0)) < flee) return Behavior::Fear;
		}
		// how many react at all: most people go on with their day, but a hero or a monster turns heads (user 23.12.: a crowd must
		// visibly react; Skyrim Reputation let up to 14-15 people react together)
		double share = 0.2 + 0.3 * famous;
		if (j.level == Level::Worshipped || j.level == Level::Feared) share = std::max(share, 0.8);
		else if (j.level == Level::Admired || j.level == Level::Hated) share = std::max(share, 0.65);
		else if (j.level == Level::Liked || j.level == Level::Disliked) share = std::max(share, 0.4);
		if (roll > share) return Behavior::None;
		const double pick = Unit(l.formId ^ 0x9E3779B9u, static_cast<std::uint64_t>(c.now * 24.0) + 17);  // which reaction
		const bool   positive = j.level == Level::Admired || j.level == Level::Worshipped;
		const float  moral = Moral();

		// roles first: beggars, guards, priests and courtiers have their own ways
		if (l.role == Role::Beggar && c.playerGold >= 100 && j.score > -0.2f && (famous > 0.3f || positive) && pick < 0.7) return Behavior::Beg;
		if (l.role == Role::Guard && (positive || (c.playerThaneHere && j.score > 0))) return pick < 0.8 ? Behavior::Salute : Behavior::Curious;
		if (l.role == Role::Priest) {
			if (positive && moral >= 150) return Behavior::Bless;
			if ((j.level == Level::Feared || j.level == Level::Hated) && moral <= -150) return Behavior::Pray;  // warding prayer
		}
		if ((l.role == Role::Courtier || l.role == Role::Merchant || l.role == Role::Innkeeper) && positive && pick < 0.6) return Behavior::Bow;

		switch (j.level) {
		case Level::Worshipped:
			if (l.boldness > 0.5f && pick < 0.4 && !moversFull) return Behavior::FanFollow;
			if (pick < 0.55) return Behavior::Admire;
			if (pick < 0.7) return l.goodness > 0 && moral > 0 ? Behavior::Kneel : Behavior::Bow;
			return Behavior::Bow;
		case Level::Admired:
			if (pick < 0.45) return Behavior::Admire;
			if (pick < 0.65) return Behavior::Whisper;
			if (pick < 0.85) return Behavior::Bow;
			return Behavior::Wave;
		case Level::Liked: return pick < 0.6 ? Behavior::Curious : Behavior::Wave;
		case Level::Newcomer: return famous > 0.3f ? Behavior::Curious : Behavior::None;
		case Level::Disliked: return (l.pers == Pers::Playful || ActiveNicknames(c.now).size()) && roll < 0.5 ? Behavior::Mock : Behavior::Whisper;
		case Level::Hated:
			if (l.role == Role::Guard) return Behavior::Suspicion;
			if (l.boldness > 0.6f) return roll < 0.25 ? Behavior::ThrowRotten : Behavior::Contempt;
			return Behavior::StepAside;
		case Level::Feared:
			if (l.role == Role::Guard) return Behavior::Suspicion;
			if (j.fear > 0.7f) return Behavior::Fear;
			if (l.goodness > 0.3f && moral <= -150 && pick < 0.25) return Behavior::Pray;
			return l.boldness > 0.85f ? Behavior::Contempt : Behavior::StepAside;
		default: return Behavior::None;
		}
	}

	GameEffects Core::Effects(Hold h, double now) const
	{
		GameEffects e;
		if (!settings.gameEffects) return e;
		float s = HoldStanding(h, now);
		// Skyrim Reputation barter bands (+15% best .. -40% worst)
		e.barterBand = s >= 75 ? 0 : s >= 50 ? 1 : s >= 25 ? 2 : s > -25 ? 3 : s > -50 ? 4 : s > -75 ? 5 : 6;
		static constexpr float kBuy[7] = { 0.85f, 0.90f, 0.95f, 1.0f, 1.10f, 1.25f, 1.40f };
		e.barterBuyMult = kBuy[e.barterBand];
		e.barterSellMult = std::clamp(2.0f - e.barterBuyMult, 0.6f, 1.15f);
		if (settings.barterShared && e.barterBand != 3) {  // Economy Overhaul's haggling perks already work on prices: half of ours
			e.barterHalved = true;
			e.barterBuyMult = 1.0f + (e.barterBuyMult - 1.0f) * 0.5f;
			e.barterSellMult = 1.0f + (e.barterSellMult - 1.0f) * 0.5f;
		}
		float m = Moral();
		if (m <= -300) e.fleeChance = std::min(0.6f, (-m - 300.0f) / 200.0f * 0.6f);
		e.guardsHostile = state.outcast && settings.outcast;
		// Tamriel Renown auras (RenownManager.cpp RefreshAuras): speech by hold standing, sneak/pickpocket by infamy,
		// shout recovery by fame and dragons. Legende's infamy = crime axis.
		e.speechBonus = s >= 75 ? 14.0f : s >= 40 ? 9.0f : s >= 15 ? 4.0f : 0.0f;
		e.speechPenalty = s <= -60 ? -12.0f : s <= -25 ? -6.0f : 0.0f;
		const float fame = Fame();
		e.speechBonus += fame >= 250 ? 4.0f : fame >= 100 ? 2.0f : 0.0f;
		const float infamy = TotalAxes().crime;
		e.sneakBonus = infamy >= 400 ? 18.0f : infamy >= 200 ? 12.0f : infamy >= 80 ? 6.0f : 0.0f;
		e.pickpocketBonus = infamy >= 400 ? 15.0f : infamy >= 200 ? 10.0f : infamy >= 80 ? 5.0f : 0.0f;
		const int dragons = Stat("dragons");
		const float shout = fame >= 450 && dragons >= 5 ? 0.12f : fame >= 200 && dragons >= 2 ? 0.08f : fame >= 80 ? 0.04f : 0.0f;
		e.shoutCooldownMult = 1.0f - shout;
		return e;
	}

	// ======================================================================= titles
	std::vector<std::string> Core::ActiveNicknames(double now) const
	{
		std::vector<std::string> out;
		if (!settings.titles) return out;
		for (auto& t : data.titles) {
			if (t.kind != "nickname" || t.stats.empty()) continue;
			bool ok = true;
			for (auto& [k, v] : t.stats) {
				auto it = state.stats.find(k);
				if (it == state.stats.end() || it->second < v) { ok = false; break; }
			}
			if (!ok) continue;
			auto lt = state.nicknameLastTrigger.find(t.id);
			if (t.fadeDays > 0 && (lt == state.nicknameLastTrigger.end() || now - lt->second > t.fadeDays)) continue;
			out.push_back(t.id);
		}
		return out;
	}

	std::vector<std::string> Core::UnlockedTitles(double now) const
	{
		std::vector<std::string> out;
		if (!settings.titles) return out;
		int thanes = 0;
		for (auto q : { "favor250", "favor252", "favor253", "favor254", "favor255", "favor256", "favor257", "favor258", "freeformriftenthane" })
			thanes += state.questsDone.contains(q) ? 1 : 0;
		float m = Moral();
		// live values titles may ask for (Tamriel Renown unlocks)
		std::map<std::string, int> live;
		for (std::size_t h = 0; h < kHolds; ++h) {
			const float s = HoldStanding(static_cast<Hold>(h), now);
			live["holds_honored"] += s >= 40 ? 1 : 0;
			live[std::string("standing:") + HoldCode(static_cast<Hold>(h))] = static_cast<int>(s);
		}
		live["undead_killed"] = Stat("ethos:DraugrKilled") + Stat("ethos:SkeletonsKilled") + Stat("ethos:VampiresKilled");
		auto statAt = [&](const std::string& k, int v) {
			if (auto l = live.find(k); l != live.end()) return l->second >= v;
			auto it = state.stats.find(k);
			return it != state.stats.end() && it->second >= v;
		};
		for (auto& t : data.titles) {
			if (t.kind == "bought") { if (state.ownedTitles.contains(t.id)) out.push_back(t.id); continue; }
			if (t.kind == "nickname") continue;
			bool ok = true, hasCond = false;
			if (!t.questDone.empty()) { hasCond = true; ok &= state.questsDone.contains(Lower(t.questDone)); }
			for (auto& [k, v] : t.stats) { hasCond = true; ok &= statAt(k, v); }
			if (t.moralAtLeast) { hasCond = true; ok &= m >= *t.moralAtLeast; }
			if (t.moralAtMost) { hasCond = true; ok &= m <= *t.moralAtMost; }
			if (!t.side.empty()) {
				bool match = false;
				for (auto& [k, v] : state.warSide) match |= v == t.side;
				ok &= match;
			}
			if (t.id == "thane") { hasCond = true; ok = thanes > 0; }
			if (t.id == "hochthane") { hasCond = true; ok = thanes >= 9; }
			if (t.id == "ehemann") { hasCond = true; ok = state.stats.contains("married"); }
			if (!t.anyQuests.empty() || !t.anyStats.empty()) {
				bool any = false;
				for (auto& q : t.anyQuests) any |= state.questsDone.contains(Lower(q));
				for (auto& [k, v] : t.anyStats) any |= statAt(k, v);
				ok = hasCond ? (ok || any) : any;
				hasCond = true;
			}
			if (hasCond && ok) out.push_back(t.id);
		}
		auto n = ActiveNicknames(now);
		out.insert(out.end(), n.begin(), n.end());
		return out;
	}

	bool Core::BuyTitle(const std::string& id, int& gold, std::string& why)
	{
		for (auto& t : data.titles) {
			if (t.id != id) continue;
			if (t.kind != "bought") { why = "not for sale"; return false; }
			if (state.ownedTitles.contains(id)) { why = "already bought"; return false; }
			if (Fame() < t.minFame) { why = "not famous enough"; return false; }
			float m = Moral();
			if (t.minMoral && m < *t.minMoral) { why = "reputation too bad"; return false; }
			if (t.maxMoral && m > *t.maxMoral) { why = "too virtuous"; return false; }
			if (gold < t.price) { why = "not enough gold"; return false; }
			gold -= t.price;
			state.ownedTitles.insert(id);
			return true;
		}
		why = "unknown title";
		return false;
	}

	bool Core::SetActiveTitle(const std::string& id, double now)
	{
		struct Changed { Core* c; ~Changed() { if (c->onChanged) c->onChanged(); } } changed{ this };
		if (id.empty()) { state.activeTitle.clear(); return true; }
		auto u = UnlockedTitles(now);
		if (std::find(u.begin(), u.end(), id) == u.end()) return false;
		state.activeTitle = id;
		return true;
	}

	std::string Core::AddressFor(const Judgement& j, const Listener&, double now) const
	{
		if (!settings.titles || j.level <= Level::Newcomer) return {};
		auto name = [&](const std::string& id) -> std::string {
			for (auto& t : data.titles)
				if (t.id == id) return t.dragon && !settings.dragonTalk ? std::string() : t.name;  // 1.3.4: no "Dragonborn" when switched off
			return {};
		};
		auto nick = ActiveNicknames(now);
		bool scornful = j.level == Level::Disliked || j.level == Level::Hated;
		if (!nick.empty() && (scornful || state.activeTitle.empty())) return name(nick.front());
		return name(state.activeTitle);
	}

	// ======================================================================= housekeeping
	void Core::Prune(double now)
	{
		std::erase_if(state.deeds, [&](const Deed& d) {
			if (d.news.vis == Vis::Secret && !d.surfaced) return false;  // may surface later
			return d.news.brisanz < 40 && Weight(d, now) < 0.02f;
		});
		if (state.deeds.size() > 3000) {
			std::sort(state.deeds.begin(), state.deeds.end(), [&](const Deed& a, const Deed& b) { return a.news.brisanz * Weight(a, now) > b.news.brisanz * Weight(b, now); });
			state.deeds.resize(3000);
			std::sort(state.deeds.begin(), state.deeds.end(), [](const Deed& a, const Deed& b) { return a.id < b.id; });
		}
	}

	void Core::Reset() { state = State{}; }
}

