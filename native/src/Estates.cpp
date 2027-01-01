// Legende - property (Besitz): Real Estate's 125 houses, shops, inns, farms, mines and specials, rebuilt natively.
// No deeds, no scripts on the signs: LegendeWelt.esp places script-free signs (base 0xB00), the DLL opens a Prisma page
// when one is activated; ownership, rent level and the gold waiting are kept in the Legende cosave (stats "estate:*").
// data/estates.json (written by esp/WeltBuilder from data/realestate.json) describes every property.
// Migration: while Real Estate is still active, the deeds in its central safe are read once and become Legende property.
#include "Plugin.h"

#include "Legende/Econ.h"

#include <nlohmann/json.hpp>

#include <SimpleIni.h>

#include <fstream>
#include <random>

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

		// switches for city overhauls (Legende.ini [Property]): the whole system, or single towns. A town switched off
		// shows no signs (nothing to buy there, nothing placed in the city); property already owned there keeps earning.
		const std::string     kIniFile = "Data/SKSE/Plugins/Legende/Legende.ini";
		const char* const     kTowns[] = { "Whiterun", "Solitude", "Riften", "Windhelm", "Markarth", "Falkreath", "Morthal", "Dawnstar",
			"Winterhold", "Riverwood", "Rorikstead", "Karthwasten" };
		bool                  g_propOn = true;
		std::set<std::string> g_townOff;
		std::string IniKey(std::string_view town) { std::string k; for (char ch : town) if (ch != ' ') k += ch; return k; }
		std::string TownOf(const Property& p)
		{
			for (auto t : kTowns) if (p.city == t) return t;
			return "Countryside";  // farms, mines and camps outside the towns
		}
		void LoadSwitches()
		{
			CSimpleIniA ini;
			ini.SetUnicode();
			ini.LoadFile(kIniFile.c_str());
			g_propOn = ini.GetBoolValue("Property", "Enabled", true);
			g_townOff.clear();
			for (auto& t : Towns()) if (!ini.GetBoolValue("Property", IniKey(t).c_str(), true)) g_townOff.insert(t);
		}
		void SaveSwitch(const std::string& key, bool on)
		{
			CSimpleIniA ini;
			ini.SetUnicode();
			ini.LoadFile(kIniFile.c_str());
			ini.SetBoolValue("Property", IniKey(key).c_str(), on);
			if (ini.SaveFile(kIniFile.c_str()) < 0) spdlog::warn("could not write {}", kIniFile);
			else spdlog::info("property switch {} = {}", key, on);
		}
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

		int Stat(const std::string& k, int def = 0) { return St().contains(k) ? St()[k] : def; }
		int Day() { return static_cast<int>(Now()); }
		bool RaidsOn() { return Engine().settings.estateRaids; }

		int OwnedInHold(Hold h)
		{
			int n = 0;
			for (auto& p : g_props) if (p.hold == h && p.type != "special" && Level(p) > 0) ++n;
			return n;
		}
		bool DragonBoom(Hold h, double day) { return Stat(std::string("estate_boom:") + HoldCode(h)) > static_cast<int>(day * 100.0); }
		int  Clears(Hold h) { return Stat(std::string("estate_clears:") + HoldCode(h)); }

		// income of one day, every modifier included (Tick books it, WeekNow shows 7 of them)
		double DayIncome(const Property& p, int day, Econ::Event ev)
		{
			const int lvl = Level(p);
			if (!lvl || p.type == "special") return 0.0;
			double v = IncomeWeek(p, lvl) / g_periodDays;
			v *= 1.0 + HoldBonus(p.hold);
			v *= Econ::EventIncome(ev, p.type);
			v *= 1.0 - Econ::BountyCut(Bounty(p.hold));
			if (Stat(K("_dmg", p.id)) > day) v *= 0.5;
			return v;
		}
		double DayWages(const Property& p, Econ::Event ev)
		{
			if (!Level(p)) return 0.0;
			return WagesWeek(p) * Econ::EventUpkeep(ev) / g_periodDays;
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
		const float tier = Level(p) > 0 ? Econ::TierIncome(Tier(p)) : 1.0f;
		return static_cast<int>(std::lround(p.incomeWeek * mult * tier * (1.0f + SpecialBonus())));
	}
	int IncomeWeek(const Property& p) { return Level(p) > 0 ? IncomeWeek(p, Level(p)) : 0; }

	int GoldWaiting() { return St().contains("estate_gold") ? St()["estate_gold"] : 0; }

	const std::vector<std::string>& Towns()
	{
		static const std::vector<std::string> t = [] { std::vector<std::string> v(std::begin(kTowns), std::end(kTowns)); v.push_back("Countryside"); return v; }();
		return t;
	}
	bool PropertyOn() { return g_propOn; }
	bool TownEnabled(const std::string& town) { return !g_townOff.contains(town); }
	bool TownOn(const Property& p) { return g_propOn && !g_townOff.contains(TownOf(p)); }
	void SetPropertyOn(bool on) { g_propOn = on; SaveSwitch("Enabled", on); RefreshSigns(); }
	void SetTown(const std::string& town, bool on)
	{
		if (on) g_townOff.erase(town); else g_townOff.insert(town);
		SaveSwitch(town, on);
		RefreshSigns();
	}
	// a sign stands only while Real Estate is not active (its own signs stand there then) and its town is switched on
	void RefreshSigns()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh) return;
		const bool re = RealEstateLoaded();
		int hidden = 0;
		for (auto& p : g_props) {
			auto sign = dh->LookupForm<RE::TESObjectREFR>(p.sign, g_plugin);
			if (!sign) continue;
			const bool show = !re && TownOn(p);
			if (!show) ++hidden;
			if (!show && !sign->IsDisabled()) sign->Disable();
			else if (show && sign->IsDisabled()) sign->Enable(false);
		}
		spdlog::info("property signs: {} shown, {} hidden", g_props.size() - hidden, hidden);
	}

	void Load(const std::string& dataFolder)
	{
		LoadSwitches();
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
			if (e.contains("location") && e["location"].is_object()) p.location = Ref(e["location"]);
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

	// 1.3.4: a mine with enemies is sold only once you cleared it, as Real Estate did (RE_MineNotClearedMsg);
	// before, buying it first switched the bandits off unfought. Cleared: the game marks the location cleared
	// (now or ever, so a later respawn does not lock it again), or every enemy of the list is dead or gone.
	static bool MineCleared(const Property& p)
	{
		if (p.type != "mine" || p.mineEnemies.empty()) return true;
		if (St().contains(K("_clear", p.id))) return true;  // every enemy seen dead (OnEnemyDeath)
		if (auto loc = Lookup(p.location) ? Lookup(p.location)->As<RE::BGSLocation>() : nullptr; loc && (loc->IsCleared() || loc->everCleared))
			return true;
		for (auto& e : p.mineEnemies) {
			auto r = Lookup(e) ? Lookup(e)->As<RE::TESObjectREFR>() : nullptr;
			if (!r) return false;  // not loaded: cannot tell, the location flag decides
			auto a = r->As<RE::Actor>();
			if (!r->IsDisabled() && !r->IsDeleted() && !(a && a->IsDead())) return false;
		}
		return true;
	}

	// game thread, after a death: once the last enemy of a mine's list died (they are loaded then), the mine counts as cleared
	// for good, even where the game sets no "cleared" flag for the location (mines without a boss)
	void OnEnemyDeath(RE::FormID dead)
	{
		std::scoped_lock l(Lock());
		for (auto& p : g_props) {
			if (p.type != "mine" || p.mineEnemies.empty() || St().contains(K("_clear", p.id))) continue;
			bool mine = false;
			for (auto& e : p.mineEnemies) if (auto f = Lookup(e); f && f->GetFormID() == dead) mine = true;
			if (!mine) continue;
			if (MineCleared(p)) {
				St()[K("_clear", p.id)] = 1;
				spdlog::info("estate {}: last enemy dead - cleared, for sale now", p.id);
			}
		}
	}

	// ----------------------------------------------------------------------------------------------- actions
	// low rent (level 1) is praised by the tenants, once a day (deeds.json "fair_rent"); farms and mines pay the same at any rent level
	static bool FairRentCounts(const Property& p) { return p.type != "farm" && p.type != "mine"; }

	std::string Buy(const std::string& id, int rentLevel)
	{
		Tick();  // settle the days so far at the old holdings (income is computed on demand, not on a timer)
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		for (auto& p : g_props) {
			if (p.id != id) continue;
			if (Level(p) > 0) return "You already own this.";
			if (!TownOn(p)) return "Property is switched off here (Book of Legend, Settings).";
			if (!MineCleared(p)) {
				spdlog::info("estate {}: not cleared yet - no sale", p.id);
				return Tr("Nobody will work here while it is overrun. Clear it of its enemies first, then the mine is yours to buy.");
			}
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
			else if (rentLevel == 1 && FairRentCounts(p)) Engine().RecordAct("fair_rent", Now(), p.hold, {});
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
			for (auto k : { "_tier", "_guard", "_dmg", "_crate" }) St().erase(K(k, p.id));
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
			else if (lvl == 1 && FairRentCounts(p)) Engine().RecordAct("fair_rent", Now(), p.hold, {});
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
		const int today = Day();
		if (!s.contains("estate_day")) { s["estate_day"] = today; return; }
		const int last = s["estate_day"];
		if (today < last) { s["estate_day"] = today; return; }  // the clock went back (console): start counting from here
		const int days = std::min(60, today - last);
		if (days <= 0) return;
		s["estate_day"] = today;
		if (!s.contains("estate_seed")) s["estate_seed"] = static_cast<std::int32_t>(std::random_device{}() & 0x7fffffff);
		const auto seed = static_cast<std::uint64_t>(s["estate_seed"]);
		// day by day (1.1): every day has its trade event, its raids and its supply crates
		double total = 0.0;
		std::vector<std::string> news;
		int raided = 0, repelled = 0, lost = 0;
		for (int d = today - days + 1; d <= today; ++d) {
			const auto ev = Econ::EventOn(d);
			for (std::size_t i = 0; i < g_props.size(); ++i) {
				const auto& p = g_props[i];
				if (!Level(p) || p.type == "special") continue;
				total += DayIncome(p, d, ev) - DayWages(p, ev);
				if (Econ::HasCrates(p.type)) {
					const int c = Stat(K("_crate", p.id)) + static_cast<int>(std::lround(100.0 / Econ::kCrateDays));
					s[K("_crate", p.id)] = std::min(Econ::kMaxCrates * 100, c);
				}
				if (!RaidsOn()) continue;
				const float chance = Econ::RaidChance(p.type, Guard(p), ev, DragonBoom(p.hold, d), Clears(p.hold));
				std::mt19937 rng(static_cast<std::uint32_t>(Econ::Hash(seed ^ (static_cast<std::uint64_t>(d) << 12) ^ i)));
				std::uniform_real_distribution<float> u(0.0f, 1.0f);
				if (u(rng) >= chance) continue;
				const char* who = Econ::Raiders(HoldCode(p.hold));
				if (Guard(p) >= Econ::kMaxGuard && u(rng) < Econ::kRepelChance) {
					const int loot = std::max(25, IncomeWeek(p) / 10);
					total += loot;
					++repelled;
					news.push_back(fmt::format("{} attacked {}. Your mercenaries drove them off and took {} gold from them.", who, p.name, loot));
					continue;
				}
				const int loss = Econ::RaidLoss(IncomeWeek(p), Guard(p));
				total -= loss;
				lost += loss;
				++raided;
				s[K("_dmg", p.id)] = d + Econ::kDamageDays;
				news.push_back(fmt::format("{} raided {}: {} gold lost, it earns half for {} days.", who, p.name, loss, Econ::kDamageDays));
			}
		}
		if (raided) s["estates_raids"] += raided;
		if (repelled) s["estates_repelled"] += repelled;
		// keep the fraction so small incomes are not lost; what the income cannot cover stays owed (estate_debt)
		std::int64_t total100 = s["estate_frac"] + std::llround(total * 100.0) - s["estate_debt"] * 100LL;
		s["estate_debt"] = 0;
		std::int64_t gold100 = s["estate_gold"] * 100LL + total100;
		if (gold100 < 0) { s["estate_debt"] = static_cast<std::int32_t>((-gold100 + 99) / 100); gold100 = 0; }
		s["estate_gold"] = static_cast<std::int32_t>(gold100 / 100);
		s["estate_frac"] = static_cast<std::int32_t>(gold100 % 100);
		spdlog::info("estates: {} day(s) settled, {:.0f} net, {} raids ({} gold lost), {} repelled, {} gold waiting", days, total, raided, lost, repelled,
			static_cast<int>(s["estate_gold"]));
		for (std::size_t i = 0; i < news.size() && i < 2; ++i) Notify(news[i]);
		if (news.size() > 2) Notify(TrF("{} more attacks on your property.", news.size() - 2));
		if (!news.empty()) s["estate_lastnews"] = today;
	}

	// ----------------------------------------------------------------------------------------------- 1.1 economy
	int Tier(const Property& p) { return std::clamp(Stat(K("_tier", p.id), 1), 1, Econ::kMaxTier); }
	int Guard(const Property& p) { return std::clamp(Stat(K("_guard", p.id), 0), 0, Econ::kMaxGuard); }
	int DamagedDays(const Property& p) { return std::max(0, Stat(K("_dmg", p.id)) - Day()); }
	int Crates(const Property& p) { return Level(p) && Econ::HasCrates(p.type) ? Stat(K("_crate", p.id)) / 100 : 0; }
	int CratesAll() { int n = 0; for (auto& p : g_props) n += Crates(p); return n; }

	int Bounty(Hold h)
	{
		static const char* fac[kHolds] = { "CrimeFactionWhiterun", "CrimeFactionFalkreath", "CrimeFactionReach", "CrimeFactionHaafingar", "CrimeFactionHjaalmarch",
			"CrimeFactionPale", "CrimeFactionWinterhold", "CrimeFactionEastmarch", "CrimeFactionRift", "DLC2CrimeRavenRockFaction" };
		static std::array<RE::TESFaction*, kHolds> cached{};
		static bool resolved = false;
		if (!resolved) { for (std::size_t i = 0; i < kHolds; ++i) cached[i] = FormAs<RE::TESFaction>(fac[i]); resolved = true; }
		const auto i = static_cast<std::size_t>(h);
		return i < kHolds && cached[i] ? std::max(0, static_cast<int>(cached[i]->GetCrimeGold())) : 0;
	}

	float HoldBonus(Hold h)
	{
		float b = Econ::Synergy(OwnedInHold(h)) + Econ::ClearBonus(Clears(h));
		if (DragonBoom(h, Now())) b += 0.18f;
		b += Contracts::CharterBonus(h);  // 1.2: the Imperial charter after the Jarl's Gold contract
		return b;
	}

	int WagesWeek(const Property& p)
	{
		if (!Level(p)) return 0;
		return static_cast<int>(std::lround(p.upkeepWeek * Econ::TierUpkeep(Tier(p)))) + Econ::GuardWageWeek(IncomeWeek(p), Guard(p));
	}

	int WeekNow(const Property& p)
	{
		const int d = Day();
		const auto ev = Econ::EventOn(d);
		return static_cast<int>(std::lround((DayIncome(p, d, ev) - DayWages(p, ev)) * g_periodDays));
	}

	float RaidChanceNow(const Property& p)
	{
		if (!RaidsOn() || p.type == "special") return 0.0f;
		return Econ::RaidChance(p.type, Guard(p), Econ::EventOn(Day()), DragonBoom(p.hold, Now()), Clears(p.hold));
	}

	namespace
	{
		bool Pay(int cost)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
			if (!pc || !gold || pc->GetItemCount(gold) < cost) return false;
			pc->RemoveItem(gold, cost, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			return true;
		}
	}

	std::string Upgrade(const std::string& id)
	{
		Tick();
		for (auto& p : g_props) {
			if (p.id != id) continue;
			if (!Level(p)) return "You don't own this.";
			if (!Econ::Upgradable(p.type)) return "This property cannot be expanded.";
			const int next = Tier(p) + 1;
			if (next > Econ::kMaxTier) return "It is already a Grand Monopoly.";
			const int cost = Econ::UpgradeCost(p.price, next);
			if (!Pay(cost)) return "You don't have enough gold for that.";
			St()[K("_tier", p.id)] = next;
			St()["estates_spent"] += cost;
			St()["estates_upgrades"] += 1;
			Engine().RecordAct("property_upgraded", Now(), p.hold, Witnesses(RE::PlayerCharacter::GetSingleton(), 1500.0f), static_cast<float>(cost));
			spdlog::info("estate upgraded: {} to tier {} for {}", p.id, next, cost);
			Contracts::On(3, p.hold, 1);
			return fmt::format("{} is now: {}.", p.name, Econ::kTierName[next]);
		}
		return "Unknown property.";
	}

	std::string HireGuard(const std::string& id)
	{
		Tick();
		for (auto& p : g_props) {
			if (p.id != id) continue;
			if (!Level(p) || p.type == "special") return "You don't own this.";
			const int next = Guard(p) + 1;
			if (next > Econ::kMaxGuard) return "The best guards are already there.";
			const int cost = Econ::GuardCost(p.price, next);
			if (!Pay(cost)) return "You don't have enough gold for that.";
			St()[K("_guard", p.id)] = next;
			St()["estates_spent"] += cost;
			spdlog::info("estate guards: {} level {} for {}", p.id, next, cost);
			return fmt::format("{} guard {} now.", Econ::kGuardName[next], p.name);
		}
		return "Unknown property.";
	}

	std::string ClaimCrates()
	{
		Tick();
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return "";
		int crates = 0;
		for (auto& p : g_props) {
			const int n = Crates(p);
			if (n <= 0) continue;
			const auto c = Econ::CrateFor(p.type);
			for (auto it : { c.a, c.b })
				if (auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(it.form))
					pc->AddObjectToContainer(obj, nullptr, n * Econ::CrateCount(it.count, Tier(p)), nullptr);
			St()[K("_crate", p.id)] = Stat(K("_crate", p.id)) % 100;
			crates += n;
			Contracts::On(2, p.hold, n);
		}
		return crates ? fmt::format("{} supply crates unloaded into your pack.", crates) : "No supply crates are waiting.";
	}

	void OnDragonSlain(Hold h)
	{
		Contracts::On(1, h, 1);
		if (h == Hold::None || h == Hold::All || !OwnedInHold(h)) return;
		St()[std::string("estate_boom:") + HoldCode(h)] = static_cast<std::int32_t>((Now() + Econ::kDragonBoomDays) * 100.0);
		Notify(TrF("A dragon fell in {}: your property there earns 18 % more for 5 days, and raiders keep away.", UI::HoldLabel(h)));
	}

	void OnCleared(Hold h)
	{
		if (h == Hold::None || h == Hold::All) return;
		Contracts::On(0, h, 1);
		const auto k = std::string("estate_clears:") + HoldCode(h);
		if (Stat(k) < Econ::kMaxClears) St()[k] = Stat(k) + 1;
	}

	bool TamrielEstatesLoaded() { return GetModuleHandleW(L"TamrielEstates.dll") != nullptr; }

	void RecountOwned() { Recount(); }

	int OwnedIn(Hold h)
	{
		if (h != Hold::All) return OwnedInHold(h);
		int n = 0;
		for (std::size_t i = 0; i < kHolds; ++i) n += OwnedInHold(static_cast<Hold>(i));
		return n;
	}

	void DebugRemigrate()
	{
		{ std::scoped_lock l(Lock()); St().erase("re_migrated"); }
		OnLoad();
	}

	int UpkeepWeek()
	{
		int w = 0;
		for (auto& p : g_props) w += WagesWeek(p);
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
			if (moved) Notify(TrF("Legende took over {} properties from Real Estate. You can disable Real Estate now.", moved));
		}
		// signs: while Real Estate is still active its own signs stand there - ours stay hidden
		RefreshSigns();
		for (auto& p : g_props)
			if (p.type == "mine") ApplyMine(p, Level(p) > 0);
		Recount();
		static bool warned = false;
		if (!warned && TamrielEstatesLoaded()) {
			warned = true;
			spdlog::info("Tamriel Estates is loaded alongside Legende");
			Notify("Tamriel Estates is installed. Legende 1.1 has its own expansions, guards, raids and trade events: use only one of the two.");
		}
	}
}
