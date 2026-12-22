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
	const int32 Water = S.Count(TEXT("bottled_water")); TestTrue("take", S.TakeFromStash(TEXT("sam"), TEXT("bottled_water"), 3)); TestEqual("moved, not copied", S.Count(TEXT("bottled_water")) + S.Roster[TEXT("sam")].Pack[TEXT("bottled_water")], Water);
	S.Add(TEXT("wood"), 5000); S.TakeFromStash(TEXT("sam"), TEXT("wood"), 5000); TestTrue("can't overload the pack", S.PackWeight(TEXT("sam")) <= S.Capacity(TEXT("sam")) + 0.01);
	S.Roster[TEXT("sam")].Thirst = 10; TestTrue("drink", S.ConsumeBest(TEXT("sam"), TEXT("thirst"))); TestEqual("thirst", S.Roster[TEXT("sam")].Thirst, 45.0);
	TestTrue("craft bandages", S.Craft(TEXT("bandage"), TEXT("sam"))); TestFalse("shells need a workshop", S.Craft(TEXT("shells"), TEXT("sam")));
	S.Add(TEXT("rope_that_does_not_exist"), 0); TestFalse("nothing added", S.StashItems().Contains(TEXT("rope_that_does_not_exist")));
	for (int32 I = 0; I < 300; ++I) for (const FJson& T : DSData::List(TEXT("loot_tables"))) for (const auto& P : S.RollLoot(DSData::Str(T, TEXT("id")))) if (!DSData::Item(P.Key) || P.Value < 1) { AddError(TEXT("bad loot ") + P.Key); return false; }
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
	FDSState S; S.NewGame(TEXT("mara")); S.StartBuild(TEXT("palisade")); Until(S, 3, 15); S.DamageWall(2, 0.5, false); S.Visit(TEXT("outskirts")); S.Area(TEXT("outskirts")).Looted.Add(TEXT("out_car1"), 3); S.Area(TEXT("outskirts")).Left.Add(TEXT("out_car1"), {{TEXT("fuel"), 1}});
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
			if (S.Day % 3 == 0) for (const TCHAR* I : { TEXT("wood"), TEXT("scrap"), TEXT("cloth"), TEXT("parts") }) if (S.Count(I) < 60) S.Add(I, 5);
			for (const FString& I : S.StashItems()) if (S.Count(I) <= 0) { AddError(TEXT("empty or negative stock: ") + I); return false; }
			for (double D : S.WallDamage) if (D < 0 || D > 1) { AddError(TEXT("wall damage out of range")); return false; }
		}
		TestEqual("47 dawns by midnight of day 49", S.Nights, 47); TestTrue("hordes keep coming", S.RaidsDone >= 7); TestTrue("things get built", S.Level(TEXT("palisade")) >= 2);
	}
	return true;
}
#endif
