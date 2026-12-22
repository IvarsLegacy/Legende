// Legende - vampire / werewolf suspicion with Skyrim Reputation's rules (docs/SR-Verdacht-Spezifikation.md).
//  component Adj = max(0, raw * mult / nom - dec); total = min(100, sum); suspicion 0..9 = buckets of total * dampener
//  against 10..90 % of 100; dampener by the aedric/daedric pair (1: .75, 2: .80, 3: .85, 0: .90, daedric: none).
//  dec grows every 6 game hours by p * Adj while Adj is above the component's floor (SR: one step per location change;
//  here each elapsed 6 h step is caught up, at most 40 at once). A cure resets dec so the component sits at its floor.
// Not taken over (no source in Legende): blood magic seen, werewolf feeds, villager comments / guard incidents raised by
// SR's own dialogue lines, and the never-used Ext* hooks.
#include "Plugin.h"

#include <cmath>

namespace LGD
{
	using namespace Legende;
	namespace
	{
		SuspicionT g_susp;
		bool       g_lastVampire = false, g_lastBeast = false, g_lastVL = false;
		int        g_enemyDawnguard = -1, g_enemyVigilants = -1;

		struct Comp { const char* key; float nom, mult, floor, p; };
		// raw counter = core stat "susp:<key>"; Nom / Mult / floor / rate from the spec tables
		constexpr Comp kVamp[] = { { "necks", 3, 1, 10, 0.00567f }, { "vl_transform", 4, 1, 8, 0.004f }, { "vl_seen", 1, 15, 15, 0.051f } };
		constexpr Comp kWere[] = { { "mauls", 10, 1, 3, 0.0032f }, { "ww_transform", 6, 1, 5, 0.0015f }, { "ww_seen", 1, 15, 15, 0.051f } };

		int   St(const std::string& k) { return Engine().Stat(k); }
		void  SetSt(const std::string& k, int v) { Engine().state.stats[k] = v; }
		float Dec(const char* key) { return St(std::string("susp_dec:") + key) / 1000.0f; }
		void  SetDec(const char* key, float v) { SetSt(std::string("susp_dec:") + key, static_cast<int>(std::lround(v * 1000.0f))); }
		float Raw(const char* key) { return static_cast<float>(St(std::string("susp:") + key)); }
		float Adj(const Comp& c) { return std::max(0.0f, Raw(c.key) * c.mult / c.nom - Dec(c.key)); }

		float AxisPair(float a, float b)  // same as Game.cpp (SR's SetAedricDaedricGlobal)
		{
			if (a > 2.3f * b) return 1;
			if (a > 1.7f * b) return 2;
			if (a > 1.1f * b) return 3;
			if (b > 2.3f * a) return 6;
			if (b > 1.7f * a) return 5;
			if (b > 1.1f * a) return 4;
			return 0;
		}

		int Bucket(float total)
		{
			const int   ad = static_cast<int>(AxisPair(Engine().TotalAxes().aedric, Engine().TotalAxes().daedric));
			const float damp = ad == 1 ? 0.75f : ad == 2 ? 0.80f : ad == 3 ? 0.85f : ad == 0 ? 0.90f : 1.0f;
			const float v = total * damp;
			for (int s = 9; s >= 1; --s)
				if (v >= 10.0f * s) return s;
			return 0;
		}

		void Calibrate(const Comp& c)  // cure: drop the component to its floor at once
		{
			SetDec(c.key, std::max(0.0f, Raw(c.key) * c.mult / c.nom - c.floor));
		}

		void Step(const Comp& c)
		{
			const float a = Raw(c.key) * c.mult / c.nom - Dec(c.key);
			if (a > c.floor) SetDec(c.key, Dec(c.key) + a * c.p);
		}

		void DecaySteps(double now)
		{
			const double last = St("susp:laststep") / 100.0;
			if (last <= 0) { SetSt("susp:laststep", static_cast<int>(now * 100.0)); return; }
			int steps = static_cast<int>((now - last) / 0.25);
			if (steps <= 0) return;
			const int done = std::min(steps, 40);
			for (int i = 0; i < done; ++i) {
				for (auto& c : kVamp) Step(c);
				for (auto& c : kWere) Step(c);
			}
			SetSt("susp:laststep", static_cast<int>((last + steps * 0.25) * 100.0));
		}

		bool FullMoon()
		{
			auto cal = RE::Calendar::GetSingleton();
			if (!cal) return false;
			const int day = static_cast<int>(cal->GetDaysPassed()) + (cal->GetHour() >= 12.0f ? 1 : 0);
			const int m = day % 24;
			return m >= 1 && m <= 3;
		}

		// stat: remembers in the save that Legende made this faction hostile. After loading (last = -1) only a faction Legende
		// turned hostile is made peaceful again - Skyrim's own hostility (quests, crimes) is never touched.
		void SetEnemy(const char* faction, bool enemy, int& last, const char* stat = nullptr)
		{
			const int want = enemy ? 1 : 0;
			if (last < 0 && stat) last = St(stat) > 0 ? 1 : 0;
			if (last == want) return;
			if (stat) SetSt(stat, want);
			auto f = FormAs<RE::TESFaction>(faction);
			if (!f) return;
			last = want;
			SKSE::GetTaskInterface()->AddTask([f, enemy] {
				auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (!vm) return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
				auto args = RE::MakeFunctionArguments(static_cast<RE::TESFaction*>(f), static_cast<bool>(enemy));
				vm->DispatchStaticCall(RE::BSFixedString("LGD_Main"), RE::BSFixedString("SetPlayerEnemy"), args, cb);
				delete args;
			});
			spdlog::info("suspicion: {} {} the player", faction, enemy ? "turns against" : "makes peace with");
		}
	}

	const SuspicionT& Verdacht() { return g_susp; }

	std::vector<DarkRumour> AllDarkRumours(Hold h, double now)
	{
		auto v = Engine().DarkRumours(h, now);
		if (Engine().settings.vampireWerewolf) {
			if (g_susp.vampire >= 3) v.push_back({ "vampire", 0, std::min(1.0f, (g_susp.vampire - 2) / 7.0f) });
			if (g_susp.werewolf >= 3) v.push_back({ "werewolf", 0, std::min(1.0f, (g_susp.werewolf - 2) / 7.0f) });
		}
		std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.strength > b.strength; });
		return v;
	}

	// engine statistics from Papyrus (LGD_Main): Necks Bitten, Mauls, Werewolf Transformations
	void SetBeastStats(int necks, int mauls, int wwTransforms)
	{
		std::scoped_lock l(Lock());
		SetSt("susp:necks", necks);
		SetSt("susp:mauls_raw", mauls);
		SetSt("susp:ww_transform", wwTransforms);
	}

	// a bounty of 1000 while in beast form = "transformation seen" (SR crime type 6), not a murder
	void NoteTransformationSeen()
	{
		std::scoped_lock l(Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto race = pc ? pc->GetRace() : nullptr;
		const bool vl = race && race->GetFormEditorID() && std::string_view(race->GetFormEditorID()) == "DLC1VampireBeastRace";
		Engine().AddStat(vl ? "susp:vl_seen" : "susp:ww_seen", Now());
	}

	bool PlayerInBeastForm()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto race = pc ? pc->GetRace() : nullptr;
		if (!race || !race->GetFormEditorID()) return false;
		const std::string_view r = race->GetFormEditorID();
		return r == "WerewolfBeastRace" || r == "DLC1VampireBeastRace" || r == "DLC2WerebearBeastRace";
	}

	// every few seconds on the game thread
	void UpdateSuspicion()
	{
		std::scoped_lock l(Lock());
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return;
		auto& c = Engine();
		if (!c.settings.vampireWerewolf) { g_susp = {}; return; }
		const double now = Now();

		auto race = pc->GetRace();
		const bool vampire = race && race->HasKeywordString("Vampire");
		const std::string_view rid = race && race->GetFormEditorID() ? race->GetFormEditorID() : "";
		const bool vl = rid == "DLC1VampireBeastRace";
		const bool wolf = rid == "WerewolfBeastRace";
		auto power = RE::TESForm::LookupByID<RE::SpellItem>(0x00092C48);  // WerewolfChange: beast blood
		const bool beastBlood = (power && pc->HasSpell(power)) || wolf;

		if (vl && !g_lastVL) c.AddStat("susp:vl_transform", now);
		if (wolf) SetSt("susp:ww_last", static_cast<int>(now * 1000.0));
		SetSt("susp:mauls", beastBlood ? St("susp:mauls_raw") : 0);  // SR counts mauls only with beast blood
		if (g_lastVampire && !vampire && !vl)
			for (auto& k : kVamp) Calibrate(k);  // vampirism cured
		if (g_lastBeast && !beastBlood)
			for (auto& k : kWere) Calibrate(k);  // lycanthropy cured
		g_lastVampire = vampire || vl;
		g_lastBeast = beastBlood;
		g_lastVL = vl;

		DecaySteps(now);
		for (auto& m : c.SettleRumours(now)) {  // paid rumours settle when the player comes by (cell change, waiting, a deed)
			Notify(m);
			spdlog::info("rumour settled: {}", m);
		}
		float vt = (vampire || vl) ? 15.0f : 0.0f, wt = beastBlood ? 17.0f : 0.0f;
		for (auto& k : kVamp) vt += Adj(k);
		for (auto& k : kWere) wt += Adj(k);
		// paid counter-rumours (Effects > Rumours) take that much off; never more than there is to doubt
		auto counter = [&](const char* k, float total) {
			const std::string key = std::string("susp_counter:") + k;
			int v = St(key);
			if (v > total) { v = static_cast<int>(total); SetSt(key, v); }
			return static_cast<float>(v);
		};
		vt -= counter("vampire", vt);
		wt -= counter("werewolf", wt);
		g_susp.vampire = Bucket(std::min(100.0f, vt));
		g_susp.werewolf = Bucket(std::min(100.0f, wt));

		// werewolf stage (sr_werewolftimerqst_scr): 4 within 3 h of the last shift, 3 within 6 h, 2 within 12 h, else 1;
		// a full moon keeps it at least 2; without beast blood 0
		if (!beastBlood) g_susp.werewolfStage = 0;
		else {
			const double last = St("susp:ww_last") / 1000.0;
			const double h = last > 0 ? (now - last) * 24.0 : 1e9;
			int s = h <= 3 ? 4 : h <= 6 ? 3 : h <= 12 ? 2 : 1;
			if (FullMoon()) s = std::max(s, 2);
			g_susp.werewolfStage = s;
		}

		// factions (sr_factions_dawnguard_scr / sr_factions_vigilstendarr_scr2), only with the faction module on
		if (c.settings.factionsLetters) {
			const bool dawnguardSide = c.state.warSide["dlc1"] == "dawnguard";
			const bool known = c.Fame() >= 150;  // SR: reputation level 2, 3, 5 or 7 (known at all)
			SetEnemy("DLC1HunterFaction", !dawnguardSide && known && (vampire || vl) && g_susp.vampire >= 7, g_enemyDawnguard, "dawnguard_hostile");
			const float ad = AxisPair(c.TotalAxes().aedric, c.TotalAxes().daedric);
			const bool  vig = ((vampire || vl) && g_susp.vampire >= 5) || (beastBlood && g_susp.werewolf >= 5) || (known && ad == 6);
			SetEnemy("VigilantOfStendarrFaction", vig, g_enemyVigilants, "vigilants_hostile");
			// Thalmor (SR_Factions_Dragonborn_Scr2, Improved): kills * 0.1 + quest enemy points > 5. Only factions Legende turned
			// hostile are made peaceful again (stat thalmor_hostile), so Northwatch etc. keep their own quest hostility.
			const bool thalmor = c.ThalmorEnemy(), was = c.Stat("thalmor_hostile") > 0;
			if (thalmor != was) {
				int last = was ? 1 : 0;
				for (auto& f : c.data.srStats.thalmorFactions) {
					last = was ? 1 : 0;
					SetEnemy(f.c_str(), thalmor, last);
				}
				SetSt("thalmor_hostile", thalmor ? 1 : 0);
				spdlog::info("thalmor enemy score {:.1f} -> {}", c.ThalmorEnemyScore(), thalmor ? "hostile" : "peace");
			}
		}
	}

	void ResetSuspicionRuntime()
	{
		g_susp = {};
		g_lastVampire = g_lastBeast = g_lastVL = false;
		g_enemyDawnguard = g_enemyVigilants = -1;
	}
}
