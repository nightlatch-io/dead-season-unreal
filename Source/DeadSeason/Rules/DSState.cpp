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
FString FDSState::WeightText(double Kg) { return FString::Printf(TEXT("%d lb"), FMath::RoundToInt32(Kg * 2.20462)); }

void FDSState::NewGame(const FString& Survivor)
{
	Load(); Wall.Build();
	const FJson Cal = List(TEXT("calendar")).Num() ? List(TEXT("calendar"))[0] : nullptr;
	Day = 1; Minute = Num(Cal, TEXT("start_hour"), 8) * 60; Weather = TEXT("clear"); WeatherHoursLeft = 6;
	Stash = { {TEXT("canned_beans"), 6}, {TEXT("bottled_water"), 8}, {TEXT("wood"), 40}, {TEXT("cloth"), 8}, {TEXT("scrap"), 6}, {TEXT("firewood"), 10}, {TEXT("bandage"), 3}, {TEXT("seeds"), 2}, {TEXT("pistol_ammo"), 12} };
	Fresh = { FDSFresh{ TEXT("fresh_produce"), 4, 6 } };
	Buildings.Reset(); Roster.Reset(); Quests.Reset(); Areas.Reset(); Flags.Reset(); Unlocked.Reset();
	for (const FJson& B : List(TEXT("buildings"))) { FDSBuilding N; N.Level = N.Target = int32(Num(B, TEXT("start_level"))); Buildings.Add(Str(B, TEXT("id")), N); }
	for (const FJson& S : List(TEXT("survivors"))) if (Flag(S, TEXT("starting"))) AddSurvivor(Str(S, TEXT("id")));
	Kills = Nights = Deaths = 0; NextRaidDay = FirstRaidDay; RaidsDone = 0; GateManual = -1; RaidReason = RaidReasons[1]; bRaidFought = false; SleepDefenders = 0;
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
		const FDSReport R = DailyTick(bRaidFought, SleepDefenders);
		bRaidFought = false; OnDawn.Broadcast(R);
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
	for (const auto& P : Roster) if (P.Value.bAlive && P.Value.Job == TEXT("build")) S = (S + 0.35 + 0.1 * Skill(P.Key, TEXT("building"), 1)) * Trait(P.Key, TEXT("build_mult"), 1);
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
bool FDSState::GateClosed(bool bRaidOn) const { return bRaidOn || (GateManual >= 0 ? GateManual == 0 : IsNight()); }

// ---------------------------------------------------------------- stores
void FDSState::DropEmpty() { Fresh.RemoveAll([](const FDSFresh& F) { return F.Count <= 0; }); }
int32 FDSState::Count(const FString& Item) const { int32 N = Stash.FindRef(Item); for (const auto& F : Fresh) if (F.Item == Item) N += F.Count; return N; }
TArray<FString> FDSState::StashItems() const { TArray<FString> K; Stash.GetKeys(K); for (const auto& F : Fresh) K.AddUnique(F.Item); K.Sort(); return K; }
int32 FDSState::CountTag(const FString& Tag) const { int32 N = 0; for (const FString& I : StashItems()) if (Strs(Item(I), TEXT("tags")).Contains(Tag)) N += Count(I); return N; }
int32 FDSState::CountCategory(const FString& C) const { int32 N = 0; for (const FString& I : StashItems()) if (Str(Item(I), TEXT("category")) == C) N += Count(I); return N; }
void FDSState::Add(const FString& Id, int32 N)
{
	if (N <= 0) return;
	const FJson D = Item(Id);
	if (Has(D, TEXT("spoil_days"))) Fresh.Add({ Id, N, Day + int32(Num(D, TEXT("spoil_days"))) }); else Stash.FindOrAdd(Id) += N;
	CheckStashQuests();
}
int32 FDSState::Remove(const FString& Id, int32 N)
{
	int32 Got = 0;
	Fresh.StableSort([](const FDSFresh& A, const FDSFresh& B) { return A.Expires < B.Expires; });
	for (auto& F : Fresh) if (Got < N && F.Item == Id) { const int32 T = FMath::Min(F.Count, N - Got); F.Count -= T; Got += T; }
	DropEmpty();
	if (Got < N) { const int32 T = FMath::Min(Stash.FindRef(Id), N - Got); Take(Stash, Id, T); Got += T; }
	return Got;
}
bool FDSState::CanAfford(const FDSItems& C) const { for (const auto& P : C) if (Count(P.Key) < P.Value) return false; return true; }
void FDSState::Deposit(const FDSItems& P)
{
	int32 N = 0; for (const auto& I : P) if (I.Value > 0) { Add(I.Key, I.Value); N += I.Value; }
	if (N > 1) Notify.Broadcast(FString::Printf(TEXT("Stored %d items in the homestead stash."), N), TEXT("loot"));
}
bool FDSState::TakeFromStash(const FString& Sid, const FString& Id, int32 N)
{
	if (!Roster.Contains(Sid)) return false;
	N = FMath::Min(N, Count(Id));
	const double W = Num(Item(Id), TEXT("weight"), 0.5);
	if (Str(Item(Id), TEXT("category")) != TEXT("weapon") && W > 0) N = FMath::Min(N, FMath::FloorToInt((Capacity(Sid) - PackWeight(Sid)) / W + 1e-6));
	if (N <= 0) return false;
	Remove(Id, N); AddToPack(Sid, Id, N);
	return true;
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
		FDSSurvivor* S = Roster.Find(Sid);
		if (const double Cap = Num(Item(Id), TEXT("capacity")); S && Cap > Num(Item(S->Backpack), TEXT("capacity"))) { S->Pack.FindOrAdd(Id) += 1; Wear(Sid, Id); if (R.Gives > 1) Add(Id, R.Gives - 1); }
		else Add(Id, R.Gives);
		Notify.Broadcast(FString::Printf(TEXT("Crafted %d x %s"), R.Gives, *ItemName(Id)), TEXT("build"));
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- people
void FDSState::AddSurvivor(const FString& Id)
{
	const FJson D = Sv(Id); if (!D || Roster.Contains(Id)) return;
	FDSSurvivor S; S.Hp = Num(D, TEXT("health"), 100); S.Weapons = Strs(D, TEXT("weapons"));
	for (const FString& W : S.Weapons) S.Mags.Add(W, int32(Num(Weapon(W), TEXT("mag"))));
	Roster.Add(Id, S);
}
TArray<FString> FDSState::Living() const { TArray<FString> O; for (const auto& P : Roster) if (P.Value.bAlive) O.Add(P.Key); return O; }
int32 FDSState::CountJob(const FString& J) const { int32 N = 0; for (const auto& P : Roster) N += P.Value.bAlive && P.Value.Job == J && P.Key != Player; return N; }
TArray<FString> FDSState::Followers() const { TArray<FString> O; for (const auto& P : Roster) if (O.Num() < MaxFollowers && P.Value.bAlive && P.Value.Job == TEXT("expedition") && P.Key != Player) O.Add(P.Key); return O; }
void FDSState::SetJob(const FString& Sid, const FString& Job)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return;
	if (Job == TEXT("expedition") && S->Job != Job && CountJob(Job) >= MaxFollowers) { Notify.Broadcast(TEXT("Only 2 can come with you."), TEXT("warn")); return; }
	S->Job = Job;
}
double FDSState::PackWeight(const FString& Sid) const { double W = 0; if (const auto* S = Roster.Find(Sid)) for (const auto& P : S->Pack) W += Num(Item(P.Key), TEXT("weight"), 0.5) * P.Value; return W; }
double FDSState::Capacity(const FString& Sid) const { const auto* S = Roster.Find(Sid); return 22 + 3 * Skill(Sid, TEXT("scavenging"), 2) + (S ? Num(Item(S->Backpack), TEXT("capacity")) : 0); }
int32 FDSState::AddToPack(const FString& Sid, const FString& Id, int32 N)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || N <= 0) return 0;
	const FJson D = Item(Id);
	if (Str(D, TEXT("category")) == TEXT("weapon"))
	{
		if (S->Weapons.Num() < 3 && !S->Weapons.Contains(Id)) { S->Weapons.Add(Id); S->Mags.Add(Id, 0); if (N > 1) S->Pack.FindOrAdd(Id) += N - 1; }
		else S->Pack.FindOrAdd(Id) += N;
		return N;
	}
	const double W = Num(D, TEXT("weight"), 0.5);
	const int32 Fit = W <= 0 ? N : FMath::Clamp(FMath::FloorToInt((Capacity(Sid) - PackWeight(Sid)) / W + 1e-6), 0, N);
	if (Fit > 0) S->Pack.FindOrAdd(Id) += Fit;
	return Fit;
}
bool FDSState::Wear(const FString& Sid, const FString& Id)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !Has(Item(Id), TEXT("capacity")) || S->Pack.FindRef(Id) <= 0) return false;
	Take(S->Pack, Id, 1); if (!S->Backpack.IsEmpty()) S->Pack.FindOrAdd(S->Backpack) += 1;
	S->Backpack = Id; return true;
}
void FDSState::Consume(const FString& Sid, const FString& Id)
{
	FDSSurvivor* S = Roster.Find(Sid); const FJson D = Item(Id); if (!S || !D) return;
	S->Hunger = Clamp100(S->Hunger + Num(D, TEXT("hunger"))); S->Thirst = Clamp100(S->Thirst + Num(D, TEXT("thirst"))); S->Fatigue = Clamp100(S->Fatigue + Num(D, TEXT("fatigue")));
	S->Warmth = Clamp100(S->Warmth + Num(D, TEXT("warmth"))); S->Hp = FMath::Clamp(S->Hp + Num(D, TEXT("health")), 1.0, MaxHp(Sid));
}
bool FDSState::UseItem(const FString& Sid, const FString& Id)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || S->Pack.FindRef(Id) <= 0) return false;
	if (Has(Item(Id), TEXT("capacity"))) return Wear(Sid, Id);
	const FString C = Str(Item(Id), TEXT("category"));
	if (C != TEXT("food") && C != TEXT("drink") && C != TEXT("medical")) return false;
	Take(S->Pack, Id, 1); Consume(Sid, Id); return true;
}
bool FDSState::ConsumeBest(const FString& Sid, const FString& Need)
{
	const FDSSurvivor* S = Roster.Find(Sid); if (!S) return false;
	const FString Cat = Need == TEXT("health") ? TEXT("medical") : Need == TEXT("hunger") ? TEXT("food") : TEXT("drink");
	FString Best; double V = 0;
	for (const auto& P : S->Pack) if (Str(Item(P.Key), TEXT("category")) == Cat) if (const double X = Num(Item(P.Key), *Need); X > V) { V = X; Best = P.Key; }
	return !Best.IsEmpty() && UseItem(Sid, Best);
}
FString FDSState::HeldWeapon(const FString& Sid) const
{
	const FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->Weapons.Num()) return TEXT("fists");
	if (S->bGearSet || Sid == Player) return S->Weapons[FMath::Clamp(S->Equipped, 0, S->Weapons.Num() - 1)];
	FString Best = S->Weapons[0]; double A = -1;
	for (const FString& W : S->Weapons) if (const double X = Num(Obj(Sv(Sid), TEXT("affinity")), *Str(Weapon(W), TEXT("class")), 1); X > A) { A = X; Best = W; }
	return Best;
}
void FDSState::TickNeeds(const FString& Sid, double H, bool bFire)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return;
	const FJson Sea = Season();
	S->Hunger = Clamp100(S->Hunger - H * 2.2 * Num(Sea, TEXT("hunger_mult"), 1) * Trait(Sid, TEXT("hunger_rate"), 1));
	S->Thirst = Clamp100(S->Thirst - H * 3.0 * Num(Sea, TEXT("thirst_mult"), 1)); S->Fatigue = Clamp100(S->Fatigue + H * 2.4 * Num(Sea, TEXT("fatigue_mult"), 1));
	double Cold = Num(Sea, TEXT("cold_per_hour")) * (IsNight() ? 1.6 : 1) * (Weather == TEXT("blizzard") ? 2.2 : Weather == TEXT("snow") || Weather == TEXT("rain") ? 1.3 : 1);
	S->Warmth = Clamp100(S->Warmth + (bFire ? H * 40 : -H * Cold + (Cold <= 0.5 ? H * 3 : 0)));
	const double Hurt = H * ((S->Hunger <= 0 ? 3 : 0) + (S->Thirst <= 0 ? 5 : 0) + (S->Warmth <= 0 ? 6 : 0) + (S->Fatigue >= 100 ? 1 : 0));
	if (Hurt > 0) { S->Hp -= Hurt; return; }
	const double Fed = FMath::Min(S->Hunger, S->Thirst), Max = MaxHp(Sid);
	if (S->Hp < Max && Fed > 30)
	{
		const double Heal = FMath::Min(Max - S->Hp, (Fed < 60 ? 1.0 : FMath::Lerp(3.0, 16.0, (Fed - 60) / 40)) * H);
		S->Hp += Heal; if (Fed >= 60) { S->Hunger = FMath::Max(0.0, S->Hunger - Heal * 0.12); S->Thirst = FMath::Max(0.0, S->Thirst - Heal * 0.05); }
	}
}
void FDSState::Died(const FString& Sid)
{
	FDSSurvivor* S = Roster.Find(Sid); if (!S || !S->bAlive) return;
	S->bAlive = false; S->Hp = 0; S->Job = TEXT("dead"); ++Deaths;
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
FDSItems FDSState::RollLoot(const FString& Table)
{
	FDSItems Out; const FJson T = Entry(TEXT("loot_tables"), Table);
	if (!T || Rand.FRand() < Num(T, TEXT("empty_chance"))) return Out;
	const auto E = Objs(T, TEXT("entries")); const auto R = Nums(T, TEXT("rolls"));
	double Total = 0; for (const FJson& X : E) Total += Num(X, TEXT("weight"), 1);
	for (int32 I = Rand.RandRange(R.Num() ? int32(R[0]) : 1, R.Num() > 1 ? int32(R[1]) : 2); I > 0; --I)
	{
		double P = Rand.FRand() * Total;
		for (const FJson& X : E) if ((P -= Num(X, TEXT("weight"), 1)) <= 0)
		{ const int32 Min = int32(Num(X, TEXT("min"), 1)); Out.FindOrAdd(Str(X, TEXT("item"))) += Rand.RandRange(Min, int32(Num(X, TEXT("max"), Min))); break; }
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
double FDSState::Barricade() const { return MaxWallHp() > 0 && WallHp() > 0 ? 0 : 4 + 3 * Living().Num(); }
double FDSState::Defense() const
{
	int32 Guards = 0; for (const auto& P : Roster) Guards += P.Value.bAlive && P.Value.Job == TEXT("guard");
	const double M = MaxWallHp();
	return Bonus(TEXT("defense")) + FMath::Min(Guards, int32(Bonus(TEXT("guard_slots")))) * 9 + Living().Num() * 1.5 + (M > 0 ? WallHp() / M * 6 : 0);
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
int32 FDSState::EatCategory(const FString& Cat, int32 N)
{
	int32 Got = 0;
	Fresh.StableSort([](const FDSFresh& A, const FDSFresh& B) { return A.Expires < B.Expires; });
	for (auto& F : Fresh) if (Str(Item(F.Item), TEXT("category")) == Cat) { const int32 T = FMath::Min(F.Count, N - Got); F.Count -= T; Got += T; }
	DropEmpty();
	for (const FString& I : StashItems()) if (Got < N && Str(Item(I), TEXT("category")) == Cat) Got += Remove(I, N - Got);
	return Got;
}
void FDSState::Scavenge(TArray<FString>& Lines)
{
	TArray<FJson> Places; for (const FJson& A : List(TEXT("areas"))) if (Str(A, TEXT("kind")) == TEXT("district") && Area(Str(A, TEXT("id"))).bVisited) Places.Add(A);
	for (auto& P : Roster)
	{
		if (!P.Value.bAlive || P.Value.Job != TEXT("scavenge")) continue;
		if (!Places.Num()) { Lines.Add(First(P.Key) + TEXT(" found no explored district to scavenge")); continue; }
		const FJson A = Places[Rand.RandRange(0, Places.Num() - 1)]; TArray<FString> Got;
		for (const auto& Y : Counts(A, TEXT("yields"))) { const int32 N = Y.Value + (Rand.FRand() < 0.5); if (N > 0) { Add(Y.Key, N); Got.Add(FString::Printf(TEXT("%d %s"), N, *ItemName(Y.Key))); } }
		if (Rand.FRand() < 0.5) { Add(TEXT("canned_beans"), 1); Got.Add(TEXT("1 ") + ItemName(TEXT("canned_beans"))); }
		FString L = FString::Printf(TEXT("%s scavenged %s: %s"), *First(P.Key), *Str(A, TEXT("name")), *FString::Join(Got, TEXT(", ")));
		if (Rand.FRand() < 0.12 * Num(A, TEXT("danger"), 1)) { P.Value.Hp = FMath::Max(MaxHp(P.Key) * 0.3, P.Value.Hp - 25); L += TEXT(" (came back hurt)"); }
		Lines.Add(L);
	}
}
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
		TArray<FString> V = Living(); V.Remove(Player); if (!V.Num()) return;
		const FString Id = V[Rand.RandRange(0, V.Num() - 1)];
		if ((Roster[Id].Hp -= 35) <= 0) { Died(Id); Lines.Add(FullName(Id) + TEXT(" was dragged from the walls and killed.")); } else Lines.Add(FullName(Id) + TEXT(" was badly hurt holding the line."));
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
	const TArray<FString> Home = Living(); const int32 People = Home.Num();

	if (const int32 N = int32(Bonus(TEXT("water_per_day")))) { Add(TEXT("well_water"), N); Say(TEXT("Well: +# water"), N); }
	if (const double G = Bonus(TEXT("food_per_day")); G > 0)
	{
		double M = Num(S, TEXT("garden_mult"), 1); if (M <= 0) M = Bonus(TEXT("winter_growing"));
		for (const FString& Id : Home) if (Roster[Id].Job == TEXT("farm")) M *= (1 + 0.1 * Skill(Id, TEXT("farming"), 1)) * Trait(Id, TEXT("garden_mult"), 1);
		const int32 N = FMath::RoundToInt(G * M);
		if (N > 0) { Add(TEXT("fresh_produce"), N); Say(TEXT("Garden: +# fresh food"), N); } else L.Add(TEXT("Garden: nothing grows in ") + Str(S, TEXT("name")).ToLower());
	}
	if (const int32 N = int32(Bonus(TEXT("firewood_per_day"))) + (CountJob(TEXT("idle")) + CountJob(TEXT("build"))) / 2) { Add(TEXT("firewood"), N); Say(TEXT("Woodshed: +# firewood"), N); }
	Add(TEXT("wood"), int32(Bonus(TEXT("wood_per_day"))));
	if (const int32 N = CountJob(TEXT("timber"))) { Add(TEXT("wood"), 2 * N); Add(TEXT("firewood"), N); Say(TEXT("Timber crew: +# wood"), 2 * N); }
	Scavenge(L);
	int32 Parts = int32(Bonus(TEXT("parts_per_day"))); if (Bonus(TEXT("craft_tier")) > 0) for (const FString& Id : Home) Parts += int32(Trait(Id, TEXT("parts_per_day"), 0));
	if (Parts > 0) { Add(TEXT("parts"), Parts); Say(TEXT("Workshop: +# parts"), Parts); }
	Add(TEXT("pistol_ammo"), int32(Bonus(TEXT("ammo_per_day"))));
	int32 Done = 0; const int32 Keep = int32(Bonus(TEXT("preserve_per_day")));
	for (const TCHAR* Src : { TEXT("raw_meat"), TEXT("fresh_produce") }) while (Done < Keep && Remove(Src, 1)) { Add(FCString::Strcmp(Src, TEXT("raw_meat")) == 0 ? TEXT("jerky") : TEXT("preserved_jar"), 1); ++Done; }
	if (Done) Say(TEXT("Smokehouse: preserved # food"), Done);
	for (const FJson& A : List(TEXT("areas"))) if (Str(A, TEXT("kind")) == TEXT("district") && Area(Str(A, TEXT("id"))).bReclaimed) { for (const auto& Y : Counts(A, TEXT("yields"))) Add(Y.Key, Y.Value); L.Add(Str(A, TEXT("name")) + TEXT(" sends supplies")); }

	const int32 Food = FMath::CeilToInt(People * Num(S, TEXT("hunger_mult"), 1)), Water = FMath::CeilToInt(People * Num(S, TEXT("thirst_mult"), 1));
	const int32 Fire = FMath::CeilToInt(People * Num(S, TEXT("firewood_per_survivor"), 0.5) / FMath::Max(1.0, Bonus(TEXT("warmth")) * 0.5));
	const int32 Ate = EatCategory(TEXT("food"), Food), Drank = EatCategory(TEXT("drink"), Water), Burned = Remove(TEXT("firewood"), Fire);
	L.Add(FString::Printf(TEXT("Used: %d food, %d water, %d firewood"), Ate, Drank, Burned));
	double Morale = Bonus(TEXT("morale")) * 0.3 - 8 * (Food - Ate) - 10 * (Water - Drank) - 6 * (Fire - Burned);
	if (Ate < Food) Say(TEXT("HUNGER: # went without food!"), Food - Ate);
	if (Drank < Water) Say(TEXT("THIRST: # went without water!"), Water - Drank);
	if (Burned < Fire) L.Add(TEXT("COLD: the hearth went dark."));
	if (People > Beds()) { Morale -= 4 * (People - Beds()); Say(TEXT("Crowded: # without a bed"), People - Beds()); }
	double Heal = Bonus(TEXT("heal_per_day")); for (const FString& Id : Home) Heal *= Trait(Id, TEXT("heal_mult"), 1);
	for (const FString& Id : Home)
	{
		FDSSurvivor& P = Roster[Id]; if (!P.bAlive) continue;          // may have died in the raid above
		P.Hp = FMath::Min(MaxHp(Id), P.Hp + Heal); P.Morale = Clamp100(P.Morale + Morale);
		if (Ate < Food) P.Hp = FMath::Max(1.0, P.Hp - 12);
		if (Burned < Fire && Num(S, TEXT("cold_per_hour")) > 5) P.Hp = FMath::Max(1.0, P.Hp - 10);
		if (Id != Player) { P.Hunger = P.Thirst = 80; P.Fatigue = 10; P.Warmth = 100; }
	}
	int32 Bad = 0; for (auto& F : Fresh) if (F.Expires <= Day) { Bad += F.Count; F.Count = 0; }
	DropEmpty(); if (Bad) Say(TEXT("Spoiled: # fresh food rotted"), Bad);
	if (const int32 W = DaysUntilWinter(); W > 0 && W <= 4) L.Add(FString::Printf(TEXT("Winter in %d days. Preserved food: %d, firewood: %d"), W, CountTag(TEXT("preserved")), Count(TEXT("firewood"))));
	CheckStashQuests(); Event(TEXT("dawn"), FString(), Day);
	R.Day = Day; R.Season = Str(S, TEXT("name")); LastReport = R; return R;
}

// ---------------------------------------------------------------- saving
static FJson New() { return MakeShared<FJsonObject>(); }
static FJson J(const FDSItems& M) { FJson O = New(); for (const auto& P : M) O->SetNumberField(P.Key, P.Value); return O; }
template <typename T> static TArray<TSharedPtr<FJsonValue>> JS(const T& L) { TArray<TSharedPtr<FJsonValue>> O; for (const FString& S : L) O.Add(MakeShared<FJsonValueString>(S)); return O; }
FJson FDSState::PersonJson(const FDSSurvivor& S)
{
	FJson B = New(); B->SetBoolField(TEXT("alive"), S.bAlive); B->SetNumberField(TEXT("hp"), S.Hp); B->SetNumberField(TEXT("hunger"), S.Hunger); B->SetNumberField(TEXT("thirst"), S.Thirst);
		B->SetNumberField(TEXT("fatigue"), S.Fatigue); B->SetNumberField(TEXT("warmth"), S.Warmth); B->SetNumberField(TEXT("morale"), S.Morale); B->SetStringField(TEXT("job"), S.Job); B->SetStringField(TEXT("backpack"), S.Backpack); B->SetStringField(TEXT("quick"), S.Quick);
		B->SetNumberField(TEXT("equipped"), S.Equipped); B->SetBoolField(TEXT("gear_set"), S.bGearSet); B->SetArrayField(TEXT("weapons"), JS(S.Weapons)); B->SetObjectField(TEXT("mags"), J(S.Mags)); B->SetObjectField(TEXT("durability"), J(S.Durability)); B->SetObjectField(TEXT("pack"), J(S.Pack));
	return B;
}
FDSSurvivor FDSState::PersonFrom(const FJson& B)
{
	FDSSurvivor S; S.bAlive = Flag(B, TEXT("alive"), true); S.Hp = Num(B, TEXT("hp"), 100); S.Hunger = Num(B, TEXT("hunger"), 85); S.Thirst = Num(B, TEXT("thirst"), 85); S.Fatigue = Num(B, TEXT("fatigue"), 10);
		S.Warmth = Num(B, TEXT("warmth"), 100); S.Morale = Num(B, TEXT("morale"), 70); S.Job = Str(B, TEXT("job"), TEXT("idle")); S.Backpack = Str(B, TEXT("backpack")); S.Quick = Str(B, TEXT("quick")); S.Equipped = int32(Num(B, TEXT("equipped"))); S.bGearSet = Flag(B, TEXT("gear_set"));
		S.Weapons = Strs(B, TEXT("weapons")); S.Mags = Counts(B, TEXT("mags")); S.Durability = Counts(B, TEXT("durability")); S.Pack = Counts(B, TEXT("pack")); return S;
}
FString FDSState::ToJson() const
{
	FJson O = New();
	O->SetNumberField(TEXT("version"), 1); O->SetNumberField(TEXT("day"), Day); O->SetNumberField(TEXT("minute"), Minute); O->SetStringField(TEXT("weather"), Weather); O->SetNumberField(TEXT("weather_left"), WeatherHoursLeft);
	O->SetObjectField(TEXT("stash"), J(Stash)); O->SetStringField(TEXT("current_area"), CurrentArea); O->SetStringField(TEXT("player"), Player);
	TArray<TSharedPtr<FJsonValue>> A; for (const auto& F : Fresh) { FJson B = New(); B->SetStringField(TEXT("item"), F.Item); B->SetNumberField(TEXT("count"), F.Count); B->SetNumberField(TEXT("expires"), F.Expires); A.Add(MakeShared<FJsonValueObject>(B)); }
	O->SetArrayField(TEXT("fresh"), A);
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
		B->SetArrayField(TEXT("rescued"), JS(P.Value.Rescued)); B->SetArrayField(TEXT("felled"), JS(P.Value.Felled)); for (const auto& X : P.Value.Left) Left->SetObjectField(X.Key, J(X.Value)); B->SetObjectField(TEXT("left"), Left); M->SetObjectField(P.Key, B);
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
	Stash = Counts(O, TEXT("stash")); CurrentArea = Str(O, TEXT("current_area"), TEXT("homestead")); Player = Who;
	Fresh.Reset(); for (const FJson& F : Objs(O, TEXT("fresh"))) Fresh.Add({ Str(F, TEXT("item")), int32(Num(F, TEXT("count"))), int32(Num(F, TEXT("expires"))) });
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
		if (const FJson L = Obj(B, TEXT("left"))) for (const auto& X : L->Values) A.Left.Add(FString(*X.Key), Counts(L, *FString(*X.Key))); Areas.Add(Id, A);
	}
	Flags.Reset(); Flags.Append(Strs(O, TEXT("flags"))); Unlocked.Reset(); Unlocked.Append(Strs(O, TEXT("unlocked")));
	NextRaidDay = int32(Num(O, TEXT("next_raid_day"), Day + 3)); RaidsDone = int32(Num(O, TEXT("raids_done"))); GateManual = int32(Num(O, TEXT("gate"), -1)); RaidReason = Str(O, TEXT("raid_reason"), RaidReasons[1]); bRaidFought = Flag(O, TEXT("raid_fought"));
	Kills = int32(Num(O, TEXT("kills"))); Nights = int32(Num(O, TEXT("nights"))); Deaths = int32(Num(O, TEXT("deaths")));
	WallDamage = Nums(O, TEXT("wall_dmg")); WallDamage.SetNumZeroed(Wall.Sections.Num()); for (double& D : WallDamage) D = FMath::Clamp(D, 0.0, 1.0);
	SleepDefenders = 0; LastHour = int32(Minute / 60); bWasNight = IsNight(); bWarnedDusk = Hour() > Num(Season(), TEXT("dusk"), 19) - 1; bActive = true; CheckUnlocks(true);
	return true;
}
