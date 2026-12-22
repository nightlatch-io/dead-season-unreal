// The screens about things and people: pack, stash, searching, planning table, travel, tasks. Each choice shows what it does, what it costs and why not.
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSNet.h"
#include "World/DSWorld.h"
using namespace DSData;

namespace
{
	const FLinearColor Bad(0.90f, 0.22f, 0.10f), Good(0.50f, 0.74f, 0.30f), Amber(1.0f, 0.60f, 0.16f), Plain(0.80f, 0.74f, 0.62f);
	FString Low(const FString& Id) { return ItemName(Id).ToLower(); }
	FString One(double V) { return FString::SanitizeFloat(FMath::RoundToDouble(V * 10) / 10, 0); }
	FString Hrs(double H) { return H < 1 ? FString(TEXT("under 1 h")) : FString::Printf(TEXT("%d h"), FMath::CeilToInt32(H)); }
	FString When(const FDSState& S, double H) { const double T = S.Day * 24 + S.Hour() + H; const int32 D = int32(T / 24), M = int32(FMath::Fmod(T, 24.0)); return FString::Printf(TEXT("%s, %d %s"), D == S.Day ? TEXT("today") : D == S.Day + 1 ? TEXT("tomorrow") : *FString::Printf(TEXT("day %d"), D), M % 12 ? M % 12 : 12, M < 12 ? TEXT("AM") : TEXT("PM")); }
	FString Key(const TCHAR* Side, const FDSStack& I) { return FString::Printf(TEXT("%s/%s/%d/%d/%d"), Side, *I.Id, I.Expires, I.Uses, I.Rounds); }
	FLinearColor Level(double F) { return F < 0.25 ? Bad : F < 0.5 ? Amber : Good; }
	const TCHAR* Kinds[][2] = { { TEXT("weapon"), TEXT("Weapons") }, { TEXT("food"), TEXT("Food") }, { TEXT("drink"), TEXT("Drink") }, { TEXT("medical"), TEXT("Medicine") }, { TEXT("ammo"), TEXT("Ammunition") }, { TEXT("gear"), TEXT("Gear") }, { TEXT("material"), TEXT("Materials") }, { TEXT("fuel"), TEXT("Fuel") }, { TEXT("misc"), TEXT("Other") } };
	FString KindOf(const FDSStack& I) { return I.Weapon() ? FString(TEXT("weapon")) : Str(Item(I.Id), TEXT("category"), TEXT("misc")); }
	FString Uses(const FString& Id)      // what a material is for
	{
		TArray<FString> P; for (const FJson& B : List(TEXT("buildings"))) for (const FJson& L : Objs(B, TEXT("levels"))) if (Counts(L, TEXT("cost")).Contains(Id)) { P.AddUnique(Str(B, TEXT("name")).ToLower()); break; } return P.Num() ? TEXT("Used to build: ") + FString::Join(P, TEXT(", ")) : FString();
	}
	double Hit(const FDSState& S, const FString& Sid, const FJson& W) { return Num(W, TEXT("damage")) * FMath::Max(1.0, Num(W, TEXT("pellets"), 1)) * Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("affinity")), *Str(W, TEXT("class"), TEXT("blunt")), 1); }
	/** Everything worth knowing about some of a thing, for whoever would use it. */
	FDSRow Goods(FDSState& S, const FString& Sid, const FDSStack& I, const TCHAR* Side)
	{
		FDSRow R; R.Text = ItemName(I.Id); R.Icon = I.Id; R.Key = Key(Side, I); if (I.Count > 1) R.Right = FString::FromInt(I.Count); const FJson D = Item(I.Id), W = Weapon(I.Id); R.Desc = Str(I.Weapon() ? W : D, TEXT("desc")); auto F = [&](const TCHAR* L, const FString& V, FLinearColor C = FLinearColor(0, 0, 0, 0), double B = -1) { R.Facts.Add({ L, V, C, B }); };
		if (I.Weapon())
		{
			const FString Hand = S.HeldWeapon(Sid); const FJson H = Weapon(Hand); const bool bCmp = Hand != I.Id && H; auto Cmp = [&](const TCHAR* L, double A, double B, const TCHAR* Unit, bool bMore = true) { const bool bDiff = bCmp && FMath::Abs(A - B) > 0.05; F(L, One(A) + Unit + (bDiff ? FString::Printf(TEXT("  (%s%s)"), A > B ? TEXT("+") : TEXT(""), *One(A - B)) : FString()), bDiff ? ((A > B) == bMore ? Good : Bad) : FLinearColor(0, 0, 0, 0)); };
			if (bCmp) F(*(TEXT("Next to the ") + Str(H, TEXT("name")).ToLower()), FString()); Cmp(TEXT("Damage"), Hit(S, Sid, W), Hit(S, Sid, H), TEXT("")); Cmp(Has(W, TEXT("ammo")) ? TEXT("Shots a second") : TEXT("Swings a second"), Num(W, TEXT("rate"), 1), Num(H, TEXT("rate"), 1), TEXT("")); Cmp(TEXT("Reach"), Num(W, TEXT("range"), 1.5) * 3.281, Num(H, TEXT("range"), 1.5) * 3.281, TEXT(" ft")); Cmp(TEXT("Heard from"), Num(W, TEXT("noise"), 2) * 3.281, Num(H, TEXT("noise"), 2) * 3.281, TEXT(" ft"), false);
			if (const FString A = Str(W, TEXT("ammo")); !A.IsEmpty()) { const FDSSurvivor* P = S.Roster.Find(Sid); F(TEXT("Loaded"), FString::Printf(TEXT("%d of %d"), I.Rounds, int32(Num(W, TEXT("mag"), 1)))); F(*ItemName(A), FString::Printf(TEXT("%d in pack, %d in stash"), P ? P->Pack.Count(A) : 0, S.Count(A))); R.Sub = FString::Printf(TEXT("%d"), I.Rounds); }
			const double Fit = Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("affinity")), *Str(W, TEXT("class")), 1); if (Fit >= 1.15 || Fit < 0.95) F(*FDSState::FullName(Sid), Fit >= 1.15 ? TEXT("Handles these well") : TEXT("Not at home with these"), Fit >= 1.15 ? Good : Amber);
			if (Num(W, TEXT("durability"), -1) > 0) { const double C = I.Condition(); R.Bar = C; R.BarTint = Level(C); F(TEXT("Condition"), FString::Printf(TEXT("%d%%"), FMath::CeilToInt32(C * 100)), Level(C), C); if (C < 0.995) F(TEXT("Mending"), S.WhyNotRepair(I).IsEmpty() ? FString::Printf(TEXT("%d metal at the workshop"), S.RepairScrap(I)) : S.WhyNotRepair(I)); }
		}
		else
		{
			const FString Fx = FDSState::Effects(I.Id); if (!Fx.IsEmpty()) { TArray<FString> P; Fx.ParseIntoArray(P, TEXT(", ")); for (const FString& X : P) F(*(X.Left(1).ToUpper() + X.Mid(1)), FString(), X.StartsWith(TEXT("-")) || X.Contains(TEXT("fever")) ? Bad : Good); }
			if (I.Expires) { const int32 N = I.Expires - S.Day; R.Sub = N <= 1 ? FString(TEXT("1 d")) : FString::Printf(TEXT("%d d"), N); R.BarTint = N <= 1 ? Bad : N <= 3 ? Amber : Good; F(TEXT("Keeps for"), N <= 1 ? FString(TEXT("one more day")) : FString::Printf(TEXT("%d days"), N), R.BarTint); }
			if (const FString U = Uses(I.Id); !U.IsEmpty()) F(*U, FString(), Plain * 0.8f); for (const FJson& W2 : List(TEXT("weapons"))) if (Str(W2, TEXT("ammo")) == I.Id) F(TEXT("Fits"), Str(W2, TEXT("name")));
		}
		F(TEXT("Weight"), FDSState::WeightText(I.Weight()) + (I.Count > 1 ? TEXT(" in all") : TEXT(""))); if (S.Count(I.Id) && FCString::Strcmp(Side, TEXT("stash"))) F(TEXT("In the stash"), FString::FromInt(S.Count(I.Id)));
		return R;
	}
	FDSPane PackPane(FDSState& S, const FString& Sid, const FString& Title, int32 Cols) { FDSPane P; P.Title = Title; P.Columns = Cols; const double W = S.PackWeight(Sid), C = FMath::Max(0.1, S.Capacity(Sid)); P.Bar = W / C; P.Note = FDSState::WeightText(W) + TEXT(" of ") + FDSState::WeightText(C); P.Empty = TEXT("Nothing in it."); return P; }
	TArray<FDSChip> Costs(const FDSState& S, const FDSItems& C) { TArray<FDSChip> L; for (const auto& I : C) { const int32 H = S.Count(I.Key); L.Add({ I.Key, FString::Printf(TEXT("%d/%d"), H, I.Value), H >= I.Value ? Good : Bad }); } return L; }
	FString Short(const FDSState& S, const FDSItems& C) { TArray<FString> P; for (const auto& I : C) if (const int32 N = I.Value - S.Count(I.Key); N > 0) P.Add(FString::Printf(TEXT("%d %s"), N, *Low(I.Key))); return P.Num() ? TEXT("You still need ") + FString::Join(P, TEXT(", ")) + TEXT(".") : FString(); }
	struct FGives { const TCHAR* Key; const TCHAR* Name; int32 How; };       // how: 0 number, 1 lb-less amount a day, 2 percent, 3 yes
	const FGives Gives[] = { { TEXT("wall_hp"), TEXT("Wall strength"), 0 }, { TEXT("defense"), TEXT("Defense"), 0 }, { TEXT("beds"), TEXT("Beds"), 0 }, { TEXT("guard_slots"), TEXT("Guard posts"), 0 }, { TEXT("food_per_day"), TEXT("Food a day"), 1 }, { TEXT("water_per_day"), TEXT("Water a day"), 1 }, { TEXT("wood_per_day"), TEXT("Wood a day"), 1 }, { TEXT("firewood_per_day"), TEXT("Firewood a day"), 1 }, { TEXT("parts_per_day"), TEXT("Parts a day"), 1 }, { TEXT("ammo_per_day"), TEXT("Ammunition a day"), 1 }, { TEXT("preserve_per_day"), TEXT("Food preserved a day"), 1 }, { TEXT("heal_per_day"), TEXT("Healing a day"), 0 }, { TEXT("morale"), TEXT("Morale"), 0 }, { TEXT("warmth"), TEXT("Warmth"), 0 }, { TEXT("craft_tier"), TEXT("Workshop level"), 0 }, { TEXT("repair"), TEXT("Wall mended a day"), 0 }, { TEXT("winter_growing"), TEXT("Grows in winter"), 3 } };
	void Rewards(FDSRow& R, const FJson& Now, const FJson& Next, FString& Line)
	{
		const FJson A = Obj(Now, TEXT("bonus")), B = Obj(Next ? Next : Now, TEXT("bonus")); TArray<FString> P; for (const FGives& G : Gives) { const double X = Num(A, G.Key), Y = Num(B, G.Key); if (X == 0 && Y == 0) continue; const bool bUp = Next && FMath::Abs(Y - X) > 0.001; R.Facts.Add({ G.Name, G.How == 3 ? FString(TEXT("Yes")) : bUp ? One(X) + TEXT("  >  ") + One(Y) : One(Y), bUp ? Good : FLinearColor(0, 0, 0, 0) }); if (bUp && P.Num() < 3) P.Add(G.How == 3 ? FString(G.Name).ToLower() : FString::Printf(TEXT("+%s %s"), *One(Y - X), Y - X == 1 && FString(G.Name).EndsWith(TEXT("s")) && !FString(G.Name).EndsWith(TEXT("ss")) ? *FString(G.Name).ToLower().LeftChop(1) : *FString(G.Name).ToLower())); } Line = FString::Join(P, TEXT(", "));
	}
	FString Sign(const FString& Building) { static const TMap<FString, FString> M = { { TEXT("farmhouse"), TEXT("beds") }, { TEXT("palisade"), TEXT("defense") }, { TEXT("watchtower"), TEXT("hunting_rifle") }, { TEXT("well"), TEXT("water") }, { TEXT("garden"), TEXT("seeds") }, { TEXT("smokehouse"), TEXT("jerky") }, { TEXT("woodshed"), TEXT("firewood") }, { TEXT("workshop"), TEXT("craft") }, { TEXT("infirmary"), TEXT("medicine") }, { TEXT("bunkhouse"), TEXT("tired") } }; const FString* S = M.Find(Building); return S ? *S : FString(TEXT("build")); }
	const TCHAR* Skills[][2] = { { TEXT("melee"), TEXT("Fighting") }, { TEXT("shooting"), TEXT("Shooting") }, { TEXT("scavenging"), TEXT("Scavenging") }, { TEXT("building"), TEXT("Building") }, { TEXT("farming"), TEXT("Farming") }, { TEXT("medicine"), TEXT("Medicine") } };
	void Person(FDSState& S, const FString& Id, FDSRow& R)
	{
		const FDSSurvivor& P = S.Roster[Id]; const FJson D = Entry(TEXT("survivors"), Id), T = Obj(D, TEXT("trait")); const double H = P.Hp / S.MaxHp(Id); R.Text = FDSState::FullName(Id); R.Icon = TEXT("survivor"); R.Key = Id; R.Bar = H; R.BarTint = Level(H); R.Desc = Str(D, TEXT("bio"));
		auto F = [&](const TCHAR* L, double V) { R.Facts.Add({ L, FString::FromInt(FMath::RoundToInt32(V)), Level(V / 100), V / 100 }); }; for (const FString& A : S.Ails(Id)) R.Facts.Add({ A, FString(), Bad }); R.Facts.Add({ TEXT("Health"), FString::Printf(TEXT("%d of %d"), FMath::CeilToInt32(P.Hp), int32(S.MaxHp(Id))), Level(H), H }); F(TEXT("Food"), P.Hunger); F(TEXT("Water"), P.Thirst); F(TEXT("Rest"), 100 - P.Fatigue); F(TEXT("Warmth"), P.Warmth); F(TEXT("Morale"), P.Morale);
		R.Facts.Add({ Str(T, TEXT("name")), FString() }); R.Facts.Add({ Str(T, TEXT("desc")), FString(), Plain * 0.85f }); R.Facts.Add({ TEXT("Skills"), FString() }); for (const auto& K : Skills) { const double V = Num(Obj(D, TEXT("skills")), K[0], 2); R.Facts.Add({ K[1], FString::Printf(TEXT("%d of 5"), int32(V)), V >= 4 ? Good : V <= 1 ? Bad : FLinearColor(0, 0, 0, 0) }); }
	}
	FDSRow Head(const FString& T, int32 Pane = 0, const FString& Right = FString()) { FDSRow R; R.Text = T; R.bHead = true; R.Pane = Pane; R.Right = Right; return R; }
}

// ---------------------------------------------------------------- pop-outs
void ADSWorld::OpenConfirm(const FString& T, const FString& B, const FString& Yes, TFunction<void()> Do) { FDSMenu M; M.Name = TEXT("confirm"); M.Title = T; M.Body = B; M.bPopup = true; FDSRow N, Y; N.Text = TEXT("No"); N.Do = [this] { Menus.Close(); }; Y.Text = Yes; Y.Do = [this, Do] { Menus.Close(); Do(); Menus.Refresh(); }; M.Rows = { N, Y }; Menus.Open(M); }
void ADSWorld::OpenAmount(const FString& T, const FString& Icon, int32 Max, const FString& Verb, TFunction<void(int32)> Do)
{
	if (Max <= 1) { if (Max == 1) Do(1); return; } TSharedRef<int32> N = MakeShared<int32>(FMath::Max(1, Max / 2)); FDSMenu M; M.Name = TEXT("amount"); M.Title = T; M.bPopup = true; auto Go = [this, Do](int32 K) { Menus.Close(); Do(K); Menus.Refresh(); };
	M.Fill = [N, Max, Verb, Go, Icon](FDSMenu& X) { FDSRow R; R.Key = TEXT("n"); R.Icon = Icon; R.Text = Verb; R.Right = FString::Printf(TEXT("%d of %d"), *N, Max); R.Bar = double(*N) / Max; R.UseText = Verb; R.Help = TEXT("Left and right change how many."); const int32 St = Max > 60 ? 5 : 1; R.Slide = [N, Max, St](int32 D) { *N = FMath::Clamp(*N + D * St, 1, Max); }; R.Do = [N, Go] { Go(*N); }; X.Rows.Add(R); FDSRow A; A.Key = TEXT("all"); A.Text = FString::Printf(TEXT("All %d"), Max); A.Do = [Go, Max] { Go(Max); }; X.Rows.Add(A); FDSRow B; B.Key = TEXT("one"); B.Text = TEXT("Just 1"); B.Do = [Go] { Go(1); }; X.Rows.Add(B); };
	Menus.Open(M);
}
/** Who things can be handed to: everyone home when you're home, else whoever is with you. */
TArray<FString> ADSWorld::Nearby() const { TArray<FString> L; for (const FString& Id : S().Living()) if (Player && Id != Player->Id && !Net->Taken(Id) && S().Roster[Id].Away <= 0 && (Home() || S().Roster[Id].Job == TEXT("expedition"))) L.Add(Id); return L; }
bool ADSWorld::GiveJob(const FString& Id, const FString& Job)
{
	if (Net->Guest()) { if (Job == TEXT("expedition")) { Toast(TEXT("Only the host can take people along."), TEXT("warn")); return false; } FJson Q = FDSNet::Msg(TEXT("job")); Q->SetStringField(TEXT("id"), Id); Q->SetStringField(TEXT("job"), Job); Net->AskRaw(Q); return true; }
	if (const FString Y = S().WhyNot(Id, Job); !Y.IsEmpty()) { Toast(Y, TEXT("warn")); return false; } S().SetJob(Id, Job); Net->Dirty();
	if (ADSPerson* P = BodyOf(Id)) P->bStay = false; StepFolk(false);
	return true;
}
void ADSWorld::OpenJobs(const FString& Id)
{
	FDSMenu M; M.Name = TEXT("jobs"); M.bPopup = true; M.Title = FDSState::FullName(Id); M.LastKey.Add(0, S().Roster[Id].Job);
	M.Fill = [this, Id](FDSMenu& X)
	{
		TArray<FJson> L = List(TEXT("jobs")); auto Sk = [Id](const FJson& J) { const FString K = Str(J, TEXT("skill")); return K.IsEmpty() ? 0.0 : Num(Obj(Entry(TEXT("survivors"), Id), TEXT("skills")), *K, 2); }; auto Can = [this, Id](const FJson& J) { return S().WhyNot(Id, Str(J, TEXT("id"))).IsEmpty(); };
		L.StableSort([&](const FJson& A, const FJson& B) { const bool a = Can(A), b = Can(B); return a != b ? a : Sk(A) > Sk(B); });
		for (const FJson& J : L) { const FString K = Str(J, TEXT("id")), Why = S().WhyNot(Id, K), Ex = S().Expect(Id, K); FDSRow R; R.Key = K; R.Text = Str(J, TEXT("name")); R.bMark = S().Roster[Id].Job == K; R.bOn = Why.IsEmpty(); R.Sub = !R.bOn ? Why : Ex.IsEmpty() ? Str(J, TEXT("desc")) : Ex; const int32 N = S().Slots(K); const double V = Sk(J); R.Right = R.bMark ? FString(TEXT("Now")) : N >= 0 ? FString::Printf(TEXT("%d of %d"), S().CountJob(K), N) : FString(); R.Help = Str(J, TEXT("desc")) + (V > 0 ? FString::Printf(TEXT(" Skill %d of 5."), int32(V)) : FString()); if (V >= 4 && R.bOn) R.Tint = Good; R.UseText = TEXT("Assign"); R.Do = [this, Id, K] { if (GiveJob(Id, K)) Menus.Close(); }; X.Rows.Add(R); }
	}; Menus.Open(M);
}
/** Walk up to somebody and have a word: orders, a job, their gear. */
void ADSWorld::OpenTalk(const FString& Id)
{
	FDSMenu M; M.Name = TEXT("talk"); M.bPopup = true; M.Title = FDSState::FullName(Id);
	M.Fill = [this, Id](FDSMenu& X)
	{
		const FDSSurvivor* P = S().Roster.Find(Id); if (!P || !P->bAlive) { X.Body = TEXT("They're gone."); return; } const bool bWith = P->Job == TEXT("expedition"); const ADSPerson* B = BodyOf(Id); const TArray<FString> Il = S().Ails(Id); X.Body = DoingText(Id) + (Il.Num() ? TEXT(". ") + FString::Join(Il, TEXT(", ")) : FString()) + TEXT(".");
		auto Add = [&](const TCHAR* T, const FString& Sub, TFunction<void()> Do, const FString& Why = FString()) { FDSRow R; R.Text = R.Key = T; R.Sub = Why.IsEmpty() ? Sub : Why; R.bOn = Why.IsEmpty(); R.Do = Do; X.Rows.Add(R); };
		if (bWith) { const bool b = B && B->bStay; Add(b ? TEXT("Follow me") : TEXT("Wait here"), FString(), [this, Id, b] { Tell(Id, !b); Menus.Close(); }); }
		if (Home()) { if (!bWith) Add(TEXT("Come with me"), FString(), [this, Id] { if (GiveJob(Id, TEXT("expedition"))) Menus.Close(); }, Net->Guest() ? FString(TEXT("Only the host can take people along.")) : S().WhyNot(Id, TEXT("expedition"))); else Add(TEXT("Stay home"), FString(), [this, Id] { if (GiveJob(Id, TEXT("idle"))) Menus.Close(); }); Add(TEXT("Give a job"), Str(FDSState::JobDef(P->Job), TEXT("name")), [this, Id] { OpenJobs(Id); }); }
		Add(TEXT("Gear"), FString(), [this, Id] { OpenGear(Id); });
	}; Menus.Open(M);
}
void ADSWorld::OpenWho(const FString& Job)
{
	const FJson J = FDSState::JobDef(Job); FDSMenu M; M.Name = TEXT("who"); M.bPopup = true; M.Title = Str(J, TEXT("name")); M.Body = Str(J, TEXT("desc"));
	M.Fill = [this, Job](FDSMenu& X)
	{
		TArray<FString> L = S().Living().FilterByPredicate([&](const FString& Id) { return Id != S().Player && !Net->Taken(Id); }); L.StableSort([&](const FString& A, const FString& B) { return S().WorkRate(A, Job) > S().WorkRate(B, Job); }); const int32 N = S().Slots(Job); X.Note = N >= 0 ? FString::Printf(TEXT("%d of %d"), S().CountJob(Job), N) : FString();
		for (const FString& Id : L) { FDSRow R; Person(S(), Id, R); const FString Was = S().Roster[Id].Job; R.bMark = Was == Job; const FString Why = R.bMark ? FString() : S().WhyNot(Id, Job); R.bOn = Why.IsEmpty(); R.Right = R.bMark ? FString(TEXT("On it")) : Str(FDSState::JobDef(Was), TEXT("name")); R.Sub = R.bOn ? S().Expect(Id, Job) : Why; R.UseText = R.bMark ? TEXT("Take off this") : TEXT("Assign"); R.Do = [this, Id, Job, b = R.bMark] { GiveJob(Id, b ? TEXT("idle") : Job); }; X.Rows.Add(R); }
		if (!L.Num()) X.Body = TEXT("Nobody else is here yet. Find survivors out there.");
	}; Menus.Open(M);
}
/** Hands some of what's in your pack (or a weapon at hand) to somebody. */
void ADSWorld::OpenGive(const FDSStack& What, bool bAtHand)
{
	FDSMenu M; M.Name = TEXT("give"); M.bPopup = true; M.Title = TEXT("Give ") + Low(What.Id); const FString Me2 = Player->Id;
	M.Fill = [this, What, bAtHand, Me2](FDSMenu& X)
	{
		for (const FString& Id : Nearby()) { FDSRow R; Person(S(), Id, R); const int32 Fit = What.Weapon() ? (S().Room(Id, What.Id) > 0) : FMath::Min(What.Count, S().Room(Id, What.Id)); R.bOn = Fit > 0; R.Right = FDSState::WeightText(S().PackWeight(Id)) + TEXT(" of ") + FDSState::WeightText(S().Capacity(Id)); R.Sub = Fit > 0 ? FString::Join(S().Ails(Id), TEXT(", ")) : FString(TEXT("Their pack is full.")); R.UseText = TEXT("Give");
			R.Do = [this, Id, What, Fit, bAtHand, Me2] { auto Hand = [this, Id, What, bAtHand, Me2](int32 N) { FDSSurvivor* P = Me(); if (!P) return; TArray<FDSStack>& From = bAtHand ? P->Weapons : P->Pack.All; const int32 I = From.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }); if (I < 0) return; if (bAtHand) { if (!S().Unequip(Me2, I)) { Toast(TEXT("Your pack is too full to take it off first."), TEXT("warn")); return; } } const int32 K = P->Pack.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }); if (K >= 0 && S().Give(Id, P->Pack, K, N)) { Play(TEXT("pickup")); Toast(FDSState::FullName(Id) + TEXT(" has it.")); } Rearm(); }; Menus.Close(); OpenAmount(TEXT("How many?"), What.Id, Fit, TEXT("Give"), Hand); }; X.Rows.Add(R); }
		if (!X.Rows.Num()) X.Body = TEXT("Nobody is close enough.");
	}; Menus.Open(M);
}
void ADSWorld::DropFrom(const FDSStack& What, int32 N) { FDSSurvivor* P = Me(); if (!P || !Player) return; const int32 I = P->Pack.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }); if (I < 0) return; FDSStore Out; Out.Add(P->Pack.TakeAt(I, N)); if (P->Quick == What.Id && !P->Pack.Count(What.Id)) P->Quick.Empty(); const FVector At = Player->GetActorLocation(); if (Net->Guest()) Net->Ask(TEXT("drop"), FString(), 0, &Out, &At); else DropBag(At, Out); Play(TEXT("pickup")); Rearm(); }
/** All that can be done with one thing in your pack. */
void ADSWorld::OpenItem(const FDSStack& What)
{
	FDSMenu M; M.Name = TEXT("item"); M.bPopup = true; M.Title = ItemName(What.Id); M.Body = Str(What.Weapon() ? Weapon(What.Id) : Item(What.Id), TEXT("desc")); const FString Sid = Player->Id, Id = What.Id;
	auto Add = [&](const TCHAR* T, TFunction<void()> Do, const FString& Why = FString()) { FDSRow R; R.Text = R.Key = T; R.bOn = Why.IsEmpty(); R.Help = Why; R.Do = [this, Do] { Menus.Close(); Do(); Menus.Refresh(); }; M.Rows.Add(R); };
	auto Find = [this, What] { FDSSurvivor* P = Me(); return P ? P->Pack.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }) : -1; }; const FJson D = Item(Id);
	if (What.Weapon()) Add(TEXT("Take in hand"), [this, Sid, Find] { if (const int32 I = Find(); I >= 0 && S().Equip(Sid, I)) { Play(TEXT("use")); Rearm(); } }); else if (Has(D, TEXT("capacity")) || Has(D, TEXT("insulation"))) Add(TEXT("Wear"), [this, Sid, Id] { if (S().Wear(Sid, Id)) Play(TEXT("use")); });
	else if (FDSState::Usable(Id)) { Add(TEXT("Use one"), [this, Sid, Id] { if (S().UseItem(Sid, Id)) Play(TEXT("use")); }, S().WhyNotUse(Sid, Id)); const bool bQ = Me()->Quick == Id; Add(bQ ? TEXT("Take off the quick button") : TEXT("Put on the quick button"), [this, Id, bQ] { Me()->Quick = bQ ? FString() : Id; }); }
	if (What.Weapon() && What.Condition() < 0.995) { const FString W = Net->Guest() ? FString(TEXT("The host does the mending.")) : !Home() ? FString(TEXT("Needs the workshop at home.")) : S().WhyNotRepair(What); Add(*FString::Printf(TEXT("Mend it for %d metal"), S().RepairScrap(What)), [this, Find] { if (const int32 I = Find(); I >= 0 && S().Repair(Me()->Pack.All[I])) Play(TEXT("hammer")); }, W); }
	Add(TEXT("Give to..."), [this, What] { OpenGive(What, false); }, Net->Guest() ? TEXT("The host hands things out.") : Nearby().Num() ? TEXT("") : TEXT("Nobody is close enough."));
	if (Home()) Add(TEXT("Put in the stash"), [this, What] { OpenAmount(TEXT("How many?"), What.Id, What.Count, TEXT("Put away"), [this, What](int32 N) { PutAway(What, N); }); }); Add(TEXT("Drop"), [this, What] { OpenAmount(TEXT("How many?"), What.Id, What.Count, TEXT("Drop"), [this, What](int32 N) { DropFrom(What, N); }); }); Menus.Open(M);
}
void ADSWorld::PutAway(const FDSStack& What, int32 N) { FDSSurvivor* P = Me(); if (!P) return; const int32 I = P->Pack.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }); if (I < 0) return; FDSStore Out; Out.Add(P->Pack.TakeAt(I, N)); if (Net->Guest()) Net->Ask(TEXT("put"), FString(), 0, &Out); else { S().Add(Out); Net->Dirty(); } Play(TEXT("pickup")); Rearm(); }

// ---------------------------------------------------------------- your pack
void ADSWorld::OpenPack()
{
	FDSMenu M; M.Name = TEXT("pack"); M.bWide = M.bDetail = true; M.Tabs = { TEXT("Pack"), TEXT("Gear"), TEXT("You") };
	M.Fill = [this](FDSMenu& X)
	{
		FDSSurvivor* P = Me(); if (!P) return; const FString Sid = Player->Id; X.Title = FDSState::FullName(Sid); X.Note = FString::Join(S().Ails(Sid), TEXT(", ")); P->Pack.Sort(); X.Panes = { PackPane(S(), Sid, P->Backpack.IsEmpty() ? FString(TEXT("Pockets")) : ItemName(P->Backpack), X.Tab == 0 ? 6 : 1) };
		if (X.Tab == 0) for (const FDSStack& It : P->Pack.All)
		{
			FDSRow R = Goods(S(), Sid, It, TEXT("pack")); const FString Id = It.Id, Why = FDSState::Usable(Id) ? S().WhyNotUse(Sid, Id) : FString(); const bool bWear = Has(Item(Id), TEXT("capacity")) || Has(Item(Id), TEXT("insulation")), bUse = FDSState::Usable(Id) && !bWear; const FDSStack St = It; if (P->Quick == Id) { R.bMark = true; R.Facts.Insert({ TEXT("On the quick button"), FString(), Good }, 0); } R.UseText = St.Weapon() ? TEXT("Take in hand") : bWear ? TEXT("Wear") : bUse ? TEXT("Use") : TEXT("Actions"); if (!Why.IsEmpty() && bUse) R.Help = Why;
			R.Do = [this, St, Sid, bWear, bUse, Why] { if (St.Weapon()) { const int32 I = Me()->Pack.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(St); }); if (I >= 0 && S().Equip(Sid, I)) { Play(TEXT("use")); Rearm(); } } else if (bWear) { if (S().Wear(Sid, St.Id)) Play(TEXT("use")); } else if (bUse) { if (!Why.IsEmpty()) Toast(Why); else if (S().UseItem(Sid, St.Id)) Play(TEXT("use")); } else OpenItem(St); };
			if (bUse) { R.QuickText = P->Quick == Id ? TEXT("Off the quick button") : TEXT("Quick button"); R.Quick = [this, Id] { FDSSurvivor* Q = Me(); Q->Quick = Q->Quick == Id ? FString() : Id; }; } R.MoreText = TEXT("More"); R.More = [this, St] { OpenItem(St); }; X.Rows.Add(R);
		}
		else if (X.Tab == 1)
		{
			X.Panes[0].Title = TEXT("At hand"); X.Rows.Add(Head(TEXT("Weapons"), 0, FString::Printf(TEXT("%d of 3"), P->Weapons.Num())));
			for (int32 I = 0; I < P->Weapons.Num(); ++I) { FDSRow R = Goods(S(), Sid, P->Weapons[I], TEXT("hand")); const FDSStack St = P->Weapons[I]; R.Key = FString::Printf(TEXT("hand%d"), I); R.bMark = P->Equipped == I; R.Right = R.bMark ? TEXT("In hand") : TEXT(""); R.Sub = Has(Weapon(St.Id), TEXT("ammo")) ? FString::Printf(TEXT("%d loaded"), St.Rounds) : FString(); R.UseText = TEXT("Take in hand"); R.Do = [this, I] { FDSSurvivor* Q = Me(); Q->Equipped = I; Q->bGearSet = true; Rearm(); }; R.QuickText = TEXT("Put in pack"); R.Quick = [this, I, Sid] { if (S().Unequip(Sid, I)) Rearm(); else Toast(TEXT("That won't fit in your pack."), TEXT("warn")); }; R.MoreText = TEXT("Give to..."); if (!Net->Guest() && Nearby().Num()) R.More = [this, St] { OpenGive(St, true); }; X.Rows.Add(R); }
			{ FDSRow R; R.Key = TEXT("fists"); R.Icon = TEXT("fists"); R.Text = TEXT("Bare hands"); R.bMark = P->Equipped < 0; R.Right = R.bMark ? TEXT("In use") : TEXT(""); R.Desc = Str(Weapon(TEXT("fists")), TEXT("desc")); R.Do = [this] { Me()->Equipped = -1; Me()->bGearSet = true; Rearm(); }; X.Rows.Add(R); }
			X.Rows.Add(Head(TEXT("Wearing"))); for (const bool bCoat : { false, true }) { const FString W = bCoat ? P->Coat : P->Backpack; FDSRow R; R.Key = bCoat ? TEXT("coat") : TEXT("bag"); if (W.IsEmpty()) { R.Text = bCoat ? TEXT("No warm coat") : TEXT("No backpack"); R.bOn = false; R.Help = bCoat ? TEXT("Coats keep the cold off. Look in houses.") : TEXT("Backpacks let you carry more. Look in stores and houses."); } else { FDSStack St; St.Id = W; R = Goods(S(), Sid, St, TEXT("worn")); R.Key = bCoat ? TEXT("coat") : TEXT("bag"); R.Sub = FDSState::Effects(W); R.UseText = TEXT("Take off"); R.Do = [this, Sid, bCoat] { if (!S().TakeOff(Sid, bCoat)) Toast(TEXT("Your pack would be too full."), TEXT("warn")); }; } X.Rows.Add(R); }
		}
		else
		{
			X.Panes[0].Title = TEXT("How you are"); struct FN { const TCHAR* Id; const TCHAR* Name; double V; const TCHAR* Say; const TCHAR* Verb; const TCHAR* Icon; }; const double Mx = S().MaxHp(Sid);
			const FN L[] = { { TEXT("health"), TEXT("Health"), P->Hp / Mx * 100, TEXT("Bandages and medkits heal wounds. A night's rest heals the rest."), TEXT("Treat"), TEXT("health") }, { TEXT("hunger"), TEXT("Food"), P->Hunger, TEXT("Hungry people tire faster and heal slower. At nothing, they starve."), TEXT("Eat"), TEXT("hunger") }, { TEXT("thirst"), TEXT("Water"), P->Thirst, TEXT("Thirst kills sooner than hunger does."), TEXT("Drink"), TEXT("thirst") }, { TEXT("fatigue"), TEXT("Rest"), 100 - P->Fatigue, TEXT("Sleep in the farmhouse. Tired arms swing slower."), TEXT(""), TEXT("tired") }, { TEXT("warmth"), TEXT("Warmth"), P->Warmth, TEXT("Fires, coats and a roof keep the cold off."), TEXT("Warm up"), TEXT("cold") }, { TEXT("morale"), TEXT("Morale"), P->Morale, TEXT("Hot food, a warm house and won fights lift it. Deaths don't."), TEXT(""), TEXT("survivor") } };
			for (const FN& N : L) { FDSRow R; Person(S(), Sid, R); R.Key = N.Id; R.Icon = N.Icon; R.Text = N.Name; R.Bar = N.V / 100; R.BarTint = Level(N.V / 100); R.Right = FString::FromInt(FMath::RoundToInt32(N.V)); R.Sub = N.Say; if (*N.Verb) { R.UseText = N.Verb; const FString K = N.Id; R.Do = [this, Sid, K] { if (S().ConsumeBest(Sid, K)) Play(TEXT("use")); else Toast(TEXT("You carry nothing for that."), TEXT("warn")); }; } X.Rows.Add(R); }
		}
	}; Menus.Open(M);
}

// ---------------------------------------------------------------- searching
void ADSWorld::OpenLoot(int32 I)
{
	if (!Area->Spots.IsValidIndex(I)) return; const FString Id = Area->Spots[I].Id; LootId = Id; FDSMenu M; M.Name = TEXT("loot"); M.Title = TEXT("Found"); M.bDetail = M.bWide = true; M.AltText = TEXT("Take everything");
	auto Find = [this, Id] { return Area->Spots.FindByPredicate([&](const FDSSpot& P) { return P.Id == Id; }); };
	auto Take = [this, Find](const FDSStack& What, int32 N) { FDSSpot* P = Find(); if (!P || !Player) return false; const int32 K = P->Items.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }); if (K < 0) return false; FDSStack St = What; const int32 Got = S().Give(Player->Id, P->Items, K, N); if (!Got) { Toast(TEXT("That won't fit in your pack."), TEXT("warn")); return false; } if (Net->Guest()) { St.Count = Got; FDSStore Out; Out.Add(St); Net->Ask(TEXT("took"), P->Id, 0, &Out); } Play(TEXT("pickup")); Rearm(); if (!P->Items.Num()) Menus.Close(); return true; };
	auto All = [this, Find, Take] { FDSSpot* P = Find(); if (!P) return; for (const FDSStack& St : TArray<FDSStack>(P->Items.All)) Take(St, St.Count); };
	M.Fill = [this, Find, Take, All](FDSMenu& X)
	{
		FDSSpot* P = Find(); if (!P || !Player) return; const FString Sid = Player->Id; P->Items.Sort(); FDSPane Here; Here.Title = TEXT("Here"); Here.Columns = 3; Here.Note = FDSState::WeightText(P->Items.Weight()); X.Panes = { Here, PackPane(S(), Sid, TEXT("Your pack"), 3) };
		if (P->Items.Num()) { FDSRow R; R.Key = TEXT("all"); R.Icon = TEXT("pack"); R.Text = R.UseText = TEXT("Take everything"); const double Free = S().Capacity(Sid) - S().PackWeight(Sid), W = P->Items.Weight(); R.Desc = W <= Free ? TEXT("It all fits in your pack.") : TEXT("It won't all fit. You take what you can carry."); if (W > Free) R.Tint = Amber; for (const FDSStack& It : P->Items.All) R.Facts.Add({ ItemName(It.Id), FString::FromInt(It.Count) }); R.Do = All; X.Rows.Add(R); }
		for (const FDSStack& It : P->Items.All) { const FDSStack St = It; FDSRow R = Goods(S(), Sid, It, TEXT("here")); if (!S().Room(Sid, It.Id)) { R.Help = TEXT("Too heavy to take. Make room in your pack first."); R.Tint = Amber; } R.UseText = TEXT("Take"); R.Do = [Take, St] { Take(St, St.Count); }; if (St.Count > 1) { R.MoreText = TEXT("Take some"); R.More = [this, Take, St] { OpenAmount(TEXT("How many?"), St.Id, FMath::Min(St.Count, S().Room(Player->Id, St.Id)), TEXT("Take"), [Take, St](int32 N) { Take(St, N); }); }; } X.Rows.Add(R); }
		FDSSurvivor* Q = Me(); Q->Pack.Sort(); for (const FDSStack& It : Q->Pack.All) { const FDSStack St = It; FDSRow R = Goods(S(), Sid, It, TEXT("pack")); R.Pane = 1; R.UseText = TEXT("Actions"); R.Do = [this, St] { OpenItem(St); }; if (!Net->Guest()) { R.MoreText = TEXT("Leave here"); R.More = [this, Find, St] { FDSSpot* P2 = Find(); FDSSurvivor* Me2 = Me(); const int32 K = Me2->Pack.All.IndexOfByPredicate([&](const FDSStack& V) { return V.Same(St); }); if (P2 && K >= 0) { P2->Items.Add(Me2->Pack.TakeAt(K, St.Count)); Play(TEXT("pickup")); } }; } X.Rows.Add(R); }
	};
	M.OnAlt = All; M.OnBack = [this, Find] { LootId.Empty(); FDSSpot* P = Find(); if (!P) return; const FDSStore Rest = P->Items; if (Net->Guest()) { Net->Ask(TEXT("left"), P->Id); P->bHasItems = Rest.Num() > 0; P->Items = FDSStore(); return; } LeaveLoot(P->Id, Rest); };
	Menus.Open(M);
}

// ---------------------------------------------------------------- the stash
void ADSWorld::OpenStash()
{
	FDSMenu M; M.Name = TEXT("stash"); M.Title = TEXT("Homestead stash"); M.bWide = M.bDetail = true;
	auto Get = [this](const FDSStack& What, int32 N) { if (Net->Guest()) { Net->Ask(TEXT("take"), What.Id, N); return; } const int32 I = S().Stash.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(What); }); if (I >= 0 && S().Give(Player->Id, S().Stash, I, N)) { Play(TEXT("pickup")); Rearm(); Net->Dirty(); } else Toast(TEXT("That won't fit in your pack."), TEXT("warn")); };
	M.Fill = [this, Get](FDSMenu& X)
	{
		FDSSurvivor* P = Me(); if (!P) return; const FString Sid = Player->Id; P->Pack.Sort(); S().Stash.Sort(); FDSPane St; St.Title = TEXT("Stash"); St.Columns = 4; St.Share = 1.3; St.Note = FString::Printf(TEXT("%d things"), S().Stash.Total()); St.Empty = TEXT("The stash is empty. What you put here feeds and builds the homestead."); X.Panes = { PackPane(S(), Sid, TEXT("Your pack"), 3), St };
		if (P->Pack.Num()) { FDSRow R; R.Key = TEXT("all"); R.Icon = TEXT("pack"); R.Text = TEXT("Put all away"); R.UseText = TEXT("Put all away"); R.Desc = TEXT("Everything in your pack goes in the stash. Weapons at hand stay with you."); R.Do = [this] { for (const FDSStack& I : TArray<FDSStack>(Me()->Pack.All)) PutAway(I, I.Count); }; X.Rows.Add(R); }
		for (const FDSStack& It : P->Pack.All) { const FDSStack W = It; FDSRow R = Goods(S(), Sid, It, TEXT("pack")); R.UseText = TEXT("Put away"); R.Do = [this, W] { PutAway(W, W.Count); }; if (W.Count > 1) { R.QuickText = TEXT("Put 1"); R.Quick = [this, W] { PutAway(W, 1); }; } R.MoreText = TEXT("More"); R.More = [this, W] { OpenItem(W); }; X.Rows.Add(R); }
		for (const auto& Kd : Kinds) { bool bHead = false; for (const FDSStack& It : S().Stash.All) { if (KindOf(It) != Kd[0]) continue; if (!bHead) { bHead = true; X.Rows.Add(Head(Kd[1], 1)); }
			const FDSStack W = It; FDSRow R = Goods(S(), Sid, It, TEXT("stash")); R.Pane = 1; const int32 Fit = FMath::Min(W.Count, S().Room(Sid, W.Id)); if (Fit < 1) { R.Help = TEXT("Too heavy for your pack right now."); R.Tint = Amber; } R.UseText = W.Count > 1 ? TEXT("Take some") : TEXT("Take"); R.Do = [this, Get, W, Fit] { if (Fit < 1) { Toast(TEXT("That won't fit in your pack."), TEXT("warn")); return; } OpenAmount(TEXT("How many?"), W.Id, Fit, TEXT("Take"), [Get, W](int32 N) { Get(W, N); }); };
			if (W.Count > 1) { R.QuickText = TEXT("Take 1"); R.Quick = [Get, W] { Get(W, 1); }; } if (W.Weapon() && W.Condition() < 0.995 && !Net->Guest() && S().WhyNotRepair(W).IsEmpty()) { R.MoreText = FString::Printf(TEXT("Mend, %d metal"), S().RepairScrap(W)); R.More = [this, W] { const int32 I = S().Stash.All.IndexOfByPredicate([&](const FDSStack& Q) { return Q.Same(W); }); if (I >= 0 && S().Repair(S().Stash.All[I])) Play(TEXT("hammer")); }; } X.Rows.Add(R); } }
	}; Menus.Open(M);
}

// ---------------------------------------------------------------- somebody's things, next to yours
void ADSWorld::OpenGear(const FString& Id)
{
	FDSMenu M; M.Name = TEXT("gear"); M.Title = FDSState::FullName(Id); M.bWide = M.bDetail = true;
	M.Fill = [this, Id](FDSMenu& X)
	{
		FDSSurvivor* P = S().Roster.Find(Id); FDSSurvivor* Q = Me(); if (!P || !Q) return; P->Pack.Sort(); Q->Pack.Sort(); X.Note = Str(FDSState::JobDef(P->Job), TEXT("name")); X.Panes = { PackPane(S(), Id, TEXT("Theirs"), 1), PackPane(S(), Player->Id, TEXT("Yours"), 1) };
		X.Rows.Add(Head(TEXT("Weapons"), 0, FString::Printf(TEXT("%d of 3"), P->Weapons.Num()))); for (int32 I = 0; I < P->Weapons.Num(); ++I) { FDSRow R = Goods(S(), Id, P->Weapons[I], TEXT("hand")); R.Key = FString::Printf(TEXT("hand%d"), I); R.bMark = S().Held(Id) == &P->Weapons[I]; R.Sub = Has(Weapon(P->Weapons[I].Id), TEXT("ammo")) ? FString::Printf(TEXT("%d loaded"), P->Weapons[I].Rounds) : FString(); R.Right = R.bMark ? TEXT("In hand") : TEXT(""); R.UseText = TEXT("Fight with this"); R.Do = [this, Id, I] { if (FDSSurvivor* V = S().Roster.Find(Id)) { V->Equipped = I; V->bGearSet = true; RearmFriend(Id); } }; R.QuickText = TEXT("Put in their pack"); R.Quick = [this, Id, I] { if (!S().Unequip(Id, I)) Toast(TEXT("Their pack is full."), TEXT("warn")); RearmFriend(Id); }; X.Rows.Add(R); }
		X.Rows.Add(Head(TEXT("Wearing"))); for (const bool bCoat : { false, true }) { const FString W = bCoat ? P->Coat : P->Backpack; FDSRow R; if (W.IsEmpty()) { R.Text = bCoat ? TEXT("No warm coat") : TEXT("No backpack"); R.bOn = false; } else { FDSStack St; St.Id = W; R = Goods(S(), Id, St, TEXT("worn")); R.Sub = FDSState::Effects(W); R.UseText = TEXT("Take off"); R.Do = [this, Id, bCoat] { if (!S().TakeOff(Id, bCoat)) Toast(TEXT("Their pack would be too full."), TEXT("warn")); }; } R.Key = bCoat ? TEXT("coat") : TEXT("bag"); X.Rows.Add(R); }
		X.Rows.Add(Head(TEXT("Pack"))); const FString Mine = Player->Id;
		auto Side = [&](FDSStore& From, const FString& Of, const FString& To, int32 Pane, const TCHAR* Verb) { for (const FDSStack& It : From.All) { const FDSStack W = It; FDSRow R = Goods(S(), To, It, Pane ? TEXT("mine") : TEXT("theirs")); R.Pane = Pane; if (Pane && !It.Weapon() && It.Expires) R.Sub = FString::Printf(TEXT("keeps %d days"), It.Expires - S().Day); else if (!It.Weapon()) R.Sub = FDSState::Effects(It.Id); R.UseText = Verb; const int32 Fit = FMath::Min(W.Count, S().Room(To, W.Id)); R.bOn = Fit > 0; if (!R.bOn) R.Help = Pane ? TEXT("Their pack is full.") : TEXT("Your pack is full.");
			auto Move = [this, Of, To, W](int32 N) { FDSSurvivor* V = S().Roster.Find(Of); const int32 K = V ? V->Pack.All.IndexOfByPredicate([&](const FDSStack& Z) { return Z.Same(W); }) : -1; if (K >= 0 && S().Give(To, V->Pack, K, N)) Play(TEXT("pickup")); Rearm(); }; R.Do = [this, Move, W, Fit, V2 = FString(Verb)] { OpenAmount(TEXT("How many?"), W.Id, Fit, V2, Move); };
			if (!Pane) { const bool bWear = Has(Item(W.Id), TEXT("capacity")) || Has(Item(W.Id), TEXT("insulation")); if (W.Weapon() || bWear || (FDSState::Usable(W.Id) && S().WhyNotUse(Of, W.Id).IsEmpty())) { R.MoreText = W.Weapon() ? TEXT("Carry at hand") : bWear ? TEXT("Wear") : TEXT("Have them use it"); R.More = [this, Of, W, bWear] { FDSSurvivor* V = S().Roster.Find(Of); const int32 K = V->Pack.All.IndexOfByPredicate([&](const FDSStack& Z) { return Z.Same(W); }); if (K < 0) return; if (W.Weapon()) { S().Equip(Of, K); RearmFriend(Of); } else if (bWear) S().Wear(Of, W.Id); else S().UseItem(Of, W.Id); Play(TEXT("use")); }; } } X.Rows.Add(R); } };
		Side(P->Pack, Id, Mine, 0, TEXT("Take")); Side(Q->Pack, Mine, Id, 1, TEXT("Give"));
	}; Menus.Open(M);
}
void ADSWorld::RearmFriend(const FString& Id) { for (auto& P : People) if (P->Id == Id && P->Kind == EDSKind::Friend && !P->bGone) P->Hold(S().HeldWeapon(Id)); }

// ---------------------------------------------------------------- where to go
void ADSWorld::OpenTravel()
{
	FDSMenu M; M.Name = TEXT("travel"); M.Title = TEXT("Where to?"); M.bDetail = M.bWide = true;
	M.Fill = [this](FDSMenu& X)
	{
		FDSPane A, B; A.Title = TEXT("Places"); A.Share = 1.4; B.Title = TEXT("Who comes along"); B.Note = FString::Printf(TEXT("%d of %d"), S().Followers().Num(), S().Slots(TEXT("expedition"))); B.Empty = TEXT("Nobody else is at the homestead yet."); X.Panes = { A, B }; X.Note = S().HordeText().IsEmpty() ? FString() : TEXT("Next horde: ") + S().HordeText();
		TArray<FJson> L = List(TEXT("areas")).FilterByPredicate([](const FJson& Q) { return Str(Q, TEXT("kind")) == TEXT("district"); }); L.StableSort([this](const FJson& P, const FJson& Q) { const bool a = S().AreaUnlocked(P), b = S().AreaUnlocked(Q); return a != b ? a : Num(P, TEXT("travel_minutes")) < Num(Q, TEXT("travel_minutes")); });
		const FString Goal2 = Goal().Quest; for (const FJson& D : L)
		{
			const FString Id = Str(D, TEXT("id")); const bool bOpen = S().AreaUnlocked(D); const FDSArea& Ar = S().Area(Id); const double Mi = Num(D, TEXT("travel_minutes"), 40), Dg = Num(D, TEXT("danger"), 1); FDSRow R; R.Key = Id; R.Icon = TEXT("map"); R.Text = Str(D, TEXT("name")); R.bOn = bOpen; R.Right = FString::Printf(TEXT("%d min"), int32(Mi)); int32 Nests = 0, Boxes = 0, Open = 0; TArray<FString> Lost; for (const FJson& It : Objs(D, TEXT("interactables"))) { const FString T = Str(It, TEXT("type")); if (T == TEXT("nest") && !Ar.Nests.Contains(Str(It, TEXT("id")))) ++Nests; if (T == TEXT("container")) { ++Boxes; Open += Ar.Looted.Contains(Str(It, TEXT("id"))); } if (T == TEXT("rescue") && !Ar.Rescued.Contains(Str(It, TEXT("survivor")))) Lost.Add(Str(It, TEXT("survivor"))); }
			R.Sub = !bOpen ? FString(TEXT("You don't know the way yet.")) : Ar.bReclaimed ? FString(TEXT("Reclaimed")) : !Ar.bVisited ? FString(TEXT("Not explored")) : FString::Printf(TEXT("%d nests left"), Nests); if (Ar.bReclaimed) R.Tint = Good; R.Desc = Str(D, TEXT("desc")); auto F = [&](const TCHAR* K, const FString& V, FLinearColor C = FLinearColor(0, 0, 0, 0)) { R.Facts.Add({ K, V, C }); };
			F(TEXT("Danger"), Ar.bReclaimed ? TEXT("Quiet") : Dg < 1.2 ? TEXT("Low") : Dg < 1.6 ? TEXT("Medium") : TEXT("High"), Ar.bReclaimed || Dg < 1.2 ? Good : Dg < 1.6 ? Amber : Bad); F(TEXT("You get there"), When(S(), Mi / 60)); F(TEXT("There and back"), FString::Printf(TEXT("%s h"), *One(Mi / 30))); if (bOpen && Ar.bVisited) { F(TEXT("Nests"), Nests ? FString::Printf(TEXT("%d left"), Nests) : FString(TEXT("All burned")), Nests ? Bad : Good); F(TEXT("Searched"), FString::Printf(TEXT("%d of %d places"), Open, Boxes)); if (Lost.Num()) F(TEXT("Someone is still out there"), FString(), Amber); }
			const FDSItems Y = Counts(D, TEXT("yields")); if (Y.Num()) { F(Ar.bReclaimed ? TEXT("Sends home each day") : TEXT("Once reclaimed, each day"), FString()); for (const auto& V : Y) F(*ItemName(V.Key), FString::Printf(TEXT("+%d"), V.Value), Ar.bReclaimed ? Good : FLinearColor(0, 0, 0, 0)); }
			if (S().RaidTonight()) R.Help = TEXT("A horde comes tonight. Whoever is home fights without you."); R.UseText = TEXT("Go"); R.Do = [this, Id] { auto Go = [this, Id] { Menus.CloseAll(); PendingArea = Id; }; if (S().RaidTonight()) OpenConfirm(TEXT("Leave now?"), TEXT("A horde comes tonight. The homestead would have to hold without you."), TEXT("Go anyway"), Go); else Go(); }; X.Rows.Add(R);
		}
		for (const FString& Id : S().Living()) { if (Id == Player->Id || Net->Taken(Id)) continue; FDSRow R; Person(S(), Id, R); R.Pane = 1; const bool bCome = S().Roster[Id].Job == TEXT("expedition"); R.bMark = bCome; const FString Why = bCome ? FString() : S().WhyNot(Id, TEXT("expedition")); R.bOn = Why.IsEmpty(); R.Right = bCome ? TEXT("Coming") : TEXT(""); R.Sub = R.bOn ? (bCome ? TEXT("Carries a ") + Str(Weapon(S().HeldWeapon(Id)), TEXT("name"), TEXT("bare hands")).ToLower() : TEXT("Now: ") + Str(FDSState::JobDef(S().Roster[Id].Job), TEXT("name"))) : Why; R.UseText = bCome ? TEXT("Stay home") : TEXT("Bring"); R.Do = [this, Id, bCome] { GiveJob(Id, bCome ? TEXT("idle") : TEXT("expedition")); }; if (!Net->Guest()) { R.MoreText = TEXT("Their gear"); R.More = [this, Id] { OpenGear(Id); }; } X.Rows.Add(R); }
	}; Menus.Open(M);
}

// ---------------------------------------------------------------- tasks
void ADSWorld::OpenJournal()
{
	FDSMenu M; M.Name = TEXT("journal"); M.Title = TEXT("Journal"); M.bWide = M.bDetail = true; M.Tabs = { TEXT("To do"), TEXT("Done"), TEXT("Past days") }; M.LastKey.Add(0, Goal().Quest);
	M.Fill = [this](FDSMenu& X)
	{
		X.Panes = { FDSPane() }; X.Panes[0].Empty = X.Tab == 1 ? TEXT("Nothing finished yet.") : X.Tab ? TEXT("The first report comes at dawn.") : TEXT("Nothing left to do."); X.Note = FString::Printf(TEXT("Day %d, %s"), S().Day, *Str(S().Season(), TEXT("name"))); if (X.Tab == 2) { for (int32 I = S().Reports.Num() - 1; I >= 0; --I) { const FDSReport& Rp = S().Reports[I]; FDSRow R; R.Key = FString::Printf(TEXT("d%d"), Rp.Day); R.Icon = TEXT("journal"); R.Text = FString::Printf(TEXT("Day %d"), Rp.Day); R.Right = Rp.Season; R.Sub = Rp.Lines.Num() ? Rp.Lines[0] : FString(); for (const FString& Ln : Rp.Lines) R.Facts.Add({ Ln, FString(), Plain }); X.Rows.Add(R); } return; }
		const FString On = Goal().Quest; for (const auto& Q : S().Quests) if (Q.Value.bDone == (X.Tab == 1))
		{
			const FJson D = Entry(TEXT("quests"), Q.Key); const auto Ob = Objs(D, TEXT("objectives")); FDSRow R; R.Key = Q.Key; R.Icon = TEXT("journal"); R.Text = Str(D, TEXT("title")); R.Desc = Str(D, TEXT("desc")); R.Facts.Add({ TEXT("Steps"), FString() }); int32 Got = 0; for (int32 I = 0; I < Ob.Num(); ++I) { const int32 N = int32(Num(Ob[I], TEXT("count"), 1)), Pg = Q.Value.bDone ? N : Q.Value.Progress.IsValidIndex(I) ? FMath::Min(N, Q.Value.Progress[I]) : 0; const bool bOk = Pg >= N; Got += bOk; R.Facts.Add({ Str(Ob[I], TEXT("text")), bOk ? FString(TEXT("Done")) : N > 1 ? FString::Printf(TEXT("%d of %d"), Pg, N) : FString(TEXT("To do")), bOk ? Good : Amber, N > 1 && !bOk ? double(Pg) / N : -1.0 }); }
			const FJson Rw = Obj(D, TEXT("rewards")); if (const FDSItems It = Counts(Rw, TEXT("items")); It.Num()) { R.Facts.Add({ TEXT("Reward"), FString() }); for (const auto& V : It) { R.Facts.Add({ ItemName(V.Key), FString::FromInt(V.Value) }); R.Chips.Add({ V.Key, FString::FromInt(V.Value) }); } }
			if (!X.Tab) { const FDSGoal G = GoalOf(Q.Key); R.Sub = G.Text; if (!G.Text.IsEmpty()) R.Facts.Insert({ TEXT("Next: ") + G.Text, FString(), Amber }, 0); R.bMark = On == Q.Key; R.Right = R.bMark ? FString(TEXT("On the map")) : FString::Printf(TEXT("%d of %d"), Got, Ob.Num()); const FString Id = Q.Key; R.UseText = TEXT("Show on the map"); R.Do = [this, Id] { S().Tracked = Id; }; } else R.Right = TEXT("Done"); X.Rows.Add(R);
		}
	}; Menus.Open(M);
}

// ---------------------------------------------------------------- the planning table
void ADSWorld::OpenPlans()
{
	FDSMenu M; M.Name = TEXT("plans"); M.Title = TEXT("Planning table"); M.bWide = M.bDetail = true; M.Tabs = { TEXT("Build"), TEXT("People"), TEXT("Jobs"), TEXT("Workshop"), TEXT("Stores"), TEXT("Homestead") };
	M.Fill = [this](FDSMenu& X)
	{
		X.Panes = { FDSPane() }; X.Note = S().HordeText().IsEmpty() ? FString() : TEXT("Next horde: ") + S().HordeText(); FDSPane& Pn = X.Panes[0]; const int32 T = X.Tab;
		if (T == 0)
		{
			const int32 Bu = S().CountJob(TEXT("build")); Pn.Title = S().WallWarning(); Pn.Note = Bu ? FString::Printf(TEXT("%d building, %d%% speed"), Bu, int32(S().BuildSpeed() * 100)) : FString(TEXT("Nobody is on building"));
			TArray<FJson> L = List(TEXT("buildings")); auto Rank = [this](const FJson& B) { const FString Id = Str(B, TEXT("id")); const FDSBuilding St = S().Buildings.FindRef(Id); const FJson N = S().LevelDef(Id, St.Level + 1); if (St.Target > St.Level) return 0; if (!N) return 5; if (Id == TEXT("palisade") && !St.Level) return 1; return !S().Unlock(Id) ? 4 : S().CanAfford(Counts(N, TEXT("cost"))) ? 2 : 3; }; L.StableSort([&](const FJson& A, const FJson& B) { return Rank(A) < Rank(B); });
			for (const FJson& B : L)
			{
				const FString Id = Str(B, TEXT("id")); const FDSBuilding St = S().Buildings.FindRef(Id); const FJson Cur = S().LevelDef(Id, St.Level), Next = S().LevelDef(Id, St.Level + 1); FDSRow R; R.Key = Id; R.Icon = Sign(Id); R.Desc = Str(B, TEXT("desc")); const int32 Lv = Objs(B, TEXT("levels")).Num() - 1; const FString Was = Str(Cur, TEXT("name"), Id); FString Gain; R.Text = Next ? Str(Next, TEXT("name")) : Was; R.Facts.Add({ TEXT("Now"), Was }); R.Facts.Add({ TEXT("Stage"), FString::Printf(TEXT("%d of %d"), St.Level, Lv) }); Rewards(R, Cur, Next, Gain); const double Sp = FMath::Max(0.1, S().BuildSpeed());
				if (St.Target > St.Level) { const double Hr = (St.Hours - St.Progress) / Sp; R.Bar = St.Progress / FMath::Max(1.0, St.Hours); R.Right = Hrs(Hr) + TEXT(" left"); R.Sub = TEXT("Being built. ") + Gain; R.Facts.Add({ TEXT("Finished"), When(S(), Hr), Good }); R.bMark = true; R.UseText = TEXT("Send people"); R.Do = [this] { OpenWho(TEXT("build")); }; R.Help = TEXT("More builders finish it sooner."); X.Rows.Add(R); continue; }
				if (!Next) { R.Sub = TEXT("As good as it gets."); R.Right = TEXT("Finished"); R.Tint = Good; X.Rows.Add(R); continue; }
				const FDSItems C = Counts(Next, TEXT("cost")); const bool bOpen = S().Unlock(Id); const double Hr = Num(Next, TEXT("hours"), 1) / Sp; R.Chips = Costs(S(), C); R.Sub = !bOpen ? S().UnlockText(Id) : FString::Printf(TEXT("From %s. "), *Was.ToLower()) + Gain; R.Right = Hrs(Hr); R.Facts.Add({ TEXT("Would be finished"), When(S(), Hr) }); R.Facts.Add({ TEXT("Cost"), FString() }); for (const auto& V : C) { const int32 Hv = S().Count(V.Key); R.Facts.Add({ ItemName(V.Key), FString::Printf(TEXT("%d, have %d"), V.Value, Hv), Hv >= V.Value ? Good : Bad }); }
				R.bOn = bOpen && S().CanAfford(C); R.Help = !bOpen ? S().UnlockText(Id) : Short(S(), C); R.UseText = TEXT("Build"); R.Do = [this, Id] { if (Net->Guest()) Net->Ask(TEXT("build"), Id); else S().StartBuild(Id); Play(TEXT("hammer")); }; X.Rows.Add(R);
			}
		}
		else if (T == 1)
		{
			const auto L = S().Living(); Pn.Title = FString::Printf(TEXT("%d people"), L.Num()); Pn.Note = FString::Printf(TEXT("%d beds"), S().Beds());
			for (const FString& Id : L)
			{
				FDSRow R; Person(S(), Id, R); const FDSSurvivor& P = S().Roster[Id]; const auto Ail = S().Ails(Id); const FString Job = Str(FDSState::JobDef(P.Job), TEXT("name")), Ex = S().Expect(Id, P.Job); if (Id == Player->Id) { R.Right = TEXT("You"); R.Sub = FString::Join(Ail, TEXT(", ")); R.UseText = TEXT("Your pack"); R.Do = [this] { OpenPack(); }; X.Rows.Add(R); continue; } if (Net->Taken(Id)) { R.Right = TEXT("A friend plays them"); X.Rows.Add(R); continue; }
				R.Right = Job; R.Sub = P.Away > 0 ? FString::Printf(TEXT("Out scavenging. Back in about %d h."), FMath::Max(1, FMath::CeilToInt32(P.Away))) : Ail.Num() ? FString::Join(Ail, TEXT(", ")) + (Ex.IsEmpty() ? TEXT("") : TEXT(". ") + Ex) : Ex.IsEmpty() ? Str(FDSState::JobDef(P.Job), TEXT("desc")) : Ex; R.Facts.Insert({ TEXT("Job"), Job + (S().OnShift(Id) ? TEXT(", at work") : P.Away > 0 ? TEXT(", away") : TEXT(", off shift")) }, 0); if (Ail.Num()) R.Tint = Amber; R.UseText = TEXT("Change job"); R.Do = [this, Id] { OpenJobs(Id); }; if (!Net->Guest() && P.Away <= 0) { R.QuickText = TEXT("Their gear"); R.Quick = [this, Id] { OpenGear(Id); }; } X.Rows.Add(R);
			}
		}
		else if (T == 2)
		{
			Pn.Title = TEXT("Who does what"); for (const FJson& J : List(TEXT("jobs"))) { const FString K = Str(J, TEXT("id")), B = Str(J, TEXT("building")); FDSRow R; R.Key = K; R.Icon = K == TEXT("guard") ? TEXT("defense") : K == TEXT("rest") ? TEXT("beds") : K == TEXT("medic") ? TEXT("medicine") : K == TEXT("cook") ? TEXT("food") : K == TEXT("farm") ? TEXT("seeds") : K == TEXT("timber") ? TEXT("wood") : K == TEXT("craft") ? TEXT("craft") : K == TEXT("scavenge") ? TEXT("pack") : K == TEXT("build") ? TEXT("build") : TEXT("survivor"); R.Text = Str(J, TEXT("name")); R.Desc = Str(J, TEXT("desc")); TArray<FString> Who; TMap<FString, double> Sum; for (const FString& Id : S().Living()) if (Id != S().Player && S().Roster[Id].Job == K) { Who.Add(FDSState::FullName(Id)); R.Facts.Add({ FDSState::FullName(Id), S().Expect(Id, K) }); for (const auto& Y : S().Yield(Id, K)) Sum.FindOrAdd(Y.Key) += Y.Value; }
				const int32 N = S().Slots(K); R.Right = N >= 0 ? FString::Printf(TEXT("%d of %d"), Who.Num(), N) : FString::FromInt(Who.Num()); R.Sub = Who.Num() ? FString::Join(Who, TEXT(", ")) : FString(TEXT("Nobody")); for (const auto& Y : Sum) if (Y.Value >= 0.05) R.Chips.Add({ Y.Key, TEXT("+") + One(Y.Value) + TEXT(" a day") }); if (const int32 Need = int32(Num(J, TEXT("min_level"))); !B.IsEmpty() && S().Level(B) < Need) { R.bOn = false; R.Help = FString::Printf(TEXT("Build the %s first."), *Str(Entry(TEXT("buildings"), B), TEXT("name"), B).ToLower()); } const double A = Num(J, TEXT("start")), E = Num(J, TEXT("end"), 24); auto Ck = [](double H) { const int32 V = int32(H) % 24; return FString::Printf(TEXT("%d %s"), V % 12 ? V % 12 : 12, V < 12 ? TEXT("AM") : TEXT("PM")); }; R.Facts.Add({ TEXT("Hours"), E - A >= 24 ? FString(TEXT("All day")) : Ck(A) + TEXT(" to ") + Ck(E) }); if (Has(J, TEXT("skill"))) R.Facts.Add({ TEXT("Skill"), Str(J, TEXT("skill")) }); R.UseText = TEXT("Choose who"); R.Do = [this, K] { OpenWho(K); }; X.Rows.Add(R); }
		}
		else if (T == 3)
		{
			const int32 Ti = int32(S().Bonus(TEXT("craft_tier"))); Pn.Title = Ti ? Str(S().LevelDef(TEXT("workshop"), S().Level(TEXT("workshop"))), TEXT("name")) : FString(TEXT("Made by hand")); for (const FDSRecipe& Rc : S().Recipes()) { const FString Id = Rc.Item; int32 Can = 999; for (const auto& C : Rc.Needs) Can = FMath::Min(Can, S().Count(C.Key) / FMath::Max(1, C.Value)); FDSStack St = S().Fresh(Id, 1); FDSRow R = Goods(S(), Player->Id, St, TEXT("make")); R.Key = TEXT("make/") + Id; R.Bar = -1; R.Chips = Costs(S(), Rc.Needs); const bool bTi = Ti >= Rc.Tier; R.Sub = FString::Printf(TEXT("Makes %d. You have %d."), Rc.Gives, S().Count(Id) + Me()->Pack.Count(Id)); R.Right = !bTi ? FString(TEXT("Locked")) : Can ? FString::Printf(TEXT("Can make %d"), Can * Rc.Gives) : FString(); R.bOn = bTi && Can > 0; R.Help = !bTi ? FString::Printf(TEXT("Needs the %s."), *Str(S().LevelDef(TEXT("workshop"), Rc.Tier), TEXT("name"), TEXT("workshop")).ToLower()) : Short(S(), Rc.Needs);
				auto Mk = [this, Id](int32 N) { if (Net->Guest()) { for (int32 I = 0; I < N; ++I) Net->Ask(TEXT("craft"), Id); return; } bool b = false; for (int32 I = 0; I < N && S().Craft(Id, Player->Id); ++I) b = true; if (b) Play(TEXT("hammer")); }; R.UseText = TEXT("Make"); R.Do = [Mk] { Mk(1); }; if (R.bOn && Can > 1) { R.QuickText = TEXT("Make more"); R.Quick = [this, Mk, Can, Id] { OpenAmount(TEXT("How many batches?"), Id, FMath::Min(Can, 50), TEXT("Make"), Mk); }; } X.Rows.Add(R); }
		}
		else if (T == 4)
		{
			const auto Fl = S().Flows(); struct FL { const TCHAR* Id; const TCHAR* Name; const TCHAR* Say; }; const FL L[] = { { TEXT("food"), TEXT("Food"), TEXT("Everyone eats at dawn.") }, { TEXT("drink"), TEXT("Water"), TEXT("Everyone drinks at dawn.") }, { TEXT("firewood"), TEXT("Firewood"), TEXT("Burned on cold nights.") }, { TEXT("wood"), TEXT("Wood"), TEXT("For building and mending the wall.") }, { TEXT("parts"), TEXT("Parts"), TEXT("For the workshop and better buildings.") } }; X.Rows.Add(Head(TEXT("Each day")));
			for (const FL& N : L) { const FDSFlow* F = Fl.Find(N.Id); if (!F) continue; const double D = F->Days(); FDSRow R; R.Key = N.Id; R.Icon = N.Id == FString(TEXT("drink")) ? TEXT("water") : N.Id; R.Text = N.Name; R.Right = FString::FromInt(F->Have); R.Sub = FString::Printf(TEXT("+%s in, -%s used. "), *One(F->In), *One(F->Use)) + (D < 0 ? FString(TEXT("It lasts.")) : D < 1 ? FString(TEXT("Gone by tomorrow.")) : FString::Printf(TEXT("Lasts %d days."), int32(D))); R.Desc = N.Say; if (D >= 0) { R.Bar = FMath::Min(1.0, D / 10); R.BarTint = D < 2 ? Bad : D < 5 ? Amber : Good; if (D < 2) R.Tint = Bad; } R.Facts.Add({ TEXT("In the stash"), FString::FromInt(F->Have) }); R.Facts.Add({ TEXT("Coming in"), TEXT("+") + One(F->In), Good }); R.Facts.Add({ TEXT("Used"), TEXT("-") + One(F->Use), F->Use > 0 ? Amber : FLinearColor(0, 0, 0, 0) }); if (FString(N.Id) == TEXT("food") || FString(N.Id) == TEXT("drink")) { int32 Bad2 = 0; for (const FDSStack& I : S().Stash.All) if (Str(Item(I.Id), TEXT("category")) == N.Id) { R.Facts.Add({ ItemName(I.Id), FString::Printf(TEXT("%d"), I.Count) + (I.Expires ? FString::Printf(TEXT(", %d d left"), I.Expires - S().Day) : FString()) }); if (I.Expires && I.Expires - S().Day <= 2) Bad2 += I.Count; } if (Bad2) R.Help = FString::Printf(TEXT("%d will rot within two days."), Bad2); } X.Rows.Add(R); }
			FString Was; for (const auto& Kd : Kinds) for (const FDSStack& It : S().Stash.All) if (KindOf(It) == Kd[0]) { if (Was != Kd[0]) { Was = Kd[0]; X.Rows.Add(Head(Kd[1])); } FDSRow R = Goods(S(), Player->Id, It, TEXT("stash")); if (It.Count == 1) R.Right = TEXT("1"); R.Sub = It.Weapon() ? FString() : FDSState::Effects(It.Id); X.Rows.Add(R); }
		}
		else
		{
			auto Add = [&](const TCHAR* K, const TCHAR* Ic, const FString& Tx, const FString& Rt, const FString& Sb, FLinearColor C = FLinearColor(0, 0, 0, 0), double B = -1) -> FDSRow& { FDSRow R; R.Key = K; R.Icon = Ic; R.Text = Tx; R.Right = Rt; R.Sub = Sb; R.Bar = B; R.BarTint = R.Tint = C; return X.Rows.Add_GetRef(R); }; const double Mw = S().MaxWallHp(), Wh = Mw > 0 ? S().WallHp() / Mw : 0, Df = S().Defense() + S().Barricade(), Th = S().RaidThreat() * 3;
			{ FDSRow& R = Add(TEXT("wall"), TEXT("defense"), TEXT("Wall"), Mw > 0 ? FString::Printf(TEXT("%d%%"), int32(Wh * 100)) : FString(TEXT("None")), Mw > 0 ? TEXT("Mend broken parts with wood, right at the wall.") : TEXT("Build one before a horde finds us."), Level(Wh), Wh); for (int32 I = 0; I < S().Wall.Sections.Num(); ++I) if (S().Broken(I)) R.Facts.Add({ S().Wall.SectionName(I), TEXT("Broken"), Bad }); }
			{ FDSRow& R = Add(TEXT("def"), TEXT("defense"), TEXT("Defense"), FString::Printf(TEXT("%d against %d"), int32(Df), int32(Th)), Df >= Th ? TEXT("We should hold the next horde.") : TEXT("The next horde is stronger than we are."), Df >= Th ? Good : Bad, Th > 0 ? FMath::Min(1.0, Df / Th) : 1.0); R.Facts.Add({ TEXT("From buildings and guards"), FString::FromInt(int32(S().Defense())) }); R.Facts.Add({ TEXT("From barricades"), FString::FromInt(int32(S().Barricade())) }); R.Facts.Add({ TEXT("Guards"), FString::Printf(TEXT("%d of %d"), S().CountJob(TEXT("guard")), S().Slots(TEXT("guard"))) }); R.UseText = TEXT("Choose guards"); R.Do = [this] { OpenWho(TEXT("guard")); }; }
			const int32 Np = S().Living().Num(), Wi = S().DaysUntilWinter(); double Mo = 0; for (const FString& Id : S().Living()) Mo += S().Roster[Id].Morale / FMath::Max(1, Np); Add(TEXT("beds"), TEXT("beds"), TEXT("Beds"), FString::Printf(TEXT("%d for %d people"), S().Beds(), Np), Np > S().Beds() ? TEXT("Someone sleeps on the floor.") : TEXT("Everyone has a bed."), Np > S().Beds() ? Amber : Good); Add(TEXT("mood"), TEXT("survivor"), TEXT("Morale"), FString::FromInt(int32(Mo)), TEXT("How people feel about staying."), Level(Mo / 100), Mo / 100);
			{ FDSRow& R = Add(TEXT("season"), TEXT("sun"), Str(S().Season(), TEXT("name")), FString::Printf(TEXT("Day %d"), S().DayOfSeason()), Wi ? FString::Printf(TEXT("Winter in %d days."), Wi) : FString(TEXT("It is winter.")), !Wi || Wi < 6 ? Amber : FLinearColor(0, 0, 0, 0)); R.Facts.Add({ TEXT("Weather"), S().Weather }); R.Facts.Add({ TEXT("Firewood for winter"), FString::FromInt(S().Count(TEXT("firewood"))) }); R.Facts.Add({ TEXT("Preserved food"), FString::FromInt(S().CountTag(TEXT("preserved"))) }); }
			X.Rows.Add(Head(TEXT("So far"))); Add(TEXT("kills"), TEXT("fists"), TEXT("The dead put down"), FString::FromInt(S().Kills), FString()); Add(TEXT("raids"), TEXT("moon"), TEXT("Hordes survived"), FString::FromInt(S().RaidsDone), FString()); Add(TEXT("lost"), TEXT("survivor"), TEXT("People lost"), FString::FromInt(S().Deaths), FString());
		}
	}; Menus.Open(M);
}
