// Legende - the town heralds (data/herald.json). One herald per city stands at the city's world location marker (the map
// marker by the gate), cries the headline his hold talks about, and sells titles (dialogue in LegendeWelt.esp, voice
// LGD_HeraldVoice, lines rendered with ElevenLabs by tools/voices/herald.py).
// LegendeWelt.esp ids: 0x8A0 NPC LGD_Herald, 0x8B0 + i news topics (category order of herald.json, fallback last),
// 0x8C0 + i title offer globals (proclamations order): 0 owned / not offered, 1 needs more fame, 2 can buy, 3 too poor.
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <fstream>

namespace LGD::Herald
{
	using namespace Legende;
	namespace
	{
		struct City { Hold hold; std::string location; };
		struct Category { std::string id; std::set<std::string> topics; };
		std::vector<City>        g_cities;
		std::vector<Category>    g_cats;  // fallback is the last one
		std::vector<std::string> g_offer; // title ids in proclamation order
		double                   g_lastCry = 0;

		constexpr RE::FormID kNpc = 0x8A0, kTopic0 = 0x8B0, kOffer0 = 0x8C0;
		constexpr const char* kWelt = "LegendeWelt.esp";

		double Seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
		std::string Key(Hold h) { return std::string("herald:") + HoldCode(h); }

		RE::Actor* HeraldOf(Hold h)
		{
			const auto id = static_cast<RE::FormID>(Engine().Stat(Key(h)));
			if (!id) return nullptr;
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			return a && !a->IsDeleted() ? a : nullptr;
		}

		RE::TESObjectREFR* Marker(const City& c)
		{
			auto loc = FormAs<RE::BGSLocation>(c.location);
			if (!loc) return nullptr;
			auto m = loc->worldLocMarker.get();
			return m.get();
		}

		// news the "dragon" category cries (dragons slain, the Voice, the Greybeards, Alduin, Miraak)
		bool DragonNews(const Deed& d)
		{
			for (auto& cat : g_cats)
				if (cat.id == "dragon")
					for (auto& t : d.news.topics)
						if (cat.topics.contains(t)) return true;
			return false;
		}

		// the category of the headline deed in this hold (Brisanz x share of people who heard x memory)
		int Headline(Hold h, double now)
		{
			const auto& c = Engine();
			const Deed* best = nullptr;
			float bestScore = 0;
			for (auto& d : c.state.deeds) {
				if (!d.news.isNews() || (d.news.vis == Vis::Secret && !d.surfaced)) continue;
				if (now - d.spreadFrom > 30) continue;  // heralds cry fresh news only
				if (!c.settings.dragonTalk && DragonNews(d)) continue;  // 1.3.4: no "A dragon has fallen!" (Alternate Start)
				const float s = d.news.brisanz * c.Coverage(d, h, now) * c.Weight(d, now);
				if (s > bestScore) { bestScore = s; best = &d; }
			}
			if (best && bestScore > 5.0f)
				for (auto& t : best->news.topics)
					for (std::size_t i = 0; i + 1 < g_cats.size(); ++i)
						if (g_cats[i].topics.contains(t)) return static_cast<int>(i);
			return static_cast<int>(g_cats.size()) - 1;
		}

		void Cry(RE::Actor* herald, int cat)
		{
			SKSE::GetTaskInterface()->AddTask([h = herald->GetHandle(), cat] {
				auto a = h.get();
				if (!a) return;
				auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (!vm) return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
				auto args = RE::MakeFunctionArguments(static_cast<RE::Actor*>(a.get()), static_cast<std::int32_t>(cat));
				vm->DispatchStaticCall(RE::BSFixedString("LGD_Herald"), RE::BSFixedString("Cry"), args, cb);
				delete args;
			});
		}
	}

	void Load(const std::string& dataFolder)
	{
		std::ifstream f(dataFolder + "/herald.json");
		auto j = nlohmann::json::parse(f, nullptr, false);
		if (j.is_discarded()) { spdlog::warn("herald.json missing - no heralds"); return; }
		for (auto& c : j["cities"]) g_cities.push_back({ HoldFromCode(c["hold"].get<std::string>()), c["location"].get<std::string>() });
		for (auto& c : j["categories"]) {
			Category cat{ c["id"].get<std::string>(), {} };
			for (auto& t : c["topics"]) cat.topics.insert(t.get<std::string>());
			g_cats.push_back(std::move(cat));
		}
		g_cats.push_back({ "quiet", {} });
		for (auto& p : j["proclamations"]) g_offer.push_back(p["title"].get<std::string>());
		spdlog::info("herald: {} cities, {} news categories, {} titles for sale", g_cities.size(), g_cats.size(), g_offer.size());
	}

	// title offers -> globals for the dialogue conditions
	void UpdateOffers(int gold)
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		auto& c = Engine();
		for (std::size_t i = 0; i < g_offer.size(); ++i) {
			auto g = dh ? dh->LookupForm<RE::TESGlobal>(kOffer0 + static_cast<RE::FormID>(i), kWelt) : nullptr;
			if (!g) continue;
			const TitleDef* t = nullptr;
			for (auto& d : c.data.titles)
				if (d.id == g_offer[i]) t = &d;
			float v = 0;
			if (t && c.settings.titles && !c.state.ownedTitles.contains(t->id)) {
				const float m = c.Moral();
				const bool moralOk = (!t->minMoral || m >= *t->minMoral) && (!t->maxMoral || m <= *t->maxMoral);
				if (c.Fame() < t->minFame || !moralOk) v = 1;
				else v = gold >= t->price ? 2.0f : 3.0f;
			}
			g->value = v;
		}
	}

	// Papyrus LGD_TIF_BuyTitle -> LGD_Core.BuyTitleIndex: returns the price paid (0 = not bought); the script removes the gold
	int Buy(int index)
	{
		std::scoped_lock l(Lock());
		if (index < 0 || index >= static_cast<int>(g_offer.size())) return 0;
		auto pc = RE::PlayerCharacter::GetSingleton();
		int gold = pc ? ActorGold(pc) : 0;
		const int before = gold;
		std::string why;
		if (!Engine().BuyTitle(g_offer[index], gold, why)) {
			spdlog::info("herald: {} not bought ({})", g_offer[index], why);
			return 0;
		}
		Engine().SetActiveTitle(g_offer[index], Now());
		Engine().RecordAct("bought_reputation", Now(), pc ? HoldOfRef(pc) : Hold::None, {});
		spdlog::info("herald: title {} bought for {}", g_offer[index], before - gold);
		return before - gold;
	}

	// game thread, on arriving somewhere and every few seconds only while a herald's gate is near (Events.cpp)
	static bool g_near = false;
	bool Near() { return g_near; }

	// test (1.3.4): is the headline the herald would cry where the player stands dragon news? caller holds Lock()
	int DebugHeadlineIsDragon()
	{
		const int cat = Headline(HoldOfRef(RE::PlayerCharacter::GetSingleton()), Now());
		spdlog::info("herald test: headline category {} ({})", cat, cat >= 0 && cat < static_cast<int>(g_cats.size()) ? g_cats[static_cast<std::size_t>(cat)].id : "?");
		return cat >= 0 && cat < static_cast<int>(g_cats.size()) && g_cats[static_cast<std::size_t>(cat)].id == "dragon" ? 1 : 0;
	}

	void Tick()
	{
		g_near = false;
		if (g_cities.empty()) return;
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto dh = RE::TESDataHandler::GetSingleton();
		auto base = dh ? dh->LookupForm<RE::TESNPC>(kNpc, kWelt) : nullptr;
		if (!pc || !base || !pc->Is3DLoaded()) return;
		std::scoped_lock l(Lock());
		auto& c = Engine();
		UpdateOffers(ActorGold(pc));
		if (!c.settings.news && !c.settings.titles) { spdlog::debug("herald: news and titles switched off"); return; }
		const auto ppos = pc->GetPosition();
		const double t = Seconds();
		for (auto& city : g_cities) {
			auto marker = Marker(city);
			if (marker && city.hold == Hold::WR)
				spdlog::debug("herald: {} marker {:08X} world {} / player world {}, distance {:.0f}", city.location, marker->GetFormID(),
					marker->GetWorldspace() ? marker->GetWorldspace()->GetFormEditorID() : "-", pc->GetWorldspace() ? pc->GetWorldspace()->GetFormEditorID() : "-",
					marker->GetPosition().GetDistance(ppos));
			else if (!marker) spdlog::debug("herald: no marker for {}", city.location);
			if (!marker || marker->GetWorldspace() != pc->GetWorldspace() || marker->GetPosition().GetDistance(ppos) > 6000.0f) continue;
			g_near = true;
			auto herald = HeraldOf(city.hold);
			if (!herald) {
				auto placed = marker->PlaceObjectAtMe(base, true);
				if (!placed) continue;
				c.state.stats[Key(city.hold)] = static_cast<std::int32_t>(placed->GetFormID());
				spdlog::info("herald placed at {} ({:08X})", city.location, placed->GetFormID());
				continue;
			}
			if (herald->IsDead()) continue;
			auto mtm = RE::MenuTopicManager::GetSingleton();
			const bool talking = mtm && mtm->speaker && mtm->speaker.get().get() == herald;
			if (!talking && !herald->IsInCombat() && herald->GetPosition().GetDistance(marker->GetPosition()) > 2500.0f)
				herald->MoveTo(marker);
			const float dist = herald->GetPosition().GetDistance(ppos);
			if (c.settings.news && !talking && dist < 1400.0f && t - g_lastCry > 75.0 && herald->Is3DLoaded() && !herald->IsInCombat()) {
				g_lastCry = t;
				const int cat = Headline(city.hold, Now());
				spdlog::info("herald {} cries {}", HoldCode(city.hold), g_cats[cat].id);
				Cry(herald, cat);
			}
		}
	}
}
