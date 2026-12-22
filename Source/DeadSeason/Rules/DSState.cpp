#include "Rules/DSState.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace DSData;

static const int32 MaxFollowers = 2, FirstRaidDay = 5;
static const TCHAR* RaidReasons[] = {
	TEXT("Gunfire in Wrenfield stirred up a big horde, and it's drifting our way."),
	TEXT("The smoke from our chimney drew a horde out of the woods."),
	TEXT("A herd of the dead is coming down the valley road."),
	TEXT("A horde is following the river south, and we're in its path."),
	TEXT("Something drove the dead out of the hills. They're heading for the farm.") };

static double Clamp100(double V) { return FMath::Clamp(V, 0.0, 100.0); }
static FJson Sv(const FString& Id) { return Entry(TEXT("survivors"), Id); }
static double Skill(const FString& Id, const TCHAR* K, double D) { return Num(Obj(Sv(Id), TEXT("skills")), K, D); }
static double Trait(const FString& Id, const TCHAR* K, double D) { return Num(Obj(Sv(Id), TEXT("trait")), K, D); }
static void Take(FDSItems& M, const FString& K, int32 N) { if (int32* C = M.Find(K)) { *C -= N; if (*C <= 0) M.Remove(K); } }
static FString First(const FString& Id) { FString A, B, N = FDSState::FullName(Id); return N.Split(TEXT(" "), &A, &B) ? A : N; }

FDSState::FDSState() { Rand.GenerateNewSeed(); }
FString FDSState::FullName(const FString& Id) { return Str(Sv(Id), TEXT("name"), Id); }
double FDSState::MaxHp(const FString& Id) const { return Num(Sv(Id), TEXT("health"), 100); }
FString FDSState::WeightText(double Kg) { const double L = Kg * 2.20462; return L > 0 && L < 0.95 ? FString::Printf(TEXT("%.1f lb"), FMath::Max(0.1, L)) : FString::Printf(TEXT("%d lb"), FMath::RoundToInt32(L)); }

void FDSState::NewGame(const FString& Survivor)
{
	Load(); Wall.Build();
	const FJson Cal = List(TEXT("calendar")).Num() ? List(TEXT("calendar"))[0] : nullptr;
	Day = 1; Minute = Num(Cal, TEXT("start_hour"), 8) * 60; Weather = TEXT("clear"); WeatherHoursLeft = 6;
	Stash = FDSItems{ {TEXT("canned_beans"), 6}, {TEXT("bottled_water"), 8}, {TEXT("wood"), 40}, {TEXT("cloth"), 8}, {TEXT("scrap"), 6}, {TEXT("firewood"), 10}, {TEXT("bandage"), 3}, {TEXT("seeds"), 2}, {TEXT("pistol_ammo"), 12} };
	Stash.Add(Fresh(TEXT("fresh_produce"), 4)); Owed.Reset(); Made.Reset(); DayLog.Reset(); Reports.Reset(); LastReport = FDSReport();
	Buildings.Reset(); Roster.Reset(); Quests.Reset(); Areas.Reset(); Flags.Reset(); Unlocked.Reset();
	for (const FJson& B : List(TEXT("buildings"))) { FDSBuilding N; N.Level = N.Target = int32(Num(B, TEXT("start_level"))); Buildings.Add(Str(B, TEXT("id")), N); }
	for (const FJson& S : List(TEXT("survivors"))) if (Flag(S, TEXT("starting"))) AddSurvivor(Str(S, TEXT("id")));
	bWhere = false; Tracked.Empty(); Kills = Nights = Deaths = 0; NextRaidDay = FirstRaidDay; RaidsDone = 0; GateManual = -1; RaidReason = RaidReasons[1]; bRaidFought = false; SleepDefenders = 0;
	for (const FJson& Q : List(TEXT("quests"))) if (Flag(Q, TEXT("auto_start"))) StartQuest(Str(Q, TEXT("id")), true);
	RestoreWall();
	Player = Roster.Contains(Survivor) ? Survivor : Living()[0];
	LastHour = int32(Minute / 60); bWasNight = IsNight(); bWarnedDusk = false; bActive = true;
	Visit(TEXT("homestead")); CheckUnlocks(true);
}

// ---------------------------------------------------------------- time
int32 FDSState::SeasonIndex() const
{
	const auto& L = List(TEXT("seasons")); int32 Total = 0;
	for (const FJson& S : L) Total += int32(Num(S, TEXT("days"), 6));
	int32 D = (Day - 1) % FMath::Max(Total, 1);
	for (int32 I = 0; I < L.Num(); ++I) if ((D -= int32(Num(L[I], TEXT("days"), 6))) < 0) return I;
	return 0;
}
FJson FDSState::Season() const { const auto& L = List(TEXT("seasons")); return L.Num() ? L[SeasonIndex()] : nullptr; }
int32 FDSState::DayOfSeason() const
{
	int32 Total = 0; for (const FJson& S : List(TEXT("seasons"))) Total += int32(Num(S, TEXT("days"), 6));
	int32 D = (Day - 1) % FMath::Max(Total, 1);
	for (const FJson& S : List(TEXT("seasons"))) { const int32 N = int32(Num(S, TEXT("days"), 6)); if (D < N) return D + 1; D -= N; }
	return 1;
}
int32 FDSState::DaysUntilWinter() const
{
	const auto& L = List(TEXT("seasons")); const int32 At = SeasonIndex();
	if (!L.Num() || Str(L[At], TEXT("id")) == TEXT("winter")) return 0;
	int32 Days = int32(Num(L[At], TEXT("days"), 6)) - DayOfSeason() + 1;
	for (int32 I = (At + 1) % L.Num(); I != At && Str(L[I], TEXT("id")) != TEXT("winter"); I = (I + 1) % L.Num()) Days += int32(Num(L[I], TEXT("days"), 6));
	return Days;
}
bool FDSState::IsNight() const { const FJson S = Season(); return Hour() >= Num(S, TEXT("dusk"), 19) || Hour() < Num(S, TEXT("dawn"), 6); }
double FDSState::Daylight() const
{
	const FJson S = Season(); const double Dawn = Num(S, TEXT("dawn"), 6), Dusk = Num(S, TEXT("dusk"), 19), H = Hour();
	return FMath::SmoothStep(Dawn - 1, Dawn + 1, H) * (1 - FMath::SmoothStep(Dusk - 1, Dusk + 1, H));
}
FString FDSState::ClockText() const
{
	const int32 H = int32(Minute / 60) % 24, M = int32(Minute) % 60;
	return FString::Printf(TEXT("%d:%02d %s"), H % 12 == 0 ? 12 : H % 12, M, H < 12 ? TEXT("AM") : TEXT("PM"));
}
void FDSState::Advance(double M) { for (; M > 20; M -= 20) Step(20); Step(M); }
void FDSState::Step(double M)
{
	Minute += M;
	while (Minute >= 1440)
	{
		Minute -= 1440; ++Day;
		if (DayOfSeason() == 1) { Notify.Broadcast(FString::Printf(TEXT("%s has come. %s"), *Str(Season(), TEXT("name")), *Str(Season(), TEXT("desc"))), TEXT("season")); OnSeason.Broadcast(); }
	}
	if (const int32 H = int32(Minute / 60); H != LastHour) { LastHour = H; OnHour(); }
	const bool bNight = IsNight();
	if (!bNight && !bWarnedDusk && Hour() > Num(Season(), TEXT("dusk"), 19) - 1) { bWarnedDusk = true; OnDusk.Broadcast(); }
	if (bNight && !bWasNight) { bWasNight = true; GateManual = -1; OnNightfall.Broadcast(); }
	else if (!bNight && bWasNight)
	{
		bWasNight = bWarnedDusk = false; ++Nights; GateManual = -1;
		const FDSReport R = DailyTick(bRaidFought || bRaidOn, SleepDefenders);
		bRaidFought = bRaidOn = false; OnDawn.Broadcast(R);
	}
}
void FDSState::OnHour()
{
	TArray<FString> Ids; Buildings.GetKeys(Ids);
	for (const FString& Id : Ids)
	{
		FDSBuilding& B = Buildings[Id];
		if (B.Target <= B.Level) continue;
		B.Progress += BuildSpeed();
		if (B.Progress < B.Hours) continue;
		B.Level = B.Target; B.Progress = 0; const int32 L = B.Level;
		Notify.Broadcast(FString::Printf(TEXT("Construction complete: %s"), *Str(LevelDef(Id, L), TEXT("name"), Id)), TEXT("build"));
		if (Id == TEXT("palisade")) RestoreWall();
		Event(TEXT("build"), Id, L); OnBuildings.Broadcast();
	}
	bool bSite = false; for (const auto& B : Buildings) bSite |= B.Value.Target > B.Value.Level;
	if (!bSite) for (auto& P : Roster) if (P.Value.bAlive && P.Value.Job == TEXT("build")) { P.Value.Job = TEXT("idle"); if (P.Key != Player) Notify.Broadcast(First(P.Key) + TEXT(" has finished building and needs a new job."), TEXT("build")); }
	WorkHour();
	if ((WeatherHoursLeft -= 1) <= 0) RollWeather();
}
FString FDSState::Weighted(const FJson& T)
{
	if (!T || !T->Values.Num()) return FString();
	double Total = 0; for (const auto& P : T->Values) Total += P.Value->AsNumber();
	double R = Rand.FRand() * Total; FString Last;
	for (const auto& P : T->Values) { Last = FString(*P.Key); if ((R -= P.Value->AsNumber()) <= 0) break; }
	return Last;
}
void FDSState::RollWeather() { Weather = Weighted(Obj(Season(), TEXT("weather"))); if (Weather.IsEmpty()) Weather = TEXT("clear"); WeatherHoursLeft = Rand.FRandRange(3, 9); }

// ---------------------------------------------------------------- buildings
FJson FDSState::LevelDef(const FString& Id, int32 L) const { const auto A = Objs(Entry(TEXT("buildings"), Id), TEXT("levels")); return A.IsValidIndex(L) ? A[L] : nullptr; }
int32 FDSState::Level(const FString& Id) const { const auto* B = Buildings.Find(Id); return B ? B->Level : 0; }
double FDSState::Bonus(const TCHAR* K) const { double T = 0; for (const auto& P : Buildings) T += Num(Obj(LevelDef(P.Key, P.Value.Level), TEXT("bonus")), K); return T; }
double FDSState::BuildSpeed() const
{
	double S = 1;
	for (const auto& P : Roster) if (P.Value.bAlive && P.Value.Job == TEXT("build") && P.Key != Player) S += 0.5 * WorkRate(P.Key, TEXT("build"));
	return S;
}
static TArray<FJson> Conditions(const FJson& Def)
{
	TArray<FJson> C = Objs(Def, TEXT("unlock"));
	if (FJson One = Obj(Def, TEXT("unlock"))) C.Add(One);
	return C;
}
bool FDSState::Unlock(const FString& Id) const
{
	const FJson Def = Entry(TEXT("buildings"), Id); const auto* B = Buildings.Find(Id);
	if (!Def || !B) return false;
	if (B->Level > Num(Def, TEXT("start_level")) || B->Target > B->Level) return true;
	for (const FJson& C : Conditions(Def))
	{
		if (Has(C, TEXT("building")) && Level(Str(C, TEXT("building"))) < Num(C, TEXT("level"), 1)) return false;
		const FString Q = Str(C, TEXT("quest"));
		if (!Q.IsEmpty() && Entry(TEXT("quests"), Q)) { const auto* S = Quests.Find(Q); if (!S || !S->bDone) return false; }
	}
	return true;
}
FString FDSState::UnlockText(const FString& Id) const
{
	TArray<FString> Parts;
	for (const FJson& C : Conditions(Entry(TEXT("buildings"), Id)))
	{
		const FString B = Str(C, TEXT("building")), Q = Str(C, TEXT("quest"));
		if (!B.IsEmpty()) Parts.Add(FString::Printf(TEXT("%s the %s"), Level(B) < 1 ? TEXT("Build") : TEXT("Upgrade to"), *Str(LevelDef(B, int32(Num(C, TEXT("level"), 1))), TEXT("name"), B)));
		if (!Q.IsEmpty()) Parts.Add(FString::Printf(TEXT("Finish \"%s\""), *Str(Entry(TEXT("quests"), Q), TEXT("title"), Q)));
	}
	return Parts.Num() ? FString::Join(Parts, TEXT(" and ")) : TEXT("Coming soon");
}
void FDSState::CheckUnlocks(bool bSilent)
{
	bool bNew = false;
	for (const FJson& B : List(TEXT("buildings")))
	{
		const FString Id = Str(B, TEXT("id"));
		if (Unlocked.Contains(Id) || !Unlock(Id)) continue;
		Unlocked.Add(Id); bNew = true;
		if (!bSilent) Notify.Broadcast(FString::Printf(TEXT("New building: %s. Plan it at the planning table."), *Str(B, TEXT("name"), Id)), TEXT("quest"));
	}
	if (bNew && !bSilent) OnBuildings.Broadcast();
}
bool FDSState::StartBuild(const FString& Id)
{
	FDSBuilding* B = Buildings.Find(Id);
	if (!B || B->Target > B->Level) return false;
	if (!Unlock(Id)) { Notify.Broadcast(TEXT("That can't be built yet."), TEXT("warn")); return false; }
	const FJson Def = LevelDef(Id, B->Level + 1);
	if (!Def) return false;
	const FDSItems Cost = Counts(Def, TEXT("cost"));
	if (!CanAfford(Cost)) { Notify.Broadcast(TEXT("Not enough materials."), TEXT("warn")); return false; }
	for (const auto& P : Cost) Remove(P.Key, P.Value);
	B->Target = B->Level + 1; B->Hours = Num(Def, TEXT("hours"), 1); B->Progress = 0;
	Notify.Broadcast(FString::Printf(TEXT("Construction started: %s (%d h)"), *Str(Def, TEXT("name"), Id), int32(B->Hours)), TEXT("build"));
	OnBuildings.Broadcast();
	return true;
}

// ---------------------------------------------------------------- wall
void FDSState::RestoreWall() { WallDamage.Init(0, Wall.Sections.Num()); OnWall.Broadcast(); }
double FDSState::WallHp() const { const double M = MaxWallHp(); double S = 0; for (double D : WallDamage) S += D; return WallDamage.Num() ? M * (1 - S / WallDamage.Num()) : M; }
bool FDSState::Broken(int32 I) const { return MaxWallHp() > 0 && WallDamage.IsValidIndex(I) && WallDamage[I] >= 1; }
int32 FDSState::WallWood(int32 I) const { return WallDamage.IsValidIndex(I) ? FMath::Max(0, FMath::CeilToInt(WallDamage[I] * (3 + FMath::Max(1, Level(TEXT("palisade")))) - 0.01)) : 0; }
void FDSState::DamageWall(int32 I, double Amount, bool bCanBreach)
{
	if (MaxWallHp() <= 0 || !WallDamage.IsValidIndex(I) || Amount <= 0) return;
	const double Was = WallDamage[I], Now = FMath::Clamp(Was + Amount, 0.0, bCanBreach ? 1.0 : FMath::Max(Was, 0.9));
	if (Now <= Was) return;
	WallDamage[I] = Now;
	if (Now >= 1) Notify.Broadcast(FString::Printf(TEXT("The dead broke through the wall on %s!"), *Wall.SectionName(I)), TEXT("danger"));
	else if (!Flags.Contains(TEXT("wall_repair_hint")))
	{
		Flags.Add(TEXT("wall_repair_hint"));
		Notify.Broadcast(FString::Printf(TEXT("The wall is damaged on %s. Walk up to it and repair it with wood."), *Wall.SectionName(I)), TEXT("build"));
	}
	OnWall.Broadcast();
}
int32 FDSState::RepairWall(int32 I, int32 Carried)
{
	const int32 Need = WallWood(I);
	if (Carried > Need) { Add(TEXT("wood"), Carried - Need); Carried = Need; }
	if (Need <= 0) return 0;
	const int32 Used = Carried + (Need > Carried ? Remove(TEXT("wood"), Need - Carried) : 0);
	if (Used <= 0) { Notify.Broadcast(TEXT("No wood. Carry some, or keep some in the stash."), TEXT("warn")); return 0; }
	WallDamage[I] = Used >= Need ? 0 : FMath::Max(0.0, WallDamage[I] - Used / (3.0 + FMath::Max(1, Level(TEXT("palisade")))));
	Notify.Broadcast(FString::Printf(TEXT("Wall %srepaired (%d wood)."), Used >= Need ? TEXT("") : TEXT("partly "), Used), TEXT("build"));
	OnWall.Broadcast();
	return Used;
}
bool FDSState::GateClosed(bool bFighting) const { return bFighting || (GateManual >= 0 ? GateManual == 0 : IsNight()); }

// ---------------------------------------------------------------- stores
FDSStack FDSState::Fresh(const FString& Id, int32 N) const { FDSStack S; S.Id = Id; S.Count = N; if (const FJson D = Item(Id); Has(D, TEXT("spoil_days"))) S.Expires = Day + int32(Num(D, TEXT("spoil_days"))); return S; }
int32 FDSState::Count(const FString& Id) const { return Stash.Count(Id); }
TArray<FString> FDSState::StashItems() const { TArray<FString> K; for (const FDSStack& S : Stash.All) K.AddUnique(S.Id); K.Sort(); return K; }
int32 FDSState::CountTag(const FString& Tag) const { int32 N = 0; for (const FDSStack& S : Stash.All) if (Strs(Item(S.Id), TEXT("tags")).Contains(Tag)) N += S.Count; return N; }
int32 FDSState::CountCategory(const FString& C) const { int32 N = 0; for (const FDSStack& S : Stash.All) if (Str(Item(S.Id), TEXT("category")) == C) N += S.Count; return N; }
void FDSState::Add(const FString& Id, int32 N) { if (N <= 0) return; Stash.Add(Fresh(Id, N)); CheckStashQuests(); }
void FDSState::Add(const FDSStore& S) { Stash.Add(S); CheckStashQuests(); }
int32 FDSState::Remove(const FString& Id, int32 N) { return Stash.Take(Id, N).Total(); }
bool FDSState::CanAfford(const FDSItems& C) const { for (const auto& P : C) if (Count(P.Key) < P.Value) return false; return true; }
void FDSState::Deposit(const FDSStore& P) { Add(P); if (const int32 N = P.Total(); N > 1) Notify.Broadcast(FString::Printf(TEXT("Stored %d items in the homestead stash."), N), TEXT("loot")); }
int32 FDSState::Give(const FString& Sid, FDSStore& From, int32 I, int32 N)
{
	if (!Roster.Contains(Sid) || !From.All.IsValidIndex(I) || N <= 0) return 0;
	FDSStack S = From.All[I]; S.Count = FMath::Min(N, S.Count); const int32 Got = AddToPack(Sid, S); if (Got > 0) From.TakeAt(I, Got); return Got;
}
bool FDSState::TakeFromStash(const FString& Sid, const FString& Id, int32 N)
{
	N = FMath::Min(N, FMath::Min(Count(Id), Room(Sid, Id))); if (N <= 0 || !Roster.Contains(Sid)) return false;
	const FDSStore Out = Stash.Take(Id, N); for (const FDSStack& S : Out.All) if (const int32 Got = AddToPack(Sid, S); Got < S.Count) { FDSStack Rest = S; Rest.Count -= Got; Stash.Add(Rest); }
	return true;
}
double FDSState::Eaten(const TCHAR* Cat) const { const bool bFood = FCString::Strcmp(Cat, TEXT("food")) == 0; double M = Num(Season(), bFood ? TEXT("hunger_mult") : TEXT("thirst_mult"), 1); if (bFood && CountJob(TEXT("cook"))) M *= 0.8; return HomeFolk().Num() * M; }
double FDSState::Burnt() const { return HomeFolk().Num() * Num(Season(), TEXT("firewood_per_survivor"), 0.5) / FMath::Max(1.0, Bonus(TEXT("warmth")) * 0.5); }
double FDSState::Grown() const
{
	double M = Num(Season(), TEXT("garden_mult"), 1); if (M <= 0) M = Bonus(TEXT("winter_growing"));
	for (const auto& P : Roster) if (P.Value.bAlive && P.Value.Job == TEXT("farm") && P.Key != Player) M *= 1 + 0.4 * WorkRate(P.Key, TEXT("farm")); return Bonus(TEXT("food_per_day")) * M;
}
TMap<FString, FDSFlow> FDSState::Flows() const
{
	TMap<FString, FDSFlow> F; auto In = [&](const FString& K, double N) { const FString C = Str(Item(K), TEXT("category")); F.FindOrAdd(C == TEXT("food") || C == TEXT("drink") ? C : K).In += N; };
	for (const TCHAR* K : { TEXT("food"), TEXT("drink") }) { F.Add(K).Have = CountCategory(K); F[K].Use = Eaten(K); } for (const TCHAR* K : { TEXT("firewood"), TEXT("wood"), TEXT("parts") }) F.Add(K).Have = Count(K); F[TEXT("firewood")].Use = Burnt();
	In(TEXT("well_water"), Bonus(TEXT("water_per_day"))); In(TEXT("fresh_produce"), Grown()); In(TEXT("firewood"), Bonus(TEXT("firewood_per_day"))); In(TEXT("wood"), Bonus(TEXT("wood_per_day"))); In(TEXT("parts"), Bonus(TEXT("parts_per_day")));
	for (const auto& P : Roster) if (P.Value.bAlive && P.Key != Player && P.Value.Job != TEXT("farm")) for (const auto& Y : Yield(P.Key, P.Value.Job)) In(Y.Key, Y.Value);
	for (const FJson& A : List(TEXT("areas"))) if (const auto* X = Areas.Find(Str(A, TEXT("id"))); X && X->bReclaimed && Str(A, TEXT("kind")) == TEXT("district")) for (const auto& Y : Counts(A, TEXT("yields"))) In(Y.Key, Y.Value);
	return F;
}
TArray<FDSRecipe> FDSState::Recipes() const
{
	TArray<FDSRecipe> R = { { TEXT("bandage"), {{TEXT("cloth"), 2}}, 2, 0 }, { TEXT("pistol_ammo"), {{TEXT("scrap"), 2}, {TEXT("parts"), 1}}, 8, 1 }, { TEXT("shells"), {{TEXT("scrap"), 2}, {TEXT("parts"), 1}}, 4, 1 },
		{ TEXT("bolts"), {{TEXT("wood"), 1}, {TEXT("scrap"), 1}}, 6, 1 }, { TEXT("rifle_ammo"), {{TEXT("scrap"), 3}, {TEXT("parts"), 2}}, 5, 2 } };
	for (const FJson& I : List(TEXT("items"))) if (const FJson C = Obj(I, TEXT("recipe"))) R.Add({ Str(I, TEXT("id")), Counts(C, TEXT("needs")), int32(Num(C, TEXT("gives"), 1)), int32(Num(C, TEXT("tier"))) });
	return R;
}
bool FDSState::Craft(const FString& Id, const FString& Sid)
{
	for (const FDSRecipe& R : Recipes())
	{
		if (R.Item != Id) continue;
		if (Bonus(TEXT("craft_tier")) < R.Tier) { Notify.Broadcast(TEXT("The workshop can't make that yet."), TEXT("warn")); return false; }
		if (!CanAfford(R.Needs)) { Notify.Broadcast(TEXT("Not enough materials."), TEXT("warn")); return false; }
		for (const auto& P : R.Needs) Remove(P.Key, P.Value);
		const FJson D = Item(Id); FDSSurvivor* S = Roster.Find(Sid); int32 Left = R.Gives;
		if (S && ((Has(D, TEXT("capacity")) && Num(D, TEXT("capacity")) > Num(Item(S->Backpack), TEXT("capacity"))) || (Has(D, TEXT("insulation")) && Num(D, TEXT("insulation")) > Num(Item(S->Coat), TEXT("insulation"))))) { S->Pack.Add(Fresh(Id, 1)); Wear(Sid, Id); --Left; }
		Add(Id, Left); Notify.Broadcast(FString::Printf(TEXT("Made %d x %s%s"), R.Gives, *ItemName(Id), Left ? TEXT(", in the stash") : TEXT(", and put it on")), TEXT("build")); return true;
	}
	return false;
}

// ---------------------------------------------------------------- people
void FDSState::AddSurvivor(const FString& Id)
{
	const FJson D = Sv(Id); if (!D || Roster.Contains(Id)) return;
	FDSSurvivor S; S.Hp = Num(D, TEXT("health"), 100); for (const FString& W : Strs(D, TEXT("weapons"))) if (S.Weapons.Num() < 3 && Weapon(W)) { FDSStack G; G.Id = W; G.Rounds = int32(Num(Weapon(W), TEXT("mag"))); S.Weapons.Add(G); }
	Roster.Add(Id, S);
}
TArray<FString> FDSState::Living() const { TArray<FString> O; for (const auto& P : Roster) if (P.Value.bAlive) O.Add(P.Key); return O; }
bool FDSState::AtHome(const FString& Sid) const { const auto* S = Roster.Find(Sid); return S && S->bAlive && S->Away <= 0 && (CurrentArea == TEXT("homestead") || (Sid != Player && !Followers().Contains(Sid))); }
TArray<FString> FDSState::HomeFolk() const { return Living().FilterByPredicate([this](const FString& I) { return AtHome(I); }); }
int32 FDSState::CountJob(const FString& J) const { int32 N = 0; for (const auto& P : Roster) N += P.Value.bAlive && P.Value.Job == J && P.Key != Player; return N; }
TArray<FString> FDSState::Followers() const { TArray<FString> O; for (const auto& P : Roster) if (O.Num() < MaxFollowers && P.Value.bAlive && P.Value.Job == TEXT("expedition") && P.Key != Player) O.Add(P.Key); return O; }
int32 FDSState::Slots(const FString& J) const { const FJson D = JobDef(J); if (!Has(D, TEXT("slots"))) return -1; return int32(Num(D, TEXT("slots")) + Num(D, TEXT("slots_per_level")) * Level(Str(D, TEXT("building")))); }
FString FDSState::WhyNot(const FString& Sid, const FString& J) const
{
	const FDSSurvivor* S = Roster.Find(Sid); const FJson D = JobDef(J); if (!S || !S->bAlive || !D) return TEXT("They can't do that."); if (Sid == Player) return TEXT("That's you.");
	if (S->Away > 0 && J != S->Job) return FString::Printf(TEXT("Out scavenging. Back in about %d h."), FMath::Max(1, FMath::CeilToInt32(S->Away)));
	const FString B = Str(D, TEXT("building")); if (const int32 L = int32(Num(D, TEXT("min_level"))); !B.IsEmpty() && Level(B) < L) return FString::Printf(TEXT("Build the %s first."), *Str(Entry(TEXT("buildings"), B), TEXT("name"), B).ToLower());
	if (S->Job != J) if (const int32 N = Slots(J); N >= 0 && CountJob(J) >= N) return J == TEXT("expedition") ? FString::Printf(TEXT("Only %d can come with you."), N) : FString::Printf(TEXT("No room for more. %d of %d are at it."), CountJob(J), N);
	if (J == TEXT("build")) { bool b = false; for (const auto& P : Buildings) b |= P.Value.Target > P.Value.Level; if (!b) return TEXT("Nothing is being built. Start something first."); }
	if (J == TEXT("farm") && Num(Season(), TEXT("garden_mult"), 1) <= 0 && Bonus(TEXT("winter_growing")) <= 0) return TEXT("Nothing grows in winter without cold frames.");
	if (J == TEXT("scavenge")) { bool b = false; for (const FJson& A : List(TEXT("areas"))) if (const auto* X = Areas.Find(Str(A, TEXT("id")))) b |= X->bVisited && Str(A, TEXT("kind")) == TEXT("district"); if (!b) return TEXT("Explore somewhere yourself first."); }
	if (S->Hp < MaxHp(Sid) * 0.3 && (J == TEXT("scavenge") || J == TEXT("guard") || J == TEXT("expedition") || J == TEXT("timber"))) return TEXT("Too badly hurt. They need rest.");
	return FString();
}
bool FDSState::SetJob(const FString& Sid, const FString& Job)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return false; if (S->Job == Job) return true;
	if (const FString Why = WhyNot(Sid, Job); !Why.IsEmpty() && Sid != Player) { Notify.Broadcast(Why, TEXT("warn")); return false; }
	S->Job = Job; return true;
}
double FDSState::WorkRate(const FString& Sid, const FString& J) const
{
	const FDSSurvivor* S = Roster.Find(Sid); const FJson D = JobDef(J); if (!S || !D) return 0; const FString Sk = Str(D, TEXT("skill")), Tr = Str(D, TEXT("trait"));
	return (Sk.IsEmpty() ? 1 : 0.7 + 0.1 * Skill(Sid, *Sk, 2)) * (Tr.IsEmpty() ? 1 : Trait(Sid, *Tr, 1)) * (S->Morale < 25 ? 0.6 : S->Morale > 75 ? 1.15 : 1) * (S->Sick > 0 ? 0.6 : 1) * (1 + Num(D, TEXT("level_boost")) * Level(Str(D, TEXT("building"))));
}
static double Shift(const FJson& D) { const double A = Num(D, TEXT("start"), 8), B = Num(D, TEXT("end"), 18); return B > A ? B - A : B - A + 24; }
TMap<FString, double> FDSState::Yield(const FString& Sid, const FString& J) const
{
	TMap<FString, double> Y; const FJson D = JobDef(J); if (!D) return Y; const double R = WorkRate(Sid, J);
	if (const FJson M = Obj(D, TEXT("makes"))) for (const auto& P : M->Values) Y.Add(FString(*P.Key), Num(M, *FString(*P.Key)) * Shift(D) * R);
	if (J == TEXT("farm")) { const auto* S = Roster.Find(Sid); const double G = Grown(), F = 1 + 0.4 * R; Y.Add(TEXT("fresh_produce"), S && S->Job == J ? G - G / F : G * (F - 1)); }
	if (J == TEXT("scavenge")) { int32 N = 0; for (const FJson& A : List(TEXT("areas"))) if (const auto* X = Areas.Find(Str(A, TEXT("id"))); X && X->bVisited && Str(A, TEXT("kind")) == TEXT("district")) { ++N; for (const auto& K : Counts(A, TEXT("yields"))) Y.FindOrAdd(K.Key) += (K.Value + 0.5) * R; } for (auto& K : Y) K.Value /= FMath::Max(1, N); }
	return Y;
}
FString FDSState::Expect(const FString& Sid, const FString& J) const
{
	TArray<FString> P; for (const auto& Y : Yield(Sid, J)) if (Y.Value >= 0.05) P.Add(FString::Printf(TEXT("%s %s"), *FString::SanitizeFloat(FMath::RoundToDouble(Y.Value * 10) / 10, 0), *ItemName(Y.Key).ToLower())); if (P.Num()) return TEXT("About ") + FString::Join(P, TEXT(", ")) + TEXT(" a day");
	if (J == TEXT("build")) return FString::Printf(TEXT("Building goes %d%% faster"), int32(50 * WorkRate(Sid, J))); if (J == TEXT("guard")) return TEXT("+9 defense"); if (J == TEXT("cook")) return TEXT("Everyone eats a fifth less"); if (J == TEXT("medic")) return FString::Printf(TEXT("+%d health a day for the hurt"), int32(12 * WorkRate(Sid, J) * Trait(Sid, TEXT("heal_mult"), 1))); if (J == TEXT("rest")) return TEXT("Heals twice as fast");
	return FString();
}
bool FDSState::OnShift(const FString& Sid) const
{
	const FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive || S->Away > 0) return false; const FJson D = JobDef(S->Job); const double A = Num(D, TEXT("start"), 8), B = Num(D, TEXT("end"), 18), H = Hour(); return B > A ? H >= A && H < B : H >= A || H < B;
}
void FDSState::Earn(const FString& Id, double N) { double& O = Owed.FindOrAdd(Id); O += N; if (const int32 W = FMath::FloorToInt(O + 1e-6); W > 0) { O -= W; Made.FindOrAdd(Id) += W; Add(Id, W); } }
void FDSState::WorkHour()
{
	const int32 H = int32(Hour());
	for (const FString& Id : Living())
	{
		FDSSurvivor& S = Roster[Id]; if (Id == Player) continue;
		if (S.Away > 0) { if ((S.Away -= 1) <= 0) ComeBack(Id); continue; }
		if (!OnShift(Id)) continue; const FJson D = JobDef(S.Job); const double R = WorkRate(Id, S.Job);
		if (const FJson M = Obj(D, TEXT("makes"))) for (const auto& P : M->Values) Earn(FString(*P.Key), Num(M, *FString(*P.Key)) * R);
		if (S.Job == TEXT("scavenge") && H <= 12)
		{
			TArray<FString> Go; for (const FJson& A : List(TEXT("areas"))) if (Str(A, TEXT("kind")) == TEXT("district") && Area(Str(A, TEXT("id"))).bVisited) Go.Add(Str(A, TEXT("id")));
			if (Go.Num() && S.Hp >= MaxHp(Id) * 0.3) { S.Trip = Go[Rand.RandRange(0, Go.Num() - 1)]; S.Away = 8; }
		}
		else if (S.Job == TEXT("craft") && Bonus(TEXT("repair")) > 0)
		{
			FDSStack* W = nullptr; for (FDSStack& X : Stash.All) if (X.Condition() < 1 && (!W || X.Condition() < W->Condition())) W = &X;
			if (W) { const int32 M = int32(Num(Weapon(W->Id), TEXT("durability"))); if ((W->Uses += FMath::Max(1, FMath::RoundToInt(M * 0.04 * R))) >= M) { W->Uses = -1; DayLog.Add(First(Id) + TEXT(" mended a ") + ItemName(W->Id).ToLower()); } }
		}
	}
}
void FDSState::ComeBack(const FString& Sid)
{
	FDSSurvivor& S = Roster[Sid]; S.Away = 0; const FJson A = Entry(TEXT("areas"), S.Trip); TArray<FString> Got; const double R = WorkRate(Sid, TEXT("scavenge"));
	auto Bring = [&](const FString& K, int32 N) { if (N > 0) { Add(K, N); Made.FindOrAdd(K) += N; Got.Add(FString::Printf(TEXT("%d %s"), N, *ItemName(K).ToLower())); } };
	for (const auto& Y : Counts(A, TEXT("yields"))) { const double N = (Y.Value + 0.5) * R; Bring(Y.Key, int32(N) + (Rand.FRand() < FMath::Frac(N))); } if (Rand.FRand() < 0.5) Bring(TEXT("canned_beans"), 1);
	FString L = FString::Printf(TEXT("%s came back from %s with %s"), *First(Sid), *Str(A, TEXT("name"), TEXT("the road")), Got.Num() ? *FString::Join(Got, TEXT(", ")) : TEXT("nothing")); S.Trip.Empty();
	if (Rand.FRand() < 0.12 * Num(A, TEXT("danger"), 1)) { S.Hp = FMath::Min(S.Hp, FMath::Max(MaxHp(Sid) * 0.2, S.Hp - 25)); L += TEXT(", and is hurt"); }
	DayLog.Add(L); Notify.Broadcast(L + TEXT("."), TEXT("loot"));
}
double FDSState::PackWeight(const FString& Sid) const { double W = 0; if (const auto* S = Roster.Find(Sid)) { W = S->Pack.Weight(); for (const FDSStack& G : S->Weapons) W += G.Weight(); } return W; }
double FDSState::Capacity(const FString& Sid) const { const auto* S = Roster.Find(Sid); return 22 + 3 * Skill(Sid, TEXT("scavenging"), 2) + (S ? Num(Item(S->Backpack), TEXT("capacity")) : 0); }
int32 FDSState::Room(const FString& Sid, const FString& Id) const { const double W = Num(Item(Id), TEXT("weight"), 0.5); return W <= 0 ? 99999 : FMath::Max(0, FMath::FloorToInt((Capacity(Sid) - PackWeight(Sid)) / W + 1e-6)); }
int32 FDSState::AddToPack(const FString& Sid, const FDSStack& What)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || What.Count <= 0 || !Item(What.Id)) return 0; int32 N = FMath::Min(What.Count, Room(Sid, What.Id)), Got = N; FDSStack One = What; if (N <= 0) return 0;
	if (What.Weapon()) for (One.Count = 1; N > 0 && S->Weapons.Num() < 3 && !S->Weapons.ContainsByPredicate([&](const FDSStack& X) { return X.Id == What.Id; }); --N) S->Weapons.Add(One);
	One.Count = N; S->Pack.Add(One); return Got;
}
bool FDSState::Equip(const FString& Sid, int32 I)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->Pack.All.IsValidIndex(I) || !S->Pack.All[I].Weapon()) return false; const FDSStack W = S->Pack.TakeAt(I, 1); S->bGearSet = true;
	if (S->Weapons.Num() < 3) { S->Equipped = S->Weapons.Add(W); return true; } const int32 At = FMath::Clamp(S->Equipped, 0, 2); S->Pack.Add(S->Weapons[At]); S->Weapons[At] = W; S->Equipped = At; return true;
}
bool FDSState::Unequip(const FString& Sid, int32 I)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->Weapons.IsValidIndex(I)) return false; S->Pack.Add(S->Weapons[I]); S->Weapons.RemoveAt(I); if (S->Equipped > I) --S->Equipped; S->Equipped = FMath::Min(S->Equipped, S->Weapons.Num() - 1); return true;
}
bool FDSState::Wear(const FString& Sid, const FString& Id)
{
	FDSSurvivor* S = Roster.Find(Sid); const FJson D = Item(Id); const bool bCoat = Has(D, TEXT("insulation")); if (!S || (!bCoat && !Has(D, TEXT("capacity"))) || !S->Pack.Take(Id, 1).Num()) return false;
	FString& On = bCoat ? S->Coat : S->Backpack; if (!On.IsEmpty()) S->Pack.Add(Fresh(On, 1)); On = Id; return true;
}
bool FDSState::TakeOff(const FString& Sid, bool bCoat) { FDSSurvivor* S = Roster.Find(Sid); if (!S) return false; FString& On = bCoat ? S->Coat : S->Backpack; if (On.IsEmpty()) return false; S->Pack.Add(Fresh(On, 1)); On.Empty(); return true; }
/** Everything they had on them. */
FDSStore FDSState::Strip(const FString& Sid)
{
	FDSStore Out; FDSSurvivor* S = Roster.Find(Sid); if (!S) return Out; Out = S->Pack; for (const FDSStack& W : S->Weapons) Out.Add(W); for (const FString* On : { &S->Backpack, &S->Coat }) if (!On->IsEmpty()) Out.Add(Fresh(*On, 1));
	S->Pack = FDSStore(); S->Weapons.Reset(); S->Backpack.Empty(); S->Coat.Empty(); S->Quick.Empty(); S->Equipped = -1; return Out;
}
int32 FDSState::RepairScrap(const FDSStack& W) const { return FMath::Max(1, FMath::CeilToInt((1 - W.Condition()) * 4)); }
FString FDSState::WhyNotRepair(const FDSStack& W) const { if (W.Condition() >= 1) return TEXT("Good as new."); if (Bonus(TEXT("repair")) <= 0) return TEXT("Needs a workshop."); if (Count(TEXT("scrap")) < RepairScrap(W)) return FString::Printf(TEXT("Needs %d metal."), RepairScrap(W)); return FString(); }
bool FDSState::Repair(FDSStack& W) { if (const FString Why = WhyNotRepair(W); !Why.IsEmpty()) { Notify.Broadcast(Why, TEXT("warn")); return false; } Remove(TEXT("scrap"), RepairScrap(W)); W.Uses = -1; return true; }
bool FDSState::Usable(const FString& Id) { const FJson D = Item(Id); const FString C = Str(D, TEXT("category")); return C == TEXT("food") || C == TEXT("drink") || C == TEXT("medical") || Has(D, TEXT("morale")); }
FString FDSState::Effects(const FString& Id)
{
	const FJson D = Item(Id); TArray<FString> P; auto N = [&](const TCHAR* K, const TCHAR* T, double Sign = 1) { if (const int32 V = int32(Num(D, K) * Sign)) P.Add(FString::Printf(TEXT("%+d %s"), V, T)); };
	N(TEXT("hunger"), TEXT("food")); N(TEXT("thirst"), TEXT("water")); N(TEXT("health"), TEXT("health")); N(TEXT("warmth"), TEXT("warmth")); N(TEXT("fatigue"), TEXT("rest"), -1); N(TEXT("morale"), TEXT("morale")); for (const FString& S : Strs(D, TEXT("stops"))) P.Add(TEXT("stops ") + S);
	if (Has(D, TEXT("sickness"))) P.Add(TEXT("may cause a fever")); if (Has(D, TEXT("capacity"))) P.Add(TEXT("carry ") + WeightText(Num(D, TEXT("capacity"))) + TEXT(" more")); if (Has(D, TEXT("insulation"))) P.Add(FString::Printf(TEXT("%d%% less cold"), int32(Num(D, TEXT("insulation")) * 100))); return FString::Join(P, TEXT(", "));
}
FString FDSState::WhyNotUse(const FString& Sid, const FString& Id) const
{
	const FDSSurvivor* S = Roster.Find(Sid); const FJson D = Item(Id); if (!S || !Usable(Id)) return TEXT("Not something you can use.");
	const TArray<FString> St = Strs(D, TEXT("stops")); if ((St.Contains(TEXT("bleeding")) && S->Bleed > 0) || (St.Contains(TEXT("sickness")) && S->Sick > 0)) return FString();
	auto Helps = [&](const TCHAR* K, double Now, double Max) { return Num(D, K) > 0 && Now < Max - 1; };
	if (Helps(TEXT("hunger"), S->Hunger, 100) || Helps(TEXT("thirst"), S->Thirst, 100) || Helps(TEXT("health"), S->Hp, MaxHp(Sid)) || Helps(TEXT("warmth"), S->Warmth, 100) || Helps(TEXT("morale"), S->Morale, 100)) return FString();
	const FString C = Str(D, TEXT("category")); return C == TEXT("food") ? TEXT("Not hungry.") : C == TEXT("drink") ? TEXT("Not thirsty.") : C == TEXT("medical") ? TEXT("Not hurt.") : TEXT("No need for that now.");
}
void FDSState::Consume(const FString& Sid, const FString& Id)
{
	FDSSurvivor* S = Roster.Find(Sid); const FJson D = Item(Id); if (!S || !D) return;
	S->Hunger = Clamp100(S->Hunger + Num(D, TEXT("hunger"))); S->Thirst = Clamp100(S->Thirst + Num(D, TEXT("thirst"))); S->Fatigue = Clamp100(S->Fatigue + Num(D, TEXT("fatigue")));
	S->Warmth = Clamp100(S->Warmth + Num(D, TEXT("warmth"))); S->Morale = Clamp100(S->Morale + Num(D, TEXT("morale"))); const double Hp = Num(D, TEXT("health")); S->Hp = FMath::Clamp(S->Hp + (Hp > 0 ? Hp * (1 + 0.06 * Skill(Sid, TEXT("medicine"), 0)) : Hp), 1.0, MaxHp(Sid));
	for (const FString& T : Strs(D, TEXT("stops"))) { if (T == TEXT("bleeding")) S->Bleed = 0; if (T == TEXT("sickness")) S->Sick = 0; } if (Rand.FRand() < Num(D, TEXT("sickness"))) S->Sick = FMath::Max(S->Sick, 24.0);
}
bool FDSState::UseItem(const FString& Sid, const FString& Id)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || S->Pack.Count(Id) <= 0) return false; if (Has(Item(Id), TEXT("capacity")) || Has(Item(Id), TEXT("insulation"))) return Wear(Sid, Id);
	if (const FString Why = WhyNotUse(Sid, Id); !Why.IsEmpty()) { if (Sid == Player) Notify.Broadcast(Why, TEXT("info")); return false; } S->Pack.Take(Id, 1); Consume(Sid, Id); return true;
}
/** The smallest thing that does the job, or the biggest there is. */
bool FDSState::ConsumeBest(const FString& Sid, const FString& Need)
{
	const FDSSurvivor* S = Roster.Find(Sid); if (!S) return false; const bool bHp = Need == TEXT("health"); const FString Cat = bHp ? TEXT("medical") : Need == TEXT("hunger") ? TEXT("food") : TEXT("drink"); const double Lack = bHp ? MaxHp(Sid) - S->Hp : 100 - (Need == TEXT("hunger") ? S->Hunger : S->Thirst);
	FString Best; double V = 0; for (const FDSStack& P : S->Pack.All) { const FJson D = Item(P.Id); if (Str(D, TEXT("category")) != Cat || Has(D, TEXT("sickness")) || !WhyNotUse(Sid, P.Id).IsEmpty()) continue; double X = Num(D, *Need); if (bHp && S->Bleed > 0) { if (!Strs(D, TEXT("stops")).Contains(TEXT("bleeding"))) continue; X = FMath::Max(X, 1.0); } if (X <= 0) continue; if (Best.IsEmpty() || (V >= Lack ? X >= Lack && X < V : X > V)) { V = X; Best = P.Id; } }
	return !Best.IsEmpty() && UseItem(Sid, Best);
}
FString FDSState::HeldWeapon(const FString& Sid) const
{
	const FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->Weapons.Num()) return TEXT("fists");
	if (S->bGearSet || Sid == Player) return S->Weapons.IsValidIndex(S->Equipped) ? S->Weapons[S->Equipped].Id : FString(TEXT("fists"));
	FString Best = S->Weapons[0].Id; double A = -1; for (const FDSStack& W : S->Weapons) if (const double X = Num(Obj(Sv(Sid), TEXT("affinity")), *Str(Weapon(W.Id), TEXT("class")), 1); X > A) { A = X; Best = W.Id; } return Best;
}
FDSStack* FDSState::Held(const FString& Sid) { const FString Id = HeldWeapon(Sid); FDSSurvivor* S = Roster.Find(Sid); if (!S) return nullptr; if (S->Weapons.IsValidIndex(S->Equipped) && S->Weapons[S->Equipped].Id == Id) return &S->Weapons[S->Equipped]; return S->Weapons.FindByPredicate([&](const FDSStack& W) { return W.Id == Id; }); }
double FDSState::Vigor(const FString& Sid) const { const FDSSurvivor* S = Roster.Find(Sid); if (!S) return 1; return FMath::Max(0.4, 1 - (S->Hunger < 25 ? 0.2 : 0) - (S->Thirst < 25 ? 0.25 : 0) - (S->Fatigue > 80 ? 0.25 : 0) - (S->Warmth < 25 ? 0.15 : 0) - (S->Sick > 0 ? 0.2 : 0)); }
TArray<FString> FDSState::Ails(const FString& Sid) const
{
	TArray<FString> A; const FDSSurvivor* S = Roster.Find(Sid); if (!S) return A; if (S->Bleed > 0) A.Add(TEXT("Bleeding")); if (S->Sick > 0) A.Add(TEXT("Fever")); if (S->Hunger <= 0) A.Add(TEXT("Starving")); else if (S->Hunger < 25) A.Add(TEXT("Hungry")); if (S->Thirst <= 0) A.Add(TEXT("Parched")); else if (S->Thirst < 25) A.Add(TEXT("Thirsty"));
	if (S->Fatigue > 80) A.Add(TEXT("Exhausted")); if (S->Warmth <= 0) A.Add(TEXT("Freezing")); else if (S->Warmth < 25) A.Add(TEXT("Cold")); if (S->Morale < 25) A.Add(TEXT("Hopeless")); return A;
}
void FDSState::TickNeeds(const FString& Sid, double H, bool bFire)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return;
	const FJson Sea = Season();
	S->Hunger = Clamp100(S->Hunger - H * 2.2 * Num(Sea, TEXT("hunger_mult"), 1) * Trait(Sid, TEXT("hunger_rate"), 1));
	S->Thirst = Clamp100(S->Thirst - H * 3.0 * Num(Sea, TEXT("thirst_mult"), 1)); S->Fatigue = Clamp100(S->Fatigue + H * 2.4 * Num(Sea, TEXT("fatigue_mult"), 1));
	double Cold = Num(Sea, TEXT("cold_per_hour")) * (IsNight() ? 1.6 : 1) * (Weather == TEXT("blizzard") ? 2.2 : Weather == TEXT("snow") || Weather == TEXT("rain") ? 1.3 : 1) * (1 - FMath::Clamp(Num(Item(S->Coat), TEXT("insulation")), 0.0, 0.95));
	S->Warmth = Clamp100(S->Warmth + (bFire ? H * 40 : -H * Cold + (Cold <= 0.5 ? H * 3 : 0)));
	const double Hurt = H * ((S->Hunger <= 0 ? 3 : 0) + (S->Thirst <= 0 ? 5 : 0) + (S->Warmth <= 0 ? 6 : 0) + (S->Fatigue >= 100 ? 1 : 0)) + FMath::Min(H, S->Bleed) * 10;
	const bool bSick = S->Sick > 0; S->Bleed = FMath::Max(0.0, S->Bleed - H); S->Sick = FMath::Max(0.0, S->Sick - H);
	if (Hurt > 0) { S->Hp -= Hurt; return; } if (bSick) { if (S->Hp > MaxHp(Sid) * 0.3) S->Hp -= H; return; }
	const double Fed = FMath::Min(S->Hunger, S->Thirst), Max = MaxHp(Sid);
	if (S->Hp < Max && Fed > 30)
	{
		const double Heal = FMath::Min(Max - S->Hp, (Fed < 60 ? 1.0 : FMath::Lerp(3.0, 16.0, (Fed - 60) / 40)) * H);
		S->Hp += Heal; if (Fed >= 60) { S->Hunger = FMath::Max(0.0, S->Hunger - Heal * 0.12); S->Thirst = FMath::Max(0.0, S->Thirst - Heal * 0.05); }
	}
}
void FDSState::Rest(const FString& Sid, double H)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return; const double Fed = FMath::Min(S->Hunger, S->Thirst); S->Fatigue = FMath::Max(0.0, S->Fatigue - H * 12); S->Hunger = FMath::Max(0.0, S->Hunger - H * 1.2); S->Thirst = FMath::Max(0.0, S->Thirst - H * 1.6); S->Warmth = 100;
	if (S->Bleed > 0) { S->Hp = FMath::Max(5.0, S->Hp - FMath::Min(H, S->Bleed) * 10); S->Bleed = 0; } else if (Fed > 15) S->Hp = FMath::Min(MaxHp(Sid), S->Hp + H * (S->Sick > 0 ? 1.5 : 5)); S->Sick = FMath::Max(0.0, S->Sick - H * 1.5);
}
void FDSState::Died(const FString& Sid)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return;
	S->bAlive = false; S->Hp = 0; S->Job = TEXT("dead"); S->Away = 0; ++Deaths; for (auto& P : Roster) if (P.Value.bAlive) P.Value.Morale = Clamp100(P.Value.Morale - 15);
	Notify.Broadcast(FString::Printf(TEXT("%s has fallen."), *FullName(Sid)), TEXT("danger"));
}
void FDSState::Rescue(const FString& Sid, const FString& A)
{
	if (Roster.Contains(Sid)) return;
	const bool bJoins = Followers().Num() < MaxFollowers && A != TEXT("homestead");
	AddSurvivor(Sid); if (FDSSurvivor* S = Roster.Find(Sid)) S->Job = bJoins ? TEXT("expedition") : TEXT("idle");
	Area(A).Rescued.AddUnique(Sid);
	Notify.Broadcast(FullName(Sid) + (bJoins ? TEXT(" joins your party and follows you.") : TEXT(" heads home to the homestead.")), TEXT("rescue"));
	if (Living().Num() > Beds()) Notify.Broadcast(TEXT("There aren't enough beds. Morale will suffer."), TEXT("warn"));
	Event(TEXT("recruit"), Sid);
}

// ---------------------------------------------------------------- places and tasks
void FDSState::Visit(const FString& Id) { CurrentArea = Id; if (!Area(Id).bVisited) { Area(Id).bVisited = true; Flags.Add(Id + TEXT("_visited")); Event(TEXT("visit"), Id); } }
bool FDSState::Looted(const FString& A, const FString& C, int32 Days) { const int32* D = Area(A).Looted.Find(C); return D && (Days <= 0 || Day - *D < Days); }
FDSStore FDSState::RollLoot(const FString& Table)
{
	FDSStore Out; const FJson T = Entry(TEXT("loot_tables"), Table);
	if (!T || Rand.FRand() < Num(T, TEXT("empty_chance"))) return Out;
	const auto E = Objs(T, TEXT("entries")); const auto R = Nums(T, TEXT("rolls"));
	double Total = 0; for (const FJson& X : E) Total += Num(X, TEXT("weight"), 1);
	for (int32 I = Rand.RandRange(R.Num() ? int32(R[0]) : 1, R.Num() > 1 ? int32(R[1]) : 2); I > 0; --I)
	{
		double P = Rand.FRand() * Total;
		for (const FJson& X : E) if ((P -= Num(X, TEXT("weight"), 1)) <= 0)
		{
			const int32 Min = int32(Num(X, TEXT("min"), 1)); FDSStack S = Fresh(Str(X, TEXT("item")), Rand.RandRange(Min, int32(Num(X, TEXT("max"), Min)))); const FJson W = Weapon(S.Id);
			if (const double D = Num(W, TEXT("durability"), -1); D > 0) S.Uses = FMath::Max(1, int32(D * Rand.FRandRange(0.35, 0.9))); if (Has(W, TEXT("ammo"))) S.Rounds = Rand.RandRange(0, int32(Num(W, TEXT("mag"), 1))); Out.Add(S); break;      // found, not new
		}
	}
	return Out;
}
bool FDSState::AreaUnlocked(const FJson& A) const { const FString R = Str(A, TEXT("requires")); return R.IsEmpty() || Flags.Contains(R); }
bool FDSState::NestsActive(const FString& A)
{
	if (Area(A).bReclaimed) return true;
	for (const auto& P : Quests) for (const FJson& O : Objs(Entry(TEXT("quests"), P.Key), TEXT("objectives"))) if (Str(O, TEXT("type")) == TEXT("reclaim") && Str(O, TEXT("area")) == A) return true;
	return false;
}
void FDSState::DestroyNest(const FString& A, const FString& Nest)
{
	FDSArea& S = Area(A); if (S.Nests.Contains(Nest)) return;
	S.Nests.Add(Nest); int32 Total = 0;
	for (const FJson& I : Objs(Entry(TEXT("areas"), A), TEXT("interactables"))) Total += Str(I, TEXT("type")) == TEXT("nest");
	if (S.Nests.Num() < Total || S.bReclaimed) { Notify.Broadcast(TEXT("The nest burns."), TEXT("rescue")); return; }
	S.bReclaimed = true;
	Notify.Broadcast(FString::Printf(TEXT("%s has been reclaimed! It will now supply the homestead each dawn."), *Str(Entry(TEXT("areas"), A), TEXT("name"), A)), TEXT("victory"));
	Event(TEXT("reclaim"), A);
}
void FDSState::StartQuest(const FString& Id, bool bSilent)
{
	const FJson Q = Entry(TEXT("quests"), Id); if (!Q || Quests.Contains(Id)) return;
	FDSQuest N; const auto Obs = Objs(Q, TEXT("objectives")); N.Progress.Init(0, Obs.Num());
	for (int32 I = 0; I < Obs.Num(); ++I)       // things already done count
	{
		const FString T = Str(Obs[I], TEXT("type")), A = Str(Obs[I], TEXT("area"));
		if ((T == TEXT("build") && Level(Str(Obs[I], TEXT("building"))) >= Num(Obs[I], TEXT("level"), 1)) || (T == TEXT("recruit") && Roster.Contains(Str(Obs[I], TEXT("survivor"))))
			|| (T == TEXT("visit") && Area(A).bVisited) || (T == TEXT("reclaim") && Area(A).bReclaimed) || (T == TEXT("flag") && Flags.Contains(Str(Obs[I], TEXT("flag"))))) N.Progress[I] = 1;
	}
	Quests.Add(Id, N);
	if (!bSilent) Notify.Broadcast(FString::Printf(TEXT("New task: %s"), *Str(Q, TEXT("title"), Id)), TEXT("quest"));
	CheckStashQuests(); TryComplete(Id); OnQuests.Broadcast();
}
void FDSState::Event(const FString& Kind, const FString& Subject, int32 Value)
{
	if (Kind == TEXT("build")) CheckUnlocks(false);
	TArray<FString> Ids; Quests.GetKeys(Ids);
	for (const FString& Id : Ids)
	{
		if (Quests[Id].bDone) continue;
		const auto Obs = Objs(Entry(TEXT("quests"), Id), TEXT("objectives"));
		for (int32 I = 0; I < Obs.Num(); ++I)
		{
			const FJson& O = Obs[I]; const FString T = Str(O, TEXT("type")); int32& P = Quests[Id].Progress[I];
			auto Is = [&](const TCHAR* K, bool bAny = false) { const FString W = Str(O, K); return W == Subject || (bAny && W.IsEmpty()); };
			if (T == TEXT("build") && Kind == T && Is(TEXT("building")) && Value >= Num(O, TEXT("level"), 1)) P = 1;
			else if (T == TEXT("recruit") && Kind == T && Is(TEXT("survivor"), true)) ++P;
			else if ((T == TEXT("visit") || T == TEXT("reclaim")) && Kind == T && Is(TEXT("area"))) P = 1;
			else if (T == TEXT("kill") && Kind == T && Is(TEXT("enemy"), true)) ++P;
			else if (T == TEXT("survive_nights") && Kind == TEXT("dawn")) ++P;
			else if (T == TEXT("day_reached") && Kind == TEXT("dawn") && Day >= Num(O, TEXT("day"), 1)) P = 1;
			else if (T == TEXT("flag") && Flags.Contains(Str(O, TEXT("flag")))) P = 1;
			else if (T == TEXT("reclaim_all"))
			{
				bool bAll = true; for (const FJson& A : List(TEXT("areas"))) if (Str(A, TEXT("kind")) == TEXT("district")) bAll &= Area(Str(A, TEXT("id"))).bReclaimed;
				P = bAll;
			}
		}
		TryComplete(Id);
	}
}
void FDSState::CheckStashQuests()
{
	TArray<FString> Ids; Quests.GetKeys(Ids);
	for (const FString& Id : Ids)
	{
		if (Quests[Id].bDone) continue;
		const auto Obs = Objs(Entry(TEXT("quests"), Id), TEXT("objectives")); bool bStash = false;
		for (int32 I = 0; I < Obs.Num(); ++I)
		{
			const FString T = Str(Obs[I], TEXT("type")); int32& P = Quests[Id].Progress[I];
			if (T == TEXT("stash_item")) P = Count(Str(Obs[I], TEXT("item"))); else if (T == TEXT("stash_tag")) P = CountTag(Str(Obs[I], TEXT("tag")));
			else if (T == TEXT("stash_category")) P = CountCategory(Str(Obs[I], TEXT("category"))); else continue;
			bStash = true;
		}
		if (bStash) TryComplete(Id);
	}
}
void FDSState::TryComplete(const FString& Id)
{
	const FJson Q = Entry(TEXT("quests"), Id); FDSQuest* S = Quests.Find(Id); if (!S || S->bDone) return;
	const auto Obs = Objs(Q, TEXT("objectives"));
	for (int32 I = 0; I < Obs.Num(); ++I) if (S->Progress[I] < Num(Obs[I], TEXT("count"), 1)) return;
	S->bDone = true;
	Notify.Broadcast(FString::Printf(TEXT("Task complete: %s"), *Str(Q, TEXT("title"), Id)), TEXT("quest"));
	const FJson R = Obj(Q, TEXT("rewards"));
	for (const FString& F : Strs(R, TEXT("flags"))) Flags.Add(F);
	for (const auto& P : Counts(R, TEXT("items"))) Add(P.Key, P.Value);
	for (const FString& P : Strs(R, TEXT("survivors"))) AddSurvivor(P);
	for (const FString& N : Strs(R, TEXT("start"))) StartQuest(N);
	if (Flag(R, TEXT("victory"))) { Flags.Add(TEXT("victory")); OnVictory.Broadcast(); }
	CheckUnlocks(false); OnQuests.Broadcast();
}

// ---------------------------------------------------------------- hordes and dawn
int32 FDSState::HordeNight() const { return Hour() >= Num(Season(), TEXT("dawn"), 6) ? Day : Day - 1; }
bool FDSState::RaidTonight() const { return HordeNight() == NextRaidDay; }
int32 FDSState::DaysUntilRaid() const { return FMath::Max(0, NextRaidDay - HordeNight()); }
void FDSState::ScheduleRaid() { NextRaidDay = Day + (Str(Season(), TEXT("id")) == TEXT("winter") ? Rand.RandRange(3, 5) : Rand.RandRange(4, 6)); RaidReason = RaidReasons[Rand.RandRange(0, 4)]; }
double FDSState::RaidThreat() const { const FJson N = Obj(Entry(TEXT("areas"), TEXT("homestead")), TEXT("night_raid")); return (Num(N, TEXT("base"), 6) + Day * Num(N, TEXT("per_day"), 1)) * Num(Season(), TEXT("night_horde_mult"), 1) * FMath::Clamp(0.5 + 0.25 * RaidsDone, 0.5, 1.0); }
double FDSState::Barricade() const { return MaxWallHp() > 0 && WallHp() > 0 ? 0 : 4 + 3 * HomeFolk().Num(); }
double FDSState::Defense() const
{
	int32 Guards = 0; for (const auto& P : Roster) Guards += P.Value.bAlive && P.Value.Job == TEXT("guard") && P.Key != Player;
	const double M = MaxWallHp();
	return Bonus(TEXT("defense")) + FMath::Min(Guards, int32(Bonus(TEXT("guard_slots")))) * 9 + HomeFolk().Num() * 1.5 + (M > 0 ? WallHp() / M * 6 : 0);
}
double FDSState::RaidPressure() const { return FMath::Clamp(RaidThreat() * 3 / FMath::Max(1.0, Defense() + Barricade()), 0.2, 2.5); }
FString FDSState::HordeText() const { const int32 N = DaysUntilRaid(); return N == 0 ? TEXT("Tonight! ") + RaidReason : N == 1 ? TEXT("Tomorrow night. ") + RaidReason : FString::Printf(TEXT("In %d days."), N); }
FString FDSState::WallWarning() const
{
	if (Level(TEXT("palisade")) > 0) return FString();
	const auto* B = Buildings.Find(TEXT("palisade")); const int32 D = DaysUntilRaid();
	if (B && B->Target > 0) return D > 1 ? TEXT("The wall is still going up.") : TEXT("The wall is still going up, and a horde is coming soon.");
	return D == 0 ? TEXT("No wall yet, and a horde is coming tonight!") : D == 1 ? TEXT("No wall yet, and a horde is coming tomorrow night!") : TEXT("No wall yet. Build one before a horde finds us.");
}
/** Soonest to rot first, and never the raw or the strong stuff. */
bool FDSState::EatOne(FDSStore& From, const FString& Cat)
{
	int32 B = -1; for (int32 I = 0; I < From.All.Num(); ++I) { const FDSStack& S = From.All[I]; const FJson D = Item(S.Id); if (Str(D, TEXT("category")) != Cat || !Flag(D, TEXT("ration"), true) || Has(D, TEXT("sickness"))) continue; if (B < 0 || (S.Expires ? S.Expires : MAX_int32) < (From.All[B].Expires ? From.All[B].Expires : MAX_int32)) B = I; }
	if (B < 0) return false; From.TakeAt(B, 1); return true;
}
int32 FDSState::Rot(FDSStore& S) const { int32 N = 0; for (int32 I = S.All.Num() - 1; I >= 0; --I) if (S.All[I].Expires && S.All[I].Expires <= Day) { N += S.All[I].Count; S.All.RemoveAt(I); } return N; }
void FDSState::ResolveRaid(int32 Defenders, TArray<FString>& Lines)
{
	const double Threat = RaidThreat() * 3, Def = Defense() + Defenders * 10 + Barricade(), Out = Def - Threat * Rand.FRandRange(0.7, 1.2);
	const int32 N = WallDamage.Num(), I0 = N ? Rand.RandRange(0, N - 1) : 0; const bool bWall = MaxWallHp() > 0 && N > 0;
	if (Barricade() > 0) Lines.Add(TEXT("With no standing wall, the survivors barricaded the farmhouse."));
	if (Out >= 0)
	{
		Lines.Add(FString::Printf(TEXT("The horde came and broke against our defenses (threat %d, defense %d)."), int32(Threat), int32(Def)));
		if (bWall) for (int32 K = 0; K < 2; ++K) DamageWall((I0 + K) % N, Rand.FRandRange(0.1, 0.3), false);
		return;
	}
	const double Dmg = -Out; bool bBroke = false;
	if (bWall) for (int32 K = 0; K < 2 + (Dmg > 8); ++K) { const int32 I = (I0 + K) % N; DamageWall(I, 0.3 + Dmg * 0.03, Dmg > 8); bBroke |= Broken(I); }
	Lines.Add(FString::Printf(TEXT("The dead pushed hard in the night (threat %d, defense %d)."), int32(Threat), int32(Def)));
	if (bBroke) Lines.Add(TEXT("They broke through the wall. Repair it before the next horde."));
	if ((Dmg > 6 && bBroke) || !bWall)
	{
		int32 Left = int32(Dmg); for (const TCHAR* I : { TEXT("canned_beans"), TEXT("fresh_produce"), TEXT("firewood"), TEXT("bottled_water") }) Left -= Remove(I, FMath::Clamp(Left, 0, 3));
		Lines.Add(TEXT("Stores were trampled and spoiled."));
	}
	if (Dmg > 12 && (bBroke || !bWall))
	{
		TArray<FString> V = HomeFolk(); V.Remove(Player); if (!V.Num()) return;
		const FString Id = V[Rand.RandRange(0, V.Num() - 1)];
		if ((Roster[Id].Hp -= 35) <= 0) { Stash.Add(Strip(Id)); Died(Id); Lines.Add(FullName(Id) + TEXT(" was dragged from the walls and killed.")); } else Lines.Add(FullName(Id) + TEXT(" was badly hurt holding the line."));
	}
}
FDSReport FDSState::DailyTick(bool bResolved, int32 Defenders)
{
	FDSReport R; TArray<FString>& L = R.Lines; const FJson S = Season();
	auto Say = [&L](const TCHAR* F, int32 N) { L.Add(FString(F).Replace(TEXT("#"), *FString::FromInt(N))); };
	if (NextRaidDay <= Day - 1) { if (!bResolved) ResolveRaid(Defenders, L); ++RaidsDone; ScheduleRaid(); }
	else L.Add(Level(TEXT("palisade")) > 0 ? TEXT("A quiet night. The wall kept the dead away.") : TEXT("A quiet night. No dead came near the farm."));
	if (NextRaidDay - Day == 0) L.Add(TEXT("A horde is coming tonight! ") + RaidReason); else if (NextRaidDay - Day == 1) L.Add(TEXT("A horde will reach us tomorrow night. ") + RaidReason);
	if (const FString W = WallWarning(); !W.IsEmpty()) L.Add(W);
	auto Grow = [&](const FString& Id, double N) { double& O = Owed.FindOrAdd(TEXT("dawn_") + Id); O += N; const int32 W = FMath::FloorToInt(O + 1e-6); O -= W; if (W > 0) Add(Id, W); return W; };
	{ TArray<FString> P; for (const auto& X : Made) P.Add(FString::Printf(TEXT("%d %s"), X.Value, *ItemName(X.Key).ToLower())); if (P.Num()) L.Add(TEXT("Everyone's work brought in ") + FString::Join(P, TEXT(", "))); L.Append(DayLog); Made.Reset(); DayLog.Reset(); }
	if (const int32 N = int32(Bonus(TEXT("water_per_day")))) { Add(TEXT("well_water"), N); Say(TEXT("Well: +# water"), N); }
	if (Bonus(TEXT("food_per_day")) > 0) { const double G = Grown(); if (G <= 0) L.Add(TEXT("Garden: nothing grows in ") + Str(S, TEXT("name")).ToLower()); else if (const int32 N = Grow(TEXT("fresh_produce"), G)) Say(TEXT("Garden: +# fresh food"), N); }
	if (const int32 N = Grow(TEXT("firewood"), Bonus(TEXT("firewood_per_day")))) Say(TEXT("Woodshed: +# firewood"), N);
	Grow(TEXT("wood"), Bonus(TEXT("wood_per_day"))); if (const int32 N = Grow(TEXT("parts"), Bonus(TEXT("parts_per_day")))) Say(TEXT("Workshop: +# parts"), N); Grow(TEXT("pistol_ammo"), Bonus(TEXT("ammo_per_day")));
	int32 Done = 0; const int32 Keep = int32(Bonus(TEXT("preserve_per_day"))), Eat = FMath::CeilToInt(Eaten(TEXT("food")));
	while (Done < Keep && Remove(TEXT("raw_meat"), 1)) { Add(TEXT("jerky"), 1); ++Done; }
	while (Done < Keep && Count(TEXT("fresh_produce")) > Eat && Remove(TEXT("fresh_produce"), 1)) { Add(TEXT("preserved_jar"), 1); ++Done; }          // today's meals stay fresh
	if (Done) Say(TEXT("Smokehouse: preserved # food"), Done);
	for (const FJson& A : List(TEXT("areas"))) if (Str(A, TEXT("kind")) == TEXT("district") && Area(Str(A, TEXT("id"))).bReclaimed) { for (const auto& Y : Counts(A, TEXT("yields"))) Add(Y.Key, Y.Value); L.Add(Str(A, TEXT("name")) + TEXT(" sends supplies")); }

	const TArray<FString> Home = HomeFolk(); const int32 People = Home.Num(), Fire = FMath::CeilToInt(Burnt() - 1e-6), Burned = Remove(TEXT("firewood"), Fire); const bool bCold = Burned < Fire;
	TSet<FString> Hungry, Dry; int32 Ate = 0, Drank = 0;
	auto Serve = [&](const TCHAR* Cat, double FDSSurvivor::* Need, TSet<FString>& Without, int32& Used)
	{
		TArray<FString> Q = Home; Q.StableSort([&](const FString& A, const FString& B) { return Roster[A].*Need < Roster[B].*Need; });          // whoever needs it most goes first
		double& O = Owed.FindOrAdd(FString(TEXT("eat_")) + Cat); const double Each = Home.Num() ? Eaten(Cat) / Home.Num() : 1; for (const FString& Id : Q) { O += Each; bool b = true; while (O >= 1 - 1e-6 && b) { b = EatOne(Stash, Cat); O -= 1; Used += b; } if (!b) Without.Add(Id); } O = FMath::Clamp(O, 0.0, 1.0);
		for (const FString& Id : Living()) if (!Home.Contains(Id) && Id != Player && Roster[Id].Away <= 0) if (!EatOne(Roster[Id].Pack, Cat) && !(Roster.Contains(Player) && EatOne(Roster[Player].Pack, Cat))) Without.Add(Id);          // on the road with you
	};
	Serve(TEXT("food"), &FDSSurvivor::Hunger, Hungry, Ate); Serve(TEXT("drink"), &FDSSurvivor::Thirst, Dry, Drank);
	L.Add(FString::Printf(TEXT("Used: %d food, %d water, %d firewood"), Ate, Drank, Burned));
	auto Names = [&](const TSet<FString>& N) { TArray<FString> P; for (const FString& Id : N) P.Add(First(Id)); return FString::Join(P, TEXT(", ")); };
	if (Hungry.Num()) L.Add(TEXT("HUNGER: no food for ") + Names(Hungry)); if (Dry.Num()) L.Add(TEXT("THIRST: no water for ") + Names(Dry)); if (bCold) L.Add(TEXT("COLD: the hearth went dark."));
	const int32 All = Living().Num(); double Morale = Bonus(TEXT("morale")) * 0.3 + 1; if (bCold) Morale -= 6; if (All > Beds()) { Morale -= 2.0 * (All - Beds()); Say(TEXT("Crowded: # without a bed"), All - Beds()); }
	double Heal = Bonus(TEXT("heal_per_day")), Floor = 0; for (const auto& P : Roster) if (P.Value.bAlive) { Floor = FMath::Max(Floor, Trait(P.Key, TEXT("morale_floor"), 0)); if (P.Value.Job == TEXT("medic") && P.Key != Player) Heal += 12 * WorkRate(P.Key, TEXT("medic")) * Trait(P.Key, TEXT("heal_mult"), 1); }
	for (const FString& Id : Living())
	{
		FDSSurvivor& P = Roster[Id]; const bool bHome = Home.Contains(Id), bNoFood = Hungry.Contains(Id), bNoWater = Dry.Contains(Id); P.Morale = FMath::Max(Floor, Clamp100(P.Morale + Morale - 12 * bNoFood - 14 * bNoWater + (P.Job == TEXT("rest") ? 6 : 0)));
		if (Id == Player) { if (bHome) { if (!bNoFood) P.Hunger = Clamp100(P.Hunger + 45); if (!bNoWater) P.Thirst = Clamp100(P.Thirst + 55); } }
		else { P.Hunger = bNoFood ? FMath::Max(0.0, P.Hunger - 35) : FMath::Max(P.Hunger, 80.0); P.Thirst = bNoWater ? FMath::Max(0.0, P.Thirst - 45) : FMath::Max(P.Thirst, 80.0); P.Fatigue = 10; P.Warmth = bCold && bHome ? 30 : 100; if (P.Hunger <= 0) P.Hp -= 20; if (P.Thirst <= 0) P.Hp -= 30; if (P.Bleed > 0) { if (P.Hp > 1) P.Hp = FMath::Max(1.0, P.Hp - 10); P.Bleed = 0; } P.Sick = FMath::Max(0.0, P.Sick - 24); }
		if (bCold && bHome && Num(S, TEXT("cold_per_hour")) > 5) { if (P.Hp > 1) P.Hp = FMath::Max(1.0, P.Hp - 10 * (1 - Num(Item(P.Coat), TEXT("insulation")))); if (Id != Player && Rand.FRand() < 0.15) { P.Sick = 48; L.Add(First(Id) + TEXT(" has a fever")); } }
		if (P.Hp <= 0 && Id != Player) { L.Add(FullName(Id) + (P.Thirst <= 0 ? TEXT(" died of thirst.") : TEXT(" starved to death."))); Stash.Add(Strip(Id)); Died(Id); continue; }
		if (bHome && !bNoFood && !bNoWater) P.Hp = FMath::Min(MaxHp(Id), P.Hp + Heal * (P.Job == TEXT("rest") ? 2 : 1) * (P.Sick > 0 ? 0.5 : 1));
	}
	const int32 Bad = Rot(Stash); for (auto& P : Roster) if (const int32 N = Rot(P.Value.Pack); N && P.Key == Player) Say(TEXT("# fresh food in your pack rotted"), N); for (auto& P : Areas) { for (auto& X : P.Value.Left) Rot(X.Value); for (auto& X : P.Value.Bags) Rot(X.Value.Items); }
	if (Bad) Say(TEXT("Spoiled: # fresh food rotted"), Bad);
	if (const int32 W = DaysUntilWinter(); W > 0 && W <= 4) L.Add(FString::Printf(TEXT("Winter in %d days. Preserved food: %d, firewood: %d"), W, CountTag(TEXT("preserved")), Count(TEXT("firewood"))));
	CheckStashQuests(); Event(TEXT("dawn"), FString(), Day);
	R.Day = Day; R.Season = Str(S, TEXT("name")); LastReport = R; Reports.Insert(R, 0); if (Reports.Num() > 7) Reports.SetNum(7); return R;
}

// ---------------------------------------------------------------- saving
static FJson New() { return MakeShared<FJsonObject>(); }
static FJson J(const FDSItems& M) { FJson O = New(); for (const auto& P : M) O->SetNumberField(P.Key, P.Value); return O; }
template <typename T> static TArray<TSharedPtr<FJsonValue>> JS(const T& L) { TArray<TSharedPtr<FJsonValue>> O; for (const FString& S : L) O.Add(MakeShared<FJsonValueString>(S)); return O; }
FJson FDSState::PersonJson(const FDSSurvivor& S)
{
	FJson B = New(); B->SetBoolField(TEXT("alive"), S.bAlive); B->SetNumberField(TEXT("hp"), S.Hp); B->SetNumberField(TEXT("hunger"), S.Hunger); B->SetNumberField(TEXT("thirst"), S.Thirst);
		B->SetNumberField(TEXT("fatigue"), S.Fatigue); B->SetNumberField(TEXT("warmth"), S.Warmth); B->SetNumberField(TEXT("morale"), S.Morale); B->SetStringField(TEXT("job"), S.Job); B->SetStringField(TEXT("backpack"), S.Backpack); B->SetStringField(TEXT("quick"), S.Quick);
		B->SetStringField(TEXT("coat"), S.Coat); B->SetNumberField(TEXT("bleed"), S.Bleed); B->SetNumberField(TEXT("sick"), S.Sick); B->SetNumberField(TEXT("away"), S.Away); B->SetStringField(TEXT("trip"), S.Trip);
		TArray<TSharedPtr<FJsonValue>> W; for (const FDSStack& G : S.Weapons) W.Add(MakeShared<FJsonValueObject>(G.Json())); B->SetNumberField(TEXT("equipped"), S.Equipped); B->SetBoolField(TEXT("gear_set"), S.bGearSet); B->SetArrayField(TEXT("weapons"), W); B->SetArrayField(TEXT("pack"), S.Pack.Json());
	return B;
}
FDSSurvivor FDSState::PersonFrom(const FJson& B)
{
	FDSSurvivor S; S.bAlive = Flag(B, TEXT("alive"), true); S.Hp = Num(B, TEXT("hp"), 100); S.Hunger = Num(B, TEXT("hunger"), 85); S.Thirst = Num(B, TEXT("thirst"), 85); S.Fatigue = Num(B, TEXT("fatigue"), 10);
		S.Warmth = Num(B, TEXT("warmth"), 100); S.Morale = Num(B, TEXT("morale"), 70); S.Job = Str(B, TEXT("job"), TEXT("idle")); S.Backpack = Str(B, TEXT("backpack")); S.Quick = Str(B, TEXT("quick")); S.Equipped = int32(Num(B, TEXT("equipped"))); S.bGearSet = Flag(B, TEXT("gear_set"));
		S.Coat = Str(B, TEXT("coat")); S.Bleed = Num(B, TEXT("bleed")); S.Sick = Num(B, TEXT("sick")); S.Away = Num(B, TEXT("away")); S.Trip = Str(B, TEXT("trip")); S.Pack = FDSStore::From(B, TEXT("pack"));
		if (!Item(S.Coat)) S.Coat.Empty(); if (!Item(S.Backpack)) S.Backpack.Empty(); if (S.Job != TEXT("dead") && !JobDef(S.Job)) S.Job = TEXT("idle");
		for (const FJson& X : Objs(B, TEXT("weapons"))) if (FDSStack G; FDSStack::From(X, G) && G.Weapon()) { G.Count = 1; S.Weapons.Add(G); }
		const FDSItems Mags = Counts(B, TEXT("mags")), Dur = Counts(B, TEXT("durability")); for (const FString& X : Strs(B, TEXT("weapons"))) if (Weapon(X)) { FDSStack G; G.Id = X; G.Rounds = FMath::Clamp(Mags.FindRef(X), 0, int32(Num(Weapon(X), TEXT("mag")))); if (Dur.Contains(X)) G.Uses = FMath::Max(1, Dur[X]); S.Weapons.Add(G); }          // saves from before 0.2.0
		while (S.Weapons.Num() > 3) S.Pack.Add(S.Weapons.Pop()); S.Equipped = FMath::Clamp(S.Equipped, -1, S.Weapons.Num() - 1); return S;
}
FString FDSState::ToJson() const
{
	FJson O = New();
	O->SetNumberField(TEXT("version"), 1); O->SetNumberField(TEXT("day"), Day); O->SetNumberField(TEXT("minute"), Minute); O->SetStringField(TEXT("weather"), Weather); O->SetNumberField(TEXT("weather_left"), WeatherHoursLeft);
	O->SetArrayField(TEXT("stash"), Stash.Json()); O->SetStringField(TEXT("current_area"), CurrentArea); O->SetStringField(TEXT("player"), Player); O->SetStringField(TEXT("tracked"), Tracked); if (bWhere) { O->SetNumberField(TEXT("at_x"), Where.X); O->SetNumberField(TEXT("at_z"), Where.Y); }
	TArray<TSharedPtr<FJsonValue>> A; FJson Ow = New(); for (const auto& P : Owed) Ow->SetNumberField(P.Key, P.Value); O->SetObjectField(TEXT("owed"), Ow); O->SetObjectField(TEXT("made"), J(Made)); O->SetArrayField(TEXT("day_log"), JS(DayLog));
	for (const FDSReport& R : Reports) { FJson B = New(); B->SetNumberField(TEXT("day"), R.Day); B->SetStringField(TEXT("season"), R.Season); B->SetArrayField(TEXT("lines"), JS(R.Lines)); A.Add(MakeShared<FJsonValueObject>(B)); } O->SetArrayField(TEXT("reports"), A);
	FJson M = New(); for (const auto& P : Buildings) { FJson B = New(); B->SetNumberField(TEXT("level"), P.Value.Level); B->SetNumberField(TEXT("target"), P.Value.Target); B->SetNumberField(TEXT("progress"), P.Value.Progress); B->SetNumberField(TEXT("hours"), P.Value.Hours); M->SetObjectField(P.Key, B); }
	O->SetObjectField(TEXT("buildings"), M); M = New();
	for (const auto& P : Roster)
	{
		const FJson B = PersonJson(P.Value);
		M->SetObjectField(P.Key, B);
	}
	O->SetObjectField(TEXT("roster"), M); M = New();
	for (const auto& P : Quests) { FJson B = New(); B->SetStringField(TEXT("state"), P.Value.bDone ? TEXT("done") : TEXT("active")); TArray<TSharedPtr<FJsonValue>> N; for (int32 V : P.Value.Progress) N.Add(MakeShared<FJsonValueNumber>(V)); B->SetArrayField(TEXT("progress"), N); M->SetObjectField(P.Key, B); }
	O->SetObjectField(TEXT("quests"), M); M = New();
	for (const auto& P : Areas)
	{
		FJson B = New(), Left = New(); B->SetBoolField(TEXT("visited"), P.Value.bVisited); B->SetBoolField(TEXT("reclaimed"), P.Value.bReclaimed); B->SetObjectField(TEXT("looted"), J(P.Value.Looted)); B->SetArrayField(TEXT("nests"), JS(P.Value.Nests));
		B->SetArrayField(TEXT("rescued"), JS(P.Value.Rescued)); B->SetArrayField(TEXT("felled"), JS(P.Value.Felled)); for (const auto& X : P.Value.Left) Left->SetArrayField(X.Key, X.Value.Json()); B->SetObjectField(TEXT("left"), Left); FJson Bg = New(); for (const auto& X : P.Value.Bags) { FJson G = New(); G->SetNumberField(TEXT("x"), X.Value.Pos.X); G->SetNumberField(TEXT("y"), X.Value.Pos.Y); G->SetArrayField(TEXT("items"), X.Value.Items.Json()); Bg->SetObjectField(X.Key, G); } B->SetObjectField(TEXT("bags"), Bg); M->SetObjectField(P.Key, B);
	}
	O->SetObjectField(TEXT("areas"), M); O->SetArrayField(TEXT("flags"), JS(Flags)); O->SetArrayField(TEXT("unlocked"), JS(Unlocked));
	O->SetNumberField(TEXT("next_raid_day"), NextRaidDay); O->SetNumberField(TEXT("raids_done"), RaidsDone); O->SetNumberField(TEXT("gate"), GateManual); O->SetStringField(TEXT("raid_reason"), RaidReason); O->SetBoolField(TEXT("raid_fought"), bRaidFought);
	O->SetNumberField(TEXT("kills"), Kills); O->SetNumberField(TEXT("nights"), Nights); O->SetNumberField(TEXT("deaths"), Deaths);
	A.Reset(); for (double D : WallDamage) A.Add(MakeShared<FJsonValueNumber>(D)); O->SetArrayField(TEXT("wall_dmg"), A);
	FString Text; FJsonSerializer::Serialize(O.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text)); return Text;
}
bool FDSState::FromJson(const FString& Text)
{
	FJson O; if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O || Num(O, TEXT("version")) != 1) return false;
	const FJson Ro = Obj(O, TEXT("roster")); const FString Who = Str(O, TEXT("player"));
	if (!Ro || !Obj(Ro, *Who)) return false;                 // refuse a damaged file before touching the running game
	Load(); Wall.Build();
	Day = FMath::Max(1, int32(Num(O, TEXT("day"), 1))); Minute = FMath::Clamp(Num(O, TEXT("minute"), 480), 0.0, 1439.99); Weather = Str(O, TEXT("weather"), TEXT("clear")); WeatherHoursLeft = Num(O, TEXT("weather_left"), 6);
	Stash = FDSStore::From(O, TEXT("stash")); CurrentArea = Str(O, TEXT("current_area"), TEXT("homestead")); Player = Who; Tracked = Str(O, TEXT("tracked")); bWhere = Has(O, TEXT("at_x")); Where = FVector2D(Num(O, TEXT("at_x")), Num(O, TEXT("at_z")));
	for (const FJson& F : Objs(O, TEXT("fresh"))) if (Item(Str(F, TEXT("item")))) { FDSStack X; X.Id = Str(F, TEXT("item")); X.Count = int32(Num(F, TEXT("count"))); X.Expires = int32(Num(F, TEXT("expires"))); Stash.Add(X); }          // saves from before 0.2.0
	Owed.Reset(); if (const FJson Ow = Obj(O, TEXT("owed"))) for (const auto& P : Ow->Values) Owed.Add(FString(*P.Key), Num(Ow, *FString(*P.Key))); Made = Counts(O, TEXT("made")); DayLog = Strs(O, TEXT("day_log")); Reports.Reset(); for (const FJson& R : Objs(O, TEXT("reports"))) Reports.Add({ int32(Num(R, TEXT("day"))), Str(R, TEXT("season")), Strs(R, TEXT("lines")) }); LastReport = Reports.Num() ? Reports[0] : FDSReport();
	Buildings.Reset(); const FJson Bs = Obj(O, TEXT("buildings"));
	for (const FJson& D : List(TEXT("buildings"))) { const FString Id = Str(D, TEXT("id")); const FJson B = Obj(Bs, *Id); const int32 L0 = int32(Num(D, TEXT("start_level"))); Buildings.Add(Id, { int32(Num(B, TEXT("level"), L0)), int32(Num(B, TEXT("target"), L0)), Num(B, TEXT("progress")), Num(B, TEXT("hours")) }); }
	Roster.Reset();
	for (const auto& P : Ro->Values)
	{
		const FString Id(*P.Key); const FDSSurvivor S = PersonFrom(Obj(Ro, *Id)); Roster.Add(Id, S);
	}
	Quests.Reset(); if (const FJson Q = Obj(O, TEXT("quests"))) for (const auto& P : Q->Values)
	{
		const FString Id(*P.Key); if (!Entry(TEXT("quests"), Id)) continue;
		const FJson B = Obj(Q, *Id); FDSQuest N; N.bDone = Str(B, TEXT("state")) == TEXT("done"); for (double V : Nums(B, TEXT("progress"))) N.Progress.Add(int32(V)); N.Progress.SetNumZeroed(Objs(Entry(TEXT("quests"), Id), TEXT("objectives")).Num()); Quests.Add(Id, N);
	}
	Areas.Reset(); if (const FJson As = Obj(O, TEXT("areas"))) for (const auto& P : As->Values)
	{
		const FString Id(*P.Key); const FJson B = Obj(As, *Id); FDSArea A; A.bVisited = Flag(B, TEXT("visited")); A.bReclaimed = Flag(B, TEXT("reclaimed")); A.Looted = Counts(B, TEXT("looted")); A.Nests = Strs(B, TEXT("nests")); A.Rescued = Strs(B, TEXT("rescued")); A.Felled.Append(Strs(B, TEXT("felled")));
		if (const FJson L = Obj(B, TEXT("left"))) for (const auto& X : L->Values) A.Left.Add(FString(*X.Key), FDSStore::From(L, *FString(*X.Key)));
		if (const FJson G = Obj(B, TEXT("bags"))) for (const auto& X : G->Values) { const FJson V = Obj(G, *FString(*X.Key)); A.Bags.Add(FString(*X.Key), { FVector2D(Num(V, TEXT("x")), Num(V, TEXT("y"))), FDSStore::From(V, TEXT("items")) }); } Areas.Add(Id, A);
	}
	Flags.Reset(); Flags.Append(Strs(O, TEXT("flags"))); Unlocked.Reset(); Unlocked.Append(Strs(O, TEXT("unlocked")));
	NextRaidDay = int32(Num(O, TEXT("next_raid_day"), Day + 3)); RaidsDone = int32(Num(O, TEXT("raids_done"))); GateManual = int32(Num(O, TEXT("gate"), -1)); RaidReason = Str(O, TEXT("raid_reason"), RaidReasons[1]); bRaidFought = Flag(O, TEXT("raid_fought"));
	Kills = int32(Num(O, TEXT("kills"))); Nights = int32(Num(O, TEXT("nights"))); Deaths = int32(Num(O, TEXT("deaths")));
	WallDamage = Nums(O, TEXT("wall_dmg")); WallDamage.SetNumZeroed(Wall.Sections.Num()); for (double& D : WallDamage) D = FMath::Clamp(D, 0.0, 1.0);
	SleepDefenders = 0; LastHour = int32(Minute / 60); bWasNight = IsNight(); bWarnedDusk = Hour() > Num(Season(), TEXT("dusk"), 19) - 1; bActive = true; CheckUnlocks(true);
	return true;
}
