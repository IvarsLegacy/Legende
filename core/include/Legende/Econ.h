// Legende - property economy (1.1): upgrade tiers, guards and raids, rotating trade events, hold synergy, dragon booms,
// cleared dungeons, bounty seizure and supply crates. Pure functions, no game types, so the core tests can check them.
// Design and numbers adapted from Tamriel Estates by P3LAY (GPL-3.0-or-later, nexusmods.com/skyrimspecialedition/mods/200913).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace Legende::Econ
{
	constexpr int kMaxTier = 4, kMaxGuard = 3;

	// ------------------------------------------------------------------------------------------- tiers
	inline constexpr std::array<float, 5> kTierIncome{ 0.0f, 1.00f, 1.55f, 2.25f, 3.20f };
	inline constexpr std::array<float, 5> kTierUpkeep{ 0.0f, 1.00f, 1.35f, 1.80f, 2.35f };
	inline constexpr std::array<float, 5> kTierCost{ 0.0f, 0.0f, 0.90f, 1.75f, 3.00f };   // x purchase price
	inline constexpr std::array<float, 5> kTierCrates{ 0.0f, 1.00f, 1.50f, 2.00f, 3.00f };
	inline constexpr const char* kTierName[5]{ "", "Deed", "Expanded", "Guildhall Charter", "Grand Monopoly" };

	inline int   Tier(int t) { return std::clamp(t, 1, kMaxTier); }
	inline float TierIncome(int t) { return kTierIncome[Tier(t)]; }
	inline float TierUpkeep(int t) { return kTierUpkeep[Tier(t)]; }
	inline bool  Upgradable(const std::string& type) { return type != "special"; }
	inline int   UpgradeCost(int price, int nextTier)
	{
		if (nextTier < 2 || nextTier > kMaxTier) return 0;
		return std::max(100, static_cast<int>(std::lround(price * kTierCost[nextTier] / 50.0f)) * 50);
	}

	// ------------------------------------------------------------------------------------------- guards
	inline constexpr std::array<float, 4> kGuardCost{ 0.0f, 0.18f, 0.40f, 0.72f };   // hiring, x purchase price
	inline constexpr std::array<float, 4> kGuardWage{ 0.0f, 0.08f, 0.15f, 0.25f };   // per week, x gross income
	inline constexpr std::array<float, 4> kGuardRisk{ 1.00f, 0.55f, 0.25f, 0.08f };
	inline constexpr std::array<float, 4> kGuardLoss{ 1.00f, 0.65f, 0.35f, 0.15f };
	inline constexpr const char* kGuardName[4]{ "Unprotected", "Night watch", "Hold garrison", "Elite mercenaries" };

	inline int GuardCost(int price, int nextLevel)
	{
		if (nextLevel < 1 || nextLevel > kMaxGuard) return 0;
		return std::max(100, static_cast<int>(std::lround(price * kGuardCost[nextLevel] / 25.0f)) * 25);
	}
	inline int GuardWageWeek(int grossWeek, int level)
	{
		level = std::clamp(level, 0, kMaxGuard);
		return level ? std::max(1, static_cast<int>(std::lround(grossWeek * kGuardWage[level]))) : 0;  // a share of the income: small farms pay little
	}

	// ------------------------------------------------------------------------------------------- trade events
	enum class Event : int { Steady, TradeFestival, OreBonanza, WarOrders, BumperHarvest, Blizzard, BanditSurge, ThalmorAudit, Count };
	constexpr int kEventDays = 4;

	inline std::uint64_t Hash(std::uint64_t x)
	{
		x += 0x9E3779B97F4A7C15ull;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
		return x ^ (x >> 31);
	}
	// the same for every save on the same day: no state, nothing to store. About a third of the time trade is steady.
	inline Event EventOn(int day)
	{
		const auto h = Hash(0x1E6E9DEull + static_cast<std::uint64_t>(std::max(0, day) / kEventDays)) % 11;
		return h < 4 ? Event::Steady : static_cast<Event>(h - 3);
	}
	inline int EventDaysLeft(int day) { return kEventDays - std::max(0, day) % kEventDays; }
	inline const char* EventName(Event e)
	{
		switch (e) {
		case Event::TradeFestival: return "Trade festival";
		case Event::OreBonanza:    return "Rich ore veins";
		case Event::WarOrders:     return "War supply orders";
		case Event::BumperHarvest: return "Bumper harvest";
		case Event::Blizzard:      return "Blizzard";
		case Event::BanditSurge:   return "Bandits on the roads";
		case Event::ThalmorAudit:  return "Thalmor tariff audit";
		default:                   return "Steady trade";
		}
	}
	inline const char* EventText(Event e)
	{
		switch (e) {
		case Event::TradeFestival: return "Inns and shops earn 25 % more.";
		case Event::OreBonanza:    return "Mines earn 30 % more.";
		case Event::WarOrders:     return "Shops and mines earn 20 % more, but raids are 15 % more likely.";
		case Event::BumperHarvest: return "Farms and inns earn 25 % more.";
		case Event::Blizzard:      return "Shops earn 20 % less, inns 20 % more.";
		case Event::BanditSurge:   return "Raids on your property are 45 % more likely.";
		case Event::ThalmorAudit:  return "Upkeep and wages cost 20 % more, shops earn 15 % more.";
		default:                   return "Trade runs as usual.";
		}
	}
	inline float EventIncome(Event e, const std::string& t)
	{
		switch (e) {
		case Event::TradeFestival: return t == "inn" || t == "shop" ? 1.25f : 1.0f;
		case Event::OreBonanza:    return t == "mine" ? 1.30f : 1.0f;
		case Event::WarOrders:     return t == "shop" || t == "mine" ? 1.20f : 1.0f;
		case Event::BumperHarvest: return t == "farm" || t == "inn" ? 1.25f : 1.0f;
		case Event::Blizzard:      return t == "shop" ? 0.80f : t == "inn" ? 1.20f : 1.0f;
		case Event::ThalmorAudit:  return t == "shop" ? 1.15f : 1.0f;
		default:                   return 1.0f;
		}
	}
	inline float EventRaid(Event e) { return e == Event::BanditSurge ? 1.45f : e == Event::WarOrders ? 1.15f : 1.0f; }
	inline float EventUpkeep(Event e) { return e == Event::ThalmorAudit ? 1.20f : 1.0f; }

	// ------------------------------------------------------------------------------------------- the hold around it
	constexpr int   kMaxClears = 6;
	constexpr float kDragonBoomDays = 5.0f;
	inline float Synergy(int ownedInHold) { return ownedInHold >= 2 ? std::min(0.24f, 0.08f * (ownedInHold - 1)) : 0.0f; }
	inline float ClearBonus(int clears) { return std::min(kMaxClears, std::max(0, clears)) * 0.02f; }
	// an unpaid bounty: the jarl seizes part of the income (8 % from 100 gold up to 35 % at 2000+)
	inline float BountyCut(int bounty)
	{
		if (bounty < 100) return 0.0f;
		return std::min(0.35f, 0.08f + 0.27f * std::min(1.0f, (bounty - 100) / 1900.0f));
	}

	// daily chance (0..0.45) that raiders hit one property
	inline float BaseRisk(const std::string& t)
	{
		return t == "mine" ? 0.07f : t == "farm" ? 0.05f : t == "shop" ? 0.04f : t == "inn" ? 0.035f : t == "house" ? 0.015f : 0.0f;
	}
	inline float RaidChance(const std::string& type, int guard, Event e, bool dragonBoom, int clears)
	{
		float p = BaseRisk(type) * kGuardRisk[std::clamp(guard, 0, kMaxGuard)];
		p *= std::max(0.70f, 1.0f - std::min(kMaxClears, std::max(0, clears)) * 0.05f);
		if (dragonBoom) p *= 0.60f;
		p *= EventRaid(e);
		return std::clamp(p, 0.0f, 0.45f);
	}
	// what raiders carry off: part of a week's income (the steward's chest), less with guards
	inline int RaidLoss(int grossWeek, int guard) { return static_cast<int>(std::lround(grossWeek * 0.6f * kGuardLoss[std::clamp(guard, 0, kMaxGuard)])); }
	constexpr float kRepelChance = 0.6f;   // elite mercenaries drive raiders off
	constexpr int   kDamageDays = 3;       // a raided property earns half for 3 days
	inline const char* Raiders(const std::string& holdCode)
	{
		return holdCode == "RE" ? "Forsworn" : holdCode == "HJ" ? "Vampires" : holdCode == "SO" ? "Ash spawn" : "Bandits";
	}

	// ------------------------------------------------------------------------------------------- supply crates
	constexpr float kCrateDays = 3.0f;
	constexpr int   kMaxCrates = 5;
	struct CrateItem { std::uint32_t form; int count; };
	struct Crate { const char* label; CrateItem a, b; };
	inline Crate CrateFor(const std::string& t)
	{
		if (t == "mine") return { "Iron and steel ingots", { 0x5ACE4, 3 }, { 0x5ACE5, 2 } };
		if (t == "farm") return { "Wheat and firewood", { 0x4B0BA, 4 }, { 0x6F993, 4 } };
		if (t == "inn")  return { "Mead and bread", { 0x34C5D, 3 }, { 0x65C97, 2 } };
		if (t == "shop") return { "Leather and salt", { 0xDB5D2, 2 }, { 0x34CDF, 3 } };
		return { "", { 0, 0 }, { 0, 0 } };
	}
	inline bool HasCrates(const std::string& t) { return t == "mine" || t == "farm" || t == "inn" || t == "shop"; }
	inline int  CrateCount(int baseCount, int tier) { return std::max(1, static_cast<int>(std::lround(baseCount * kTierCrates[Tier(tier)]))); }
}
