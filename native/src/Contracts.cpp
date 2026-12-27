// Legende 1.2 - contracts from the Jarl and the guilds (idea and Bronze/Silver/Gold ladder after Tamriel Estates by P3LAY,
// GPL-3.0; no code taken). Everything happens in the world, nothing is clicked in a menu (user 23.12.):
//  - the courier brings the offer (books LegendeWelt.esp 0xC00.., esp/WeltBuilder/Contracts.cs)
//  - real deeds fulfil it: a place cleared, a dragon slain, supply crates brought in, a property expanded - in the hold
//  - the courier brings the thanks and the pay; the Jarl's Gold contract also brings the Imperial charter for that hold
//    (+10 % from every property there, Estates::HoldBonus)
// Who offers: the Jarl of a hold where you own property; the Companions when you are one of them; the Thieves Guild when
// you are a member and own property. One open contract per issuer; the next comes 3 days after the last was settled.
#include "Plugin.h"

namespace LGD::Contracts
{
	using namespace Legende;
	namespace
	{
		enum Issuer { kJarl, kCompanions, kGuild, kIssuers };
		enum Kind { kClear, kDragon, kSupply, kExpand };
		constexpr int  kNeed[4][4] = { { 0, 1, 2, 3 }, { 0, 1, 1, 2 }, { 0, 3, 6, 9 }, { 0, 1, 1, 2 } };  // same table in Contracts.cs
		constexpr int  kPay[4] = { 0, 500, 1500, 4000 };
		constexpr const char* kName[kIssuers] = { "jarl", "companions", "guild" };
		constexpr const char* kTierName[4] = { "", "Bronze", "Silver", "Gold" };

		auto& St() { return Engine().state.stats; }
		int   Stat(const std::string& k) { auto it = St().find(k); return it == St().end() ? 0 : it->second; }
		std::string Key(const char* what, int i) { return std::string("contract_") + what + ":" + kName[i]; }

		RE::TESObjectBOOK* Book(std::uint32_t local)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESObjectBOOK>(local, "LegendeWelt.esp") : nullptr;
		}

		void Courier(RE::TESObjectBOOK* letter, int gold)
		{
			if (!letter) return;
			SKSE::GetTaskInterface()->AddTask([letter, gold] {
				auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (!vm) return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
				auto args = RE::MakeFunctionArguments(static_cast<RE::TESForm*>(letter), static_cast<std::int32_t>(gold));
				vm->DispatchStaticCall(RE::BSFixedString("LGD_Main"), RE::BSFixedString("SendPayment"), args, cb);
				delete args;
			});
		}

		bool Member(const char* faction) { return Stat(std::string("member:") + faction) > 0; }

		// the hold the Jarl's next contract comes from: where you own property and the ladder is not finished
		Hold JarlHold()
		{
			Hold best = Hold::None;
			int  bestOwned = 0;
			for (std::size_t i = 0; i < kHolds; ++i) {
				const Hold h = static_cast<Hold>(i);
				const int  owned = Estates::OwnedIn(h);
				if (owned <= 0 || Stat(std::string("contract_done:jarl:") + HoldCode(h)) >= 3) continue;
				if (Realm::PlayerRules(h)) continue;  // Realmforge: you are the Jarl there yourself
				if (owned > bestOwned) { best = h; bestOwned = owned; }
			}
			return best;
		}

		int  DoneTier(int issuer, Hold h)
		{
			return issuer == kJarl ? Stat(std::string("contract_done:jarl:") + HoldCode(h)) : std::min(3, Stat(Key("done", issuer)));
		}

		void Offer(int issuer, double now)
		{
			Hold h = Hold::All;
			std::vector<int> kinds;
			if (issuer == kJarl) {
				h = JarlHold();
				if (h == Hold::None) return;
				kinds = { kClear, kDragon, kSupply, kExpand };
			} else if (issuer == kCompanions) {
				if (!Member("CompanionsFaction")) return;
				kinds = { kClear, kDragon };
			} else {
				if (!Member("ThievesGuildFaction") || Estates::OwnedIn(Hold::All) <= 0) return;
				kinds = { kSupply };
			}
			const int tier = std::min(3, DoneTier(issuer, h) + 1);
			// which kind: rotates, so the same task does not come twice in a row
			const int kind = kinds[static_cast<std::size_t>(Stat(Key("count", issuer))) % kinds.size()];
			St()[Key("kind", issuer)] = kind * 10 + tier;
			St()[Key("hold", issuer)] = static_cast<int>(h) + 1;
			St()[Key("prog", issuer)] = 0;
			St()[Key("count", issuer)] += 1;
			Courier(Book(0xC00u + static_cast<std::uint32_t>(issuer * 16 + kind * 4 + tier)), 0);
			spdlog::info("contract offered: {} {} kind {} in {} (need {})", kName[issuer], kTierName[tier], kind, HoldCode(h), kNeed[kind][tier]);
		}

		void Settle(int issuer, double now)
		{
			const int v = Stat(Key("kind", issuer));
			const int tier = v % 10;
			const Hold h = static_cast<Hold>(Stat(Key("hold", issuer)) - 1);
			St()[Key("kind", issuer)] = 0;
			St()[Key("next", issuer)] = static_cast<std::int32_t>((now + 3.0) * 100.0);
			if (issuer == kJarl) {
				auto& d = St()[std::string("contract_done:jarl:") + HoldCode(h)];
				d = std::max(d, tier);
			} else
				St()[Key("done", issuer)] = std::max(Stat(Key("done", issuer)), tier);
			St()["contracts_done"] += 1;
			auto pc = RE::PlayerCharacter::GetSingleton();
			Engine().RecordAct("contract_fulfilled", now, h == Hold::All ? (pc ? HoldOfRef(pc) : Hold::None) : h, pc ? Witnesses(pc, 1500.0f) : std::vector<std::uint32_t>{},
				static_cast<float>(tier));
			Courier(Book(0xC40u + static_cast<std::uint32_t>(issuer * 4 + tier)), kPay[tier]);
			if (issuer == kJarl && tier == 3 && h < Hold::Count) {
				St()[std::string("estate_charter:") + HoldCode(h)] = 1;
				Engine().RecordAct("charter_granted", now, h, {}, 0);
				Courier(Book(0xC50u), 0);
			}
			Notify(TrF("Contract fulfilled. A courier will bring the {} pay.", kTierName[tier]));
			spdlog::info("contract fulfilled: {} {} in {}", kName[issuer], kTierName[tier], HoldCode(h));
		}
	}

	// a deed that may count for an open contract (called from Estates / Events with the hold it happened in)
	void On(int kind, Hold where, int n)
	{
		if (n <= 0) return;
		const double now = Now();
		for (int i = 0; i < kIssuers; ++i) {
			const int v = Stat(Key("kind", i));
			if (!v || v / 10 != kind) continue;
			const Hold h = static_cast<Hold>(Stat(Key("hold", i)) - 1);
			if (h != Hold::All && h != where) continue;
			auto& p = St()[Key("prog", i)];
			p += n;
			const int need = kNeed[kind][v % 10];
			if (p >= need) Settle(i, now);
			else Notify(TrF("Contract: {} of {} done.", p, need));
		}
	}

	// housekeeping (30 s): offer the next contract when it is time
	void Tick()
	{
		if (!Engine().settings.contracts) return;
		const double now = Now();
		for (int i = 0; i < kIssuers; ++i) {
			if (Stat(Key("kind", i))) continue;
			if (now * 100.0 < Stat(Key("next", i))) continue;
			if (!Stat(Key("next", i))) {  // first time: not right away after loading an old save
				St()[Key("next", i)] = static_cast<std::int32_t>((now + 1.0) * 100.0);
				continue;
			}
			Offer(i, now);
			if (!Stat(Key("kind", i))) St()[Key("next", i)] = static_cast<std::int32_t>((now + 1.0) * 100.0);  // nobody to ask yet
		}
	}

	// test (DebugBook "contract:<issuer>"): offer now
	void DebugOffer(int issuer)
	{
		if (issuer < 0 || issuer >= kIssuers) return;
		St()[Key("kind", issuer)] = 0;
		Offer(issuer, Now());
	}

	float CharterBonus(Hold h) { return h < Hold::Count && Stat(std::string("estate_charter:") + HoldCode(h)) ? 0.10f : 0.0f; }
}
