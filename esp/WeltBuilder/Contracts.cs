// Legende 1.2 - contracts from the Jarl and the guilds (after Tamriel Estates' Bronze/Silver/Gold contracts, user 23.12.),
// but in the world: the courier brings the offer, real deeds in Skyrim fulfil it, the courier brings letter and pay.
// LegendeCore.dll (native/src/Contracts.cpp) uses these local ids - keep them stable:
//   0xC00 + issuer*16 + kind*4 + tier   offer letters  (issuer 0 Jarl, 1 Companions, 2 Thieves Guild; kind 0 clear, 1 dragon,
//                                                       2 supply, 3 expand; tier 1 Bronze, 2 Silver, 3 Gold)
//   0xC40 + issuer*4 + tier             pay letters
//   0xC50                               the Imperial charter (after the Jarl's Gold contract in a hold)
public static class ContractBooks
{
    static readonly string[] Tier = { "", "Bronze", "Silver", "Gold" };
    static readonly int[,] Need = { { 0, 1, 2, 3 }, { 0, 1, 1, 2 }, { 0, 3, 6, 9 }, { 0, 1, 1, 2 } };  // same table in Contracts.cpp
    static readonly int[] Pay = { 0, 500, 1500, 4000 };

    static string Count(int n, string one, string many) => n == 1 ? "one " + one : (n == 2 ? "two " : n == 3 ? "three " : n == 6 ? "six " : n == 9 ? "nine " : n + " ") + many;

    static string Task(int kind, int n) => kind switch
    {
        0 => $"clear {Count(n, "place", "places")} in the hold where bandits, beasts or worse have made their nest",
        1 => n == 1 ? "slay a dragon in the hold" : "slay two dragons in the hold",
        2 => $"bring in {Count(n, "crate", "crates")} of supplies from your own properties",
        _ => n == 1 ? "expand one of your properties in the hold" : "expand two of your properties in the hold",
    };

    public static IEnumerable<(uint id, string ed, string name, string text)> All()
    {
        for (int tier = 1; tier <= 3; tier++)
        {
            foreach (var kind in new[] { 0, 1, 2, 3 })
                yield return (0xC00u + (uint)(kind * 4 + tier), $"LGD_Contract_Jarl_{kind}_{tier}", $"Contract of the Jarl ({Tier[tier]})",
                    $"<p align=\"center\">By order of the Jarl</p>\n\nThe Jarl has noted that you hold land in this hold, and that your name is spoken in the market.\n\n" +
                    $"A {Tier[tier].ToLower()} contract is offered to you: {Task(kind, Need[kind, tier])}.\n\n" +
                    $"Do this, and the hold will pay you {Pay[tier]} septims by courier. " +
                    (tier == 3 ? "Fulfil it, and the Jarl will speak your name to the Empire itself.\n\n" : "Serve well, and greater contracts will follow.\n\n") +
                    "- The Jarl's Steward");
            foreach (var kind in new[] { 0, 1 })
                yield return (0xC10u + (uint)(kind * 4 + tier), $"LGD_Contract_Companions_{kind}_{tier}", $"Work from Jorrvaskr ({Tier[tier]})",
                    $"Shield-sibling,\n\nThere is honest work for strong arms. The people send word to Jorrvaskr, and Jorrvaskr sends word to you.\n\n" +
                    $"{char.ToUpper(Task(kind, Need[kind, tier])[0])}{Task(kind, Need[kind, tier])[1..]} - any hold will do.\n\n" +
                    $"The pay is {Pay[tier]} septims, and the glory is yours to keep.\n\n- The Companions");
            yield return (0xC20u + (uint)(2 * 4 + tier), $"LGD_Contract_Guild_2_{tier}", $"A quiet word ({Tier[tier]})",
                $"Friend,\n\nGoods that move without questions are worth their weight in gold. You have properties. We have buyers.\n\n" +
                $"Bring in {Count(Need[2, tier], "crate", "crates")} of supplies from your own land - we will see that they find the right hands.\n\n" +
                $"Your share: {Pay[tier]} septims, delivered by someone who forgets faces.\n\nShadows hide you.");
            yield return (0xC40u + (uint)tier, $"LGD_Contract_Paid_Jarl_{tier}", "The Jarl's thanks",
                $"The Jarl thanks you. The hold remembers those who serve it.\n\nEnclosed: {Pay[tier]} septims, as agreed.\n\n- The Jarl's Steward");
            yield return (0xC44u + (uint)tier, $"LGD_Contract_Paid_Companions_{tier}", "Jorrvaskr pays its debts",
                $"Well fought. The pay is with this letter: {Pay[tier]} septims.\n\nThe mead hall raises a horn to you.\n\n- The Companions");
            yield return (0xC48u + (uint)tier, $"LGD_Contract_Paid_Guild_{tier}", "Your share",
                $"The goods have moved. So has your share: {Pay[tier]} septims.\n\nBurn this letter.");
        }
        yield return (0xC50u, "LGD_Contract_Charter", "Imperial Charter",
            "<p align=\"center\">IMPERIAL CHARTER</p>\n\nBy leave of the Emperor and on the word of the Jarl, the bearer is granted the right of free trade " +
            "in this hold. Their properties shall pay a lighter tithe and their goods pass the gates unhindered.\n\n" +
            "Let every steward, guard and merchant of the hold know it.\n\n<p align=\"center\">- Sealed in the name of the Empire</p>");
    }
}
