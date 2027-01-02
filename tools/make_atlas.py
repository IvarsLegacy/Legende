# Builds dist/lenceviox-legende.json, Legende's in-game guide for Mod Atlas (optional mod).
# Shipped at SKSE/Plugins/SkyrimTutorials/Packs/lenceviox-legende.json. Keep the article ids stable across updates.
# Player knowledge only: no changelog, no version history, no technical details.
import json, os, re

S = "Legende"
A = []

def art(id, title, text, group=None, overview=False, tags=None):
    a = {"id": id}
    if overview: a["is_overview"] = True
    a.update({"category": "Gameplay", "subject": S, "title": title})
    if group: a["group"] = group
    a["text"] = re.sub(r"\n{3,}", "\n\n", text.strip("\n"))
    if tags: a["tags"] = tags
    A.append(a)

art("overview", "Welcome to Legende", """
Skyrim remembers who you are. Legende is a reputation, morality and renown system inspired by Fable. Everything you do is seen, told and retold: some deeds stay rumours, some become legend, and some are never known at all. Your soul changes either way, and so does the way Skyrim treats you.

Legende keeps three values apart, and it helps to understand them early:
- Morality is what you really are. Every deed counts, even one nobody saw.
- Fame is how well known you are.
- Standing is what the people of each hold think of you, based only on what they know.

Getting started is simple:
- You get the lesser power "Book of Legend" automatically. Cast it to open the book with everything about you.
- Settings live in the book (Settings tab) and in the SKSE Menu Framework (F1, entry "Legende"). There is no MCM.
- Then just play. At the start nobody knows you, so almost nobody reacts. That is intended: reactions, remarks and titles come once your deeds become known.

Every part of Legende can be switched off on its own, and it works on new and existing saves. The pages below explain each part in more detail.
""", overview=True, tags=["reputation", "morality", "fame", "fable"])

# ---------------------------------------------------------------- getting started
G = "Getting started"
art("book-of-legend", "The Book of Legend", """
The Book of Legend is your window into your own story. Cast the lesser power "Book of Legend" to open it.

The main page shows the important things at a glance: your morality, fame, your standing where you are right now, your best and worst hold, property income and the latest news about you. Every row leads to its own page:
- Standing: what every hold thinks of you.
- Effects: what your reputation does for you here (prices, speech, sneak, shout), plus rumours you can pay for.
- Reputation: the finer sides of your name, such as faith, law and dependability.
- Titles: choose which title you wear.
- Property: everything you own, income waiting for you, expansions, guards and supply crates.
- Chronicle: your deeds and who knows about them.
- Statistics: kills by type, thefts and more.
- Settings: switches, values and the look of the book.

Controls:
- Controller: D-pad or left stick to move, LB/RB to turn the page, A to choose, B to go back or close.
- Keyboard and mouse: click to choose, Esc to go back or close.

When you click something like "Buy" or "Collect", the answer appears in the info line at the bottom of the book, for example when you don't have enough gold.

Lost the power, for example after an alternate start or a reset mod? It comes back after the next loading screen. You can also get it any time: F1, Legende, Morality, Settings, "Get the Book of Legend power".
""", G, tags=["book", "menu", "controller", "keys"])

art("settings", "Settings and switches", """
Legende is built so you can keep what you like and switch off the rest.

You find the switches in two places:
- In the Book of Legend, on the Settings page.
- In the SKSE Menu Framework: press F1 and open "Legende".

Every module can be turned off on its own: morality, the transformation, outcasts, fame and news, standing, titles, voiced greetings, reactions and gestures, remarks as you pass, attacks over dark rumours, vampire and werewolf rumours, gameplay effects, factions and courier letters, raids on your property, contracts, relationships, gold rewards for kills and the notifications in the top left corner.

Under "Other mods" each supported mod can be switched off separately. You can also tune how strongly people judge your race, how loud the spoken remarks are, and switch property off for the whole of Skyrim or for single towns (handy with city overhauls).

Playing an alternate start character who is not the Dragonborn? Switch off "Dragonborn and dragon talk". Then nobody calls you Dragonborn or praises you as Alduin's bane, people don't greet you with dragon titles like Dragonslayer, nobody talks about the dragons you slew, and the herald doesn't announce it. Only Legende's own lines change. What the base game says about the Dragonborn stays as it is.

The look of the book (themes and colours) is chosen in its Settings page too.
""", G, tags=["settings", "mcm", "f1", "modules"])

# ---------------------------------------------------------------- reputation
G = "Your reputation"
art("three-values", "Morality, fame and standing", """
Legende tracks three things, and they work very differently.

Morality (-500 to +500) is what you really are. Every deed counts, even in secret. It drives the visible change of your body. A murder nobody saw still darkens your soul.

Fame (0 to 1000) is how well known you are. It grows with the news of your deeds and does not fade. The more famous you are, the faster news about you travels, and the harder it gets to gain even more.

Standing per hold (-100 to +100) is what the people of Whiterun, Riften, Solstheim and every other hold think of you. It only changes when people there know about a deed, and old deeds slowly fade from memory. So you can be a hero in one hold and hated in the next.

In short: morality counts everything, fame and standing only count what people know.
""", G, tags=["morality", "fame", "standing", "hold"])

art("what-counts", "What counts as good or evil", """
Almost everything you do leaves a mark on your morality.

Killing:
- Murdering a peaceful citizen costs a lot, a guard even more. Even a chicken or a fox counts.
- Bandits, Forsworn, necromancers, monsters, undead and Daedra are good kills (a little each, capped per day). Hagravens, dragon priests and dragons count more.
- Anyone who attacked you first is not a murder. Kills by your followers and summons count as yours.

Crime:
- Every theft costs a little, seen or not. Getting caught pickpocketing, assault, trespassing and prison escapes cost too.
- A stolen item counts once. Storing it in your own chest or giving it to a follower and taking it back costs nothing again.

Good deeds:
- Temple donations (a lot), gifts to beggars (a little, a few times a day), paying your bounty, clearing dungeons, marriage and notice board jobs.

Dark deeds:
- Cannibalism, feeding as a vampire in front of people and similar acts weigh heavily. Raising the dead only counts when someone sees it.

Quests:
- Over 200 quests are judged by the choices you make, from Daedric deeds to true heroism.

A short "Moral +N / -N" message in the top left tells you how a kill was judged. With gold rewards on, kills also pay a few septims.

Playing a thief with a good heart? Stealing still counts as a bad deed, but giving to beggars and temples lets you balance it out.
""", G, tags=["morality", "deeds", "theft", "kill", "donation"])

art("transformation", "Your body changes", """
Like in Fable, your soul shows on your body, step by step and never as a sudden switch.

- From morality +-100 your skin starts to change: a good soul grows bright filigree, an evil one black-red veins. It gets stronger the further you go.
- From +-300 a circle appears on the ground in your chosen colour.
- From +-380 your eyes glow.
- From +-400 a swarm follows you: butterflies or flies.
- From +-480 a haze surrounds you.
- At +480 you get a halo, at -480 horns.

Everything disappears again when your morality drops back below the threshold.

Halo, horns and glowing eyes show even under a hood, so people recognise you by them.

You can tune or switch off every part (face, body, hands, aura, eye colour, glow, halo and horns): F1, Legende, Morality, Settings.
""", G, tags=["halo", "horns", "aura", "eyes", "transformation"])

art("outcast", "Becoming an outcast", """
Sink to morality -400 and you become an outcast.

Guards of every hold, the Legion, the Stormcloaks and Raven Rock attack you on sight, citizens flee, and an angry mob may come for you. On the other hand, bandits, Forsworn, necromancers, warlocks and vampires leave you alone.

You are forgiven once your morality climbs back above -350.

Don't want this at all? The outcast system can be switched off in the settings.
""", G, tags=["outcast", "evil", "guards"])

art("news", "How news travels", """
Your deeds don't reach the whole of Skyrim at once. They travel like real news.

- Whoever sees a deed knows it at once.
- Everyone else hears it later: first in the same hold, then in the neighbouring holds. Big news travels about a day per hold, small news can take a week or never leave its hold. Solstheim hears late, by ship.
- Innkeepers, bards and jarls hear the most, hermits the least.
- Secret deeds stay secret until three people know. Then they become a rumour.
- Old deeds fade. Great legends, like killing Alduin, never fade completely.

A town herald in Whiterun, Solitude, Windhelm, Riften and Markarth calls out the latest story about you when you come close.

Hoods and helmets: strangers don't recognise you and only half believe what they heard. Friends, followers and partners still know you.

Wearing the Gray Cowl: your deeds are blamed on the Gray Fox. Your morality still changes, your fame and standing don't.
""", G, tags=["news", "herald", "hood", "gray cowl", "witness"])

art("race", "Judged by your race", """
Before people know anything about you, they already have an opinion about your race. A Breton is thought a bit shady and self-serving, a Nord dependable and pious, and a Dunmer gets the worst of it.

It is only a starting point: your deeds soon outweigh it. Race mods count as their base race.

You can choose how strong this prejudice is in the Book of Legend: Settings, Values, "Judged by your race" (Normal, Mild, Off or Harsh).
""", G, tags=["race", "prejudice"])

# ---------------------------------------------------------------- rumours
G = "Rumours and suspicion"
art("rumours", "Telling your own story", """
You don't have to leave your name to chance. You can pay people to spread a story for you.

Open the Book of Legend: Effects, Rumours. You need to stand next to a bard, an innkeeper or a beggar, because they are the ones who spread it.

There are three offers:
- A word in passing: cheap, but not often believed.
- A well-told story: more expensive, believed more often.
- Spread far and wide: costly, but most people believe it.
Bards and cities make a rumour a bit more believable.

What it does:
- A counter-rumour weakens a story about you. Against vampire or werewolf whispers it lowers the suspicion.
- A paid good word raises your standing in that hold.

It settles about a day later, the next time you change area, wait or sleep.

Be careful: the gold is gone even if nobody believes the story, and sometimes you get caught paying. Then the bribe itself becomes the story.
""", G, tags=["rumour", "rumor", "bard", "innkeeper", "bribe"])

art("dark-rumours", "Dark rumours and attacks", """
While dark stories about you go round in a hold (murder, cannibalism, the Dark Brotherhood, or whispers that you are a vampire or a werewolf), a bold, decent citizen may decide to attack you.

This happens at most once a day per place, never in an inn, and never from guards, merchants, priests or jarls. A message tells you why, for example "<Name> has heard what people say about you, and believes it."

To calm things down, pay for a counter-rumour. If you don't want these attacks at all, switch off "Attacks over dark rumours".
""", G, tags=["attack", "dark rumour"])

art("vampire-werewolf", "Vampire and werewolf suspicion", """
People notice the signs: feeding, transformations seen by others, mauled bodies, being a vampire or carrying beast blood. The suspicion slowly goes down again over time, and a cure resets it.

- From suspicion level 3 people whisper about it, which counts as a dark rumour.
- From level 5 the Vigilants of Stendarr become hostile.
- As a well-known vampire, the Dawnguard turns against you, unless you are one of them.

Feeding as a vampire only counts as seen when someone other than your victim is close enough to watch. Feed unseen and nobody knows.

A counter-rumour lowers the suspicion. Killing many Thalmor, by the way, makes the Thalmor holdouts hostile.
""", G, tags=["vampire", "werewolf", "vigilant", "dawnguard", "feeding"])

art("heart-gossip", "Gossip about your heart", """
Love and friendship make stories too: an affair, a broken heart, a mistreated partner or a betrayed friend, but also a faithful marriage or a best friend who vouches for you.

Nobody cares about the love life of a nobody. Below fame 80 only those who were there know. The more famous you are, the more people talk, and from fame 250 the story reaches other holds.

These stories appear in the book under "Gossip about your heart", where you can pay for a counter-rumour.

A scene with your spouse is never infidelity, your own home is private, and followers, your spouse and partners never count as strangers watching.
""", G, tags=["love", "affair", "marriage", "relationship"])

# ---------------------------------------------------------------- reactions
G = "How Skyrim reacts"
art("reactions", "Reactions, greetings and remarks", """
Once people know you, Skyrim starts to react.

If you are liked, admired or worshipped, people stop to look, wave, applaud, bow, kneel, pray or follow you around. Children run after a hero and guards salute.

If you are disliked, hated or feared, they whisper, mock you, throw rotten vegetables, step aside, cower and flee. A very dark soul makes people run away.

Priests bless a good soul and pray when an evil one passes. Beggars ask a rich hero for coins. Even seated guests in an inn react from their chairs.

Voiced greetings: thousands of greeting lines react to your reputation, your title and your vampire or werewolf nature. People only greet you when you are close by.

Remarks as you pass: people say what they think of you, use your title and whisper the stories they heard. The remark is shown as a subtitle line, and in many voice types it is spoken out loud. Too loud? Book of Legend, Settings, "Volume of remarks".

Reactions are rare on purpose: only a few people at once, each person only every few hours, and never in combat, dialogue or scenes. Right after loading a save nobody gestures until you leave the area.
""", G, tags=["reaction", "greeting", "remark", "voice", "gesture"])

art("effects", "What your reputation does for you", """
Your name has real effects on your game:

- Prices: cheaper in holds that love you, a lot more expensive where they hate you. Selling works the other way round.
- Speech: a bonus where you are loved, a penalty where you are hated. A hood hides the penalty.
- Fear: from morality -300 people run from you.
- Fame: a Speech bonus once you are well known, and the Voice returns faster for a famous dragon slayer.
- Sneak and pickpocket: a bonus for a well-known criminal.

The Effects page of the book shows all of this for the hold you are standing in. Switch off "Gameplay effects" to remove them all.
""", G, tags=["prices", "speech", "sneak", "shout", "bonus"])

art("titles", "Titles and nicknames", """
There are dozens of titles to collect: some you earn (Dragonborn, Thane, Bane of Alduin, the Saint, the Butcher ...), some you buy, and some are nicknames people give you.

You wear one title at a time: Book of Legend, Titles. People who know you use it in greetings and remarks.

Buying a title: talk to the town herald and say you'd like to buy a title. The cheapest is a joke, the most expensive are Lord and Lady, which need a lot of gold and fame. Some titles need a good or evil soul. Buying one costs a little morality, because people know it was paid for.

Nicknames are given by the people, whether you like it or not: Chicken Terror, Light-Fingers, the Naked, Benefactor ... They fade when you stop doing what earned them. You can't buy them away.
""", G, tags=["title", "nickname", "herald", "lord"])

art("letters", "Courier letters and factions", """
The normal courier brings letters when your deeds call for them: invitations, offers to train, rewards, warnings and bans.

Some letters have real consequences, so read carefully:
- A letter from the hagravens is cursed when you read it.
- One letter can put a bounty on you in the Reach; others clear it and pay you.
- The Companions or the College can suspend you if you are known as a murderer. Both come with a way back.
- The Thieves Guild may offer a way back in, and Madanach an alliance with the Forsworn.

Guards, merchants, jarls, the Companions, the College, the Thieves Guild, the Dark Brotherhood and the Dawnguard all respond to your name. After you help Madanach escape, the Forsworn see you as an ally, as long as you don't kill too many of them.
""", G, tags=["courier", "letter", "faction", "companions", "forsworn"])

# ---------------------------------------------------------------- property
G = "Property"
art("property-buy", "Buying property", """
Over a hundred houses, shops, inns, farms, mines and a few special buildings across Skyrim are for sale. Each one has a sign at the door.

Activate the sign to see the price and buy. If you don't have enough gold, nothing happens and the book tells you so in its info line at the bottom.

Prices range from a few hundred gold for small mines to a fortune for big inns. Selling gives back about half to two thirds.

Buying a mine drives out the creatures living in it (in the vanilla mines Legende knows). They only leave once the mine is really yours.

Vanilla and Hearthfire homes, and many modded player homes, count as your property too.

Using a city overhaul? You can switch property off for the whole of Skyrim or for single towns in the settings. A town switched off shows no signs and sells nothing; what you already own there keeps earning.
""", G, tags=["property", "buy", "house", "mine", "farm", "inn", "shop", "sign"])

art("property-income", "Rent and income", """
Houses, shops and inns earn rent every week. You choose the rent: none, low, usual, high or extortionate.

- Owning, buying, expanding and selling property costs no morality.
- Extortionate rent costs morality and your tenants talk about it.
- A low rent on a house, shop or inn gains a little morality and a good word in that hold (once a day).

Farms and mines earn a fixed weekly income at any rent. Mines pay their workers first.

Income piles up while you travel. Collect it in the Book of Legend under Property.
""", G, tags=["rent", "income", "gold"])

art("property-empire", "Expansions, guards and raids", """
Every property can grow in steps: Deed, Expanded, Guildhall Charter and finally Grand Monopoly, each one earning more than the last.

Guards: hire a night watch, the hold garrison or elite mercenaries. Unguarded property gets raided now and then by bandits, Forsworn in the Reach, vampires in Hjaalmarch or ash spawn on Solstheim. A raid carries off part of a week's income and the property earns less for a few days. Elite mercenaries drive most raiders off. Guards cost a weekly wage. Raids can be switched off (module "Raids on your property").

Trade events change every few days: trade festivals, rich ore veins, war supply orders, a bumper harvest, a blizzard, bandits on the roads or a Thalmor tariff audit. The book shows the current one.

Your deeds help your business: several properties in one hold, cleared dungeons there and a slain dragon all raise your income. An unpaid bounty lets the jarl seize part of it.

Supply crates come every few days: ingots from mines, wheat and firewood from farms, mead and bread from inns, leather and salt from shops. Collect them in the book.
""", G, tags=["expansion", "guards", "raid", "trade event", "crates"])

art("contracts", "Contracts by courier", """
Once you own property, the Jarl's steward of that hold, the Companions and the Thieves Guild (if you are a member) start sending you contracts by courier: clear a lair, slay a dragon, deliver supply crates or expand your holdings.

There are three tiers, Bronze, Silver and Gold. You fulfil them simply by doing it in the world, there is nothing to click. The pay and a letter of thanks arrive by courier.

After a Gold contract for a Jarl you receive an Imperial Charter, which raises the income of all your property in that hold.

Don't want contracts? Switch off the module "Contracts by courier".
""", G, tags=["contract", "jarl", "steward", "courier"])

# ---------------------------------------------------------------- other mods
G = "Other mods"
art("other-mods", "Working with other mods", """
Legende notices many other mods and counts what you do in them. Each one can be switched off under "Other mods" in the settings.

- Heartbound: partners and friends react to the stories they hear about you.
- OStim and SexLab: intimate scenes only count when something sexual happens. A kiss, a hug or a dance is not a love scene.
- Realmforge: founding your realm, conquering cities, becoming Jarl, plundering and how you treat prisoners count as deeds. In holds you rule, people greet you as their Jarl.
- Immersive Speechcraft: robbing, begging, gifts, provoking and tricks count as deeds.
- Economy Overhaul: Legende's price bonus or penalty is halved, because its haggling already moves prices.
- Shadowmask: behind a mask or a disguise your deeds are not yours, until a guard unmasks you.
- Aetherium Forge Destroys Items: destroying an artifact in the Aetherium Forge becomes a deed of your legend.
- Adventurers Guild: every new guild rank becomes a story. Rank E to C is local talk, from rank B the whole hold knows, rank A reaches the neighbouring holds and rank S is told across Skyrim. A hold's crest stamp and your party passing the Golden Hand are stories too, and ranks A and S give you a title. Guild ranks add fame, not morality: the jobs and dungeons behind them already count on their own. Only a rank higher than any before counts, so a recalculated or lowered rank tells nothing new. Where a crest stamp gives you the guild's discount, Legende's price bonus is halved so the two do not stack.
- Isekai Hero: what the System hands you is not fame. When a HERO or ASCENDED blessing lifts your skills, your reputation still counts only the skill you earned yourself, so a reborn character is not famous for a gift. The gift itself becomes a story once (a stranger with a veteran's skill, then a power no mortal should have), and every new System Rank from D to S becomes a story; rank S gives you the title Otherworlder, and from rank B people remark on you. In return the System pays System Points for your renown: for every title you earn by your deeds and for every 100 fame, multiplied like all its rewards. Quests, kills and guild work are paid by Isekai Hero itself, so nothing is paid twice. Legende.ini, section [IsekaiHero], sets the points (0 turns them off).
- Polyglot: lets you play Legende in German or another language and switch right away.

People another mod is holding in place (a scene, a hug, a talk) get no gestures from Legende, so nobody breaks away from a hug to wave at you.
""", G, tags=["heartbound", "ostim", "sexlab", "realmforge", "adventurers guild", "polyglot", "compatibility"])

# ---------------------------------------------------------------- help
G = "Help"
art("tips", "Good to know", """
A few things that save surprises:

- Morality counts everything, fame and standing only what people know.
- Kills by your followers and summons count as yours. A guard who started a fight with you while you had no bounty is no murder.
- Paying for a rumour spends the gold even if nobody believes it.
- At morality -400 you become an outcast; you are forgiven above -350.
- Love and friendship stories only spread once you are known.
- People only walk over to greet you when they are close. Loading doors and fast travel end every greeting, so nobody follows you through.
- Thane of Whiterun counts as soon as Balgruuf names you Thane.
- Some courier letters have consequences. Read them before you act.
""", G, tags=["tips", "faq"])

art("troubleshooting", "If something looks wrong", """
Matte or dark body that stays wrong after changing clothes: a broken skin texture entry from another mod or tool is stored in your save. Open the console and type:
stopquest LGD_SkinFix
startquest LGD_SkinFix
Legende removes only empty skin texture entries from your character and tells you how many it found. Save afterwards to keep the repair.

The Book of Legend power is gone: it comes back after the next loading screen, or get it in F1, Legende, Morality, Settings.

Removing Legende in the middle of a playthrough is not recommended. If you must: first switch off "Show transformation, halo and horns" (F1, Legende, Morality, Settings) and the module "Gameplay effects", wait a few seconds, save, then uninstall.
""", G, tags=["help", "skin", "uninstall", "problem"])

pack = {"schema_version": 1, "id": "lenceviox-legende", "title": "Legende", "version": "1.0.0",
        "documented_mod_version": "1.3.3", "requires_plugin": "Legende.esp", "articles": A}

# checks: unique ids, id charset, one overview, text limit
ids = [a["id"] for a in A]
assert len(ids) == len(set(ids)), "duplicate article id"
assert all(re.fullmatch(r"[a-z0-9._-]+", i) for i in ids + [pack["id"]])
assert sum(1 for a in A if a.get("is_overview")) == 1
assert all(len(a["text"].encode("utf-8")) < 128 * 1024 for a in A)
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "dist", "lenceviox-legende.json")
with open(out, "w", encoding="utf-8", newline="\n") as f: json.dump(pack, f, ensure_ascii=False, indent=2); f.write("\n")
json.load(open(out, encoding="utf-8"))
print(f"{os.path.normpath(out)}: {len(A)} articles, {os.path.getsize(out)} bytes")
