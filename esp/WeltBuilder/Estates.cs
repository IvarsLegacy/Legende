// Legende - estates taken over from Real Estate (RE_RealEstate*.esp, open permissions): one script-less sign activator,
// one persistent sign REFR per RE property at RE's exact placement, and data\estates.json (generated every build).
// Source of truth: data\realestate.json (full RE extraction, see docs\RealEstate-Analyse.md) + Skyrim.esm (names, values).
// LegendeCore.dll handles activation, purchase and income; the signs carry no scripts.
//
// Form layout (LegendeCore.dll uses these local ids, keep them stable):
//   0xB00     ACTI LGD_EstateSign       model Legende\EstateSign.nif (My Little Shop property sign, textures in textures\Legende\ES)
//   0xB10 + i REFR LGD_EstateSign_<id>  i = index of the property sorted by RE sign form id (RE_RealEstate.esp local id)
//   WRLD / persistent CELL overrides of the 6 worldspaces (Skyrim.esm form ids, no new ids)
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;
using Noggog;

static class Estates
{
    const uint SignBaseId = 0xB00, SignRefFirst = 0xB10;
    const string CorePlugin = "RE_RealEstate_Core.esp";

    // German names: proper names kept, generic words translated (House -> Haus, Farm -> Hof, Mine -> Mine, Inn -> Gasthaus, ...)
    static readonly Dictionary<string, string> NameDe = new()
    {
        ["warmaidens"] = "Warmaiden's",
        ["the_drunken_huntsman"] = "The Drunken Huntsman",
        ["belethors_general_goods"] = "Belethors Gemischtwaren",
        ["arcadias_cauldron"] = "Arcadias Kessel",
        ["bannered_mare"] = "Gasthaus Bannered Mare",
        ["house_gray_mane"] = "Haus Gray-Mane",
        ["templeof_kynareth"] = "Tempel der Kynareth",
        ["houseof_clan_battle_born"] = "Haus des Clans Battle-Born",
        ["amrens_house"] = "Amrens Haus",
        ["uthgerds_house"] = "Uthgerds Haus",
        ["carlotta_valentias_house"] = "Carlotta Valentias Haus",
        ["ysoldas_house"] = "Ysoldas Haus",
        ["olavathe_feebles_house"] = "Haus von Olava der Schwachen",
        ["honorhall_orphanage"] = "Waisenhaus Honorhall",
        ["the_scorched_hammer"] = "Schmiede The Scorched Hammer",
        ["the_beeand_barb"] = "Gasthaus Bee and Barb",
        ["haelgas_bunkhouse"] = "Haelgas Schlafhaus",
        ["bollis_house"] = "Bollis Haus",
        ["aerins_house"] = "Aerins Haus",
        ["snow_shod_manor"] = "Snow-Shod-Anwesen",
        ["templeof_mara"] = "Tempel der Mara",
        ["black_briar_manor"] = "Black-Briar-Anwesen",
        ["black_briar_meadery"] = "Black-Briar-Metbrauerei",
        ["pawned_prawn"] = "Pfandhaus Pawned Prawn",
        ["elgrims_elixirs"] = "Elgrims Elixiere",
        ["marise_aravels_house"] = "Marise Aravels Haus",
        ["valindors_house"] = "Valindors Haus",
        ["romlyn_dreths_house"] = "Romlyn Dreths Haus",
        ["beitilds_house"] = "Beitilds Haus",
        ["silus_vesuiuss_house"] = "Silus Vesuius' Haus",
        ["the_mortarand_pestle"] = "Mörser und Stößel",
        ["irgnirs_house"] = "Irgnirs Haus",
        ["leigelfs_house"] = "Leigelfs Haus",
        ["rustleifs_house"] = "Rustleifs Haus",
        ["frukis_house"] = "Frukis Haus",
        ["windpeak_inn"] = "Gasthaus Windpeak",
        ["brinas_house"] = "Brinas Haus",
        ["kraldars_house"] = "Kraldars Haus",
        ["birnas_oddments"] = "Birnas Kuriositäten",
        ["the_frozen_hearth"] = "Gasthaus Frozen Hearth",
        ["thaumaturgists_hut"] = "Hütte des Thaumaturgen",
        ["thonnirs_house"] = "Thonnirs Haus",
        ["moorside_inn"] = "Gasthaus Moorside",
        ["jorgenand_lamis_house"] = "Haus von Jorgen und Lami",
        ["alvas_house"] = "Alvas Haus",
        ["falions_house"] = "Falions Haus",
        ["dead_mans_drink"] = "Gasthaus Dead Man's Drink",
        ["corpselight_farm"] = "Corpselight-Hof",
        ["gray_pine_goods"] = "Gray Pine Waren",
        ["lods_house"] = "Lods Haus",
        ["grave_concoctions"] = "Grave Concoctions",
        ["dengeirs_house"] = "Dengeirs Halle",
        ["the_white_phial"] = "Die Weiße Phiole",
        ["houseof_clan_shatter_shield"] = "Haus des Clans Shatter-Shield",
        ["viola_giordanos_house"] = "Viola Giordanos Haus",
        ["houseof_clan_cruel_sea"] = "Haus des Clans Cruel-Sea",
        ["candlehearth_hall"] = "Gasthaus Candlehearth Hall",
        ["niranyes_house"] = "Niranyes Haus",
        ["calixtos_houseof_curiosities"] = "Calixtos Kuriositätenhaus",
        ["brunwulf_free_winters_house"] = "Brunwulf Free-Winters Haus",
        ["belyn_hlaalus_house"] = "Belyn Hlaalus Haus",
        ["atheron_residence"] = "Residenz Atheron",
        ["new_gnisis_cornerclub"] = "Eckklub Neu-Gnisis",
        ["sadris_used_wares"] = "Sadris Gebrauchtwaren",
        ["silver_blood_inn"] = "Gasthaus Silver-Blood",
        ["arnleifand_sons_trading_company"] = "Handelshaus Arnleif und Söhne",
        ["endons_house"] = "Endons Haus",
        ["ogmunds_house"] = "Ogmunds Haus",
        ["templeof_dibella"] = "Tempel der Dibella",
        ["the_hags_cure"] = "The Hag's Cure",
        ["smelter_overseers_house"] = "Haus des Schmelzaufsehers",
        ["the_winking_skeever"] = "Gasthaus Winking Skeever",
        ["radiant_raiment"] = "Radiant Raiment",
        ["bitsand_pieces"] = "Bits and Pieces",
        ["angelines_aromatics"] = "Angelines Aromatika",
        ["fletcher"] = "Bogenmacherei Fletcher",
        ["solitude_blacksmith"] = "Schmiede von Solitude",
        ["templeofthe_divines"] = "Tempel der Göttlichen",
        ["vittoria_vicis_house"] = "Vittoria Vicis Haus",
        ["addvars_house"] = "Addvars Haus",
        ["evette_sans_house"] = "Evette Sans Haus",
        ["jalas_house"] = "Jalas Haus",
        ["brylings_house"] = "Brylings Haus",
        ["erikurs_house"] = "Erikurs Haus",
        ["blue_palace"] = "Der Blaue Palast",
        ["halted_stream_camp"] = "Lager am Halted Stream",
        ["svenand_hildeshouse"] = "Haus von Sven und Hilde",
        ["alvorand_sigrids_house"] = "Haus von Alvor und Sigrid",
        ["riverwood_trader"] = "Riverwood Trader",
        ["hodand_gerdurshouse"] = "Haus von Hod und Gerdur",
        ["faendalshouse"] = "Faendals Haus",
        ["sleeping_giant_inn"] = "Gasthaus Sleeping Giant",
        ["bilegulch_mine"] = "Bilegulch-Mine",
        ["dushnikh_mine"] = "Dushnikh-Yal-Mine",
        ["embershard_mine"] = "Embershard-Mine",
        ["gloombound_mine"] = "Gloombound-Mine",
        ["goldenrock_mine"] = "Goldenrock-Mine",
        ["iron_breaker_mine"] = "Iron-Breaker-Mine",
        ["knifepoint_mine"] = "Knifepoint Ridge",
        ["kolskeggr_mine"] = "Kolskeggr-Mine",
        ["left_hand_mine"] = "Left-Hand-Mine",
        ["mor_khazgur_mine"] = "Mor-Khazgur-Mine",
        ["northwind_mine"] = "Northwind-Mine",
        ["quicksilver_mine"] = "Quecksilbermine",
        ["redbelly_mine"] = "Redbelly-Mine",
        ["rockwallow_mine"] = "Rockwallow-Mine",
        ["sanuarach_mine"] = "Sanuarach-Mine",
        ["fenns_gulch_mine"] = "Fenn's-Gulch-Mine",
        ["steamscorch_mine"] = "Steamscorch-Gully-Mine",
        ["whistling_mine"] = "Whistling-Mine",
        ["battle_born_farm"] = "Battle-Born-Hof",
        ["brandy_mug_farm"] = "Brandy-Mug-Hof",
        ["chillfurrow_farm"] = "Chillfurrow-Hof",
        ["cowflop_farm"] = "Cowflop-Bauernhaus",
        ["lemkils_farm"] = "Lemkils Bauernhaus",
        ["fellstar_farm"] = "Fellstar-Hof",
        ["hlaalu_farm"] = "Hlaalu-Hof",
        ["hollyfrost_farm"] = "Hollyfrost-Hof",
        ["katlas_farm"] = "Katlas Hof",
        ["loreius_farm"] = "Loreius-Hof",
        ["merryfair_farm"] = "Merryfair-Hof",
        ["pelagia_farm"] = "Pelagia-Hof",
        ["salvius_farm"] = "Salvius-Hof",
        ["sarethi_farm"] = "Sarethi-Hof",
        ["snow_shod_farm"] = "Snow-Shod-Hof",
    };

    // English names: RE took the _Location name; where that differs from the interior cell name the player sees on the door
    // (or is misspelled), the cell name is used
    static readonly Dictionary<string, string> NameFix = new()
    {
        ["the_drunken_huntsman"] = "The Drunken Huntsman",
        ["olavathe_feebles_house"] = "Olava the Feeble's House",
        ["the_scorched_hammer"] = "The Scorched Hammer",
        ["the_beeand_barb"] = "The Bee and Barb",
        ["aerins_house"] = "Aerin's House",
        ["snow_shod_manor"] = "Snow-Shod Manor",
        ["black_briar_manor"] = "Black-Briar Manor",
        ["black_briar_meadery"] = "Black-Briar Meadery",
        ["elgrims_elixirs"] = "Elgrim's Elixirs",
        ["kraldars_house"] = "Kraldar's House",
        ["birnas_oddments"] = "Birna's Oddments",
        ["gray_pine_goods"] = "Gray Pine Goods",
        ["grave_concoctions"] = "Grave Concoctions",
        ["the_hags_cure"] = "The Hag's Cure",
        ["radiant_raiment"] = "Radiant Raiment",
        ["fletcher"] = "Fletcher",
        ["brylings_house"] = "Bryling's House",
        ["svenand_hildeshouse"] = "Sven and Hilde's House",
        ["riverwood_trader"] = "Riverwood Trader",
        ["embershard_mine"] = "Embershard Mine",
        ["fellstar_farm"] = "Fellstar Farm",
    };

    static FormKey Fk(JsonNode? n) => new(ModKey.FromNameAndExtension((string)n!["plugin"]!), Convert.ToUInt32((string)n["id"]!, 16));
    static JsonObject Ref(FormKey fk) => new() { ["plugin"] = fk.ModKey.FileName.String, ["id"] = $"{fk.ID:X6}" };
    static JsonObject Ref(string plugin, uint id) => new() { ["plugin"] = plugin, ["id"] = $"{id:X6}" };

    public static int Build(SkyrimMod mod, ISkyrimModDisposableGetter skyrim, string dataDir, string projDir, string outDir, List<string> report)
    {
        int errors = 0;
        var key = mod.ModKey;
        var re = JsonNode.Parse(File.ReadAllText(Path.Combine(projDir, "data", "realestate.json")))!;
        var props = re["properties"]!.AsArray().Select(p => p!).OrderBy(p => Convert.ToUInt32((string)p["sign"]!["refs"]![0]!["ref"]!["id"]!, 16)).ToList();
        var glob = re["globals"]!.AsArray().ToDictionary(g => (string)g!["edid"]!, g => (double)g!["default"]!);

        // ---------------------------------------------------------------- assets: sign model Legende\EstateSign.nif (+ textures\Legende\ES)
        errors += Assets(dataDir, outDir, report);

        // ---------------------------------------------------------------- sign base
        var sign = new Mutagen.Bethesda.Skyrim.Activator(new FormKey(key, SignBaseId), SkyrimRelease.SkyrimSE)
        {
            EditorID = "LGD_EstateSign",
            Name = "Property for sale",
            ActivateTextOverride = "Read",
            Model = new Model { File = @"Legende\EstateSign.nif" },
        };
        mod.Activators.Add(sign);

        // ---------------------------------------------------------------- worldspace + persistent cell overrides
        using var update = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(dataDir, "Update.esm"), SkyrimRelease.SkyrimSE);
        var worlds = new Dictionary<FormKey, Worldspace>();
        Cell PersistentCell(FormKey wfk)
        {
            if (worlds.TryGetValue(wfk, out var w)) return w.TopCell!;
            var src = skyrim.Worldspaces.First(x => x.FormKey == wfk);
            var upd = update.Worldspaces.FirstOrDefault(x => x.FormKey == wfk);
            var wsSrc = upd ?? src;
            w = wsSrc.DeepCopy(new Worldspace.TranslationMask(true) { SubCells = false, TopCell = false });
            w.SubCells.Clear();
            w.OffsetData = null;  // OFST holds cell offsets of the source file (Update.esm): stale in an override, xEdit removes it too
            var cellSrc = upd?.TopCell ?? src.TopCell ?? throw new Exception($"{src.EditorID} has no persistent cell");
            var cell = cellSrc.DeepCopy(new Cell.TranslationMask(true) { Persistent = false, Temporary = false, Landscape = false, NavigationMeshes = false });
            cell.Persistent.Clear();
            cell.Temporary.Clear();
            w.TopCell = cell;
            mod.Worldspaces.Add(w);
            worlds[wfk] = w;
            report.Add($"estates: override WRLD {w.EditorID} {wfk} (record from {(upd != null ? "Update.esm" : "Skyrim.esm")}), persistent CELL {cell.FormKey} (from {(upd?.TopCell != null ? "Update.esm" : "Skyrim.esm")})");
            return cell;
        }

        // ---------------------------------------------------------------- Skyrim.esm look-ups
        var locs = skyrim.Locations.ToDictionary(l => l.FormKey);
        var kwEd = skyrim.Keywords.ToDictionary(k => k.FormKey, k => k.EditorID ?? "");
        var items = new Dictionary<FormKey, (string name, uint value)>();
        foreach (var i in skyrim.Ingredients) items[i.FormKey] = (i.Name?.String ?? "", i.Value);
        foreach (var i in skyrim.MiscItems) items[i.FormKey] = (i.Name?.String ?? "", i.Value);
        foreach (var i in skyrim.Ingestibles) items[i.FormKey] = (i.Name?.String ?? "", i.Value);
        string? Place(FormKey? lfk)
        {
            for (var cur = lfk; cur != null && locs.TryGetValue(cur.Value, out var l); cur = l.ParentLocation.FormKeyNullable)
            {
                var kws = l.Keywords?.Select(k => kwEd.GetValueOrDefault(k.FormKey)).ToList() ?? new();
                if (kws.Contains("LocTypeHold")) break;
                if (kws.Any(k => k is "LocTypeCity" or "LocTypeTown" or "LocTypeSettlement")) return l.Name?.String;
            }
            return lfk != null && locs.TryGetValue(lfk.Value, out var own) ? own.Name?.String : null;
        }

        // Sanuarach mine (RE:013949 has neither _Location nor _PropertyDeed): location / cell / deed from Skyrim.esm + RE's unused deed
        var sanLoc = skyrim.Locations.FirstOrDefault(l => (l.EditorID ?? "").Contains("Sanuarach", StringComparison.OrdinalIgnoreCase));
        var interiorByLoc = new Dictionary<FormKey, List<FormKey>>();
        var cellNames = new Dictionary<FormKey, string>();
        foreach (var blk in skyrim.Cells)
            foreach (var sb in blk.SubBlocks)
                foreach (var c in sb.Cells)
                {
                    if (c.Name?.String is { Length: > 0 } cn) cellNames[c.FormKey] = cn;
                    if (!c.Location.IsNull) { if (!interiorByLoc.TryGetValue(c.Location.FormKey, out var l)) interiorByLoc[c.Location.FormKey] = l = new(); l.Add(c.FormKey); }
                }
        var reUnused = re["unusedDeeds"]!.AsArray().Select(d => d!).ToList();
        FormKey? UnusedDeed(string edidPart)
        {
            var d = reUnused.FirstOrDefault(x => ((string?)x["edid"] ?? "").Contains(edidPart, StringComparison.OrdinalIgnoreCase));
            return d == null ? null : Fk(d);
        }

        // rent level globals used by more than one sign (RE bug: Faendal shares Falion's)
        var rentUse = new Dictionary<FormKey, List<string>>();
        JsonNode? RentNode(JsonNode p) => (string)p["type"]! == "farm" ? p["income"]!["mode"]?["global"] : p["income"]!["rentLevelGlobal"];
        foreach (var p in props)
        {
            var g = RentNode(p);
            if (g == null || (string)g["id"]! == "000000") continue;
            var fk = Fk(g);
            if (!rentUse.TryGetValue(fk, out var l)) rentUse[fk] = l = new();
            l.Add((string)p["id"]!);
        }

        // ---------------------------------------------------------------- per property: sign REFR + estates.json entry
        var outProps = new JsonArray();
        var skipped = new List<string>();
        uint idx = 0;
        foreach (var p in props)
        {
            var id = (string)p["id"]!;
            if (id == "sanuarach_mine_unlinked") id = "sanuarach_mine";
            var cat = (string)p["category"]!;
            var type = cat.ToLowerInvariant();
            var r = p["sign"]!["refs"]![0]!;
            var notes = new List<string>();
            if (p["sign"]!["refs"]!.AsArray().Count != 1) notes.Add($"RE had {p["sign"]!["refs"]!.AsArray().Count} sign refs, first taken");
            var pos = r["pos"]?.AsArray();
            if (pos == null || r["world"] == null) { skipped.Add($"{id}: RE sign {r["ref"]!["id"]} has no position"); continue; }

            // sign REFR
            var refFk = new FormKey(key, SignRefFirst + idx++);
            var po = new PlacedObject(refFk, SkyrimRelease.SkyrimSE)
            {
                EditorID = "LGD_EstateSign_" + string.Concat(id.Split('_').Select(s => s.Length > 0 ? char.ToUpperInvariant(s[0]) + s[1..] : s)),
                Placement = new Placement
                {
                    Position = new P3Float((float)pos[0]!, (float)pos[1]!, (float)pos[2]!),
                    Rotation = new P3Float((float)r["rotRad"]![0]!, (float)r["rotRad"]![1]!, (float)r["rotRad"]![2]!),
                },
            };
            po.Base.SetTo(sign);
            var scale = (double?)r["scale"] ?? 1.0;
            if (Math.Abs(scale - 1.0) > 1e-6) po.Scale = (float)scale;
            po.MajorRecordFlagsRaw |= 0x400;   // persistent: LegendeCore.dll looks the signs up while their cell is unloaded
            if ((bool?)r["interior"] == true)
            {
                skipped.Add($"{id}: interior sign not supported by this builder");
                continue;
            }
            PersistentCell(Fk(r["world"])).Persistent.Add(po);
            if ((bool?)r["persistent"] != true) notes.Add("RE's sign was not persistent (Legende's is)");

            // names / place
            FormKey? loc = p["location"] != null ? Fk(p["location"]) : null;
            string name = (string)p["name"]!;
            if (id == "sanuarach_mine")
            {
                if (sanLoc == null) { errors++; report.Add("ERROR estates: Sanuarach location not found in Skyrim.esm"); }
                loc = sanLoc?.FormKey;
                name = sanLoc?.Name?.String ?? "Sanuarach Mine";
                if (sanLoc != null && interiorByLoc.TryGetValue(sanLoc.FormKey, out var sc)) foreach (var c in sc) if (cellNames.TryGetValue(c, out var n)) { report.Add($"estates: sanuarach location '{name}', cell {c} '{n}'"); name = n; break; }
                notes.Add($"RE bug fixed: sign RE:013949 had no _Location/_PropertyDeed/EDID; identified as {name} ({sanLoc?.EditorID}) by position (KarthwastenExterior02), ore (7x Silver Ore) and owner Ainethach; RE's unused deed linked");
            }
            if (loc != null && locs.TryGetValue(loc.Value, out var lrec) && lrec.Name?.String is { Length: > 0 } ln && ln != name && !NameFix.ContainsKey(id))
                report.Add($"estates: name {id}: RE '{name}' vs location '{ln}' (kept RE)");
            if (NameFix.TryGetValue(id, out var fixedName)) { notes.Add($"name fixed (RE: '{name}')"); name = fixedName; }
            var hold = (string?)p["hold"] ?? (id == "sanuarach_mine" ? "RE" : null);
            var city = (string?)p["city"] ?? Place(loc);

            // RE links
            FormKey? deed = p["deed"] != null ? Fk(p["deed"]) : null;
            if (deed == null && id == "brandy_mug_farm") { deed = UnusedDeed("BrandyMugFarm"); notes.Add("RE bug fixed: sign had no _PropertyDeed; RE's unused deed RE_PropertyDeed_BrandyMugFarm linked"); }
            if (deed == null && id == "sanuarach_mine") deed = UnusedDeed("SanuarachMine");
            if (deed == null) { errors++; report.Add($"ERROR estates: {id} has no deed"); }
            FormKey? rent = null;
            var rn = RentNode(p);
            if (rn != null && (string)rn["id"]! != "000000") rent = Fk(rn);
            if (rent != null && rentUse[rent.Value].Count > 1) notes.Add($"RE bug: rent level global {rent.Value.ID:X6} shared with {string.Join(", ", rentUse[rent.Value].Where(x => x != (string)p["id"]!))}");
            if (rent == null && type is "house" or "shop" or "inn" or "farm") notes.Add("RE has no rent level global for this property");

            // prices / income with RE's default globals
            var pr = p["price"]!;
            int price, sell, income = 0, upkeep = 0;
            var inc = p["income"]!;
            if (type == "mine")
            {
                var ore = Fk(inc["ore"]);
                var qty = (int)inc["qty"]!;
                var (oreName, oreValue) = items[ore];
                var intended = (int)Math.Round(oreValue * qty * glob["RE_MineOreMult"]);
                price = Math.Max(intended, (int)glob["RE_MineMinPrice"]);
                income = (int)Math.Round(oreValue * qty * glob["RE_MineOreMult"]);
                // RE charged the whole price again every period as wages, i.e. the ore's own value: a mine never paid off.
                // Legende: miners keep what is left after the owner's share of 10 % of the price a week (like a farm).
                upkeep = Math.Max(0, income - (int)Math.Round(price * 0.1));
                income = Math.Max(income, upkeep + (int)Math.Round(price * 0.1));
                sell = 0;
                notes.Add($"{qty}x {oreName} ({oreValue} gold) per period; price = RE's intended formula max(ore value x qty x RE_MineOreMult, RE_MineMinPrice {glob["RE_MineMinPrice"]}) instead of the flat 50 (MinePrice-global bug); RE charged it again every period as wages; here wages = income minus 10 % of the price (upkeepWeek)");
            }
            else
            {
                var ov = (double?)pr["override"];
                if (ov != null) price = (int)ov.Value;
                else
                {
                    var bas = (double)pr["basePriceGlobal"]!["default"]!;
                    var lm = (double?)pr["locationMultGlobal"]?["default"] ?? glob["RE_SkyrimMult"];
                    var min = (double)pr["minPriceGlobal"]!["default"]!;
                    price = (int)Math.Round(Math.Max(bas * lm * glob["RE_PriceMult"], min));
                }
                sell = (int)Math.Round(price * (double)pr["sellPriceMultGlobal"]!["default"]!);
                if ((int?)pr["default"] is int d && d != price) report.Add($"WARN estates: {id} price {price} != realestate.json {d}");
                if (type == "farm")
                {
                    var parts = new List<string>();
                    foreach (var it in inc["produce"]!.AsArray())
                    {
                        var (n, v) = items[Fk(it)];
                        income += (int)v * (int)it!["qty"]!;
                        parts.Add($"{it["qty"]}x {n} ({v})");
                    }
                    notes.Add($"produce per period: {string.Join(", ", parts)}; or deliver to inns: +{inc["innIncomeIncreasePercent"]}% inn income");
                }
                else if (type != "special")
                {
                    var typeMult = glob[cat switch { "House" => "RE_HouseIncomeMult", "Shop" => "RE_ShopIncomeMult", _ => "RE_InnIncomeMult" }];
                    income = (int)Math.Round(price * glob["RE_IncomeMult"] * typeMult);
                }
            }

            // cell / map marker / mine enemies
            JsonNode? cellRef = null;
            var cells = p["cells"]?.AsArray();
            if (cells != null && cells.Count > 0) cellRef = Ref(Fk(cells[0]!["cell"]));
            else if (loc != null && interiorByLoc.TryGetValue(loc.Value, out var cl) && cl.Count > 0) cellRef = Ref(cl[0]);
            JsonNode? marker = null;
            var mm = p["mapMarkers"]?.AsArray();
            if (mm != null && mm.Count > 0) marker = Ref(Fk(mm[0]!["ref"]));
            var enemies = new JsonArray();
            foreach (var e in r["scriptProps"]?["_Enemy"]?.AsArray() ?? new JsonArray()) enemies.Add(Ref(Fk(e)));

            if (!NameDe.TryGetValue(id, out var de)) { errors++; report.Add($"ERROR estates: no German name for {id}"); de = name; }
            var o = new JsonObject
            {
                ["id"] = id, ["name"] = name, ["nameDe"] = de, ["type"] = type, ["hold"] = hold, ["city"] = city,
                ["price"] = price, ["sellPrice"] = sell, ["incomeWeek"] = income,
            };
            if (type == "mine") o["upkeepWeek"] = upkeep;
            o["specialBonus"] = type == "special" ? 0.05 : 0;
            o["sign"] = $"{refFk.ID:X3}";
            o["cell"] = cellRef; o["marker"] = marker;
            o["reSign"] = Ref(Fk(r["ref"]));
            o["reDeed"] = deed != null ? Ref(deed.Value) : null;
            o["reRentGlobal"] = rent != null ? Ref(rent.Value) : null;
            // 1.3.4: a mine with enemies is sold only once its location is cleared (RE: _Location.IsCleared(), RE_MineNotClearedMsg)
            if (type == "mine" && enemies.Count > 0 && loc != null) o["location"] = Ref(loc.Value);
            o["mineEnemies"] = enemies;
            o["note"] = string.Join("; ", notes);
            outProps.Add(o);
        }
        report.Add($"estates: {outProps.Count} signs placed (0x{SignRefFirst:X}..0x{SignRefFirst + idx - 1:X}), {worlds.Count} worldspaces; skipped {skipped.Count}" + (skipped.Count > 0 ? ": " + string.Join("; ", skipped) : ""));

        var doc = new JsonObject
        {
            ["version"] = 1,
            ["_doc"] = "Estates taken over from Real Estate (generated by esp\\WeltBuilder from data\\realestate.json + Skyrim.esm on every build - do not edit). " +
                "'sign' = local id of the persistent, script-less sign REFR in LegendeWelt.esp (base ACTI LGD_EstateSign 0xB00) at RE's exact placement; LegendeCore.dll handles activation, purchase and income. " +
                "price/sellPrice/incomeWeek use RE's default globals: price = override or max(type base price x location mult x RE_PriceMult, min price); sellPrice = price x type sell mult; " +
                "incomeWeek = gold per 7 days at rent level 2 (rentMult[2] = 1) = price x RE_IncomeMult 0.1 x type income mult 1.0 (RE's random +-50 and the inn bonus from farms left out); " +
                "farms: gold value of the produce per period at vanilla item values; mines: gold value of the ore per period. specials: income 0, each owned special +specialBonus on all rent income. " +
                "Mines: RE's price is broken (MinePrice global None -> flat RE_MineMinPrice 50). Here price = RE's intended max(ore value x qty x RE_MineOreMult, RE_MineMinPrice 50); RE charged that price at purchase and again every period as wages (a mine never paid off); here upkeepWeek = income minus 10 % of the price, so a mine nets 10 % of its price a week like a farm; RE pays 0 on 'Fire Miners' -> sellPrice 0. " +
                "reSign/reDeed/reRentGlobal/reSafe: RE forms for migrating saves while RE is still active (deed in reSafe = owned; rent global 0..4, farms 0 = deliver to safe, 1 = to inns). " +
                "cell = first interior cell of the property's location, marker = its own map marker (town properties have none). mineEnemies = RE's _Enemy refs (disabled while RE miners work the mine).",
            ["plugin"] = "LegendeWelt.esp",
            ["reSafe"] = Ref(CorePlugin, 0x003354),
            ["rentMult"] = new JsonArray(0, 0.5, 1, 1.5, 2),
            ["incomePeriodDays"] = (int)glob["RE_IncomeRate"],
            ["properties"] = outProps,
        };
        var path = Path.Combine(projDir, "data", "estates.json");
        File.WriteAllText(path, doc.ToJsonString(new JsonSerializerOptions { WriteIndented = true, Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping }) + "\n");
        foreach (var g in outProps.GroupBy(x => (string)x!["type"]!))
            report.Add($"estates: {g.Key} {g.Count()}: price {g.Min(x => (int)x!["price"]!)}..{g.Max(x => (int)x!["price"]!)}, incomeWeek {g.Min(x => (int)x!["incomeWeek"]!)}..{g.Max(x => (int)x!["incomeWeek"]!)}");
        report.Add("estates: per hold " + string.Join(", ", outProps.GroupBy(x => (string?)x!["hold"] ?? "?").OrderBy(g => g.Key).Select(g => $"{g.Key} {g.Count()}")));
        report.Add($"estates: {outProps.Count} entries -> {path}");
        return errors;
    }

    // Sign model: the property sign of the user's own "My Little Shop" (littleshop\PropertySign.nif, made from a modder's
    // resource pack), texture paths moved in place from textures\littleshop\ to textures\Legende\ES\ (same length, no NIF
    // block size changes). The prepared files live in esp\welt (= outDir) and are only checked here; nothing comes from Real Estate.
    static int Assets(string dataDir, string outDir, List<string> report)
    {
        var nif = Path.Combine(outDir, @"meshes\Legende\EstateSign.nif");
        var tex = Path.Combine(outDir, @"textures\Legende\ES");
        var texNames = new[] { "note.dds", "wood.dds", "wood_n.dds" };
        var missing = new[] { nif }.Concat(texNames.Select(t => Path.Combine(tex, t))).Where(f => !File.Exists(f)).ToList();
        var text = File.Exists(nif) ? Encoding.ASCII.GetString(File.ReadAllBytes(nif)) : "";
        bool foreign = text.Contains("littleshop", StringComparison.OrdinalIgnoreCase) || text.Contains("re_realestate", StringComparison.OrdinalIgnoreCase);
        if (missing.Count > 0) report.Add("ERROR estates: sign assets missing: " + string.Join(", ", missing));
        else if (foreign) report.Add("ERROR estates: EstateSign.nif still points to littleshop or re_realestate textures");
        else report.Add($"estates: sign {nif} with textures {string.Join(", ", texNames)} in {tex}");
        return missing.Count > 0 || foreign ? 1 : 0;
    }
}
