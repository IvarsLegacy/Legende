// ShadowMask link (Legende 1.2, user 23.12.): only when ShadowMask.dll is loaded. No code of ShadowMask is used: Legende
// reads the status file ShadowMask writes itself (Data/SKSE/Plugins/ShadowMask/status.json, about 1 s after each change).
//  - mask on: deeds go to the masked outlaw (like the Gray Cowl), strangers do not know your face
//  - a guard sees you take the mask off (ShadowMask moves that hold's masked bounty to your real name): the outlaw's deeds
//    become yours, and that is news ("outlaw_unmasked")
//  - faction disguise worn: nobody recognises you, deeds are not yours; cover blown in front of people: "spy_exposed"
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

namespace LGD::ShadowMask
{
	using namespace Legende;
	namespace
	{
		struct Status
		{
			bool                       masked = false;
			std::string                disguise;  // "" = none
			bool                       coverBlown = false;
			std::array<int, 10>        real{}, maskedBounty{};
		};
		std::mutex                       g_lock;
		Status                           g_st;
		bool                             g_have = false;
		std::filesystem::file_time_type  g_mtime{};
		int                              g_loaded = -1;

		Hold HoldOfName(const std::string& n)
		{
			static const std::pair<const char*, Hold> map[] = { { "Whiterun", Hold::WR }, { "Eastmarch", Hold::EM }, { "Haafingar", Hold::HA },
				{ "Hjaalmarch", Hold::HJ }, { "The Pale", Hold::PA }, { "The Reach", Hold::RE }, { "The Rift", Hold::RI }, { "Falkreath", Hold::FK },
				{ "Winterhold", Hold::WI }, { "Solstheim", Hold::SO } };
			for (auto& [s, h] : map)
				if (n == s) return h;
			return Hold::None;
		}

		std::filesystem::path StatusPath() { return std::filesystem::path("Data") / "SKSE" / "Plugins" / "ShadowMask" / "status.json"; }

		bool Read(Status& out)
		{
			std::ifstream f(StatusPath());
			if (!f) return false;
			auto j = nlohmann::json::parse(f, nullptr, false);
			if (j.is_discarded() || !j.is_object()) return false;
			out.masked = j.value("isMasked", false);
			out.disguise = j.value("disguiseFaction", std::string("None"));
			if (out.disguise == "None") out.disguise.clear();
			out.coverBlown = j.value("coverBlown", false);
			if (auto h = j.find("holds"); h != j.end() && h->is_array())
				for (auto& e : *h) {
					const Hold hold = HoldOfName(e.value("hold", std::string()));
					if (hold == Hold::None) continue;
					out.real[static_cast<std::size_t>(hold)] = e.value("realBounty", 0);
					out.maskedBounty[static_cast<std::size_t>(hold)] = e.value("maskedBounty", 0);
				}
			return true;
		}
	}

	bool Loaded()
	{
		if (g_loaded < 0) g_loaded = GetModuleHandleW(L"ShadowMask.dll") ? 1 : 0;
		return g_loaded == 1;
	}

	bool Masked() { std::scoped_lock l(g_lock); return Loaded() && g_have && g_st.masked; }
	bool Disguised() { std::scoped_lock l(g_lock); return Loaded() && g_have && !g_st.disguise.empty(); }
	std::string DisguiseName() { std::scoped_lock l(g_lock); return g_st.disguise; }

	// called on equip changes (twice: at once and after ShadowMask wrote its file) and every 30 s; cheap when nothing changed
	void Refresh()
	{
		if (!Loaded()) return;
		std::error_code ec;
		const auto mt = std::filesystem::last_write_time(StatusPath(), ec);
		Status now;
		{
			std::scoped_lock l(g_lock);
			if (ec || (g_have && mt == g_mtime)) return;
			if (!Read(now)) return;
			g_mtime = mt;
		}
		Status before;
		bool   first;
		{
			std::scoped_lock l(g_lock);
			before = g_st;
			first = !g_have;
			g_st = now;
			g_have = true;
		}
		if (first || before.masked != now.masked || before.disguise != now.disguise) {
			spdlog::info("shadowmask: mask {}, disguise '{}'", now.masked ? "on" : "off", now.disguise);
			RequestUpdate(Upd::kEffects | Upd::kNearby);  // Effects sets who the deeds belong to; people look again
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (first || !pc) return;
		std::scoped_lock l(Lock());
		auto& c = Engine();
		// unmasking seen by a guard: ShadowMask moved a hold's masked bounty onto the real name
		if (before.masked && !now.masked)
			for (std::size_t h = 0; h < now.real.size(); ++h)
				// the real bounty rises exactly when the mask comes off: ShadowMask merged the masked one (in-game 23.12.: the
				// file with the masked bounty may not have been read yet when the mask came off, so only the real side is compared)
				if (now.real[h] > before.real[h]) {
					const int n = c.UnmaskOutlaw(Now(), static_cast<Hold>(h), Witnesses(pc, 2500.0f));
					spdlog::info("shadowmask: unmasked in front of a guard in {} - {} deeds of the masked outlaw are yours now", HoldCode(static_cast<Hold>(h)), n);
					Notify("They saw your face. Everyone will know who the masked outlaw is.");
					break;
				}
		if (!before.coverBlown && now.coverBlown) {
			const auto w = Witnesses(pc, 2000.0f);
			c.RecordAct("spy_exposed", Now(), HoldOfRef(pc), w);
			spdlog::info("shadowmask: cover blown ({}), {} witnesses", before.disguise.empty() ? now.disguise : before.disguise, w.size());
		}
	}
}
