#include "Misc/AutomationTest.h"
#include "Rules/DSState.h"
#if WITH_DEV_AUTOMATION_TESTS
#define DS_TEST(Name, Path) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Name, "DeadSeason.Rules." Path, EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

static void Until(FDSState& S, int32 Day, double Hour) { while (S.Day < Day || (S.Day == Day && S.Hour() < Hour)) S.Advance(10); }

DS_TEST(FDSNewGame, "NewGame")
bool FDSNewGame::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam"));
	TestEqual("starts as Sam", S.Player, FString(TEXT("sam"))); TestEqual("wood", S.Count(TEXT("wood")), 40); TestEqual("fresh food", S.Count(TEXT("fresh_produce")), 4);
	TestEqual("clock", S.ClockText(), FString(TEXT("8:00 AM"))); TestFalse("daytime", S.IsNight()); TestTrue("wall has sections", S.Wall.Sections.Num() >= 8); TestEqual("no wall yet", S.MaxWallHp(), 0.0);
	TestTrue("home is inside the wall", S.Wall.Inside(FVector2D(0, 2))); TestFalse("woods are outside", S.Wall.Inside(FVector2D(60, 0)));
	TestTrue("first task is on", S.Quests.Contains(TEXT("first_walls"))); TestFalse("farmhouse upgrade is locked", S.Unlock(TEXT("farmhouse")));
	return true;
}
DS_TEST(FDSBuildWall, "BuildWall")
bool FDSBuildWall::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam")); int32 Built = 0; S.OnBuildings.AddLambda([&] { ++Built; });
	TestTrue("can start", S.StartBuild(TEXT("palisade"))); TestFalse("not twice", S.StartBuild(TEXT("palisade"))); TestEqual("wood spent", S.Count(TEXT("wood")), 15);
	S.Advance(60 * 5); TestEqual("built after 4 hours", S.Level(TEXT("palisade")), 1); TestEqual("wall strength", S.WallHp(), 400.0); TestTrue("world told", Built >= 2);
	TestTrue("task done", S.Quests[TEXT("first_walls")].bDone); TestTrue("next task", S.Quests.Contains(TEXT("find_mechanic")));
	S.DamageWall(0, 5, false); TestFalse("ordinary dead can't break through", S.Broken(0)); S.DamageWall(0, 5, true); TestTrue("a horde can", S.Broken(0));
	const int32 Need = S.WallWood(0); TestEqual("repair uses its wood", S.RepairWall(0, 0), Need); TestFalse("mended", S.Broken(0));
	return true;
}
DS_TEST(FDSStores, "Stores")
bool FDSStores::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam"));
	TestEqual("never removes more than there is", S.Remove(TEXT("scrap"), 99), 6); TestEqual("none left", S.Count(TEXT("scrap")), 0);
	const int32 Water = S.Count(TEXT("bottled_water")); TestTrue("take", S.TakeFromStash(TEXT("sam"), TEXT("bottled_water"), 3)); TestEqual("moved, not copied", S.Count(TEXT("bottled_water")) + S.Roster[TEXT("sam")].Pack.Count(TEXT("bottled_water")), Water);
	S.Add(TEXT("wood"), 5000); S.TakeFromStash(TEXT("sam"), TEXT("wood"), 5000); TestTrue("can't overload the pack", S.PackWeight(TEXT("sam")) <= S.Capacity(TEXT("sam")) + 0.01);
	S.Roster[TEXT("sam")].Thirst = 10; TestTrue("drink", S.ConsumeBest(TEXT("sam"), TEXT("thirst"))); TestEqual("thirst", S.Roster[TEXT("sam")].Thirst, 45.0);
	TestTrue("craft bandages", S.Craft(TEXT("bandage"), TEXT("sam"))); TestFalse("shells need a workshop", S.Craft(TEXT("shells"), TEXT("sam")));
	S.Add(TEXT("rope_that_does_not_exist"), 0); TestFalse("nothing added", S.StashItems().Contains(TEXT("rope_that_does_not_exist")));
	for (int32 I = 0; I < 300; ++I) for (const FJson& T : DSData::List(TEXT("loot_tables"))) { const FDSStore L = S.RollLoot(DSData::Str(T, TEXT("id"))); for (const FDSStack& P : L.All) if (!DSData::Item(P.Id) || P.Count < 1) { AddError(TEXT("bad loot ") + P.Id); return false; } }
	return true;
}
DS_TEST(FDSHorde, "Horde")
bool FDSHorde::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam")); int32 Dusk = 0, Night = 0, Dawn = 0; S.OnDusk.AddLambda([&] { ++Dusk; }); S.OnNightfall.AddLambda([&] { ++Night; }); S.OnDawn.AddLambda([&](const FDSReport&) { ++Dawn; });
	TestEqual("first horde in 4 days", S.DaysUntilRaid(), 4); Until(S, 5, 20); TestTrue("night 5 is a horde", S.RaidTonight()); TestEqual("four dawns", Dawn, 4); TestEqual("five nightfalls", Night, 5); TestEqual("five dusks", Dusk, 5);
	Until(S, 6, 2); TestTrue("still that night after midnight", S.RaidTonight()); Until(S, 6, 9); TestFalse("over by morning", S.RaidTonight()); TestEqual("counted", S.RaidsDone, 1); TestTrue("next one is days off", S.NextRaidDay >= 10);
	return true;
}
DS_TEST(FDSSaves, "Saves")
bool FDSSaves::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("mara")); S.StartBuild(TEXT("palisade")); Until(S, 3, 15); S.DamageWall(2, 0.5, false); S.Visit(TEXT("outskirts")); S.Area(TEXT("outskirts")).Looted.Add(TEXT("out_car1"), 3); S.Area(TEXT("outskirts")).Left.Add(TEXT("out_car1"), FDSItems{{TEXT("fuel"), 1}}); S.Area(TEXT("outskirts")).Bags.Add(TEXT("drop_1"), { FVector2D(3, 4), FDSItems{{TEXT("machete"), 1}} }); S.Roster[TEXT("mara")].Weapons[0].Uses = 7;
	S.Rescue(TEXT("jonah"), TEXT("outskirts")); const FString A = S.ToJson(); FDSState T; TestTrue("loads", T.FromJson(A)); TestEqual("same after a round trip", T.ToJson(), A); TestTrue("Jonah follows", T.Followers().Contains(TEXT("jonah")));
	const FString Before = T.ToJson(); TestFalse("junk refused", T.FromJson(TEXT("{\"version\":1"))); TestFalse("no people refused", T.FromJson(TEXT("{\"version\":1,\"roster\":{}}"))); TestEqual("and the running game is untouched", T.ToJson(), Before);
	return true;
}
DS_TEST(FDSLongRun, "TwoYears")
bool FDSLongRun::RunTest(const FString&)
{
	for (int32 Seed = 1; Seed <= 5; ++Seed)
	{
		FDSState S; S.Rand.Initialize(Seed); S.NewGame(TEXT("sam"));
		for (const FJson& Q : DSData::List(TEXT("quests"))) S.StartQuest(DSData::Str(Q, TEXT("id")), true);
		while (S.Day < 49)
		{
			S.Advance(60); S.TickNeeds(TEXT("sam"), 1, false); for (const FJson& B : DSData::List(TEXT("buildings"))) { const FString Id = DSData::Str(B, TEXT("id")); if (S.Unlock(Id)) S.StartBuild(Id); }
			for (const TCHAR* I : { TEXT("canned_beans"), TEXT("bottled_water"), TEXT("firewood") }) if (S.Count(I) < 60) S.Add(I, 40);
			if (S.Day % 3 == 0) for (const TCHAR* I : { TEXT("wood"), TEXT("scrap"), TEXT("cloth"), TEXT("parts") }) if (S.Count(I) < 60) S.Add(I, 5);
			for (const FString& I : S.StashItems()) if (S.Count(I) <= 0) { AddError(TEXT("empty or negative stock: ") + I); return false; }
			for (double D : S.WallDamage) if (D < 0 || D > 1) { AddError(TEXT("wall damage out of range")); return false; }
		}
		TestEqual("47 dawns by midnight of day 49", S.Nights, 47); TestTrue("hordes keep coming", S.RaidsDone >= 7); TestTrue("things get built", S.Level(TEXT("palisade")) >= 2);
	}
	return true;
}
DS_TEST(FDSGear, "Gear")
bool FDSGear::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam")); FDSSurvivor& P = S.Roster[TEXT("sam")]; const FString Sam = TEXT("sam"); auto New = [&](const TCHAR* W, int32 Uses) { FDSStack G; G.Id = W; G.Uses = Uses; return G; };
	S.AddToPack(Sam, New(TEXT("machete"), 20)); TestEqual("third weapon goes to hand", P.Weapons.Num(), 3); S.AddToPack(Sam, New(TEXT("wood_axe"), 50)); TestEqual("fourth goes in the pack", P.Pack.Count(TEXT("wood_axe")), 1);
	P.Equipped = 2; const int32 At = P.Pack.Find(TEXT("wood_axe")); TestTrue("swap it in", S.Equip(Sam, At)); TestEqual("axe in hand", S.HeldWeapon(Sam), FString(TEXT("wood_axe"))); TestEqual("wear kept in hand", S.Held(Sam)->Uses, 50); TestEqual("machete put away, wear kept", P.Pack.All[P.Pack.Find(TEXT("machete"))].Uses, 20);
	while (P.Weapons.Num()) S.Unequip(Sam, 0); TestEqual("bare hands", S.HeldWeapon(Sam), FString(TEXT("fists"))); TestTrue("weapons weigh something", S.PackWeight(Sam) > 4);
	S.Strip(Sam); FDSStack Gun; Gun.Id = TEXT("revolver"); Gun.Rounds = 4; S.Stash.Add(Gun); TestTrue("take the loaded one", S.TakeFromStash(Sam, TEXT("revolver"), 1)); TestTrue("rounds still in it", P.Weapons.ContainsByPredicate([](const FDSStack& X) { return X.Rounds == 4; }));
	S.Stash.Add(New(TEXT("machete"), 45)); const int32 Mi = S.Stash.Find(TEXT("machete")); TestFalse("repair needs a workshop", S.WhyNotRepair(S.Stash.All[Mi]).IsEmpty()); S.Buildings[TEXT("workshop")].Level = 1; const int32 Sc = S.Count(TEXT("scrap")); FDSStack M = S.Stash.TakeAt(Mi); TestTrue("repair", S.Repair(M)); TestEqual("good as new", M.Condition(), 1.0); TestEqual("cost metal", S.Count(TEXT("scrap")), Sc - 2);
	S.Add(TEXT("cloth"), 30); S.Craft(TEXT("quilted_coat"), Sam); TestEqual("coat is worn", P.Coat, FString(TEXT("quilted_coat")));
	const FDSStore Gear = S.Strip(Sam); TestEqual("gun and coat come off", Gear.Total(), 2); TestEqual("nothing left on them", P.Pack.Num() + P.Weapons.Num(), 0);
	return true;
}
DS_TEST(FDSFood, "FoodAndMedicine")
bool FDSFood::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam")); FDSSurvivor& P = S.Roster[TEXT("sam")]; const FString Sam = TEXT("sam"); P.Hunger = P.Thirst = P.Morale = 100;
	S.AddToPack(Sam, TEXT("canned_beans"), 2); TestFalse("not eaten when full", S.UseItem(Sam, TEXT("canned_beans"))); TestEqual("and not wasted", P.Pack.Count(TEXT("canned_beans")), 2);
	S.AddToPack(Sam, TEXT("bandage"), 2); S.AddToPack(Sam, TEXT("medkit"), 1); P.Hp = 100; TestTrue("heals", S.ConsumeBest(Sam, TEXT("health"))); TestEqual("small wound, small remedy", P.Pack.Count(TEXT("medkit")), 1);
	P.Bleed = 2; const double Hp = P.Hp; S.TickNeeds(Sam, 1, false); TestTrue("bleeding hurts", P.Hp < Hp - 5); S.ConsumeBest(Sam, TEXT("health")); TestEqual("treated", P.Bleed, 0.0);
	S.TakeFromStash(Sam, TEXT("fresh_produce"), 2); TestEqual("fresh food is dated in the pack", P.Pack.All[P.Pack.Find(TEXT("fresh_produce"))].Expires, 6); S.Add(TEXT("canned_beans"), 60); S.Add(TEXT("bottled_water"), 60); S.Add(TEXT("firewood"), 60); Until(S, 7, 12); TestEqual("and rots there", P.Pack.Count(TEXT("fresh_produce")), 0);
	FDSState H; H.NewGame(TEXT("sam")); H.Stash = FDSStore(); Until(H, 2, 12); TestTrue("no food makes them hungry", H.Roster[TEXT("mara")].Hunger < 60); TestTrue("and unhappy", H.Roster[TEXT("mara")].Morale < 65); for (int32 D = 3; D < 13; ++D) { Until(H, D, 12); const FDSSurvivor& Q = H.Roster[TEXT("mara")]; AddInfo(FString::Printf(TEXT("DAY %d hp %.0f hunger %.0f thirst %.0f morale %.0f food %d: %s"), D, Q.Hp, Q.Hunger, Q.Thirst, Q.Morale, H.CountCategory(TEXT("food")), *FString::Join(H.LastReport.Lines, TEXT(" / ")))); } TestFalse("and in the end kills them", H.Roster[TEXT("mara")].bAlive); TestTrue("their gear is kept", H.Count(TEXT("kitchen_knife")) >= 1);
	return true;
}
DS_TEST(FDSJobs, "Jobs")
bool FDSJobs::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam")); S.Add(TEXT("canned_beans"), 60); S.Add(TEXT("bottled_water"), 60);
	for (const TCHAR* J : { TEXT("guard"), TEXT("farm"), TEXT("scavenge"), TEXT("build"), TEXT("craft") }) { TestFalse(FString(TEXT("says why not: ")) + J, S.WhyNot(TEXT("mara"), J).IsEmpty()); TestFalse(FString(TEXT("refused: ")) + J, S.SetJob(TEXT("mara"), J)); } TestEqual("and she keeps her job", S.Roster[TEXT("mara")].Job, FString(TEXT("idle")));
	TestTrue("tobias cuts timber", S.SetJob(TEXT("tobias"), TEXT("timber"))); Until(S, 2, 7.5); const double Say = S.Yield(TEXT("tobias"), TEXT("timber"))[TEXT("wood")]; const int32 W = S.Count(TEXT("wood")); Until(S, 2, 12); TestTrue("wood comes in during the day", S.Count(TEXT("wood")) > W); Until(S, 2, 19); TestTrue("as much as promised", FMath::Abs(S.Count(TEXT("wood")) - W - Say) <= 1.01);
	S.StartBuild(TEXT("palisade")); const double Alone = S.BuildSpeed(); TestTrue("now she can build", S.SetJob(TEXT("mara"), TEXT("build"))); TestTrue("and it helps", S.BuildSpeed() > Alone); Until(S, 3, 7); TestEqual("free again when it's done", S.Roster[TEXT("mara")].Job, FString(TEXT("idle")));
	S.Visit(TEXT("outskirts")); S.Visit(TEXT("homestead")); TestTrue("lena scavenges", S.SetJob(TEXT("lena"), TEXT("scavenge"))); Until(S, 3, 11); TestTrue("she's out", S.Roster[TEXT("lena")].Away > 0); TestFalse("so not at home", S.AtHome(TEXT("lena"))); TestFalse("and can't be reassigned", S.SetJob(TEXT("lena"), TEXT("idle"))); Until(S, 3, 21); TestTrue("back by night", S.AtHome(TEXT("lena")));
	S.Roster[TEXT("lena")].Hp = 95; S.SetJob(TEXT("mara"), TEXT("expedition")); S.SetJob(TEXT("lena"), TEXT("expedition")); TestFalse("only two come along", S.SetJob(TEXT("tobias"), TEXT("expedition")));
	return true;
}
DS_TEST(FDSOldSave, "OldSaves")
bool FDSOldSave::RunTest(const FString&)
{
	FDSState S; const FString T = TEXT("{\"version\":1,\"day\":3,\"minute\":600,\"player\":\"sam\",\"stash\":{\"wood\":12,\"gone_item\":4},\"fresh\":[{\"item\":\"fresh_produce\",\"count\":3,\"expires\":6}],\"roster\":{\"sam\":{\"hp\":80,\"weapons\":[\"baseball_bat\",\"revolver\"],\"mags\":{\"revolver\":3},\"durability\":{\"baseball_bat\":31},\"pack\":{\"bandage\":2}}}}");
	TestTrue("loads", S.FromJson(T)); TestEqual("wood", S.Count(TEXT("wood")), 12); TestEqual("unknown things dropped", S.Stash.Num(), 2); TestEqual("fresh food keeps its date", S.Stash.All[S.Stash.Find(TEXT("fresh_produce"))].Expires, 6);
	const FDSSurvivor& P = S.Roster[TEXT("sam")]; TestEqual("bat wear", P.Weapons[0].Uses, 31); TestEqual("rounds", P.Weapons[1].Rounds, 3); TestEqual("pack", P.Pack.Count(TEXT("bandage")), 2);
	return true;
}
#endif
