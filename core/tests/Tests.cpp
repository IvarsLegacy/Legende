// Scenario tests for the Legende core. Run: LegendeTests.exe <data folder>
#include "Legende/Econ.h"
#include "Legende/Legende.h"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <string>

using namespace Legende;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...)                                                   \
	do {                                                                   \
		if (cond) { ++g_pass; }                                            \
		else { ++g_fail; std::printf("  FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } \
	} while (0)

static Listener Npc(std::uint32_t id, Hold h, Role r = Role::Commoner, float good = 0.3f)
{
	Listener l;
	l.formId = id; l.hold = h; l.role = r; l.goodness = good;
	return l;
}

// share of 2000 synthetic NPCs in a hold that heard a deed
static float HeardShare(const Core& c, const Deed& d, Hold h, double now, Role r = Role::Commoner)
{
	int n = 0;
	for (std::uint32_t i = 0; i < 2000; ++i) n += c.HasHeard(d, Npc(0x10000 + i * 7, h, r), now) ? 1 : 0;
	return n / 2000.0f;
}

static const Deed& DeedById(const Core& c, std::uint32_t id)
{
	for (auto& d : c.state.deeds)
		if (d.id == id) return d;
	static Deed none;
	return none;
}

// GameQuery where every quest is completed at every stage and nobody is dead
static GameQuery AllDone()
{
	GameQuery q;
	q.stageDone = [](auto&, auto&, int) { return true; };
	q.questCompleted = [](auto&, auto&) { return true; };
	q.isDead = [](auto&, auto&) { return false; };
	q.global = [](auto&, auto&, auto&) { return 0.0f; };
	q.var = [](auto&) { return std::string("false"); };
	return q;
}

int main(int argc, char** argv)
{
	std::string folder = argc > 1 ? argv[1] : "data";
	Core base;
	auto err = base.data.LoadFolder(folder);
	std::printf("[load] %s\n", err.empty() ? "ok" : err.c_str());
	CHECK(err.empty(), "load errors");
	CHECK(base.data.quests.size() >= 200, "quests=%zu", base.data.quests.size());
	CHECK(base.data.world.hops[(int)Hold::WR][(int)Hold::RE] == 1, "WR-RE hops");
	CHECK(base.data.world.hops[(int)Hold::HA][(int)Hold::SO] >= 5, "HA-SO hops=%d", base.data.world.hops[(int)Hold::HA][(int)Hold::SO]);

	// ---------------------------------------------------------------- 1 dragon at the watchtower
	{
		std::printf("[1] Drache am Wachturm (MQ104)\n");
		Core c = base;
		GameQuery q = AllDone();
		auto id = c.CheckQuest("MQ104", q, 10.0);
		CHECK(id != 0, "quest recorded");
		CHECK(c.CheckQuest("MQ104", q, 11.0) == 0, "not counted twice");
		auto& d = DeedById(c, id);
		float wr0 = HeardShare(c, d, Hold::WR, 10.1), wr2 = HeardShare(c, d, Hold::WR, 12.0);
		float re2 = HeardShare(c, d, Hold::RE, 12.0), re10 = HeardShare(c, d, Hold::RE, 20.0), ha = HeardShare(c, d, Hold::HA, 40.0);
		std::printf("    heard: Weisslauf nach 2,4h %.0f%%, nach 2 Tagen %.0f%% | Reach nach 2 Tagen %.0f%%, nach 10 Tagen %.0f%% | Haafingar nach 30 Tagen %.0f%%\n", wr0 * 100, wr2 * 100, re2 * 100, re10 * 100, ha * 100);
		CHECK(wr2 > 0.75f, "Whiterun knows");
		CHECK(re10 < 0.35f, "Markarth mostly does not");
		CHECK(ha == 0.0f, "Solitude does not");
		auto inn = HeardShare(c, d, Hold::WR, 12.0, Role::Innkeeper);
		CHECK(inn >= wr2, "innkeepers know more (%.2f vs %.2f)", inn, wr2);
		float sWR = c.HoldStanding(Hold::WR, 12.0), sRE = c.HoldStanding(Hold::RE, 12.0);
		std::printf("    Ansehen: Weisslauf %.1f, Reach %.1f, Ruhm %.1f, Moral %.1f\n", sWR, sRE, c.state.fame, c.Moral());
		CHECK(sWR > sRE && sWR > 0, "standing Whiterun > Reach");
	}

	// ---------------------------------------------------------------- 2 Alduin: everyone, everywhere
	{
		std::printf("[2] Alduin besiegt (MQ305)\n");
		Core c = base;
		auto id = c.CheckQuest("MQ305", AllDone(), 100.0);
		auto& d = DeedById(c, id);
		for (Hold h : { Hold::WR, Hold::RE, Hold::WI, Hold::SO }) {
			float s = HeardShare(c, d, h, 110.0);
			std::printf("    %s nach 10 Tagen: %.0f%%\n", HoldCode(h), s * 100);
			CHECK(s > 0.6f, "everybody heard in %s", HoldCode(h));
		}
		auto j = c.Judge(Npc(0xABC, Hold::RE), {}, {}, 110.0);
		std::printf("    Markarth-Buerger: %s (score %.2f, F %.1f)\n", LevelName(j.level), j.score, j.familiarity);
		CHECK(j.level >= Level::Liked && j.score > 0.3f, "hero liked");
		auto weight3y = c.Weight(d, 100.0 + 3 * 365);
		CHECK(weight3y >= 0.35f, "legend does not fade (%.2f)", weight3y);
	}

	// ---------------------------------------------------------------- 3 secrets
	{
		std::printf("[3] Geheimer Mord (Dunkle Bruderschaft)\n");
		Core c = base;
		auto id = c.CheckQuest("DB02", AllDone(), 5.0);
		auto& d = DeedById(c, id);
		CHECK(HeardShare(c, d, Hold::FK, 30.0) == 0, "nobody knows a secret");
		CHECK(c.HasHeard(d, Npc(0x999, Hold::HA), 6.0) == false, "not even far away");
		c.WitnessSecret(id, 0x500, 7.0);
		CHECK(c.HasHeard(DeedById(c, id), Npc(0x500, Hold::FK), 7.0), "witness knows");
		c.WitnessSecret(id, 0x501, 8.0);
		c.WitnessSecret(id, 0x502, 9.0);
		auto& d2 = DeedById(c, id);
		CHECK(d2.surfaced && d2.news.vis == Vis::Rumor, "three witnesses: it becomes a rumor");
		float s = HeardShare(c, d2, Hold::FK, 30.0);
		std::printf("    nach dem Auffliegen kennen es in Falkenring %.0f%%\n", s * 100);
		CHECK(s > 0.05f && s < 0.6f, "rumor spreads partly");
	}

	// ---------------------------------------------------------------- 4 kills (ETHOS) and outcast
	{
		std::printf("[4] ETHOS-Toetungen und Outcast\n");
		Core c = base;
		KillInfo bandit; bandit.factions = { "BanditFaction" };
		for (int i = 0; i < 20; ++i) c.RecordKill(bandit, 1.0);
		CHECK(std::fabs(c.state.ethos - 12.0f) < 0.01f, "bandits capped at 12/day: ethos=%.1f", c.state.ethos);
		KillInfo dragon; dragon.races = { "DragonRace" }; dragon.where = Hold::WR;
		c.RecordKill(dragon, 2.0);
		CHECK(std::fabs(c.state.ethos - 27.0f) < 0.01f, "dragon +15");
		CHECK(c.state.stats["dragons"] == 1, "dragon stat");
		KillInfo guard; guard.isGuard = true; guard.isNPC = true; guard.where = Hold::WR; guard.witnesses = { 0x700 };
		auto gid = c.RecordKill(guard, 3.0);
		CHECK(std::fabs(c.state.ethos - (27.0f - 75.0f)) < 0.01f, "guard -75");
		CHECK(DeedById(c, gid).news.vis == Vis::Public, "witnessed guard murder is public");
		KillInfo civ; civ.isNPC = true; civ.wasHostileBeforeCombat = false;
		c.RecordKill(civ, 3.0);
		KillInfo hostileNpc; hostileNpc.isNPC = true; hostileNpc.wasHostileBeforeCombat = true;
		float before = c.state.ethos;
		c.RecordKill(hostileNpc, 3.0);
		CHECK(c.state.ethos == before, "someone who attacked first costs nothing");
		{
			KillInfo brawl = guard; brawl.wasHostileBeforeCombat = true;  // fought you or a follower while you had no bounty
			const int murders = c.state.stats["murders"], guards = c.state.stats["guards_killed"];
			before = c.state.ethos;
			auto bid = c.RecordKill(brawl, 3.5);
			CHECK(std::fabs(c.state.ethos - before + 10.0f) < 0.01f, "guard in a fight without bounty: only -10 (%.1f)", c.state.ethos - before);
			CHECK(c.state.stats["murders"] == murders, "guard in a fight without bounty is no murder");
			CHECK(c.state.stats["guards_killed"] == guards + 1, "still counted as a guard killed");
			CHECK(!DeedById(c, bid).news.isNews(), "no murder news");
			before = c.state.ethos;
			auto bid2 = c.RecordKill(brawl, 3.6);  // the second the same day: no more excuse
			CHECK(std::fabs(c.state.ethos - before + 75.0f) < 0.01f, "second self-defence guard the same day is murder (%.1f)", c.state.ethos - before);
			CHECK(c.state.stats["murders"] == murders + 1, "second one counts as murder");
			CHECK(DeedById(c, bid2).news.isNews(), "second one is news");
		}
		for (int i = 0; i < 6; ++i) c.RecordKill(guard, 4.0 + i);
		std::printf("    Moral nach 7 Wachenmorden: %.0f, Outcast=%d, Phase=%d\n", c.Moral(), c.state.outcast, c.OverlayPhase());
		CHECK(c.state.outcast, "outcast at <= -400");
		CHECK(c.OverlayPhase() <= -7, "dark overlay");
		auto e = c.Effects(Hold::WR, 12.0);
		CHECK(e.guardsHostile, "guards hostile");
		c.state.ethos += 60;  // redemption: still below -350 -> stays outcast
		c.UpdateOutcast();
		CHECK(c.state.outcast, "hysteresis keeps outcast at %.0f", c.Moral());
		c.state.ethos = -340.0f - c.state.axes.MoralScore() * c.settings.axisToMoral;  // redeemed to -340 overall
		c.UpdateOutcast();
		CHECK(!c.state.outcast, "forgiven above -350 (%.0f)", c.Moral());
		CHECK(c.ActiveNicknames(12.0).size() > 0, "Wachenschreck nickname");
	}

	// ---------------------------------------------------------------- 5 Huehnerschreck
	{
		std::printf("[5] Huehnerschreck\n");
		Core c = base;
		KillInfo chicken; chicken.races = { "ChickenRace" }; chicken.where = Hold::WR; chicken.witnesses = { 0x42 };
		for (int i = 0; i < 3; ++i) c.RecordKill(chicken, 1.0 + i * 0.1);
		auto n = c.ActiveNicknames(2.0);
		CHECK(n.size() == 1 && n[0] == "huehnerschreck", "nickname active");
		CHECK(c.ActiveNicknames(80.0).empty(), "nickname fades after 60 days");
		auto j = c.Judge(Npc(0x42, Hold::WR), {}, {}, 2.0);
		std::printf("    Zeuge: %s, Anrede: \"%s\"\n", LevelName(j.level), c.AddressFor(j, Npc(0x42, Hold::WR), 2.0).c_str());
	}

	// ---------------------------------------------------------------- 6 civil war sides
	{
		std::printf("[6] Buergerkrieg\n");
		Core c = base;
		c.state.warSide["civilwar"] = "stormcloak";
		auto id = c.CheckQuest("CWObj", AllDone(), 50.0);
		auto& d = DeedById(c, id);
		Listener imp = Npc(1, Hold::HA), sons = Npc(2, Hold::EM);
		float vi = c.Valence(d, imp), vs = c.Valence(d, sons);
		std::printf("    Einsamkeit: %.1f  Windhelm: %.1f\n", vi, vs);
		CHECK(vi < 0 && vs > 0, "sides judge the end of the war differently");
		CHECK(c.HoldStanding(Hold::EM, 70.0) > c.HoldStanding(Hold::HA, 70.0), "Windhelm likes you more than Solitude");
	}

	// ---------------------------------------------------------------- 7 Heartbound: experience beats hearsay
	{
		std::printf("[7] Persoenliche Erfahrung schlaegt Geruechte\n");
		Core c = base;
		KillInfo guard; guard.isGuard = true; guard.isNPC = true; guard.where = Hold::WR; guard.witnesses = { 0x700 };
		for (int i = 0; i < 3; ++i) c.RecordKill(guard, 1.0 + i);
		Listener l = Npc(0x700, Hold::WR);
		auto stranger = c.Judge(l, {}, {}, 5.0);
		PersonalRelation p; p.exists = true; p.aff = 80; p.trust = 70; p.hoursTogether = 60; p.stage = 4;
		auto friend_ = c.Judge(l, p, {}, 5.0);
		std::printf("    Fremde/r: %s (%.2f) | Partner/in: %s (%.2f, Bekanntschaft %.2f)\n", LevelName(stranger.level), stranger.score, LevelName(friend_.level), friend_.score, friend_.acquaintance);
		CHECK(stranger.score < 0, "stranger who saw the murders dislikes you");
		CHECK(friend_.score > 0.5f, "partner still loves you");
		auto mStr = c.Relationship(stranger, l, {}), mFr = c.Relationship(friend_, l, {});
		CHECK(std::fabs(mFr.charm) < std::fabs(mStr.charm) + 0.01f, "reputation weighs little once you know someone");
		CHECK(mStr.firstAff < 0, "bad first impression");
	}

	// ---------------------------------------------------------------- 8 appearance & relationships
	{
		std::printf("[8] Heiligenschein und Hoerner\n");
		Core c = base;
		c.state.ethos = 490;
		Appearance halo; halo.halo = true;
		Listener good = Npc(5, Hold::WR, Role::Commoner, 0.8f);
		good.pers = Pers::Devoted;
		auto j = c.Judge(good, {}, halo, 1.0);
		auto m = c.Relationship(j, good, halo);
		std::printf("    Heiligenschein, gute Person: %s, Anziehung %+.1f\n", LevelName(j.level), m.attraction);
		CHECK(m.attraction > 0, "a saint attracts the devoted");
		c.state.ethos = -490;
		Appearance horns; horns.horns = true; horns.glowingEyes = true;
		auto j2 = c.Judge(good, {}, horns, 1.0);
		auto m2 = c.Relationship(j2, good, horns);
		Listener evil = Npc(6, Hold::WR, Role::Commoner, -0.8f); evil.pers = Pers::Bold;
		auto j3 = c.Judge(evil, {}, horns, 1.0);
		auto m3 = c.Relationship(j3, evil, horns);
		std::printf("    Hoerner: gute Person %s (Anziehung %+.1f, Angst %.2f) | boese Person %s (Anziehung %+.1f)\n", LevelName(j2.level), m2.attraction, j2.fear, LevelName(j3.level), m3.attraction);
		CHECK(m2.attraction < 0 && m3.attraction > m2.attraction, "horns repel the good, intrigue the wicked");
	}

	// ---------------------------------------------------------------- 9 behaviours
	{
		std::printf("[9] Verhalten\n");
		Core c = base;
		c.CheckQuest("MQ305", AllDone(), 1.0);
		c.CheckQuest("MQ105", AllDone(), 1.0);
		c.CheckQuest("C06", AllDone(), 1.0);
		BehaviorContext ctx; ctx.now = 20.0;
		int counts[(int)Behavior::Count]{};
		for (std::uint32_t i = 0; i < 300; ++i) {
			Listener l = Npc(0x2000 + i, Hold::WR);
			l.boldness = (i % 10) / 10.0f;
			auto j = c.Judge(l, {}, {}, 20.0);
			counts[(int)c.ChooseBehavior(j, l, {}, ctx)]++;
		}
		std::printf("    Weisslauf, 300 Buerger:");
		for (int b = 0; b < (int)Behavior::Count; ++b)
			if (counts[b]) std::printf(" %s=%d", BehaviorName((Behavior)b), counts[b]);
		std::printf("\n");
		CHECK(counts[(int)Behavior::Admire] + counts[(int)Behavior::FanFollow] + counts[(int)Behavior::Bow] + counts[(int)Behavior::Kneel] + counts[(int)Behavior::Wave] > 30, "heroes get admired");
		CHECK(counts[(int)Behavior::Admire] > 5, "applause is still the most common way (%d)", counts[(int)Behavior::Admire]);
		CHECK(counts[(int)Behavior::None] > 30 && counts[(int)Behavior::None] < 120, "a worshipped hero turns most heads, not all (%d)", counts[(int)Behavior::None]);
		BehaviorContext busy = ctx; busy.npcInDialogue = true;
		auto jj = c.Judge(Npc(0x3000, Hold::WR), {}, {}, 20.0);
		CHECK(c.ChooseBehavior(jj, Npc(0x3000, Hold::WR), {}, busy) == Behavior::None, "never during dialogue");
		BehaviorContext full = ctx; full.activeReactors = 12;
		CHECK(c.ChooseBehavior(jj, Npc(0x3000, Hold::WR), {}, full) == Behavior::None, "limited number of reactors (12)");
		{  // a crowd: with 8 people already clapping, others still join in; but no more than 4 follow or come over
			BehaviorContext crowd = ctx; crowd.activeReactors = 8; crowd.activeMovers = 4;
			int standing = 0, movers = 0;
			for (std::uint32_t i = 0; i < 300; ++i) {
				Listener l = Npc(0x5000 + i, Hold::WR); l.boldness = (i % 10) / 10.0f;
				auto b = c.ChooseBehavior(c.Judge(l, {}, {}, 20.0), l, {}, crowd);
				if (b != Behavior::None) (IsMover(b) ? movers : standing)++;
			}
			CHECK(standing > 30 && movers == 0, "crowd: %d more join in, %d movers", standing, movers);
		}
		{  // quest people (essential) clap and bow too, but never follow
			BehaviorContext ess = ctx; ess.npcEssential = true;
			int standing = 0, movers = 0;
			for (std::uint32_t i = 0; i < 300; ++i) {
				Listener l = Npc(0x6000 + i, Hold::WR); l.boldness = (i % 10) / 10.0f;
				auto b = c.ChooseBehavior(c.Judge(l, {}, {}, 20.0), l, {}, ess);
				if (b != Behavior::None) (IsMover(b) ? movers : standing)++;
			}
			CHECK(standing > 100 && movers == 0, "quest people: %d react standing, %d movers", standing, movers);
			BehaviorContext scene = ctx; scene.npcInScene = true;
			CHECK(c.ChooseBehavior(jj, Npc(0x3000, Hold::WR), {}, scene) == Behavior::None, "never while a scene runs");
		}
		Listener kid = Npc(0x3001, Hold::WR); kid.isChild = true; kid.role = Role::Child;
		auto bk = c.ChooseBehavior(c.Judge(kid, {}, {}, 20.0), kid, {}, ctx);
		CHECK(bk == Behavior::ChildFollow || bk == Behavior::Curious || bk == Behavior::None, "children only harmless (%s)", BehaviorName(bk));
		BehaviorContext out = ctx; out.playerOutcast = true;
		CHECK(c.ChooseBehavior(jj, Npc(0x3002, Hold::WR, Role::Guard), {}, out) == Behavior::Hostile, "outcast: guards attack");
		// roles: guards salute heroes, beggars beg from the rich, priests bless the good
		int salutes = 0, begs = 0, blessings = 0, guardsReacting = 0;
		BehaviorContext rich = ctx; rich.playerGold = 5000;
		for (std::uint32_t i = 0; i < 300; ++i) {
			Listener g = Npc(0x4000 + i, Hold::WR, Role::Guard);
			auto bg = c.ChooseBehavior(c.Judge(g, {}, {}, 20.0), g, {}, ctx);
			if (bg != Behavior::None) ++guardsReacting;
			if (bg == Behavior::Salute) ++salutes;
			Listener b = Npc(0x5000 + i, Hold::WR, Role::Beggar);
			if (c.ChooseBehavior(c.Judge(b, {}, {}, 20.0), b, {}, rich) == Behavior::Beg) ++begs;
			Listener p = Npc(0x6000 + i, Hold::WR, Role::Priest);
			if (c.ChooseBehavior(c.Judge(p, {}, {}, 20.0), p, {}, ctx) == Behavior::Bless) ++blessings;
		}
		std::printf("    Wachen: %d reagieren, %d salutieren; Bettler %d; Priester segnen %d (Moral %.0f)\n", guardsReacting, salutes, begs, blessings, c.Moral());
		CHECK(guardsReacting == 0 || salutes * 2 >= guardsReacting, "guards mostly salute a hero");
		CHECK(begs > 0, "beggars approach a famous rich player");
	}

	// ---------------------------------------------------------------- 10 full playthrough: fame scale, titles
	{
		std::printf("[10] Alle Quests abgeschlossen\n");
		Core c = base;
		c.state.warSide["civilwar"] = "imperial";
		double day = 1;
		for (auto& q : c.data.quests) c.CheckQuest(q.edid, AllDone(), day += 1.5);
		auto t = c.UnlockedTitles(day);
		std::printf("    Ruhm %.0f, Moral %.0f, Deeds %zu, Titel %zu, Ansehen WR %.0f RE %.0f RI %.0f SO %.0f\n", c.state.fame, c.Moral(), c.state.deeds.size(), t.size(),
			c.HoldStanding(Hold::WR, day), c.HoldStanding(Hold::RE, day), c.HoldStanding(Hold::RI, day), c.HoldStanding(Hold::SO, day));
		CHECK(c.state.fame > 700 && c.state.fame <= 1000, "fame scale (%.0f)", c.state.fame);
		CHECK(std::find(t.begin(), t.end(), "hochthane") != t.end(), "all thanes");
		CHECK(std::find(t.begin(), t.end(), "drachenblut") != t.end(), "Dragonborn");
		CHECK(c.SetActiveTitle("erzmagier", day), "set title");
		int gold = 20000; std::string why;
		CHECK(c.BuyTitle("baron", gold, why) && gold == 14000, "buy baron: %s", why.c_str());
		CHECK(!c.BuyTitle("baron", gold, why), "not twice");

		// ---------------------------------------------------------------- 11 save/load
		std::printf("[11] Speichern/Laden\n");
		c.Prune(day);
		auto buf = c.Save();
		Core d = base;
		std::string e;
		CHECK(d.Load(buf, e), "load: %s", e.c_str());
		CHECK(d.Save() == buf, "round trip identical (%zu bytes)", buf.size());
		CHECK(d.state.deeds.size() == c.state.deeds.size() && d.state.fame == c.state.fame && d.state.activeTitle == "erzmagier", "state equal");
		auto bad = buf; bad.resize(bad.size() / 2);
		Core x = base;
		CHECK(!x.Load(bad, e), "truncated save rejected");
		std::printf("    %zu Bytes fuer %zu Taten\n", buf.size(), c.state.deeds.size());
	}

	// ---------------------------------------------------------------- 12 hood
	{
		std::printf("[12] Kapuze\n");
		Core c = base;
		c.CheckQuest("MQ104", AllDone(), 1.0);
		c.CheckQuest("C06", AllDone(), 1.0);
		Listener l = Npc(0x4444, Hold::WR, Role::Innkeeper);
		Appearance hood; hood.hooded = true;
		auto open = c.Judge(l, {}, {}, 10.0), hid = c.Judge(l, {}, hood, 10.0);
		std::printf("    ohne Kapuze %s (F %.1f) | mit Kapuze %s (F %.1f)\n", LevelName(open.level), open.familiarity, LevelName(hid.level), hid.familiarity);
		CHECK(hid.familiarity < open.familiarity * 0.5f, "hooded: strangers do not recognize you");
	}

	// ---------------------------------------------------------------- 13 ETHOS theft, statistics, rewards
	{
		std::printf("[13] ETHOS Diebstahl, Statistik, Belohnung\n");
		Core c = base;
		// unseen theft of 4 items: -3 moral (ETHOS), counted as one theft and 4 items, no news
		c.RecordTheft(4, 1.0, Hold::WR, {});
		CHECK(std::fabs(c.state.ethos + 3.0f) < 0.01f, "theft -3, ethos=%.1f", c.state.ethos);
		CHECK(c.Stat("thefts") == 1 && c.Stat("items_stolen") == 4 && c.Stat(EthosStat(1)) == 1, "theft counters");
		CHECK(c.state.deeds.empty(), "unseen theft is no news");
		// caught with cheap loot: bounty act adds news but no second -3
		float before = c.state.ethos;
		c.RecordAct("theft", 1.1, Hold::WR, { 0x1234 }, 30.0f);
		CHECK(std::fabs(c.state.ethos - before) < 0.01f, "being caught with cheap loot adds no moral, delta=%.1f", c.state.ethos - before);
		c.RecordAct("theft", 1.2, Hold::WR, { 0x1234 }, 1000.0f);
		CHECK(c.state.ethos < before - 4.9f, "valuable loot weighs more");

		// 1.3.4: seen raising the dead costs NecromancyPenalty (6) in all, at most 3 a day
		{
			float m0 = c.Moral();
			c.RecordAct("necromancy_seen", 1.3, Hold::WR, { 0x1234 });
			CHECK(std::fabs(c.Moral() - m0 + 6.0f) < 0.01f, "necromancy costs 6, delta=%.2f", c.Moral() - m0);
			c.RecordAct("necromancy_seen", 1.31, Hold::WR, { 0x1234 });
			c.RecordAct("necromancy_seen", 1.32, Hold::WR, { 0x1234 });
			float m3 = c.Moral();
			c.RecordAct("necromancy_seen", 1.33, Hold::WR, { 0x1234 });
			CHECK(std::fabs(c.Moral() - m3) < 0.01f, "fourth raising on one day costs nothing, delta=%.2f", c.Moral() - m3);
			c.settings.necromancyPenalty = 0;
			float mz = c.Moral();
			c.RecordAct("necromancy_seen", 3.0, Hold::WR, { 0x1234 });
			CHECK(std::fabs(c.Moral() - mz) < 0.01f, "NecromancyPenalty 0 = off");
			c.settings.necromancyPenalty = 6;
		}
		// statistics like ETHOS: a draugr in DraugrFaction and DraugrRace counts once
		KillInfo dr; dr.factions = { "DraugrFaction" }; dr.races = { "DraugrRace" }; dr.hostileAtDeath = true;
		c.RecordKill(dr, 2.0);
		CHECK(c.Stat(EthosStat(9)) == 1 && c.Stat(EthosStat(0)) == 1, "draugr counted once (%d)", c.Stat(EthosStat(9)));
		KillInfo hen; hen.races = { "ChickenRace" };
		c.RecordKill(hen, 2.0);
		CHECK(c.Stat(EthosStat(26)) == 1 && c.Stat(EthosStat(25)) == 1, "chicken = animal");
		KillInfo skel; skel.races = { "skeletonRace" };  // Skyrim writes this editor id with a small s (found in game 2026-12-18)
		c.RecordKill(skel, 2.0);
		CHECK(c.Stat(EthosStat(10)) == 1, "skeleton counted whatever the case of the race id");
		KillInfo farmer; farmer.isNPC = true;
		c.RecordKill(farmer, 2.0);
		CHECK(c.Stat(EthosStat(8)) == 1, "peaceful NPC = civilian");
		KillInfo bandit; bandit.isNPC = true; bandit.hostileAtDeath = true; bandit.factions = { "BanditFaction" };
		c.RecordKill(bandit, 2.0);
		CHECK(c.Stat(EthosStat(2)) == 1 && c.Stat(EthosStat(8)) == 1, "bandit is no civilian");
		c.settings.statistics = false;
		c.RecordKill(bandit, 2.0);
		CHECK(c.Stat(EthosStat(2)) == 1, "statistics off: not counted");
		c.ResetEthosStats();
		CHECK(c.Stat(EthosStat(0)) == 0 && c.Stat("thefts") == 1, "reset clears only ETHOS statistics");

		// rewards: ETHOS tiers
		c.state.ethos = 250; c.settings.rewards = true;
		CHECK(c.KillReward(0) == 2 && c.KillReward(1) == 100 && c.KillReward(2) == 200, "rewards %d/%d/%d", c.KillReward(0), c.KillReward(1), c.KillReward(2));
		c.state.ethos = 20;
		CHECK(c.KillReward(0) == 1 && c.KillReward(1) == 50, "minimum tier 1");
		c.settings.rewards = false;
		CHECK(c.KillReward(1) == 0, "rewards off");
	}

	{
		std::printf("[14] Tamriel Renown: Auren, Titel; SR Improved: Graue Gugel\n");
		Core c = base;
		c.settings.gameEffects = true;
		auto e = c.Effects(Hold::WR, 1.0);
		CHECK(e.speechBonus == 0 && e.sneakBonus == 0 && e.shoutCooldownMult == 1.0f && e.barterBand == 3, "unknown: no aura");
		c.settings.barterShared = true;
		CHECK(!c.Effects(Hold::WR, 1.0).barterHalved, "Economy Overhaul, normal prices: nothing to halve");
		c.settings.barterShared = false;
		{  // good standing in Whiterun (dungeons cleared and contracts kept there, word spread for a month): with Economy Overhaul the band is halved
			Core g = base;
			g.settings.gameEffects = true;
			for (int i = 0; i < 20; ++i) { g.RecordAct("dungeon_cleared", 1.0 + i, Hold::WR, { 0x99, 0x9A }); g.RecordAct("contract_fulfilled", 1.2 + i, Hold::WR, { 0x99 }); }
			for (auto& d : g.state.deeds) { d.moral = 25; d.news.brisanz = 80; d.news.reach = 2; }  // heroic deeds the whole hold talks about
			const auto full = g.Effects(Hold::WR, 40.0);
			g.settings.barterShared = true;
			const auto half = g.Effects(Hold::WR, 40.0);
			CHECK(full.barterBand < 3 && !full.barterHalved && half.barterHalved && half.barterBand == full.barterBand,
				"band %d, halved %d/%d (standing %.1f, deeds %zu)", full.barterBand, full.barterHalved, half.barterHalved, g.HoldStanding(Hold::WR, 40.0), g.state.deeds.size());
			CHECK(std::fabs((half.barterBuyMult - 1.0f) * 2.0f - (full.barterBuyMult - 1.0f)) < 0.001f, "buy %.3f -> %.3f (half the discount)", full.barterBuyMult, half.barterBuyMult);
		}
		{  // 1.3.1 AFDI: an artifact destroyed in the Aetherium Forge, with AFDI's own Reputation values or the act's
			Core f = base;
			Axes afdi; afdi.aedric = 5; afdi.law = -1; afdi.dependability = 2;
			const auto a0 = f.TotalAxes();
			CHECK(f.RecordAct("artifact_destroyed", 7.0, Hold::RI, {}, 0, &afdi) != 0, "AFDI deed recorded");
			const auto a1 = f.TotalAxes();
			CHECK(std::fabs(a1.aedric - a0.aedric - 5) < 0.01f && std::fabs(a1.law - a0.law + 1) < 0.01f && std::fabs(a1.dependability - a0.dependability - 2) < 0.01f,
				"AFDI's values used: aedric %.1f law %.1f dep %.1f", a1.aedric - a0.aedric, a1.law - a0.law, a1.dependability - a0.dependability);
			CHECK(f.state.deeds.back().news.topics == std::vector<std::string>{ "daedra" } && f.state.deeds.back().news.isNews(), "it is a daedra story");
			f.RecordAct("artifact_destroyed", 7.5, Hold::RI, {});
			CHECK(std::fabs(f.TotalAxes().aedric - a1.aedric - 2) < 0.01f, "without AFDI's values the act's own: %.1f", f.TotalAxes().aedric - a1.aedric);
		}
		{  // 1.3.4 (Nexus, Alternate Start): the dragon titles are marked; with dragon talk off nobody addresses you by them
			Core f = base;
			int marked = 0;
			for (auto& t : f.data.titles) marked += t.dragon ? 1 : 0;
			auto title = [&](const char* id) { return std::find_if(f.data.titles.begin(), f.data.titles.end(), [&](const TitleDef& t) { return t.id == id; }); };
			CHECK(marked == 6 && title("drachenblut")->dragon && title("drachenjaeger")->dragon && !title("held")->dragon, "dragon titles marked: %d", marked);
			Judgement j{}; j.level = Level::Admired;
			f.state.activeTitle = "drachenblut";
			CHECK(f.AddressFor(j, Npc(0x42, Hold::WR), 2.0) == "Dragonborn", "on: \"%s\"", f.AddressFor(j, Npc(0x42, Hold::WR), 2.0).c_str());
			f.settings.dragonTalk = false;
			CHECK(f.AddressFor(j, Npc(0x42, Hold::WR), 2.0).empty(), "off: \"%s\"", f.AddressFor(j, Npc(0x42, Hold::WR), 2.0).c_str());
			f.state.activeTitle = "held";
			CHECK(!f.AddressFor(j, Npc(0x42, Hold::WR), 2.0).empty(), "off, other title still said: \"%s\"", f.AddressFor(j, Npc(0x42, Hold::WR), 2.0).c_str());
		}
		{  // 1.3.4 Isekai Hero: the System's gift and ranks are stories without morality; rank S earns "Otherworlder"; a gifted skill floor is not reputation
			Core f = base;
			const float m0 = f.Moral(), fame0 = f.Fame();
			for (auto id : { "isekai_hero", "isekai_ascended", "isekai_rank_d", "isekai_rank_c", "isekai_rank_b", "isekai_rank_a", "isekai_rank_s" })
				CHECK(f.RecordAct(id, 8.0, Hold::WR, {}) != 0, "%s recorded", id);
			CHECK(std::fabs(f.Moral() - m0) < 0.01f, "no morality from the System: %.2f -> %.2f", m0, f.Moral());
			CHECK(f.Fame() > fame0 + 10.0f, "fame rises: %.1f -> %.1f", fame0, f.Fame());
			auto has = [&](const char* id) { auto u = f.UnlockedTitles(8.0); return std::find(u.begin(), u.end(), id) != u.end(); };
			CHECK(!has("isekai_rank_s"), "no Otherworlder before rank S");
			f.state.stats["isekai_rank"] = 6;
			CHECK(has("isekai_rank_s"), "rank S: Otherworlder");
			Core g = base, h = base;
			for (auto k : { "LightArmor", "HeavyArmor", "Block", "Marksman", "OneHanded", "TwoHanded", "Illusion", "Destruction", "Alteration", "Conjuration", "Restoration", "Enchanting" }) {
				g.state.stats[std::string("skill:") + k] = 100;  // an ASCENDED body counted as the player's own
				h.state.stats[std::string("skill:") + k] = 20;   // the same body with the gift taken off (IsekaiHero.cpp OwnSkill)
			}
			const auto ag = g.TotalAxes(), ah = h.TotalAxes();
			CHECK(ag.dependability > ah.dependability + 1.0f && ag.ambition > ah.ambition + 1.0f && ag.aedric > ah.aedric,
				"skills 100 vs own 20: dependability %.1f/%.1f ambition %.1f/%.1f aedric %.1f/%.1f", ag.dependability, ah.dependability, ag.ambition, ah.ambition, ag.aedric, ah.aedric);
		}
		{  // 1.3.3 Adventurers Guild: rank stories carry no morality; B stays in its hold, A and S travel
			Core f = base;
			const float m0 = f.Moral(), fame0 = f.Fame();
			for (auto id : { "ag_registered", "ag_rank_d", "ag_rank_c", "ag_rank_b", "ag_rank_a", "ag_rank_s", "ag_hold_stamp", "ag_rival_passed" })
				CHECK(f.RecordAct(id, 8.0, Hold::WR, {}) != 0, "%s recorded", id);
			CHECK(std::fabs(f.Moral() - m0) < 0.01f, "no morality from guild ranks: %.2f -> %.2f", m0, f.Moral());
			CHECK(f.Fame() > fame0 + 20.0f, "fame rises: %.1f -> %.1f", fame0, f.Fame());
			auto deed = [&](const char* k) -> const Deed& { return *std::find_if(f.state.deeds.begin(), f.state.deeds.end(), [&](const Deed& d) { return d.key == k; }); };
			CHECK(f.Coverage(deed("ag_rank_b"), Hold::WR, 30.0) > 0.0f && f.Coverage(deed("ag_rank_b"), Hold::RI, 60.0) == 0.0f,
				"rank B: Whiterun %.2f, Riften %.2f", f.Coverage(deed("ag_rank_b"), Hold::WR, 30.0), f.Coverage(deed("ag_rank_b"), Hold::RI, 60.0));
			CHECK(f.Coverage(deed("ag_rank_s"), Hold::RI, 60.0) > 0.0f, "rank S reaches Riften: %.2f", f.Coverage(deed("ag_rank_s"), Hold::RI, 60.0));
		}
		{  // 1.2.1 fair landlord: low rent +1 morality (+1 more from dependability), praised in the hold, once a day
			Core f = base;
			const float m0 = f.Moral();
			f.RecordAct("fair_rent", 5.0, Hold::WR, {});
			f.RecordAct("fair_rent", 5.2, Hold::WR, {});
			CHECK(std::fabs(f.Moral() - m0 - 2.0f) < 0.01f, "fair rent once a day (+1 and dependability): %.2f", f.Moral() - m0);
			f.RecordAct("fair_rent", 6.5, Hold::WR, {});
			CHECK(std::fabs(f.Moral() - m0 - 4.0f) < 0.01f, "next day again: %.2f", f.Moral() - m0);
			CHECK(f.state.deeds.back().news.topics == std::vector<std::string>{ "charity" }, "the tenants tell it as charity");
			CHECK(f.Valence(f.state.deeds.back(), Listener{}) > 0, "the story speaks well of you");
		}
		{  // 1.2.1 owning property is morally neutral: buying, expanding and selling cost no morality, only rent does
			Core f = base;
			const float m0 = f.Moral();
			f.RecordAct("property_bought", 5.0, Hold::WR, {});
			f.RecordAct("property_upgraded", 5.1, Hold::WR, {});
			f.RecordAct("property_sold", 5.2, Hold::WR, {});
			CHECK(std::fabs(f.Moral() - m0) < 0.01f, "property neutral: %.2f", f.Moral() - m0);
			f.RecordAct("rent_gouging", 6.0, Hold::WR, {});
			CHECK(f.Moral() < m0 - 1.0f, "gouging still costs: %.2f", f.Moral() - m0);
		}
		{  // Immersive Speechcraft deeds (ModLinks topics): mugging -8 up to 3 a day, gifts +1
			Core d = base;
			const float m0 = d.Moral();
			for (int i = 0; i < 3; ++i) d.RecordAct("mugging", 1.0 + i * 0.001, Hold::WR, { 0x99 });
			const float m3 = d.Moral();
			d.RecordAct("mugging", 1.01, Hold::WR, { 0x99 });
			CHECK(m3 < m0 - 20.0f && d.Moral() == m3, "mugging: 3 a day count, the 4th not (%.1f, %.1f)", m3 - m0, d.Moral() - m3);
			const float m1 = d.Moral();
			d.RecordAct("gift_given", 1.1, Hold::WR, { 0x99 });
			CHECK(d.Moral() > m1, "gift: a little better (%.1f)", d.Moral() - m1);
		}
		c.state.fame = 260; c.state.axes.crime = 210; c.state.stats["dragons"] = 2;
		e = c.Effects(Hold::WR, 1.0);
		CHECK(e.speechBonus == 4 && e.sneakBonus == 12 && e.pickpocketBonus == 10, "fame 260 / infamy 210: speech %.0f sneak %.0f", e.speechBonus, e.sneakBonus);
		CHECK(std::fabs(e.shoutCooldownMult - 0.92f) < 0.001f, "fame 200 + 2 dragons: shout x0.92 (%.2f)", e.shoutCooldownMult);
		// title alternatives (any): Companions membership unlocks the Harbinger title without C06
		auto has = [&](const char* id) { auto u = c.UnlockedTitles(1.0); return std::find(u.begin(), u.end(), id) != u.end(); };
		CHECK(!has("herold"), "no harbinger yet");
		c.state.stats["member:CompanionsFaction"] = 1;
		CHECK(has("herold"), "companion member -> harbinger");
		c.state.stats["dragons"] = 3;
		CHECK(has("drachenjaeger"), "3 dragons -> dragonslayer");
		// Gray Cowl: the deed belongs to the Gray Fox
		const float fame = c.state.fame;
		c.disguised = true;
		KillInfo guard; guard.isNPC = true; guard.isGuard = true;
		c.RecordKill(guard, 2.0);
		CHECK(c.state.fame == fame && c.Stat("grayfox_deeds") == 1, "cowl: no fame for the player (%.1f)", c.state.fame);
		bool secret = true;
		for (auto& d : c.state.deeds) secret &= d.news.vis == Vis::Secret;
		CHECK(secret, "cowl: the story is only a secret");
		CHECK(c.state.ethos < 0, "cowl: the soul still pays (%.1f)", c.state.ethos);
		// ShadowMask: the masked outlaw's deeds come back to the player when a guard sees the unmasking
		c.disguised = true; c.maskedOutlaw = true;
		KillInfo seen = guard; seen.witnesses = { 0x99 };  // seen by someone: a public story once it is known who did it
		c.RecordKill(seen, 2.5);
		CHECK(c.Stat("outlaw_deeds") == 1 && c.state.fame == fame, "mask: deed kept for the outlaw, no fame (%.1f)", c.state.fame);
		c.disguised = false; c.maskedOutlaw = false;
		const auto before = c.state.deeds.size();
		const int n = c.UnmaskOutlaw(3.0, Hold::WR, { 0x1234 });
		bool back = false, news = false;
		for (auto& d : c.state.deeds) { if (d.key == "outlaw_unmasked") news = true; }
		for (auto& d : c.state.deeds) if (d.day == 2.5 && d.news.vis != Vis::Secret) back = true;
		CHECK(n == 1 && back && news && c.state.deeds.size() == before + 1 && c.state.fame > fame, "unmasked: %d deed(s), back %d news %d deeds +%d, fame %.1f", n, back, news, (int)(c.state.deeds.size() - before), c.state.fame);
		CHECK(c.UnmaskOutlaw(3.1, Hold::WR, {}) == 0, "nothing left for the outlaw after that");
	}

	{
		std::printf("[15] Skyrim Reputation: Statistik-Anteile der Achsen (srstats.json), Graue Gugel, Thalmor\n");
		auto near_ = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
		Core c = base;
		CHECK(base.data.srStats.rules.size() >= 30, "srstats rules=%zu", base.data.srStats.rules.size());
		CHECK(near_(c.StatAxes().fame, 0) && near_(c.TotalAxes().crime, 0), "no stats: no stat axes");
		// fame: min(stat, Max) / Nom, recomputed from the current values
		c.AddGameStat("Quests Completed", 1.0, 40);          // 40/20 = 2
		c.SetGameStat("Locations Discovered", 120);          // 120/60 = 2
		c.AddGameStat("People Killed", 1.0, 5000);           // cap 1000 -> 10
		CHECK(near_(c.StatAxes().fame, 14), "fame terms 2+2+10 = %.2f", c.StatAxes().fame);
		c.SetGameStat("Locations Discovered", 120);
		CHECK(near_(c.StatAxes().fame, 14), "a repeated push does not add up (%.2f)", c.StatAxes().fame);
		CHECK(near_(c.Fame(), 28), "Fame() = deeds + 2 x stat fame (%.1f)", c.Fame());
		// crime: Murders/10 - Days Jailed/5, the total never drops below 0
		c.SetGameStat("Murders", 30);
		CHECK(c.SetGameStat("Days Jailed", 50) == 0, "first poll: no rise");
		CHECK(near_(c.StatAxes().crime, -7) && near_(c.TotalAxes().crime, 0), "jail outweighs: crime %.2f / total %.2f", c.StatAxes().crime, c.TotalAxes().crime);
		CHECK(c.SetGameStat("Days Jailed", 53) == 3, "three more days in jail");
		c.state.axes.crime = 20;
		CHECK(near_(c.TotalAxes().crime, 20 + 3 - 10.6f), "quest crime 20 + 3 - 10.6 = %.2f", c.TotalAxes().crime);
		// skills: WarriorSkill = int((LA+HA+Block+Marksman/2+OneHanded/2+TwoHanded)/5) / 5, ArcaneMastery the same for magic
		for (auto [k, v] : { std::pair{ "skill:LightArmor", 50 }, { "skill:HeavyArmor", 50 }, { "skill:Block", 50 }, { "skill:Marksman", 40 }, { "skill:OneHanded", 60 }, { "skill:TwoHanded", 50 }, { "skill:Illusion", 17 } })
			c.state.stats[k] = v;
		CHECK(near_(c.StatAxes().dependability, 10), "warrior skill 50 -> dependability 10 (%.2f)", c.StatAxes().dependability);
		CHECK(near_(c.StatAxes().ambition, 0.6f), "arcane int(17/5)=3 -> 0.6 (%.2f)", c.StatAxes().ambition);
		// race (SR RaceScore): a Breton starts crime +1, ambition +1, aedric +1; RacePrejudice scales only the bad part
		{
			Core r = base;
			r.state.stats["race:BretonRace"] = 1;
			CHECK(near_(r.StatAxes().crime, 1) && near_(r.StatAxes().ambition, 1) && near_(r.StatAxes().aedric, 1), "breton 1/1/1 (%.2f %.2f %.2f)", r.StatAxes().crime, r.StatAxes().ambition, r.StatAxes().aedric);
			r.settings.racism = 0;
			CHECK(near_(r.StatAxes().crime, 0) && near_(r.StatAxes().aedric, 1), "prejudice off: crime %.2f, aedric stays %.2f", r.StatAxes().crime, r.StatAxes().aedric);
			r.state.stats.clear();
			r.state.stats["race:DarkElfRace"] = 1;
			r.settings.racism = 1.5f;
			CHECK(near_(r.StatAxes().daedric, 7.5f), "dunmer daedric 5 x 1.5 = %.2f", r.StatAxes().daedric);
			r.state.stats["skill:Conjuration"] = 100;
			CHECK(near_(r.StatAxes().daedric, 7.5f), "conjuration skill alone is not daedric (%.2f)", r.StatAxes().daedric);
		}
		const Axes t = c.TotalAxes();
		CHECK(near_(c.Moral(), std::clamp(c.state.ethos + t.MoralScore() * c.settings.axisToMoral, -500.0f, 500.0f)), "moral uses quest + stat axes");
		// Gray Cowl (SRTStatTracker): what is gathered under the cowl is subtracted, Books Read is kept
		c.SetGameStat("Bribes", 10);
		c.disguised = true;
		c.SetGameStat("Bribes", 10);
		c.SetGameStat("Bribes", 30);
		CHECK(c.GameStat("Bribes") == 10, "cowl on: bribes stay 10 (%d)", c.GameStat("Bribes"));
		c.AddGameStat("People Killed", 2.0);
		c.AddGameStat("Books Read", 2.0);
		c.disguised = false;
		c.SetGameStat("Bribes", 30);
		c.SetGameStat("Bribes", 35);
		CHECK(c.GameStat("Bribes") == 15, "cowl off: 35 - 20 hidden = %d", c.GameStat("Bribes"));
		CHECK(c.GameStat("People Killed") == 5000 && c.GameStat("Books Read") == 1, "kills under the cowl not counted, books are");
		// seeding from QueryStat: once per save
		c.SeedGameStat("Undead Killed", 300);
		c.SeedGameStat("Undead Killed", 999);
		c.AddGameStat("Undead Killed", 3.0);
		CHECK(c.GameStat("Undead Killed") == 301, "seeded once, then counted (%d)", c.GameStat("Undead Killed"));
		// Thalmor: kills * 0.1 + quest enemy points > 5
		Core th = base;
		KillInfo k; k.isNPC = true; k.wasHostileBeforeCombat = true; k.hostileAtDeath = true; k.factions = { "ThalmorFaction" };
		std::uint32_t id = 0;
		for (int i = 0; i < 30; ++i) id = th.RecordKill(k, 1.0 + i * 0.01);
		CHECK(th.Stat("thalmor_killed") == 30 && near_(th.ThalmorEnemyScore(), 3) && !th.ThalmorEnemy(), "30 kills = 3 (%.2f)", th.ThalmorEnemyScore());
		CHECK(DeedById(th, id).key == "thalmor", "thalmor kill rule (%s)", DeedById(th, id).key.c_str());
		th.CheckQuest("MQ201", AllDone(), 2.0);
		CHECK(th.Stat("flag:ThalmorQuestEnemy") == 5 && th.ThalmorEnemy(), "MQ201 +5 -> enemy (%.1f)", th.ThalmorEnemyScore());
		th.CheckQuest("FreeformMarkarthM", AllDone(), 2.0);
		CHECK(th.Stat("flag:ThalmorQuestEnemy") == 4, "FreeformMarkarthM -1 (%d)", th.Stat("flag:ThalmorQuestEnemy"));
		// new producers: jail act, pickpocket caught, donations count their title statistics
		Core b = base;
		b.RecordAct("temple_donation", 1.0, Hold::WR, {}, 250);
		b.RecordAct("bard_song", 1.0, Hold::WR, {}, 100);
		b.RecordAct("shout_in_town", 1.0, Hold::WR, { 7 });
		CHECK(b.Stat("temple_donations_gold") == 250 && b.Stat("bard_songs_paid") == 1 && b.Stat("shouts_in_town") == 1, "title stats from acts");
		CHECK(b.RecordAct("jail", 1.0, Hold::WR, {}, 3) != 0 && b.RecordAct("pickpocket_caught", 1.0, Hold::WR, { 7 }) != 0, "jail / pickpocket acts");
	}

	// ---------------------------------------------------------------- paid rumours and rumour attacks
	{
		std::printf("[rumours]\n");
		CHECK(Core::RumourPrice(1) == 150 && Core::RumourPrice(2) == 400 && Core::RumourPrice(3) == 1000, "prices");
		CHECK(Core::RumourChance(1, Role::Beggar, false) == 35 && Core::RumourChance(3, Role::Bard, true) == 95, "chances %d %d",
			Core::RumourChance(1, Role::Beggar, false), Core::RumourChance(3, Role::Bard, true));
		Core c = base;
		Deed m; m.key = "civilian"; m.day = 1; m.moral = -20; m.news.origin = Hold::WR; m.news.brisanz = 60; m.news.reach = 2; m.news.topics = { "murder" };
		const auto id = c.AddDeed(m);
		CHECK(c.DarkRumours(Hold::WR, 1.0).empty(), "not known yet on the same day");
		auto dark = c.DarkRumours(Hold::WR, 20.0);
		CHECK(dark.size() == 1 && dark[0].deedId == id && dark[0].strength >= 0.4f, "murder known after 19 days (%zu, %.2f)", dark.size(), dark.empty() ? 0.f : dark[0].strength);
		Deed slay; slay.key = "vampire_slain"; slay.day = 1; slay.moral = 5; slay.news.origin = Hold::WR; slay.news.brisanz = 60; slay.news.topics = { "vampire" };
		c.AddDeed(slay);
		CHECK(c.DarkRumours(Hold::WR, 20.0).size() == 1, "slaying a vampire is no dark story");
		// attacks: a bold, decent commoner, some hours tried
		Judgement j; j.level = Level::Neutral;
		BehaviorContext bc; bc.darkRumour = 1.0f; bc.rumourAttackOk = true;
		int mobs = 0, guards = 0, blocked = 0;
		for (int h = 0; h < 400; ++h) {
			bc.now = 20.0 + h / 24.0;
			Listener l = Npc(0x5000 + h, Hold::WR); l.boldness = 0.9f; l.goodness = 0.5f;
			mobs += c.ChooseBehavior(j, l, {}, bc) == Behavior::Mob;
			Listener g = Npc(0x5000 + h, Hold::WR, Role::Guard); g.boldness = 0.9f; g.goodness = 0.5f;
			guards += c.ChooseBehavior(j, g, {}, bc) == Behavior::Mob;
			BehaviorContext no = bc; no.rumourAttackOk = false;
			blocked += c.ChooseBehavior(j, l, {}, no) == Behavior::Mob;
		}
		CHECK(mobs >= 30 && mobs <= 100 && guards == 0 && blocked == 0, "about 15 %% attack (%d / 400), guards %d, after today's attack %d", mobs, guards, blocked);
		// paid counter-rumour against the murder story
		std::string why;
		const float b0 = DeedById(c, id).news.brisanz;
		CHECK(c.StartRumour("deed:" + std::to_string(id), 3, Role::Bard, Hold::WR, true, 20.0, why), "start: %s", why.c_str());
		CHECK(!c.StartRumour("deed:" + std::to_string(id), 1, Role::Bard, Hold::WR, true, 20.0, why), "only one at a time");
		CHECK(!c.StartRumour("deed:999999", 1, Role::Bard, Hold::WR, true, 20.0, why), "unknown deed");
		CHECK(c.PendingRumours().size() == 1 && c.PendingRumours()[0].chance == 95 && c.Stat("rumours_gold") == 1000, "pending");
		CHECK(c.SettleRumours(20.5).empty(), "not yet: a day");
		auto msg = c.SettleRumours(21.0);
		CHECK(msg.size() == 1 && c.PendingRumours().empty(), "settled after a day (%zu)", msg.size());
		const float b1 = DeedById(c, id).news.brisanz;
		const bool caught = c.Stat("rumours_caught") == 1, believed = c.Stat("rumours_believed") == 1;
		CHECK(caught || believed || b1 == b0, "one outcome");
		if (believed) CHECK(std::fabs(b1 - b0 * 0.3f) < 0.01f, "believed: the story weakens (%.1f -> %.1f)", b0, b1);
		// many tries: the odds hold (tier 2, beggar: 60 % told, 15 % caught first)
		int ok = 0, got = 0;
		for (int i = 0; i < 300; ++i) {
			Core t = base;
			const double day = 30.0 + i * 1.37;
			t.StartRumour("vampire", 2, Role::Beggar, Hold::RI, false, day, why);
			t.SettleRumours(day + 1.0);
			ok += t.Stat("susp_counter:vampire") == 30;
			got += t.Stat("rumours_caught") == 1;
		}
		CHECK(ok > 120 && ok < 195 && got > 25 && got < 75, "vampire tier 2: believed %d / 300 (about 51 %%), caught %d (about 15 %%)", ok, got);
		// praise: everybody approves
		Core pr = base;
		for (int i = 0; i < 40; ++i) {
			pr.StartRumour("praise", 3, Role::Bard, Hold::WR, true, 1.0 + i * 2, why);
			pr.SettleRumours(2.0 + i * 2);
		}
		CHECK(pr.Stat("rumours_believed") > 25 && pr.HoldStanding(Hold::WR, 90.0) > 5.0f, "paid praise lifts standing (%d told, %.1f)", pr.Stat("rumours_believed"), pr.HoldStanding(Hold::WR, 90.0));
	}

	// ---------------------------------------------------------------- a dark soul makes people flee
	{
		std::printf("[F] Flucht\n");
		Core c = base;
		c.state.ethos = -500;  // outcast off here: only the fear
		c.settings.outcast = false;
		BehaviorContext ctx; ctx.now = 20.0;
		Appearance dark; dark.ethosPhase = -8; dark.glowingEyes = true;
		int fled = 0, guards = 0, bold = 0;
		for (std::uint32_t i = 0; i < 400; ++i) {
			Listener l = Npc(0x4000 + i, Hold::WR); l.boldness = 0.3f;
			fled += c.ChooseBehavior(c.Judge(l, {}, dark, 20.0), l, dark, ctx) == Behavior::Fear;
			Listener g = Npc(0x4000 + i, Hold::WR, Role::Guard); g.boldness = 0.3f;
			guards += c.ChooseBehavior(c.Judge(g, {}, dark, 20.0), g, dark, ctx) == Behavior::Fear;
			Listener b = Npc(0x4000 + i, Hold::WR); b.boldness = 0.9f;
			bold += c.ChooseBehavior(c.Judge(b, {}, dark, 20.0), b, dark, ctx) == Behavior::Fear;
		}
		Core n = base; n.state.ethos = -200;
		int none = 0;
		for (std::uint32_t i = 0; i < 400; ++i) { Listener l = Npc(0x4000 + i, Hold::WR); l.boldness = 0.3f; none += n.ChooseBehavior(n.Judge(l, {}, dark, 20.0), l, dark, ctx) == Behavior::Fear; }
		std::printf("    Moral -500: %d/400 fliehen (Wachen %d, Mutige %d); Moral -200: %d\n", fled, guards, bold, none);
		CHECK(fled > 160 && fled < 300 && guards == 0 && bold == 0 && none == 0, "dark soul: about 60 %% flee, never guards or the bold, nobody above -300");
	}

	// ---------------------------------------------------------------- relationship stories (Heartbound)
	{
		std::printf("[R] Beziehungsgeruechte\n");
		Core c = base;
		{  // a nobody: only the witnesses know, nobody else cares
			Core n = base;
			auto nid = n.RecordAct("affair_discovered", 10.0, Hold::WR, { 0x700 });
			int heard = 0;
			for (std::uint32_t k = 0; k < 400; ++k) heard += !n.StoriesHeard(Npc(0x1000 + k, Hold::WR), 30.0).empty();
			CHECK(heard == 0 && !n.StoriesHeard(Npc(0x700, Hold::WR), 11.0).empty() && n.Gossip(Hold::WR, 30.0).empty(), "unknown: nobody talks about it (%d, deed %u)", heard, nid);
			Core m2 = base;
			m2.state.fame = 150;
			m2.RecordAct("affair_discovered", 10.0, Hold::WR, { 0x700 });
			int wr2 = 0, re2 = 0;
			for (std::uint32_t k = 0; k < 400; ++k) {
				wr2 += !m2.StoriesHeard(Npc(0x1000 + k, Hold::WR), 16.0).empty();
				re2 += !m2.StoriesHeard(Npc(0x1000 + k, Hold::RE), 16.0).empty();
			}
			std::printf("    Ruhm 150: Weisslauf %d/400, Reach %d/400\n", wr2, re2);
			CHECK(wr2 > 10 && re2 == 0, "a bit known: talk in the hold only");
		}
		c.state.fame = 400;  // well known: it spreads
		// seen affair in Whiterun: the betrayed wife (0x700) saw it, a stranger in Whiterun hears later, Markarth (one hop) a bit
		const std::uint32_t wife = 0x700;
		auto id = c.RecordAct("affair_discovered", 10.0, Hold::WR, { wife });
		c.SetAbout(id, wife);
		CHECK(id && c.About(id) == wife, "about remembered");
		auto sw = c.StoriesHeard(Npc(wife, Hold::WR), 10.1);
		CHECK(sw.size() == 1 && sw[0].witnessed && sw[0].about == wife && sw[0].act == "affair_discovered" && sw[0].strength > 0.9f, "the wife knows it at once");
		int wr = 0, re = 0;
		for (std::uint32_t n = 0; n < 400; ++n) {
			wr += !c.StoriesHeard(Npc(0x1000 + n, Hold::WR), 16.0).empty();
			re += !c.StoriesHeard(Npc(0x1000 + n, Hold::RE), 16.0).empty();
		}
		std::printf("    nach 6 Tagen gehoert: Weisslauf %d/400, Reach %d/400\n", wr, re);
		CHECK(wr > 80 && re > 0 && re < wr, "spreads in Whiterun, less in the Reach");
		auto g = c.Gossip(Hold::WR, 16.0);
		CHECK(!g.empty() && g[0].deedId == id, "gossip page lists it");
		CHECK(c.HoldStanding(Hold::WR, 16.0) < 0, "standing in Whiterun drops (%.1f)", c.HoldStanding(Hold::WR, 16.0));
		// a counter-rumour weakens it for those who hear it
		float s0 = 0;
		for (std::uint32_t n = 0; n < 400 && s0 == 0; ++n) if (auto v = c.StoriesHeard(Npc(0x1000 + n, Hold::WR), 16.0); !v.empty()) s0 = v[0].strength;
		for (auto& d : c.state.deeds) if (d.id == id) d.news.brisanz *= 0.3f;
		float s1 = 0;
		for (std::uint32_t n = 0; n < 400 && s1 == 0; ++n) if (auto v = c.StoriesHeard(Npc(0x1000 + n, Hold::WR), 16.0); !v.empty()) s1 = v[0].strength;
		CHECK(s1 < s0, "counter-rumour lowers strength (%.2f -> %.2f)", s0, s1);
		// good stories are no gossip; a marriage is a story
		Core m = base;
		auto mid = m.RecordAct("marriage", 5.0, Hold::RI, { 0x800 });
		CHECK(m.Gossip(Hold::RI, 20.0).empty() && !m.StoriesHeard(Npc(0x800, Hold::RI), 6.0).empty(), "marriage: story, not gossip (%u)", mid);
		// friendliness: rogues like a bad name as a mate, decent people do not
		Core e = base;
		e.state.fame = 400;
		for (int i = 0; i < 12; ++i) e.RecordAct("partner_mistreated", 2.0 + i, Hold::RI, { 0x900 });
		e.RecordAct("friend_betrayed", 3.0, Hold::RI, { 0x900 });
		Listener thief = Npc(0x901, Hold::RI, Role::Commoner, -0.6f); thief.factions = kFacThieves;
		Listener priest = Npc(0x902, Hold::RI, Role::Priest, 0.8f);
		auto jt = e.Judge(thief, {}, {}, 40.0), jp = e.Judge(priest, {}, {}, 40.0);
		auto ft = e.Relationship(jt, thief, {}).friendliness, fp = e.Relationship(jp, priest, {}).friendliness;
		std::printf("    friendliness: Dieb %.1f (score %.2f), Priester %.1f (score %.2f)\n", ft, jt.score, fp, jp.score);
		CHECK(ft > fp, "a thief likes the rogue more than a priest does");
	}

	// [E] property economy 1.1 (after Tamriel Estates)
	{
		using namespace Legende::Econ;
		std::printf("[E] Besitz 1.1\n");
		CHECK(UpgradeCost(53000, 2) == 47700 && UpgradeCost(53000, 4) == 159000 && UpgradeCost(53000, 5) == 0, "upgrade costs %d %d", UpgradeCost(53000, 2), UpgradeCost(53000, 4));
		CHECK(GuardCost(10000, 1) == 1800 && GuardCost(10000, 3) == 7200 && GuardCost(10000, 4) == 0, "guard costs");
		CHECK(GuardWageWeek(300, 1) == 24 && GuardWageWeek(5300, 3) == 1325 && GuardWageWeek(5300, 0) == 0, "wages %d", GuardWageWeek(5300, 3));
		// events: deterministic, all kinds appear, steady about a third
		int seen[(int)Event::Count]{}, changes = 0;
		for (int d = 0; d < 4000; ++d) { ++seen[(int)EventOn(d)]; if (d && EventOn(d) != EventOn(d - 1)) { ++changes; CHECK(d % kEventDays == 0, "event changes only every 4 days (day %d)", d); } }
		bool all = true; for (int i = 0; i < (int)Event::Count; ++i) all = all && seen[i] > 0;
		std::printf("    steady %d/4000, festival %d, bandits %d, changes %d\n", seen[0], seen[1], seen[6], changes);
		CHECK(all && seen[0] > 900 && seen[0] < 2000, "event mix");
		CHECK(EventOn(17) == EventOn(17) && EventDaysLeft(16) == 4 && EventDaysLeft(19) == 1, "event days");
		CHECK(EventIncome(Event::OreBonanza, "mine") > 1.2f && EventIncome(Event::OreBonanza, "inn") == 1.0f, "event income by type");
		// raids: guards cut the risk, a dragon and cleared dungeons too, never above 45 %
		const float r0 = RaidChance("mine", 0, Event::Steady, false, 0), r3 = RaidChance("mine", 3, Event::Steady, false, 0);
		CHECK(r0 > 0.06f && r3 < 0.006f, "mine risk %.3f -> %.4f", r0, r3);
		CHECK(RaidChance("mine", 0, Event::BanditSurge, false, 0) > r0 && RaidChance("mine", 0, Event::Steady, true, 6) < r0 * 0.5f, "surge up, dragon + clears down");
		CHECK(RaidChance("special", 0, Event::BanditSurge, false, 0) == 0.0f && RaidChance("house", 0, Event::Steady, false, 0) < r0, "special never, house rarely");
		CHECK(RaidLoss(1000, 0) == 600 && RaidLoss(1000, 3) == 90, "raid loss");
		// guards pay off for a mine: expected weekly loss + wage, as a share of income
		auto cost = [&](int g) { const float raids = RaidChance("mine", g, Event::Steady, false, 0) * 7; return kGuardWage[g] + raids * (0.6f * kGuardLoss[g] + 0.5f * kDamageDays / 7.0f) * (g == 3 ? 1 - kRepelChance : 1); };
		std::printf("    mine weekly cost share: none %.2f, watch %.2f, garrison %.2f, elite %.2f\n", cost(0), cost(1), cost(2), cost(3));
		CHECK(cost(1) < cost(0) && cost(2) < cost(0), "guards worth it on a mine");
		CHECK(Synergy(1) == 0.0f && Synergy(2) > 0.07f && Synergy(9) <= 0.24f, "hold synergy");
		CHECK(BountyCut(50) == 0.0f && BountyCut(100) > 0.07f && BountyCut(5000) <= 0.35f, "bounty cut");
		CHECK(CrateCount(3, 1) == 3 && CrateCount(3, 4) == 9 && HasCrates("farm") && !HasCrates("house"), "crates");
		CHECK(std::string(Raiders("RE")) == "Forsworn" && std::string(Raiders("HJ")) == "Vampires", "raiders by hold");
	}

	std::printf("\n%d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
