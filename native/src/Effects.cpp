// Legende - game effects actually applied (Tamriel Renown's aura technique, RenownManager.cpp ApplyAV): the values
// computed by Core::Effects become permanent actor value deltas; what was applied is kept in the cosave ("fx:*", x1000)
// so only the difference is ever added. Prices: exactly one perk LGD_BarterBand<n> (Legende.esp 0x880 + n).
// Also here (refreshed with the effects): civil-war / Dawnguard side from faction membership, dungeon cleared.
#include "Plugin.h"

namespace LGD
{
	using namespace Legende;
	namespace
	{
		void ApplyAV(RE::PlayerCharacter* pc, RE::ActorValue av, const char* key, float want)
		{
			auto& stats = Engine().state.stats;
			const float applied = stats[std::string("fx:") + key] / 1000.0f;
			const float diff = want - applied;
			if (std::fabs(diff) < 0.005f) return;
			pc->AsActorValueOwner()->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, av, diff);
			stats[std::string("fx:") + key] = static_cast<std::int32_t>(std::lround(want * 1000.0f));
		}

		// halved: LGD_BarterBandHalf<n> (0x8B0 + n), half the effect, when Economy Overhaul moves prices as well
		void SetBarterBand(RE::PlayerCharacter* pc, int band, bool halved)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			for (int b = 0; b < 7; ++b)
				for (RE::FormID base : { 0x880u, 0x8B0u }) {
					auto perk = dh ? dh->LookupForm<RE::BGSPerk>(base + b, kEsp) : nullptr;
					if (!perk) continue;
					const bool want = b == band && b != 3 && (base == 0x8B0u) == halved;
					if (want && !pc->HasPerk(perk)) pc->AddPerk(perk);
					else if (!want && pc->HasPerk(perk)) pc->RemovePerk(perk);
				}
		}

		void UpdateSides(RE::PlayerCharacter* pc)
		{
			auto& ws = Engine().state.warSide;
			auto in = [&](const char* edid) { auto f = FormAs<RE::TESFaction>(edid); return f && pc->IsInFaction(f); };
			if (in("CWImperialFaction")) ws["civilwar"] = "imperial";
			else if (in("CWSonsFaction")) ws["civilwar"] = "stormcloak";
			if (in("DLC1VampireFaction")) ws["dlc1"] = "vampire";
			else if (in("DLC1DawnguardFaction")) ws["dlc1"] = "dawnguard";
			// membership for title unlocks (titles.json when.stat "member:<faction>")
			auto& stats = Engine().state.stats;
			for (auto f : { "CompanionsFaction", "CollegeofWinterholdFaction", "ThievesGuildFaction", "DarkBrotherhoodFaction",
			                "CWImperialFaction", "CWSonsFaction", "DLC1DawnguardFaction", "DLC1VampireFaction" })
				if (in(f)) stats[std::string("member:") + f] = 1;
		}

		// Tamriel Renown CheckDungeonCleared: cleared dungeon/clearable/mine location, credited once per location
		void CheckDungeonCleared(RE::PlayerCharacter* pc)
		{
			auto loc = pc->GetCurrentLocation();
			if (!loc || !loc->IsCleared()) return;
			if (!loc->HasKeywordString("LocTypeDungeon") && !loc->HasKeywordString("LocTypeClearable") && !loc->HasKeywordString("LocTypeMine")) return;
			auto& c = Engine();
			const std::string key = fmt::format("cleared:{:08X}", loc->GetFormID());
			if (c.state.stats.contains(key)) return;
			c.state.stats[key] = 1;
			c.RecordAct("dungeon_cleared", Now(), HoldOfRef(pc), {});
			spdlog::info("dungeon cleared: {}", loc->GetName());
		}
	}

	namespace
	{
		// base skill levels for Skyrim Reputation's WarriorSkill / ArcaneMastery / Restoration / Conjuration terms (srstats.json)
		void UpdateSkills(RE::PlayerCharacter* pc)
		{
			static const std::pair<const char*, RE::ActorValue> skills[] = {
				{ "LightArmor", RE::ActorValue::kLightArmor }, { "HeavyArmor", RE::ActorValue::kHeavyArmor }, { "Block", RE::ActorValue::kBlock },
				{ "Marksman", RE::ActorValue::kArchery }, { "OneHanded", RE::ActorValue::kOneHanded }, { "TwoHanded", RE::ActorValue::kTwoHanded },
				{ "Illusion", RE::ActorValue::kIllusion }, { "Destruction", RE::ActorValue::kDestruction }, { "Alteration", RE::ActorValue::kAlteration },
				{ "Conjuration", RE::ActorValue::kConjuration }, { "Restoration", RE::ActorValue::kRestoration }, { "Enchanting", RE::ActorValue::kEnchanting } };
			auto avo = pc->AsActorValueOwner();
			if (!avo) return;
			auto& c = Engine();
			auto& stats = c.state.stats;
			// 1.3.4 Isekai Hero: what the System handed over (HERO / ASCENDED skill floor) is not the player's own (IsekaiHero.cpp)
			std::array<int, 12> raw{};
			for (std::size_t i = 0; i < raw.size(); ++i) raw[i] = static_cast<int>(avo->GetBaseActorValue(skills[i].second));
			Isekai::SeeSkills(raw);
			for (std::size_t i = 0; i < raw.size(); ++i) stats[std::string("skill:") + skills[i].first] = Isekai::OwnSkill(c, i, raw[i]);
			// the player's race for Skyrim Reputation's race scores (srstats.json "race:<Race>"); a vampire keeps the race
			// Race mods give the player own copies (e.g. "Nord DZ"): the vanilla race is found by name in the editor ID or the race name
			std::string race;
			if (auto r = pc->GetRace()) {
				static constexpr std::pair<const char*, const char*> kRaces[] = {
					{ "darkelf", "DarkElfRace" }, { "dunmer", "DarkElfRace" }, { "dark elf", "DarkElfRace" }, { "highelf", "HighElfRace" }, { "altmer", "HighElfRace" },
					{ "high elf", "HighElfRace" }, { "woodelf", "WoodElfRace" }, { "bosmer", "WoodElfRace" }, { "wood elf", "WoodElfRace" }, { "argonian", "ArgonianRace" },
					{ "breton", "BretonRace" }, { "imperial", "ImperialRace" }, { "khajiit", "KhajiitRace" }, { "redguard", "RedguardRace" }, { "orc", "OrcRace" },
					{ "orsimer", "OrcRace" }, { "nord", "NordRace" } };
				for (std::string s : { std::string(r->GetFormEditorID() ? r->GetFormEditorID() : ""), std::string(r->GetFullName() ? r->GetFullName() : "") }) {
					std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
					for (auto& [key, vanilla] : kRaces)
						if (s.find(key) != std::string::npos) { race = vanilla; break; }
					if (!race.empty()) break;
				}
				static RE::FormID logged = 0;
				if (logged != r->GetFormID()) { logged = r->GetFormID(); spdlog::info("player race {} ({}) -> {}", r->GetFormEditorID() ? r->GetFormEditorID() : "?", r->GetFullName() ? r->GetFullName() : "?", race.empty() ? "no race score" : race); }
			}
			for (auto it = stats.begin(); it != stats.end();) it = it->first.rfind("race:", 0) == 0 && it->first != "race:" + race ? stats.erase(it) : std::next(it);
			if (!race.empty()) stats["race:" + race] = 1;
		}
	}

	// ticker, game thread
	void ApplyEffects()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto ui = RE::UI::GetSingleton();
		if (!pc || !pc->Is3DLoaded() || (ui && (ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)))) return;
		const auto ap = PlayerAppearance();
		const bool hooded = ap.hooded;
		std::scoped_lock l(Lock());
		auto& c = Engine();
		// ShadowMask (when installed): a mask makes the deeds the masked outlaw's, a faction disguise makes them nobody's
		const bool smMask = !ap.grayCowl && ShadowMask::Masked();
		const bool hidden = ap.grayCowl || smMask || ShadowMask::Disguised();
		c.maskedOutlaw = smMask;
		if (c.disguised != hidden) {
			spdlog::info("disguise {} (gray cowl {}, shadowmask mask {}, disguise '{}')", hidden ? "on - deeds are not yours" : "off", ap.grayCowl, smMask,
				ShadowMask::DisguiseName());
			c.disguised = hidden;
			SendEvent("LGD_PullStats", 0, nullptr);  // QueryStat baseline / hidden part right at the switch (SRTStatTracker)
		}
		UpdateSkills(pc);
		UpdateSides(pc);
		CheckDungeonCleared(pc);
		// 1.3.3: also while an Adventurers Guild crest stamp gives its own discount in this hold, so the two do not stack
		c.settings.barterShared = Integr::PluginOn("EconomyOverhaulandSpeechcraftImprovements.esp") || Guild::StampDiscount();
		if (static bool was = false; was != c.settings.barterShared) {
			was = c.settings.barterShared;
			spdlog::info("prices: Legende's band {} (another mod's discount {})", was ? "halved" : "full", was ? "applies here" : "does not apply");
		}
		Isekai::PayRenown(c, Now());  // 1.3.4: titles and fame the System pays for (only with Isekai Hero)
		const auto e = c.Effects(HoldOfRef(pc), Now());   // all neutral when the module is off
		const bool on = c.settings.gameEffects;
		ApplyAV(pc, RE::ActorValue::kSpeech, "speech", on ? e.speechBonus + (hooded ? 0.0f : e.speechPenalty) : 0.0f);
		ApplyAV(pc, RE::ActorValue::kSneak, "sneak", on ? e.sneakBonus : 0.0f);
		ApplyAV(pc, RE::ActorValue::kPickpocket, "pickpocket", on ? e.pickpocketBonus : 0.0f);
		ApplyAV(pc, RE::ActorValue::kShoutRecoveryMult, "shout", on ? e.shoutCooldownMult - 1.0f : 0.0f);
		SetBarterBand(pc, on ? e.barterBand : 3, e.barterHalved);
	}
}
