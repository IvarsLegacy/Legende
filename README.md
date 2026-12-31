# Legende – Reputation, Morality and Renown (Skyrim SE 1.5.97)

Source code of the Legende mod: `LegendeCore.dll` (SKSE, C++), Papyrus scripts, the plugin builders (Mutagen),
the data tables, the Book of Legend (Prisma UI view) and the test tools.

License: GPL-3.0-or-later (see LICENSE.txt). Legende uses logic from
[Tamriel Renown](https://www.nexusmods.com/skyrimspecialedition/mods/200971) by P3LAY (GPL-3.0).

Third-party mods that the builders read (Skyrim Reputation, SR Improved, Tamriel Renown sources) are **not** part of
this repository. Put them into `vendor/` yourself to build the plugins. Credits: see the Nexus page.

## Translations

The texts of the F1 menu, the Book of Legend, the property signs and the notifications can be translated with
Polyglot - In-Game Translation Framework (or a plain `SKSE/Plugins/Legende/translation.json`).

- `SKSE/Plugins/Polyglot/Legende/TRANSLATION_TEMPLATE.txt`: every English text, one per line, `English<TAB>translation`.
  Fill it in and save it as `<LANGUAGE>.txt` (UTF-8), e.g. `RUSSIAN.txt`. `GERMAN.json` in the same folder is a finished example.
- `python tools/check_translations.py <your file>` checks the placeholders (`%d`, `{}`, `{0}` ...) and lists what is still English.
- Send your file as an issue or pull request. New texts of each version are listed in the "Translations" issue.
