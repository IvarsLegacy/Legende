Legende - Reputation, Morality and Renown
=========================================

Skyrim remembers who you are. Legende merges a reputation system, a morality system and hold standing
into one native system, inspired by Fable.

Requirements
- Skyrim Special Edition 1.5.97 or Anniversary Edition 1.6.x with Dawnguard, Hearthfire and Dragonborn (one DLL for
  both, not VR). For Skyrim 1.7 there is a separate untested beta file on the Nexus page.
- SKSE64, Address Library for SKSE Plugins, RaceMenu, powerofthree's Papyrus Extender
- Angelic Halos and Demonic Horns (meshes and textures for halo and horns)
- Optional: Prisma UI or Magelight UI (Book of Legend; Legende takes whichever is installed,
  Legende.ini [Book] UIHost = auto | prisma | magelight), SKSE Menu Framework (settings menu)
- Optional: Mod Atlas shows the in-game guide for Legende (SKSE/Plugins/SkyrimTutorials/Packs/lenceviox-legende.json;
  without Mod Atlas the file does nothing)
- Works together with Heartbound: https://www.nexusmods.com/skyrimspecialedition/mods/204498

Do not use together with (Legende replaces them):
- Skyrim Reputation, Skyrim Reputation Improved, Skyrim Reputation - Fixed and Patched
- Tamriel Renown
- RE - Real Estate / Real Estate Continued
- Tamriel Estates (Legende 1.1 has its own expansions, guards, raids, trade events and contracts; a notice appears if both run)
- ETHOS (Legende contains its morality; a warning appears if both run)

Installation
- Install with Vortex or Mod Organizer 2. You can add it to an existing save.

How to use
- The lesser power "Book of Legend" opens the book (Prisma UI or Magelight UI). Fully playable with a controller.
- Settings and modules: SKSE Menu Framework (F1), entry "Legende". There is no MCM.
- What people say as you pass is shown as a subtitle line and, since 1.2, spoken aloud in 21 voice types (guards,
  commoners, Nords, soldiers, nobles ...; other voices show the line only). Switch: module "Remarks as you pass" or
  Legende.ini [Modules] Remarks = 0. The lines are in SKSE\Plugins\Legende\data\remarks.json.
  Only people within about 5 metres speak (1.2.1), at full volume only close by; the range is "near" in remarks.json.
  Too loud? Book of Legend > Settings > "Volume of remarks" (100/75/50/25 %, Legende.ini [Tuning] RemarkVolume);
  whispered gossip is always half as loud.
- Alternate start (1.3.4): Book of Legend > Settings > "Dragonborn and dragon talk" off (Legende.ini [Modules]
  DragonbornComments = 0) silences every line of Legende that takes you for the Dragonborn or talks of your dragons:
  the voiced greetings ("Dragonborn!", "You saved us all"), title greetings (Dragonborn, Dragonslayer, Dragon Hunter,
  Bane of Alduin, Bane of Miraak, the Loudmouth), "Heard he slew another dragon." and the herald's dragon news.
  The base game's own Dragonborn lines are not touched.
- Property (1.1): expand each property up to "Grand Monopoly" (more income), hire guards, collect supply crates in the
  Book of Legend. Bandits, Forsworn or vampires raid unguarded property now and then; switch: module "Raids on your
  property" or Legende.ini [Modules] EstateRaids = 0. Trade events change every 4 days, a slain dragon or cleared
  dungeons help your property in that hold, an unpaid bounty lets the jarl seize part of the income.
- Rent: buying, expanding or selling property costs no morality (1.2.1); extortionate rent costs morality and makes your tenants talk; a low rent on a house, shop or inn (1.2.1) gains a
  little morality and a good word in that hold (once a day). Farms and mines pay the same at any rent.
- Contracts (1.1): once you own property, the Jarl's steward, the Companions and the Thieves Guild (members only)
  send contracts by courier (Bronze, Silver, Gold): clear a lair, slay a dragon, deliver crates, expand. Do it in the
  world; pay and a letter of thanks come by courier. A Gold contract for a Jarl brings an Imperial Charter (+10 %
  income in that hold). Switch: module "Contracts by courier" or Legende.ini [Modules] Contracts = 0.
- Judged by your race (1.2): as in Skyrim Reputation, people start with a prejudice about your race (a Breton is
  thought a bit shady and self-serving, a Dunmer gets the worst of it). Book of Legend > Settings > Values or
  Legende.ini [Tuning] RacePrejudice = 1 (Normal), 0.5 (Mild), 0 (Off), 1.5 (Harsh). Race mods count as their base race.
- Necromancy (1.2): raising the dead only counts when someone sees it (followers and your thralls do not count).
- Property for city overhauls (1.2): switch the whole property system or single towns off (Book of Legend > Settings,
  SKSE menu or Legende.ini [Property]). A town switched off shows no signs and sells nothing; what you own keeps earning.
- Immersive Speechcraft and Economy Overhaul (optional, 1.2): robbing, begging, gifts, provoking and tricks from
  Immersive Speechcraft count as deeds. With Economy Overhaul, Legende's price bonus or penalty is halved, because its
  haggling perks move prices too. Both can be switched off under "Other mods".
- Shadowmask (optional): behind its mask or a faction disguise your deeds are not yours. Unmasked in front of a
  guard, the masked outlaw's deeds become yours. Legende only reads Shadowmask's status file.
- A guard who started a fight with you or your follower while you had no bounty costs only -10 and is no murder
  (once a day). Kills typed into the console are ignored.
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
  (SKSE Menu Framework: Legende, Morality, Settings) and the module "Gameplay effects" (price perks and skill
  bonuses), wait a few seconds, save, then uninstall.

Good to know
- Morality counts every deed, even unseen. Fame and standing only count what people know.
- Kills by your followers and summons count as yours.
- Some courier letters have consequences (a cursed hagraven letter, a bounty in the Reach, guild suspensions).
- Paying for a rumour spends the gold even if nobody believes it. Dark rumours can make a bold citizen attack you
  (never in an inn); switch "Attacks over dark rumours" off if you do not want that.
- At morality -400 you become an outcast: guards everywhere attack you. Forgiven above -350.
- Intimacy (1.2.2): a scene with your spouse is never infidelity. Your own home is private, and followers, your spouse
  and partners never count as strangers watching.
- OStim scenes (1.2.3) only count when something sexual happens. A kiss, a hug, holding hands or a dance (for
  example from OStim Romance) is not a love scene, so nobody laughs at you for it.
- People another mod is holding in place (an OStim scene, a Heartbound hug or talk) get no gestures or reactions
  from Legende (1.2.3), so nobody breaks away from a hug to wave at you.
- Town herald (1.3.0): his mouth moves when he speaks, and he stays out of the crowd's reactions. Crowds applaud
  instead of the war cheer (that looked like waving an invisible banner).
- Theft (1.3.0): a stolen item counts once. Putting it into your own chest or any container that is not someone
  else's, giving it to a follower or dropping it, then taking it back costs no morality again.
- Realmforge (1.3.0, optional): founding your realm, conquering or negotiating cities, becoming Jarl, plundering,
  executing or pardoning prisoners and changing taxes count as deeds in that hold. In holds you rule, people greet
  you as their Jarl and the guards salute. Realmforge reads your standing there for how content the people are.
- Isekai Hero (1.3.4, optional): the System's gift is not fame. When a HERO or ASCENDED blessing lifts your skills,
  your reputation still counts only the skill you earned yourself (measured skill by skill, so SHATTERED and CUSTOM
  blessings are handled too, and a Reboot that gives your old body back takes the gift back). The gift becomes a story
  once, and so does every new System Rank from D to S (rank S: title "Otherworlder"; from rank B people remark on you).
  The System pays System Points for every title earned by deeds and every 100 fame, multiplied like its own rewards
  (Legende.ini [IsekaiHero] PointsPerTitle = 3, PointsPerFame = 5, 0 = off). Quests, kills and guild work it pays itself.
- Raising the dead (1.3.4, Nexus report) counts only when peaceful people see it, not the draugr or bandits you are fighting, and costs 6 instead of 16 (Legende.ini [Tuning] NecromancyPenalty, 0 = off; at most 3 a day). Older entries are corrected once when you load your save.
- Mines full of enemies (1.3.4, Nexus report) are for sale only once you cleared them, as in Real Estate:
  Embershard, Bilegulch, Halted Stream, Knifepoint Ridge, Kolskeggr, Northwind and Redbelly. Before, buying one
  first simply removed its bandits. The sign tells you when it is not safe yet.
- Adventurers Guild (1.3.3, optional): every new guild rank becomes a story (from rank B the whole hold knows,
  rank S is told across Skyrim), so do crest stamps and passing the Golden Hand; ranks A and S give a title. Fame
  only, no morality, and only a rank higher than any before counts. A crest stamp's discount and Legende's prices
  do not stack.
- Former love-scene partners (1.3.3, Nexus report) keep knowing you after they stop following you, and they never
  gossip about the scenes they shared with you.
- Keys in the window at a property sign and in the Book of Legend (1.3.3): choose with E, Skyrim's Activate key,
  as in every Skyrim menu (Enter works too); A / D or left / right turn the pages. Before, E turned the page and
  Enter never reached the window. An action's answer such as "You don't have enough gold for that." stays visible.
- Esc always gets you out (1.3.3, Nexus report on 1.6.1170): the window at a property sign and the Book of Legend now
  also listen for Esc directly, even when the UI mod keeps the key from the game, and check that the window really
  closed. If you ever get stuck, please send Documents\My Games\Skyrim Special Edition\SKSE\Legende.log.
- No greetings from far away (1.3.2, Nexus report): reputation greetings used as idle chatter are only spoken
  when you are close by.
- Aetherium Forge Destroys Items (1.3.1, optional): an artifact you destroy in the Aetherium Forge becomes a deed
  of your legend, with the faith, law and dependability values AFDI gives Skyrim Reputation.
- Thane of Whiterun (1.2.3) counts as soon as Balgruuf names you Thane at the end of Dragon Rising.
- Feeding as a vampire (1.2.2) only counts as seen when someone other than your victim is close enough to watch.
- Greetings (1.2.2): only people within about 10 metres walk over; guards, traders and anyone further away greet you
  from where they stand. Loading doors and fast travel end every greeting, so nobody follows you through.
- Love and friendship stories only spread once you are known (fame 80+, other holds from 250).
- German (1.3.0): Legende comes with a German translation of the F1 menu, the Book of Legend and its messages. It
  is used through Polyglot - In-Game Translation Framework (optional): pick the language for Legende in Polyglot's
  menu, it switches right away (only the F1 menu's tab names need a restart). Without Polyglot nothing changes.
- Book of Legend power (1.3.1): if a start or reset mod (Live Another Life, other alternate starts, skill or spell
  resets) takes the lesser power away, it comes back after the next loading screen. You can also get it any time
  in the F1 menu: Legende, Morality, Settings, "Get the Book of Legend power".
- Translations (1.2.1): the texts built into the DLL (F1 menu, the book's rows and settings, notifications) can be
  translated in SKSE/Plugins/Legende/translation.json. Copy translation.template.json from the same folder, rename it
  and fill in the values; an empty value keeps the English text, so new texts after an update just stay English.
  Keep every placeholder (%d, %s, {} ...) as it is. An installed translation.json always wins, also with Polyglot.
  With Polyglot the same file can instead go to SKSE/Plugins/Polyglot/Legende/<LANGUAGE>.json (SPANISH.json ...),
  so players can switch languages in game. Quests, titles, letters and remarks are in SKSE/Plugins/Legende/data.
- The full feature list and an FAQ are on the Nexus page.

License
- Code (LegendeCore.dll, scripts, tools): GPL-3.0-or-later, see "Legende - LICENSE.txt". Legende uses code from
  Tamriel Renown (GPL-3.0) and design and numbers from Tamriel Estates by P3LAY (GPL-3.0). Source code: https://github.com/IvarsLegacy/Legende
- Own assets (herald voice, overlays, aura, data files) are released under GPL-3.0 together with the code.
- Assets from other mods follow the permissions of their authors (see the credits on the mod page).

Credits
- See the mod page for the full list: Skyrim Reputation (dcyren), Skyrim Reputation Improved (kieranjohn1),
  Real Estate (Habalak), Tamriel Estates (P3LAY), Angelic Halos and Demonic Horns (volvaga0), Tamriel Renown contributors,
  CommonLibSSE-NG, Magelight UI API header (Severause, MIT), nlohmann/json, spdlog, fmt.
- The herald's voice and the voiced remarks were made with ElevenLabs (designed voices). Legende was written with AI assistance (Claude by Anthropic).

Third-party notice: Magelight UI API header
MIT License

Copyright (c) 2026 Severause

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
