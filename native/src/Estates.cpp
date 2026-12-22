// Legende - property (Besitz): Real Estate's 125 houses, shops, inns, farms, mines and specials, rebuilt natively.
// No deeds, no scripts on the signs: LegendeWelt.esp places script-free signs (base 0xB00), the DLL opens a Prisma page
// when one is activated; ownership, rent level and the gold waiting are kept in the Legende cosave (stats "estate:*").
// data/estates.json (written by esp/WeltBuilder from data/realestate.json) describes every property.
// Migration: while Real Estate is still active, the deeds in its central safe are read once and become Legende property.
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <fstream>

namespace LGD::Estates
{
	using namespace Legende;
	namespace
	{
		std::vector<Property> g_props;
		std::array<float, 5>  g_rentMult{ 0.0f, 0.5f, 1.0f, 1.5f, 2.0f };
		double                g_periodDays = 7.0;
		std::string           g_plugin = "LegendeWelt.esp";
		RE::FormID            g_reSafe = 0;
		std::string           g_reSafePlugin;
		constexpr RE::FormID  kSignBase = 0xB00;

		auto& St() { return Engine().state.stats; }
		std::string K(const char* what, const std::string& id) { return std::string("estate") + what + ":" + id; }

		RE::FormID Hex(const nlohmann::json& j, const char* key)
		{
			if (!j.contains(key) || !j[key].is_string()) return 0;
			return static_cast<RE::FormID>(std::stoul(j[key].get<std::string>(), nullptr, 16));
		}
		RefSpec Ref(const nlohmann::json& j)
		{
			RefSpec r;
			if (j.is_object()) { r.plugin = j.value("plugin", ""); r.id = Hex(j, "id"); }
			return r;
		}
		RE::TESForm* Lookup(const RefSpec& r)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh && r.id && !r.plugin.empty() ? dh->LookupForm(r.id, r.plugin) : nullptr;
		}

		float SpecialBonus()
		{
			float b = 0;
			for (auto& p : g_props) if (p.type == "special" && Level(p) > 0) b += 0.05f;
			return b;
		}

		void Recount()
		{
			auto& s = St();
			int all = 0;
			std::map<std::string, int> by;
			for (auto& p : g_props) if (Level(p) > 0) { ++all; ++by[p.type]; }
			// plus houses / shops bought in other mods (ModLinks.cpp, data/modlinks.json)
			s["estates_owned"] = all + (s.contains("estates_mods") ? s["estates_mods"] : 0);
			for (auto t : { "house", "shop", "inn", "farm", "mine", "special" }) {
				const auto mk = std::string("estates_mods_") + t;
				s[std::string("estates_") + t] = by[t] + (s.contains(mk) ? s[mk] : 0);
			}
		}

		// mines: the vanilla enemies stay away while the mine is yours (Real Estate disabled them for good)
		void ApplyMine(const Property& p, bool owned)
		{
			for (auto& e : p.mineEnemies)
				if (auto r = Lookup(e) ? Lookup(e)->As<RE::TESObjectREFR>() : nullptr) {
					if (owned && !r->IsDisabled()) r->Disable();
					else if (!owned && r->IsDisabled() && !RealEstateLoaded()) r->Enable(false);
				}
		}
	}

	bool RealEstateLoaded()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		return PluginLoaded(dh, "RE_RealEstate_Core.esp");
	}

	int Level(const Property& p) { return St().contains(K("", p.id)) ? St()[K("", p.id)] : 0; }  // 0 = not owned, 1..5 = rent level 0..4

	const std::vector<Property>& All() { return g_props; }

	int IncomeWeek(const Property& p, int lvl)
	{
		if (p.type == "special") return 0;
		const int rent = std::clamp(lvl - 1, 0, 4);
		const float mult = (p.type == "farm" || p.type == "mine") ? 1.0f : g_rentMult[rent];
		return static_cast<int>(std::lround(p.incomeWeek * mult * (1.0f + SpecialBonus())));
	}
	int IncomeWeek(const Property& p) { return Level(p) > 0 ? IncomeWeek(p, Level(p)) : 0; }

	int GoldWaiting() { return St().contains("estate_gold") ? St()["estate_gold"] : 0; }

	void Load(const std::string& dataFolder)
	{
		std::ifstream f(dataFolder + "/estates.json");
		auto j = nlohmann::json::parse(f, nullptr, false);
		if (j.is_discarded() || !j.contains("properties")) { spdlog::info("estates.json missing - no property"); return; }
		g_plugin = j.value("plugin", g_plugin);
		if (j.contains("rentMult")) for (std::size_t i = 0; i < 5 && i < j["rentMult"].size(); ++i) g_rentMult[i] = j["rentMult"][i].get<float>();
		g_periodDays = j.value("incomePeriodDays", 7.0);
		if (j.contains("reSafe")) { g_reSafePlugin = j["reSafe"].value("plugin", ""); g_reSafe = Hex(j["reSafe"], "id"); }
		for (auto& e : j["properties"]) {
			Property p;
			p.id = e.value("id", "");
			p.name = e.value("name", p.id);
			p.nameDe = e.contains("nameDe") && e["nameDe"].is_string() ? e["nameDe"].get<std::string>() : p.name;
			p.type = e.value("type", "house");
			p.hold = HoldFromCode(e.value("hold", ""));
			p.city = e.value("city", "");
			p.price = e.value("price", 0);
			p.sellPrice = e.value("sellPrice", p.price / 2);
			p.incomeWeek = e.value("incomeWeek", 0);
			p.upkeepWeek = e.value("upkeepWeek", 0);
			p.sign = Hex(e, "sign");
			if (e.contains("marker")) p.marker = Ref(e["marker"]);
			if (e.contains("reDeed")) p.reDeed = Ref(e["reDeed"]);
			if (e.contains("reRentGlobal")) p.reRent = Ref(e["reRentGlobal"]);
			if (e.contains("mineEnemies")) for (auto& m : e["mineEnemies"]) p.mineEnemies.push_back(Ref(m));
			if (!p.id.empty()) g_props.push_back(std::move(p));
		}
		spdlog::info("estates: {} properties", g_props.size());
	}

	const Property* BySign(RE::TESObjectREFR* ref)
	{
		if (!ref || !ref->GetBaseObject()) return nullptr;
		auto dh = RE::TESDataHandler::GetSingleton();
		auto base = dh ? dh->LookupForm(kSignBase, g_plugin) : nullptr;
		if (!base || ref->GetBaseObject() != base) return nullptr;
		const auto local = ref->GetLocalFormID();
		for (auto& p : g_props) if (p.sign == local) return &p;
		return nullptr;
	}

	// ----------------------------------------------------------------------------------------------- actions
	std::string Buy(const std::string& id, int rentLevel)
	{
		Tick();  // settle the days so far at the old holdings (income is computed on demand, not on a timer)
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		for (auto& p : g_props) {
			if (p.id != id) continue;
			if (Level(p) > 0) return "You already own this.";
			if (!pc || pc->GetItemCount(gold) < p.price) return "You don't have enough gold for that.";
			pc->RemoveItem(gold, p.price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			St()[K("", p.id)] = std::clamp(rentLevel, 0, 4) + 1;
			St()[K("_paid", p.id)] = p.price;
			St()[K("_since", p.id)] = static_cast<std::int32_t>(Now() * 100.0);
			St()["estates_spent"] += p.price;
			Recount();
			if (p.type == "mine") ApplyMine(p, true);
			Engine().RecordAct("property_bought", Now(), p.hold, Witnesses(pc, 1500.0f), static_cast<float>(p.price));
			if (rentLevel >= 4) Engine().RecordAct("rent_gouging", Now(), p.hold, {});
			spdlog::info("estate bought: {} for {}", p.id, p.price);
			return "Bought: " + p.name + ".";
		}
		return "Unknown property.";
	}

	std::string Sell(const std::string& id)
	{
		Tick();
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		for (auto& p : g_props) {
			if (p.id != id) continue;
			if (Level(p) == 0) return "You don't own this.";
			if (pc && gold) pc->AddObjectToContainer(gold, nullptr, p.sellPrice, nullptr);
			St().erase(K("", p.id));
			St().erase(K("_paid", p.id));
			St().erase(K("_since", p.id));
			Recount();
			if (p.type == "mine") ApplyMine(p, false);
			Engine().RecordAct("property_sold", Now(), p.hold, {}, static_cast<float>(p.sellPrice));
			return "Sold for " + std::to_string(p.sellPrice) + " gold: " + p.name + ".";
		}
		return "Unknown property.";
	}

	std::string SetRent(const std::string& id, int rentLevel)
	{
		Tick();
		for (auto& p : g_props) {
			if (p.id != id || Level(p) == 0) continue;
			const int lvl = std::clamp(rentLevel, 0, 4);
			St()[K("", p.id)] = lvl + 1;
			if (lvl >= 4) Engine().RecordAct("rent_gouging", Now(), p.hold, {});
			return "Rent changed.";
		}
		return "";
	}

	int Collect()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		Tick();
		const int g = GoldWaiting();
		if (g <= 0 || !pc || !gold) return 0;
		pc->AddObjectToContainer(gold, nullptr, g, nullptr);
		St()["estate_gold"] = 0;
		St()["estates_income_total"] += g;
		return g;
	}

	// ----------------------------------------------------------------------------------------------- daily / load
	// income accrues per game day (Real Estate paid every 7 days into its safe; here it builds up and is collected in the book).
	// No timer: it is settled from the days passed whenever it matters - the book opens, buy / sell / rent / collect,
	// a location change, sleeping or waiting (Events.cpp kHouse).
	void Tick()
	{
		if (g_props.empty()) return;
		auto& s = St();
		const int today = static_cast<int>(Now());
		if (!s.contains("estate_day")) { s["estate_day"] = today; return; }
		const int last = s["estate_day"];
		if (today < last) { s["estate_day"] = today; return; }  // the clock went back (console): start counting from here
		const int days = std::min(60, today - last);
		if (days <= 0) return;
		s["estate_day"] = today;
		int perWeek = 0;
		for (auto& p : g_props) perWeek += IncomeWeek(p);
		perWeek -= UpkeepWeek();  // miners' wages, as Real Estate charged them every period
		if (perWeek == 0) return;
		// keep the fraction so small incomes are not lost; wages the income cannot cover stay owed (estate_gold < 0 is
		// not allowed: the rest goes to estate_debt and is paid from the next income)
		std::int64_t total100 = s["estate_frac"] + std::llround(perWeek * 100.0 * days / g_periodDays) - s["estate_debt"] * 100LL;
		s["estate_debt"] = 0;
		std::int64_t gold100 = s["estate_gold"] * 100LL + total100;
		if (gold100 < 0) { s["estate_debt"] = static_cast<std::int32_t>((-gold100 + 99) / 100); gold100 = 0; }
		s["estate_gold"] = static_cast<std::int32_t>(gold100 / 100);
		s["estate_frac"] = static_cast<std::int32_t>(gold100 % 100);
		spdlog::info("estates: {} day(s) settled, {} per week, {} gold waiting", days, perWeek, static_cast<int>(s["estate_gold"]));
	}

	void RecountOwned() { Recount(); }

	void DebugRemigrate()
	{
		{ std::scoped_lock l(Lock()); St().erase("re_migrated"); }
		OnLoad();
	}

	int UpkeepWeek()
	{
		int w = 0;
		for (auto& p : g_props) if (Level(p) > 0) w += p.upkeepWeek;
		return w;
	}

	// on every load (game thread): migrate Real Estate once, hide our signs while RE still has its own, mines
	void OnLoad()
	{
		if (g_props.empty()) return;
		std::scoped_lock l(Lock());
		auto dh = RE::TESDataHandler::GetSingleton();
		const bool re = RealEstateLoaded();
		if (re && Integr::On("RealEstate") && !St().contains("re_migrated")) {  // switched off: Real Estate keeps its properties
			auto safe = dh && g_reSafe ? dh->LookupForm<RE::TESObjectREFR>(g_reSafe, g_reSafePlugin) : nullptr;
			int moved = 0;
			if (safe) {
				auto inv = safe->GetInventory();
				for (auto& p : g_props) {
					auto deed = Lookup(p.reDeed);
					if (!deed) continue;
					for (auto& [obj, data] : inv)
						if (obj == deed && data.first > 0) {
							int lvl = 2;
							if (auto g = Lookup(p.reRent) ? Lookup(p.reRent)->As<RE::TESGlobal>() : nullptr) lvl = std::clamp(static_cast<int>(g->value), 0, 4);
							St()[K("", p.id)] = lvl + 1;
							St()[K("_since", p.id)] = static_cast<std::int32_t>(Now() * 100.0);
							++moved;
						}
				}
				// what was waiting in the safe (gold, ore, produce) goes to the player
				if (auto pc = RE::PlayerCharacter::GetSingleton())
					for (auto& [obj, data] : inv)
						if (data.first > 0 && obj && !obj->Is(RE::FormType::Scroll)) {
							safe->RemoveItem(obj, data.first, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, pc);
						}
			}
			St()["re_migrated"] = 1;
			Recount();
			spdlog::info("Real Estate migration: {} properties taken over", moved);
			if (moved) Notify(fmt::format("Legende took over {} properties from Real Estate. You can disable Real Estate now.", moved));
		}
		// signs: while Real Estate is still active its own signs stand there - ours stay hidden
		for (auto& p : g_props) {
			auto sign = dh ? dh->LookupForm<RE::TESObjectREFR>(p.sign, g_plugin) : nullptr;
			if (sign) {
				if (re && !sign->IsDisabled()) sign->Disable();
				else if (!re && sign->IsDisabled()) sign->Enable(false);
			}
			if (p.type == "mine") ApplyMine(p, Level(p) > 0);
		}
		Recount();
	}
}
