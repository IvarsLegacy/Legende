// Legende 1.3.1 - Aetherium Forge Destroys Items (AFDI, Nexus mods/114021), optional, no master.
//
// AFDI destroys items dropped into the lava of the Aetherium Forge. For an artifact it sends the mod event
// "AFDI_ArtifactDestroyed" (strArg = the global it sets, e.g. "ANDR_AFDI_IsDestroyed_AzurasStar") and, when Skyrim
// Reputation is installed, raises Reputation's aedric/law/dependability counters by its own globals
// AFDI_GLOB_REP_<Prince>_Aed/_Law/_Dep. Legende replaces Reputation, so it listens to the same event and records the
// deed "artifact_destroyed" with exactly those values (the player may have tuned them in AFDI). Event driven, nothing
// is polled; without AFDI nothing is registered.

#include "Plugin.h"

#include <map>

namespace LGD::Afdi
{
	using namespace Legende;

	namespace
	{
		// AFDI's destroyed-global -> the prefix of its Reputation globals (from ANDR_AFDI_DestroyQuestScript.psc and
		// ANDR_AFDI_QuestItems_TriggerScript.psc, AFDI 2.1.2). Black Books have no Reputation values in AFDI: they get the act's own.
		const std::map<std::string, std::string, std::less<>> kRep = {
			{ "AzurasStar", "Azura" }, { "BlackStar", "AzuraBL" }, { "ClavicusVile", "Clavicus" }, { "Hircine", "Hircine" },
			{ "MehrunesDagon", "Mehrunes" }, { "Meridia", "Meridia" }, { "MolagBal", "Molag" }, { "Vaermina", "Vaermina" },
			{ "Boethiah", "Boethiah" }, { "HermaMora_OghmaInfinium", "HermaMora_Oghma" }, { "Malacath", "Malacath" },
			{ "Mephala", "Mephala" }, { "Namira", "Namira" }, { "Peryite", "Peryite" }, { "Sanguine", "Sanguine" },
			{ "Sheogorath", "Sheogorath" }, { "Nocturnal", "Nocturnal" }, { "AurielsBow", "Auriel" }, { "AurielsShield", "Auriel" },
			{ "Jyggalag", "Jyggalag" }, { "NecroAmulet", "Mannimarco" }, { "Sithis", "Sithis" }, { "Magnus", "Magnus" },
		};

		bool Global(const std::string& edid, float& out)
		{
			auto g = RE::TESForm::LookupByEditorID<RE::TESGlobal>(edid);
			if (!g) return false;
			out = g->value;
			return true;
		}

		void Destroyed(std::string key)
		{
			if (!Integr::On("AFDI")) return;
			constexpr std::string_view kPrefix = "ANDR_AFDI_IsDestroyed_";
			const std::string what = key.starts_with(kPrefix) ? key.substr(kPrefix.size()) : key;
			Axes axes;
			bool own = false;
			if (auto it = kRep.find(what); it != kRep.end()) {
				const std::string base = "AFDI_GLOB_REP_" + it->second;
				float aed = 0, law = 0, dep = 0;
				own = Global(base + "_Aed", aed) && Global(base + "_Law", law) && Global(base + "_Dep", dep);
				axes.aedric = aed;
				axes.law = law;
				axes.dependability = dep;
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			std::uint32_t id = 0;
			{
				std::scoped_lock l(Lock());
				id = Engine().RecordAct("artifact_destroyed", Now(), HoldOfRef(pc), Witnesses(pc, 1500.0f), 0, own ? &axes : nullptr);
			}
			spdlog::info("AFDI: {} destroyed, deed {} ({})", what, id,
				own ? std::format("AFDI's values aedric {} law {} dependability {}", axes.aedric, axes.law, axes.dependability) : std::string("Legende's values"));
		}

		struct Sink : RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* ev, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (!ev || !ev->eventName.c_str() || std::string_view(ev->eventName.c_str()) != "AFDI_ArtifactDestroyed")
					return RE::BSEventNotifyControl::kContinue;
				std::string key = ev->strArg.c_str() ? ev->strArg.c_str() : "";
				SKSE::GetTaskInterface()->AddTask([key] { Destroyed(key); });
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_sink;
	}

	void Init()
	{
		if (!PluginLoaded(RE::TESDataHandler::GetSingleton(), "Aetherium Forge Destroys Items.esp")) return;
		if (auto src = SKSE::GetModCallbackEventSource()) src->AddEventSink(&g_sink);
		spdlog::info("AFDI: listening for artifacts destroyed in the Aetherium Forge");
	}
}
