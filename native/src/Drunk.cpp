// Legende - drinking, reputation side only. Heartbound (Herzensband.esp) owns the whole alcohol system: drunk levels,
// effects, animations, giving drinks. Legende never applies or removes anything here; it only
//   - counts the player's drinks (stat "drinks", nickname Kneipenkoenig),
//   - reads Heartbound's drunk keywords (HB_Drunk1..3, Herzensband.esp 0x951..0x953) for the book and for "drunk_in_public",
//   - records "drink_given" when Heartbound reports that the player bought someone a drink (LegendeAPI.h, message 'LGDD').
#include "Plugin.h"

namespace LGD::Drunk
{
	using namespace Legende;
	namespace
	{
		constexpr const char* kHB = "Herzensband.esp";
		constexpr RE::FormID  kHbDrunk1 = 0x951;  // .. 0x953

		std::set<RE::FormID> g_alcohol;
		bool                 g_shamed = false;  // drunk_in_public once per binge

		struct EquipSink : RE::BSTEventSink<RE::TESEquipEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* e, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				if (e && e->equipped && e->actor && e->actor->IsPlayerRef() && g_alcohol.contains(e->baseObject))
					SKSE::GetTaskInterface()->AddTask([] { std::scoped_lock l(Lock()); Engine().AddStat("drinks", Now()); });
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_equip;
	}

	void Init()
	{
		static const RE::FormID kVanilla[] = { 0x034C5E, 0x034C5D, 0x0508CA, 0x02C35A, 0x0F693F, 0x03133B, 0x0C5349, 0x03133C, 0x0C5348, 0x085368,
			0x01895F, 0x0B91D7, 0x065C37, 0x065C38, 0x065C39, 0x09380D, 0x0555E8, 0x107A8A, 0x0F257E, 0x0D055E };
		for (auto id : kVanilla) g_alcohol.insert(id);
		static const char* kWords[] = { "ale", "mead", "wine", "brandy", "flin", "sujamma", "shein", "matze", "mazte", "rum", "beer", "cider",
			"whiskey", "whisky", "liquor", "grog", "schnapps", "vodka", "stout", "lager", "met", "bier", "wein" };
		if (auto dh = RE::TESDataHandler::GetSingleton())
			for (auto f : dh->GetFormArray<RE::AlchemyItem>()) {
				if (!f || !f->IsFood() || !f->GetName()) continue;
				std::string n = f->GetName();
				std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::isalnum(c) ? std::tolower(c) : ' '); });
				std::istringstream words(n);
				for (std::string w; words >> w;)
					if (std::find_if(std::begin(kWords), std::end(kWords), [&](const char* k) { return w == k; }) != std::end(kWords)) { g_alcohol.insert(f->GetFormID()); break; }
			}
		if (auto h = RE::ScriptEventSourceHolder::GetSingleton()) h->AddEventSink<RE::TESEquipEvent>(&g_equip);
	}

	void OnLoad() { g_shamed = false; }

	bool IsAlcohol(RE::FormID drink) { return g_alcohol.contains(drink); }

	// Heartbound's level: 0 sober, 1..3 (read only)
	int Level(RE::Actor* a)
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		auto mt = a ? a->AsMagicTarget() : nullptr;
		if (!dh || !mt || !Integr::On("Heartbound")) return 0;
		for (int l = 3; l >= 1; --l)
			if (auto kw = dh->LookupForm<RE::BGSKeyword>(kHbDrunk1 + l - 1, kHB); kw && mt->HasMagicEffectWithKeyword(kw, nullptr)) return l;
		return 0;
	}
	int PlayerLevel() { return Level(RE::PlayerCharacter::GetSingleton()); }

	// Heartbound reports a drink changing hands; only the player's generosity counts for the legend
	int GiveDrink(RE::Actor* giver, RE::Actor* receiver, RE::FormID)
	{
		if (!giver || !receiver || !giver->IsPlayerRef() || receiver->IsPlayerRef()) return Level(receiver);
		std::scoped_lock l(Lock());
		Engine().RecordAct("drink_given", Now(), HoldOfRef(giver), Witnesses(giver, 1500.0f));
		return Level(receiver);
	}

	// event, not polling: Heartbound puts its drunk effects (keywords HB_Drunk1..3) on the player when a level is reached.
	// Level 1 starts a new binge, level 3 is checked at once; arriving somewhere drunk is checked by Events.cpp on cell load.
	void OnEffectApplied(RE::FormID mgef)
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		auto fx = RE::TESForm::LookupByID<RE::EffectSetting>(mgef);
		if (!dh || !fx || !Integr::On("Heartbound")) return;
		auto kw = [&](int l) { auto k = dh->LookupForm<RE::BGSKeyword>(kHbDrunk1 + l - 1, kHB); return k && fx->HasKeyword(k); };
		if (kw(1)) g_shamed = false;                                    // a new binge counts again
		if (kw(3)) SKSE::GetTaskInterface()->AddTask([] { Tick(); });  // after the effect is really on the player
	}

	// blind drunk in town, seen by people -> deed (once per binge)
	void Tick()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return;
		if (g_shamed) return;
		const int lvl = PlayerLevel();
		if (lvl < 3 || !pc->GetParentCell() || pc->GetParentCell()->IsInteriorCell()) return;
		const Hold h = HoldOfRef(pc);
		auto w = Witnesses(pc, 1500.0f);
		if (h == Hold::None || w.empty()) return;
		g_shamed = true;
		std::scoped_lock l(Lock());
		Engine().RecordAct("drunk_in_public", Now(), h, w);
	}
}
