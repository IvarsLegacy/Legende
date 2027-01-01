// Legende - links to other mods, each one switchable on its own.
//
// A link works only when its mod is loaded AND the player left it switched on (Legende.ini [Integrations]).
// Without the mod it is off by itself and greyed out in the menus; nothing is looked up, so a missing mod can not
// crash anything. The fixed links are listed here; the data-driven ones (other mods' houses, shops and quests in
// data/modlinks.json and data/quests_mods.json) get one switch per mod, named after the plugin.

#include "Plugin.h"

#include <SimpleIni.h>
#include <algorithm>
#include <mutex>

namespace LGD::Integr
{
	namespace
	{
		const std::string kIni = "Data/SKSE/Plugins/Legende/Legende.ini";
		std::vector<Def>                  g_defs;
		std::map<std::string, bool>       g_enabled;   // lower-case id -> switch
		std::map<std::string, std::string> g_byPlugin; // lower-case plugin -> id
		std::once_flag                    g_once;

		std::string Lower(std::string s)
		{
			std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}

		bool Vanilla(const std::string& plugin)
		{
			static const char* base[] = { "skyrim.esm", "update.esm", "dawnguard.esm", "hearthfires.esm", "dragonborn.esm" };
			const auto p = Lower(plugin);
			if (p.starts_with("legende") || p.starts_with("cc")) return true;  // our own plugins, Creation Club
			return std::any_of(std::begin(base), std::end(base), [&](const char* b) { return p == b; });
		}

		void Add(std::string id, std::string name, std::string plugin, std::string what)
		{
			const auto key = Lower(id);
			if (std::any_of(g_defs.begin(), g_defs.end(), [&](const Def& d) { return Lower(d.id) == key; })) return;
			g_byPlugin[Lower(plugin)] = key;
			g_defs.push_back({ std::move(id), std::move(name), std::move(plugin), std::move(what) });
		}

		void Build()
		{
			Add("OStim", "OStim", "OStim.esp", "Love scenes count for your reputation (affairs, infidelity, the spouse finding out).");
			Add("SexLab", "SexLab", "SexLab.esm", "Love scenes count for your reputation, like with OStim.");
			Add("Heartbound", "Heartbound", "Herzensband.esp", "Weddings, breakups and affairs from Heartbound; being drunk in public.");
			Add("RealEstate", "Real Estate", "RE_RealEstate_Core.esp", "Properties bought with Real Estate are taken over once when a save loads.");
			Add("Missives", "Missives", "Missives.esp", "Finished notice board jobs earn fame, law and dependability in their hold.");
			Add("ETHOS", "ETHOS (conflict warning)", "ETHOS.esp", "Legende has its own morality system: you are told to disable ETHOS, or morality counts twice.");
			Add("ImmersiveSpeechcraft", "Immersive Speechcraft", "Immersive Speechcraft.esp", "Robbing, begging, gifts, insults and tricks in its dialogue count as deeds.");
			Add("EconomyOverhaul", "Economy Overhaul", "EconomyOverhaulandSpeechcraftImprovements.esp", "Its haggling perks already move prices: Legende's price band is halved and the total kept within limits.");
			Add("AFDI", "Aetherium Forge Destroys Items", "Aetherium Forge Destroys Items.esp", "Destroying an artifact in the Aetherium Forge counts as a deed, with the reputation values AFDI gives it.");
			Add("AdventurersGuild", "Adventurers Guild", "AdventurersGuild.esp", "Guild promotions, hold crest stamps and passing the Golden Hand become stories; a stamp's guild discount and Legende's prices do not stack.");
			Add("IsekaiHero", "Isekai Hero", "IsekaiHero.esp", "What the System hands you is not fame; its gifts and your System Rank become stories, and your titles and fame earn System Points.");
			const auto fixed = g_defs.size();
			// one switch per other mod that data/modlinks.json and data/quests_mods.json know
			auto plugins = ModLinks::Plugins();
			{ std::scoped_lock l(Lock()); for (auto& q : Engine().data.quests) if (!q.plugin.empty()) plugins.push_back(q.plugin); }
			for (auto& plugin : plugins)
				if (!Vanilla(plugin)) {
					auto name = plugin.substr(0, plugin.find_last_of('.'));
					Add(plugin, name, plugin, "Houses, shops, inns and quests of this mod count for Legende.");
				}
			std::sort(g_defs.begin() + static_cast<std::ptrdiff_t>(fixed), g_defs.end(), [](const Def& a, const Def& b) { return Lower(a.name) < Lower(b.name); });
		}
	}

	void Init()
	{
		std::call_once(g_once, Build);
		CSimpleIniA ini;
		ini.SetUnicode();
		ini.LoadFile(kIni.c_str());
		auto dh = RE::TESDataHandler::GetSingleton();
		int present = 0;
		for (auto& d : g_defs) {
			g_enabled[Lower(d.id)] = ini.GetBoolValue("Integrations", d.id.c_str(), true);
			if (PluginLoaded(dh, d.plugin)) ++present;
		}
		spdlog::info("integrations: {} known, {} of their mods loaded", g_defs.size(), present);
	}

	const std::vector<Def>& All() { std::call_once(g_once, Build); return g_defs; }

	bool Present(const Def& d) { return PluginLoaded(RE::TESDataHandler::GetSingleton(), d.plugin); }

	bool Enabled(const std::string& id)
	{
		auto it = g_enabled.find(Lower(id));
		return it == g_enabled.end() || it->second;
	}

	bool On(const std::string& id)
	{
		for (auto& d : All())
			if (Lower(d.id) == Lower(id)) return Enabled(id) && Present(d);
		return false;
	}

	bool PluginOn(const std::string& plugin)
	{
		if (Vanilla(plugin)) return true;
		auto it = g_byPlugin.find(Lower(plugin));
		if (it != g_byPlugin.end() && !Enabled(it->second)) return false;
		return PluginLoaded(RE::TESDataHandler::GetSingleton(), plugin);
	}

	void Set(const std::string& id, bool on)
	{
		g_enabled[Lower(id)] = on;
		CSimpleIniA ini;
		ini.SetUnicode();
		ini.LoadFile(kIni.c_str());
		ini.SetBoolValue("Integrations", id.c_str(), on);
		if (ini.SaveFile(kIni.c_str()) < 0) spdlog::warn("could not write {}", kIni);
		else spdlog::info("integration {} = {}", id, on);
		RequestUpdate(Upd::kHouse | Upd::kQuests);
	}
}
