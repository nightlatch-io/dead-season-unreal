#pragma once
#include "CoreMinimal.h"
#include "Rules/DSData.h"
#include "Rules/DSItems.h"
#include "Rules/DSWall.h"

struct FDSSurvivor
{
	bool bAlive = true;
	double Hp = 100, Hunger = 85, Thirst = 85, Fatigue = 10, Warmth = 100, Morale = 70;
	double Bleed = 0, Sick = 0;                 // hours left of each
	double Away = 0; FString Trip;              // hours until back from scavenging, and where
	FString Job = TEXT("idle"), Backpack, Coat, Quick;
	TArray<FDSStack> Weapons;                   // up to three at hand
	int32 Equipped = 0;                         // -1 is bare hands
	bool bGearSet = false;
	FDSStore Pack;
};
struct FDSBuilding { int32 Level = 0, Target = 0; double Progress = 0, Hours = 0; };
struct FDSQuest { bool bDone = false; TArray<int32> Progress; };
struct FDSBag { FVector2D Pos = FVector2D::ZeroVector; FDSStore Items; };
struct FDSArea { bool bVisited = false, bReclaimed = false; FDSItems Looted; TArray<FString> Nests, Rescued; TMap<FString, FDSStore> Left; TMap<FString, FDSBag> Bags; TSet<FString> Felled; };
/** What the homestead gains and uses in a day, as things stand. */
struct FDSFlow { double In = 0, Use = 0; int32 Have = 0; double Days() const { return Use > In ? Have / (Use - In) : -1; } };      // -1: lasts
struct FDSReport { int32 Day = 0; FString Season; TArray<FString> Lines; };
struct FDSRecipe { FString Item; FDSItems Needs; int32 Gives = 1, Tier = 0; };

DECLARE_MULTICAST_DELEGATE(FDSEvent);
DECLARE_MULTICAST_DELEGATE_OneParam(FDSReportEvent, const FDSReport&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FDSNotify, const FString& /*Text*/, const FString& /*Kind*/);

/** Every rule of the game that isn't about moving things around: clock, stores, building, people, tasks, hordes, saving.
 *  Plain C++ on purpose, so tests can run a whole year of it without a world. */
class FDSState
{
public:
	// -- state
	bool bActive = false, bRaidFought = false, bRaidOn = false;          // on: being fought right now
	int32 Day = 1; double Minute = 480; int32 SleepDefenders = 0;
	FString Weather = TEXT("clear"); double WeatherHoursLeft = 6;
	FDSStore Stash; TMap<FString, double> Owed; FDSItems Made; TArray<FString> DayLog;      // part-done work, and what came in since dawn
	TMap<FString, FDSBuilding> Buildings; TMap<FString, FDSSurvivor> Roster; TMap<FString, FDSQuest> Quests; TMap<FString, FDSArea> Areas;
	TSet<FString> Flags, Unlocked;
	int32 NextRaidDay = 5, RaidsDone = 0, GateManual = -1; FString RaidReason;
	int32 Kills = 0, Nights = 0, Deaths = 0;
	TArray<double> WallDamage; FDSWallLine Wall;
	FString CurrentArea = TEXT("homestead"), Player, Tracked;          // the task the player chose to follow, if any
	FVector2D Where = FVector2D::ZeroVector; bool bWhere = false;          // where the player stood when this was saved
	FDSReport LastReport; TArray<FDSReport> Reports; FRandomStream Rand;

	// -- events
	FDSNotify Notify; FDSEvent OnDusk, OnNightfall, OnBuildings, OnWall, OnQuests, OnSeason, OnVictory; FDSReportEvent OnDawn;

	// -- game
	FDSState();
	void NewGame(const FString& Survivor);
	void Advance(double Minutes);
	static FJson PersonJson(const FDSSurvivor& S); static FDSSurvivor PersonFrom(const FJson& B);
	FString ToJson() const; bool FromJson(const FString& Text);

	// -- time
	FJson Season() const; int32 SeasonIndex() const, DayOfSeason() const, DaysUntilWinter() const;
	double Hour() const { return Minute / 60; } bool IsNight() const; double Daylight() const; FString ClockText() const;

	// -- buildings
	FJson LevelDef(const FString& Id, int32 Level) const; int32 Level(const FString& Id) const;
	double Bonus(const TCHAR* Key) const; double BuildSpeed() const; bool Unlock(const FString& Id) const; FString UnlockText(const FString& Id) const;
	bool StartBuild(const FString& Id); int32 Beds() const { return int32(Bonus(TEXT("beds"))); }

	// -- wall
	double MaxWallHp() const { return Bonus(TEXT("wall_hp")); } double WallHp() const; bool Broken(int32 I) const;
	void RestoreWall(); void DamageWall(int32 I, double Amount, bool bCanBreach); int32 WallWood(int32 I) const; int32 RepairWall(int32 I, int32 Carried);
	bool GateClosed(bool bFighting) const;

	// -- stores
	int32 Count(const FString& Item) const; int32 CountTag(const FString& Tag) const, CountCategory(const FString& Cat) const; TArray<FString> StashItems() const;
	void Add(const FString& Item, int32 N); void Add(const FDSStore& Items); int32 Remove(const FString& Item, int32 N); bool CanAfford(const FDSItems& Cost) const;
	FDSStack Fresh(const FString& Item, int32 N) const;                              // new goods, dated if they rot
	void Deposit(const FDSStore& Pack); bool TakeFromStash(const FString& Sid, const FString& Item, int32 N);
	int32 Give(const FString& Sid, FDSStore& From, int32 I, int32 N);                // as many as fit; the rest stay where they were
	TMap<FString, FDSFlow> Flows() const;                                            // food, drink, firewood, wood, parts
	TArray<FDSRecipe> Recipes() const; bool Craft(const FString& Item, const FString& Sid);

	// -- people
	void AddSurvivor(const FString& Id); TArray<FString> Living() const; int32 CountJob(const FString& Job) const; bool SetJob(const FString& Sid, const FString& Job);
	static FJson JobDef(const FString& Job) { return DSData::Entry(TEXT("jobs"), Job); } int32 Slots(const FString& Job) const;           // -1: any number
	FString WhyNot(const FString& Sid, const FString& Job) const;                    // empty when they can do it
	double WorkRate(const FString& Sid, const FString& Job) const; TMap<FString, double> Yield(const FString& Sid, const FString& Job) const; FString Expect(const FString& Sid, const FString& Job) const;
	bool OnShift(const FString& Sid) const, AtHome(const FString& Sid) const; TArray<FString> HomeFolk() const;
	static FString FullName(const FString& Sid); double MaxHp(const FString& Sid) const;
	double PackWeight(const FString& Sid) const, Capacity(const FString& Sid) const; int32 Room(const FString& Sid, const FString& Item) const;
	int32 AddToPack(const FString& Sid, const FDSStack& What); int32 AddToPack(const FString& Sid, const FString& Item, int32 N) { return AddToPack(Sid, Fresh(Item, N)); }
	bool Equip(const FString& Sid, int32 PackIndex), Unequip(const FString& Sid, int32 Slot), Wear(const FString& Sid, const FString& Item), TakeOff(const FString& Sid, bool bCoat);
	FDSStack* Held(const FString& Sid); FString HeldWeapon(const FString& Sid) const; FDSStore Strip(const FString& Sid);
	int32 RepairScrap(const FDSStack& W) const; FString WhyNotRepair(const FDSStack& W) const; bool Repair(FDSStack& W);
	static bool Usable(const FString& Item); static FString Effects(const FString& Item); FString WhyNotUse(const FString& Sid, const FString& Item) const;
	bool UseItem(const FString& Sid, const FString& Item), ConsumeBest(const FString& Sid, const FString& Need);
	void TickNeeds(const FString& Sid, double Hours, bool bNearFire); void Rest(const FString& Sid, double Hours); double Vigor(const FString& Sid) const; TArray<FString> Ails(const FString& Sid) const;
	void Died(const FString& Sid); void Rescue(const FString& Sid, const FString& Area);
	TArray<FString> Followers() const; static FString WeightText(double Kg);

	// -- places and tasks
	FDSArea& Area(const FString& Id) { return Areas.FindOrAdd(Id); }
	void Visit(const FString& Id); bool Looted(const FString& AreaId, const FString& Cid, int32 RespawnDays); FDSStore RollLoot(const FString& Table);
	bool NestsActive(const FString& AreaId); void DestroyNest(const FString& AreaId, const FString& Nest);
	bool AreaUnlocked(const FJson& Area) const; void StartQuest(const FString& Id, bool bSilent = false);
	void Event(const FString& Kind, const FString& Subject = FString(), int32 Value = 0); void Killed(const FString& Enemy) { ++Kills; Event(TEXT("kill"), Enemy); }
	FString Weighted(const FJson& Table);

	// -- hordes
	bool RaidTonight() const; int32 DaysUntilRaid() const; double RaidThreat() const, RaidPressure() const, Defense() const, Barricade() const;
	FString WallWarning() const, HordeText() const;
	FDSReport DailyTick(bool bRaidResolved, int32 Defenders);

private:
	int32 LastHour = -1; bool bWarnedDusk = false, bWasNight = false;
	void Step(double M); void OnHour(); void RollWeather(); void CheckUnlocks(bool bSilent); void CheckStashQuests(); void TryComplete(const FString& Id);
	void ScheduleRaid(); void ResolveRaid(int32 Defenders, TArray<FString>& Lines); int32 HordeNight() const;
	void WorkHour(); void ComeBack(const FString& Sid); void Earn(const FString& Item, double N); void Consume(const FString& Sid, const FString& Item);
	static bool EatOne(FDSStore& From, const FString& Cat); int32 Rot(FDSStore& S) const; double Eaten(const TCHAR* Cat) const, Burnt() const, Grown() const;
};
