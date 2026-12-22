Legende - Reputation, Morality and Renown
=========================================

Skyrim remembers who you are. Legende merges a reputation system, a morality system and hold standing
into one native system, inspired by Fable.

Requirements
- Skyrim Special Edition 1.5.97 with Dawnguard, Hearthfire and Dragonborn
- SKSE64, Address Library for SKSE Plugins, RaceMenu, powerofthree's Papyrus Extender
- Angelic Halos and Demonic Horns (meshes and textures for halo and horns)
- Optional: Prisma UI (Book of Legend), SKSE Menu Framework (settings menu)
- Works together with Heartbound: https://www.nexusmods.com/skyrimspecialedition/mods/204498

Do not use together with (Legende replaces them):
- Skyrim Reputation, Skyrim Reputation Improved, Skyrim Reputation - Fixed and Patched
- Tamriel Renown
- RE - Real Estate / Real Estate Continued

Installation
- Install with Vortex or Mod Organizer 2. You can add it to an existing save.

How to use
- The lesser power "Book of Legend" opens the book (Prisma UI). Fully playable with a controller.
- Settings and modules: SKSE Menu Framework (F1), entry "Legende". There is no MCM.
- Settings file: SKSE\Plugins\Legende\Legende.ini. Log: Documents\My Games\Skyrim Special Edition\SKSE\Legende.log

Troubleshooting
- Matte or dark body that stays wrong after changing clothes: a broken skin texture entry from another mod or tool
  is stored in your save. Open the console and type:
    stopquest LGD_SkinFix
    startquest LGD_SkinFix
  Legende removes only empty skin texture entries from your character and tells you how many it found.
  Save afterwards to keep the repair.

Uninstall
- Not recommended in the middle of a playthrough. First switch off "Show transformation, halo and horns"
  (SKSE Menu Framework: Legende, Morality, Settings), save, then uninstall.

License
- Code (LegendeCore.dll, scripts, tools): GPL-3.0-or-later, see "Legende - LICENSE.txt". Legende uses code from
  Tamriel Renown (GPL-3.0). Source code: https://github.com/IvarsLegacy/Legende
- Own assets (herald voice, overlays, aura, data files) are released under GPL-3.0 together with the code.
- Assets from other mods follow the permissions of their authors (see the credits on the mod page).

Credits
- See the mod page for the full list: Skyrim Reputation (dcyren), Skyrim Reputation Improved (kieranjohn1),
  Real Estate (Habalak), Angelic Halos and Demonic Horns (volvaga0), Tamriel Renown contributors,
  CommonLibSSE-NG, nlohmann/json, spdlog, fmt.
- The herald's voice was made with ElevenLabs. Legende was written with AI assistance (Claude by Anthropic).
