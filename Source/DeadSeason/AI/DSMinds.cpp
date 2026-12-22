// What people do. The State Trees in /Game/AI choose between these; this file says how each one looks and when it is over.
#include "AI/DSMind.h"
#include "AI/DSWork.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "StateTree.h"
#include "StateTreeExecutionContext.h"
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSNet.h"
#include "World/DSStrike.h"
#include "World/DSWorld.h"

using namespace DSData;
static const double Walk = 4.3;
static double Rnd(double A, double B) { return A + (B - A) * FMath::FRand(); }
static FVector2D Flat(const FVector& V) { return FVector2D(V.X, V.Y); }
static double D2(const FVector& A, const FVector& B) { return FVector::Dist2D(A, B) / 100; }          // metres
static double SkillOf(const FString& Sid, const TCHAR* K) { return Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("skills")), K, 2); }
static double Affinity(const FString& Sid, const FJson& W) { return Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("affinity")), *Str(W, TEXT("class"), TEXT("blunt")), 1); }
static bool Armed(const FString& W) { return !W.IsEmpty() && W != TEXT("fists"); }
static FJson Trade(const ADSPerson* P) { return Entry(TEXT("behaviors"), Str(P->Data, TEXT("behavior"))); }

// ---------------------------------------------------------------- running the trees
void ADSWorld::Think(ADSPerson* P, float Dt)
{
	TObjectPtr<UStateTree>& T = P->Kind == EDSKind::Dead ? InfectedMind : SurvivorMind;
	if (!T) T = LoadObject<UStateTree>(nullptr, P->Kind == EDSKind::Dead ? TEXT("/Game/AI/ST_Infected.ST_Infected") : TEXT("/Game/AI/ST_Survivor.ST_Survivor"));
	if (!T || !T->IsReadyToRun()) { static bool bOnce = false; if (!bOnce) { bOnce = true; UE_LOG(LogTemp, Error, TEXT("No State Tree to think with. Run Tools/minds.sh.")); } return; }
	FStateTreeExecutionContext C(*P, *T, P->Brain); if (!C.IsValid()) return;
	if (!P->bAwake) { P->bAwake = true; C.Start(); } C.Tick(Dt);
}
bool ADSWorld::Is(ADSPerson* P, EDSAsk A) const
{
	const ADSPerson* X = P->Target.Get(); const bool bX = X && !X->bGone; const FDSSurvivor* M = P->Kind == EDSKind::Dead ? nullptr : S().Roster.Find(P->Id); const FString Job = M ? M->Job : FString(); const bool bMine = Job == TEXT("expedition"), bHome = Home(); const double Hr = S().Hour();
	switch (A)
	{
	case EDSAsk::Leaving: return P->bLeaving; case EDSAsk::Rushing: return P->SpecialT >= 0; case EDSAsk::Striking: return P->StrikeT >= 0;
	case EDSAsk::SeesPrey: return bX && P->Lost < 1.2; case EDSAsk::LostPrey: return bX; case EDSAsk::InHorde: return P->bRaid && bRaid; case EDSAsk::Heard: return P->bHeard;
	case EDSAsk::AtWall: { FVector V; if (!P->bRaid || !bRaid || !WallUp() || P->RaidSpot.IsZero()) return false; const FVector2D L = ToData(P->GetActorLocation()); return !S().Wall.Inside(L) && S().Wall.Distance(L) < 2.6 && (P->Stuck > 0.6 || D2(P->GetActorLocation(), P->RaidSpot) < 1.4 || P->Doing == EDSDo::Batter) && !Route(P, ToWorld(S().Wall.Center), V); }
	case EDSAsk::GoingOut: return bHome && M && M->Away > 0;
	case EDSAsk::OnWatch: return bHome && Job == TEXT("guard") && (bRaid || S().OnShift(P->Id));
	case EDSAsk::Threatened: return bX && P->Kind == EDSKind::Friend;
	case EDSAsk::Afraid: return bHome && !bMine && (bRaid || P->ScareT > 0);
	case EDSAsk::ToldToStay: return bMine && P->bStay; case EDSAsk::WithYou: return bMine;
	case EDSAsk::AtWork: { FVector V; const FJson J = FDSState::JobDef(Job); return bHome && Has(J, TEXT("act")) && S().OnShift(P->Id) && Works && Works->Find(Str(J, TEXT("place")), V); }
	case EDSAsk::Bedtime: return bHome && (Job == TEXT("guard") ? Hr >= 7.5 && Hr < 15 : Hr >= 21.5 || Hr < 6);
	default: return true;
	}
}
void ADSWorld::Begin(ADSPerson* P, EDSDo D)
{
	P->Doing = D; P->Phase = 0; P->PhaseT = 0; P->bWalking = false; P->NoWayT = 0;
	switch (D)
	{
	case EDSDo::Strike: P->bStruck = false; P->Swing(float(P->StrikeLen)); break;
	case EDSDo::Search: P->Goal = P->SeenAt; P->T = 0; break;
	case EDSDo::Investigate: P->T = 0; break;
	case EDSDo::Wander: P->Goal = P->GetActorLocation(); P->T = Rnd(0, 3); break;
	case EDSDo::March: P->PhaseT = Rnd(0, 0.5); break;
	default: break;
	}
}
void ADSWorld::Finish(ADSPerson* P, EDSDo D)
{
	if (D == EDSDo::Investigate) P->bHeard = false; if (D == EDSDo::Search && P->Lost >= 1.2) { P->Target.Reset(); P->Home = P->GetActorLocation(); }
	if (P->Kind != EDSKind::Dead) { P->Lie(false); P->Carry(FString()); P->bUp = false; }
}
bool ADSWorld::Act(ADSPerson* P, EDSDo D, float Dt) { return P->Kind == EDSKind::Dead ? ActDead(P, D, Dt) : ActFriend(P, D, Dt); }

// ---------------------------------------------------------------- the infected
double ADSWorld::Pace(const ADSPerson* Z) const { return Num(Z->Data, TEXT("speed"), 1.7) * (S().IsNight() ? Num(Z->Data, TEXT("night_speed_mult"), 1.3) : 1) * Num(S().Season(), TEXT("move_mult"), 1); }
void ADSWorld::Alert(ADSPerson* Z, const FVector& At) { if (!Z || Z->bGone || Z->bLeaving) return; Z->Goal = Area->Grid.Nearest(At); Z->bHeard = true; if (Z->Doing == EDSDo::Investigate) Z->T = 0; }
/** Sight reaches ahead, not through walls or out of the back of the head; right beside them they always know. A torch carries further. */
bool ADSWorld::Notices(const ADSPerson* Z, const ADSPerson* X, double Sight) const
{
	const FVector To = X->GetActorLocation() - Z->GetActorLocation(); const double L = To.Size2D() / 100; if (To.Z > 200 || L > Sight * (X->bLight ? 1.4 : 1)) return false;
	const bool bKnown = Z->Target.Get() == X; if (L > 2.2 && !bKnown && (To.GetSafeNormal2D() | Z->GetActorForwardVector()) < 0.35) return false; return Reach(Z, X);
}
void ADSWorld::Sense(ADSPerson* Z, float Dt)
{
	const FJson D = Z->Data, B = Trade(Z); const FVector P = Z->GetActorLocation(); ADSPerson* X = Z->Target.Get(); FVector Way; if (X && X->bGone) { Z->Target.Reset(); X = nullptr; }
	const double Ambush = Num(B, TEXT("ambush_range")), Sight = Ambush > 0 && !X ? Ambush : Num(D, TEXT("sight"), 12) * (S().IsNight() ? 0.75 : 1); ADSPerson* Best = nullptr; double Bd = 1e9;
	for (auto& Q : People) if (Q->Kind != EDSKind::Dead && !Q->bGone) if (const double L = D2(Q->GetActorLocation(), P) * (Q == X ? 0.75 : 1); L < Bd && Notices(Z, Q, Sight) && Route(Z, Q->GetActorLocation(), Way)) { Bd = L; Best = Q; }
	if (Best)
	{
		if (Best != X) { Play(TEXT("groan"), &P); for (auto& Q : People) if (Q != Z && Q->Kind == EDSKind::Dead && !Q->bGone && !Q->Target.IsValid() && !Q->bHeard && D2(Q->GetActorLocation(), P) < 9 && Flag(Trade(Q), TEXT("investigate"), true)) Alert(Q, Best->GetActorLocation()); }          // the others nearby turn to look
		Z->Target = Best; Z->Lost = 0; Z->SeenAt = Best->GetActorLocation(); Z->bHeard = false;
	}
	else if (X)
	{
		Z->Lost += Dt; if (Z->Lost < 1.2) Z->SeenAt = X->GetActorLocation(); if (Z->Lost > 1.2 + Num(B, TEXT("give_up_time"), 8) || !Route(Z, Z->SeenAt, Way)) { Z->Target.Reset(); Z->Home = P; }
	}
	if ((!Z->Target.IsValid() || Z->Lost > 1.2) && Flag(B, TEXT("investigate"), true) && !Z->bRaid) { double Sc = 0; for (const FDSNoise& N : Noises) if (const double V = N.Radius * Num(D, TEXT("hearing"), 1) - D2(N.Pos, P); N.Until > Now && V > Sc) { Sc = V; Z->Target.Reset(); Alert(Z, N.Pos); } }
	// spread round whoever they're after instead of queueing at one point
	Z->Ring = FVector::ZeroVector; if (Best && Bd < 5)
	{
		const FVector C = Best->GetActorLocation(); double Ang = FMath::Atan2(P.Y - C.Y, P.X - C.X); for (const auto& Q : People) if (Q != Z && Q->Kind == EDSKind::Dead && !Q->bGone && Q->Target.Get() == Best && D2(Q->GetActorLocation(), C) < D2(P, C)) { const FVector V = Q->GetActorLocation() - C; const double Df = FMath::FindDeltaAngleRadians(FMath::Atan2(V.Y, V.X), Ang); if (FMath::Abs(Df) < 0.65) Ang += (Df < 0 ? -1 : 1) * (0.65 - FMath::Abs(Df)); }
		const FVector R(FMath::Cos(Ang), FMath::Sin(Ang), 0); if (const FVector At = C + R * Num(D, TEXT("attack_range"), 1.3) * 80; Area->Grid.Open(At) && Area->Grid.Sees(P, At)) Z->Ring = At - C;
	}
}
void ADSWorld::StepDead(ADSPerson* Z, float Dt)
{
	const FVector P = Z->GetActorLocation(); Z->T += Dt; Z->Cooldown -= Dt; Z->SpecialCd -= Dt; if ((Z->GroanT -= Dt) <= 0) { Z->GroanT = Rnd(5, 14); Play(TEXT("groan"), &P, 0.7f); }
	if ((Z->PlanT -= Dt) <= 0) { const float Gap = 0.15f; Z->PlanT = Gap + Rnd(0, 0.03); if (!Z->bLeaving && Z->StrikeT < 0) Sense(Z, Gap); }
	Think(Z, Dt);
	if (!Z->bRaid && WallUp() && !S().Wall.Inside(ToData(P)) && S().Wall.Inside(ToData(Z->GetActorLocation()))) Z->SetActorLocation(P);          // the ordinary dead never get in
	Z->Animate(Dt, false);
}
/** Walks there. False when the wall is in the way. */
bool ADSWorld::Stalk(ADSPerson* Z, const FVector& To, double Speed, float Dt) { FVector Way; if (!Route(Z, To, Way)) { Z->Move(FVector2D::ZeroVector, 0, Dt, Area); return false; } WalkTo(Z, Way, Speed, Dt); return true; }
bool ADSWorld::ActDead(ADSPerson* Z, EDSDo Do, float Dt)
{
	const FJson D = Z->Data, B = Trade(Z); const FVector P = Z->GetActorLocation(); const double Sp = Pace(Z), Rate = FMath::Max(0.2, Num(D, TEXT("attack_rate"), 0.8)), Range = Num(D, TEXT("attack_range"), 1.3), Dmg = Num(D, TEXT("damage"), 10) * (1 + 0.03 * S().Day);
	ADSPerson* X = Z->Target.Get(); if (X && X->bGone) X = nullptr; auto Stand = [&] { Z->Move(FVector2D::ZeroVector, 0, Dt, Area); };
	switch (Do)
	{
	case EDSDo::Leave:
	{
		if (Z->Goal.IsZero() || Z->Phase == 0) { Z->Phase = 1; const FVector C = ToWorld(S().Wall.Center); Z->Goal = Area->Grid.Nearest(C + (P - C).GetSafeNormal2D() * 5000, 20); }
		Z->Target.Reset(); WalkTo(Z, Z->Goal, Sp * 0.8, Dt); return true;
	}
	case EDSDo::Rush:          // a moment's warning, then straight ahead: step aside and it goes past
	{
		const bool bCharge = Flag(B, TEXT("charge")); const double Tell = bCharge ? 0.6 : 0.32, Go = bCharge ? 0.8 : 0.36, Rest = bCharge ? 0.7 : 0.3; Z->SpecialT += Dt;
		if (Z->SpecialT < Tell) { Stand(); if (X) { const FVector To = X->GetActorLocation() - P; Z->Face(To, Dt, 14); Z->Rush = Flat(To).GetSafeNormal() * Num(B, bCharge ? TEXT("charge_speed") : TEXT("lunge_speed"), 8); } return true; }
		if (Z->SpecialT < Tell + Go) { Z->Move(Z->Rush.GetSafeNormal(), Z->Rush.Size(), Dt, Area); if (!Z->bStruck && X && D2(X->GetActorLocation(), Z->GetActorLocation()) < 1.3 && Reach(Z, X)) { Z->bStruck = true; Z->Swing(0.5f); HurtPerson(X, Dmg * (bCharge ? 1.5 : 1), P); if (bCharge) X->Knock = Z->Rush.GetSafeNormal() * 8; } return true; }
		Stand(); if (Z->SpecialT < Tell + Go + Rest) return true; Z->SpecialT = -1; Z->Cooldown = 0.3; return false;
	}
	case EDSDo::Strike:
	{
		Z->StrikeT += Dt; Stand(); const double Hit = Z->StrikeLen * 0.4; if (X && Z->StrikeT < Hit * 0.6) Z->Face(X->GetActorLocation() - P, Dt, 10);          // committed after that
		if (!Z->bStruck && Z->StrikeT >= Hit) { Z->bStruck = true; Z->Cooldown = 1 / Rate; if (X) { const FVector To = X->GetActorLocation() - P; if (To.Size2D() / 100 < Range + 0.45 && To.Z < 200 && (To.GetSafeNormal2D() | Z->GetActorForwardVector()) > 0.4 && Reach(Z, X)) HurtPerson(X, Dmg, P); } }
		if (Z->StrikeT < Z->StrikeLen) return true; Z->StrikeT = -1; return false;
	}
	case EDSDo::Chase:
	{
		if (!X) return false; const FVector At = X->GetActorLocation(); const double L = D2(At, P); const bool bNear = L < 8 && Reach(Z, X);
		if (L <= Range + 0.1 && bNear && Z->Cooldown <= 0 && ((At - P).GetSafeNormal2D() | Z->GetActorForwardVector()) > 0.6) { Z->StrikeLen = 0.6 / FMath::Max(0.4, Rate) + 0.25; Z->StrikeT = 0; Stand(); return true; }
		const bool bLunge = Flag(B, TEXT("lunge")), bCharge = Flag(B, TEXT("charge")); if (bNear && Z->SpecialCd <= 0 && ((bLunge && L < Num(B, TEXT("lunge_range"), 4) && L > 1.5) || (bCharge && L < Num(B, TEXT("charge_range"), 7) && L > 3))) { Z->SpecialT = 0; Z->bStruck = false; Z->SpecialCd = Num(B, bLunge ? TEXT("lunge_cooldown") : TEXT("charge_cooldown"), 4); Play(TEXT("groan"), &P); Stand(); return true; }
		const FVector To = At + Z->Ring; if (L > Range * 0.8 && D2(To, P) > 0.25) { if (!Stalk(Z, To, Sp, Dt)) { Z->Target.Reset(); return false; } if (L < 2.5) Z->Face(At - P, Dt, 8); } else { Stand(); Z->Face(At - P, Dt, 10); } return true;
	}
	case EDSDo::Search:          // to where they were last seen, then a look round
		if (Z->PhaseT > 0) { Z->PhaseT -= Dt; Stand(); Z->SetActorRotation(Z->GetActorRotation() + FRotator(0, Dt * (Z->GetUniqueID() % 2 ? 70 : -70), 0)); return true; }
		if (D2(Z->Goal, P) < 0.8 || Z->Stuck > 1) { Z->PhaseT = Rnd(0.7, 1.5); Z->Goal = Area->Grid.Nearest(Z->SeenAt + FVector(Rnd(-500, 500), Rnd(-500, 500), 0)); return true; } return Stalk(Z, Z->Goal, Sp * (Z->Phase ? 0.6 : 0.9), Dt);
	case EDSDo::Batter:
	{
		const int32 K = S().Wall.SectionAt(ToData(P)); Stand(); Z->Face(-ToWorld(S().Wall.Outward(K)), Dt, 8); if (Z->Phase == 0) { if (Z->Cooldown > 0) return true; Z->Phase = 1; Z->PhaseT = 0; Z->Swing(0.8f); return true; }
		if ((Z->PhaseT += Dt) >= 0.32 && Z->Phase == 1) { Z->Phase = 2; Play(TEXT("wall_hit"), &P); S().DamageWall(K, Num(D, TEXT("damage"), 10) * 0.8 / FMath::Max(1.0, S().MaxWallHp() * 6) * Pressure, Pressure > 1); }
		if (Z->PhaseT >= 0.8) { Z->Phase = 0; Z->Cooldown = FMath::Max(0.0, 1 / Rate - 0.8); } return true;
	}
	case EDSDo::March:          // for the gap in the wall, the wall itself, or whoever is nearest once inside
	{
		if ((Z->PhaseT -= Dt) <= 0)
		{
			Z->PhaseT = Rnd(0.8, 1.3); FVector Way; const FVector C = Area->Grid.Nearest(ToWorld(S().Wall.Center), 20); if (!Route(Z, C, Way) && !Z->RaidSpot.IsZero()) Z->Goal = Z->RaidSpot;
			else { Z->Goal = C; double Bd = 1e9; for (const auto& Q : People) if (Q->Kind != EDSKind::Dead && !Q->bGone && Route(Z, Q->GetActorLocation(), Way)) if (const double L = D2(Q->GetActorLocation(), P); L < Bd) { Bd = L; Z->Goal = Area->Grid.Nearest(Q->GetActorLocation()); } }
		}
		if (D2(Z->Goal, P) < 0.7) Stand(); else Stalk(Z, Z->Goal, Sp * 0.85, Dt); return true;
	}
	case EDSDo::Investigate: if (D2(Z->Goal, P) < 1.5 || Z->T > 20 || Z->Stuck > 2 || !Stalk(Z, Z->Goal, Sp * 0.75, Dt)) { Stand(); if ((Z->PhaseT += Dt) < 1.6) { Z->SetActorRotation(Z->GetActorRotation() + FRotator(0, Dt * 55, 0)); return true; } Z->bHeard = false; Z->Home = P; return false; } return true;
	default:
	{
		const double R = Num(B, TEXT("wander_radius"), 8); if (R <= 0) { Stand(); return true; }
		if (Z->Phase == 0) { Stand(); if (Z->T > 5) { const double A = Rnd(0, 2 * PI); Z->Goal = Area->Grid.Nearest(Z->Home + FVector(FMath::Cos(A), FMath::Sin(A), 0) * FMath::FRand() * R * 100); Z->Phase = 1; Z->T = 0; } return true; }
		if (D2(Z->Goal, P) < 1 || Z->T > 12 || !Stalk(Z, Z->Goal, Sp * 0.45, Dt)) { Z->Phase = 0; Z->T = Rnd(0, 3); } return true;
	}
	}
}

// ---------------------------------------------------------------- the living
ADSPerson* ADSWorld::BodyOf(const FString& Id) const { for (const auto& P : People) if (P && P->Id == Id && P->Kind != EDSKind::Dead && !P->bGone) return P; return nullptr; }
ADSPerson* ADSWorld::Arrive(const FString& Id, const FVector& At, bool bSettle)
{
	ADSPerson* P = GetWorld()->SpawnActor<ADSPerson>(Area->Grid.Nearest(At), FRotator(0, Rnd(0, 360), 0)); P->Setup(EDSKind::Friend, Id); P->Hold(S().Roster[Id].Job == TEXT("expedition") ? S().HeldWeapon(Id) : FString(TEXT("fists"))); P->bSettle = bSettle; P->PlanT = Rnd(0, 0.3); People.Add(P); return P;
}
/** Everybody who is here has a body here: at home all of them, elsewhere only those with you. */
void ADSWorld::StepFolk(bool bNow)
{
	if (bTitle || !Area || !Player || Net->Guest() || (!bNow && Now < FolkT)) return; FolkT = Now + 0.5; const TArray<FString> With = S().Followers(); FVector Road = Player->GetActorLocation(); if (Works) Works->Find(TEXT("road"), Road);
	for (const FString& Id : S().Living())
	{
		if (Id == S().Player || Net->Taken(Id)) continue; const bool bWith = With.Contains(Id); if (!bWith && (!Home() || S().Roster[Id].Away > 0)) continue; if (BodyOf(Id)) continue;
		if (bWith) Arrive(Id, Player->GetActorLocation() + FVector(-180, With.IndexOfByKey(Id) ? 160 : -160, 0), false); else if (bNow) Arrive(Id, Player->GetActorLocation(), true); else Arrive(Id, Area->bGateShut ? ToWorld(S().Wall.Center + FVector2D(0, 20)) : Road, false);          // back from the road
	}
	for (int32 I = People.Num() - 1; I >= 0; --I) if (ADSPerson* P = People[I]; P->Kind == EDSKind::Friend && !P->bRemote && !P->bGone) if (const FDSSurvivor* M = S().Roster.Find(P->Id); !M || !M->bAlive || P->Id == S().Player || Net->Taken(P->Id)) { if (Works) Works->Free(P); P->Destroy(); People.RemoveAt(I); }
}
void ADSWorld::LayWork() { if (!Works) Works = NewObject<UDSWorkplaces>(this); if (Home() && !bTitle && !Net->Guest()) Works->Rebuild(*Area, S()); else Works->Clear(); ++WorkGen; }
/** Something infected worth fighting: near, in reach, and not already somebody else's. Folk at home without a weapon only fight when cornered. */
void ADSWorld::Watchful(ADSPerson* P)
{
	const FDSSurvivor* M = S().Roster.Find(P->Id); const FString We = S().HeldWeapon(P->Id); const FJson W = Weapon(We); const bool bGun = Has(W, TEXT("ammo")), bWith = M && M->Job == TEXT("expedition"), bIn = WallUp() && S().Wall.Inside(ToData(P->GetActorLocation())); double Sight = bGun ? 14 : 7; if (!bWith && !Armed(We)) Sight = 2; if (P->bStay && !bGun) Sight = 4; if (P == nullptr) return;
	if (ADSPerson* O = P->Order.Get(); O && !O->bGone) { P->Target = O; return; } ADSPerson* Best = nullptr; double Bd = 1e9; bool bNear = false;
	for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone)
	{
		const double L = D2(Z->GetActorLocation(), P->GetActorLocation()); if (L > 16) continue; const bool bOut = WallUp() && S().Wall.Inside(ToData(Z->GetActorLocation())) != bIn; if (!bOut || bGun) bNear |= L < 14 && !bOut; if (L > Sight || (bOut && !bGun) || !Reach(P, Z)) continue;
		double Sc = L * (P->Target.Get() == Z ? 0.7 : 1); for (const auto& Q : People) if (Q != P && Q->Kind == EDSKind::Friend && Q->Target.Get() == Z) Sc += 1.5; if (Sc < Bd) { Bd = Sc; Best = Z; }
	}
	P->Target = Best; if (bNear) P->ScareT = 6;
}
void ADSWorld::StepFriend(ADSPerson* P, float Dt)
{
	if (!S().Roster.Contains(P->Id) || !Player) return; P->Cooldown -= Dt; P->ScareT -= Dt; P->T += Dt; if ((P->PlanT -= Dt) <= 0) { P->PlanT = 0.2; Watchful(P); }
	if (const FVector L = P->GetActorLocation(); !P->bUp && L.Z > 2) { FVector G = Area->Grid.Nearest(FVector(L.X, L.Y, 0)); const double Z = FMath::Max(0.0, L.Z - 260 * Dt); P->Vel = FVector2D::ZeroVector; P->SetActorLocation(Z > 5 ? FVector(L.X, L.Y, Z) : G); P->Animate(Dt, false); return; }          // down the ladder, or out of bed
	Think(P, Dt); if (P->MeleeAt > 0 && (P->MeleeAt -= Dt) <= 0) if (ADSPerson* X = P->Target.Get(); X && !X->bGone) { const FJson W = Weapon(P->Weapon); if (D2(X->GetActorLocation(), P->GetActorLocation()) < Num(W, TEXT("range"), 1.8) + 0.5) { const FVector At = X->GetActorLocation(); Hurt(X, Num(W, TEXT("damage"), 10) * Affinity(P->Id, W) * (1 + 0.08 * SkillOf(P->Id, TEXT("melee"))), At - P->GetActorLocation(), Num(W, TEXT("knockback"), 1)); Play(TEXT("hit"), &At); } }
	const double Dark = 1 - S().Daylight(); const bool bWith = S().Roster[P->Id].Job == TEXT("expedition"); P->Lantern->SetIntensity(float(P->Doing == EDSDo::Sleep ? 0 : Dark * (bWith ? 3 : 1.6)));
	P->Animate(Dt, P->Doing == EDSDo::Fight || (P->Doing == EDSDo::Watch && bRaid));
}
/** Walks there; true once arrived. Someone just put into the world is there at once, and nobody stays stuck for ever. */
bool ADSWorld::GoTo(ADSPerson* P, const FVector& To, double Speed, float Dt)
{
	const FVector G = Area->Grid.Nearest(FVector(To.X, To.Y, 0)), L = P->GetActorLocation(); if (P->bSettle) { P->bSettle = false; P->SetActorLocation(G); P->Vel = FVector2D::ZeroVector; return true; }
	if (FVector::Dist2D(L, G) < 40) { P->Move(FVector2D::ZeroVector, 0, Dt, Area); return true; }
	const bool bWent = WalkTo(P, G, Speed, Dt); P->NoWayT = !bWent || P->Stuck > 0.5 ? P->NoWayT + Dt : FMath::Max(0.0, P->NoWayT - Dt); if (P->NoWayT > (P->Body->WasRecentlyRendered(0.5f) ? 12 : 4)) { P->NoWayT = 0; P->SetActorLocation(G); return true; } return false;
}
bool ADSWorld::TakePost(ADSPerson* P, const FString& Place, const FString& Act)
{
	const FString Key = Place + TEXT("/") + Act; if (P->bPost && P->PostKey == Key && P->PostGen == WorkGen) return true; if (!Works || (P->PostKey == Key && P->PostGen == WorkGen && Now < P->PostT)) return false;
	P->PostKey = Key; P->PostGen = WorkGen; P->PostT = Now + 3; return P->bPost = Works->Claim(P, Place, Act, P->Post);
}
/** To the claimed spot, up onto it if it is raised, and facing the right way. */
bool ADSWorld::AtPost(ADSPerson* P, double Speed, float Dt, bool bOnto)
{
	const FVector A = P->Post.GetLocation(), L = P->GetActorLocation(); bOnto |= A.Z > 100; const bool bHere = P->bUp && FVector::Dist2D(L, A) < 150;
	if (!bHere) { const bool bJump = P->bSettle; if (!GoTo(P, A, Speed, Dt)) return false; if (bOnto) { P->bUp = true; if (bJump) P->SetActorLocation(A); } }
	P->Vel = FVector2D::ZeroVector; if (P->bUp) { P->SetActorLocation(FMath::VInterpConstantTo(P->GetActorLocation(), A, Dt, 170)); if (FVector::Dist(P->GetActorLocation(), A) > 3) return false; }
	return true;
}
bool ADSWorld::ActFriend(ADSPerson* P, EDSDo Do, float Dt)
{
	const FDSSurvivor& M = S().Roster[P->Id]; const FVector L = P->GetActorLocation(); const double Sp = Walk * Num(P->Data, TEXT("speed"), 1) * Num(S().Season(), TEXT("move_mult"), 1), Easy = Sp * 0.42; auto Stand = [&] { P->Move(FVector2D::ZeroVector, 0, Dt, Area); }; auto Look = [&](const FVector& V, double R = 6) { P->Face(V, Dt, R); }; const FString Mine = S().HeldWeapon(P->Id);
	if (Do != EDSDo::Follow && Do != EDSDo::Fight && Do != EDSDo::Stay && P->bSettle && !Home()) P->bSettle = false;
	switch (Do)
	{
	case EDSDo::GoOut: { P->Hold(Mine); FVector R = L; Works->Free(P); P->bPost = false; if (P->bSettle || !Works->Find(TEXT("road"), R) || P->T > 60 || GoTo(P, R, Sp * 0.55, Dt)) P->bLeft = true; if (P->Phase == 0) { P->Phase = 1; P->T = 0; } return true; }
	case EDSDo::Watch:
	{
		P->Hold(Has(Weapon(Mine), TEXT("ammo")) ? Mine : FString(TEXT("hunting_rifle"))); if (!TakePost(P, TEXT("watchtower"), TEXT("watch"))) { FVector C = L; Works->Find(TEXT("watchtower"), C); if (GoTo(P, C + FVector(250, 0, 0), Sp, Dt)) Stand(); return true; } if (!AtPost(P, bRaid ? Sp * 1.3 : Easy, Dt)) return true;
		ADSPerson* Best = nullptr; double Bd = 40; if (bRaid || P->ScareT > 0) for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) if (const double D = D2(Z->GetActorLocation(), L); D < Bd) { Bd = D; Best = Z; } P->Target = Best;
		if (Best) Look(Best->GetActorLocation() - L, 9); else Look(P->Post.GetRotation().Rotator().RotateVector(FVector::ForwardVector).RotateAngleAxis(50 * FMath::Sin(Now * 0.25 + P->GetUniqueID()), FVector::UpVector), 2); return true;
	}
	case EDSDo::Fight:
	{
		ADSPerson* X = P->Target.Get(); if (!X || X->bGone) return false; P->Hold(Mine); P->bSettle = false; const FJson W = Weapon(P->Weapon); const bool bGun = Has(W, TEXT("ammo")); const FVector To = X->GetActorLocation() - L; const double Td = To.Size2D() / 100, Range = Num(W, TEXT("range"), 1.4) * (bGun ? 0.7 : 1);
		if (P->MeleeAt > 0) { Stand(); return true; } const bool bClear = Reach(P, X);
		if (bGun && Td < 3 && bClear) { const FVector Back = -To.GetSafeNormal2D(); P->Move(Area->Grid.Open(L + Back * 80) ? Flat(Back) : FVector2D::ZeroVector, Sp * 0.6, Dt, Area); Look(To, 14); }          // a gun wants room
		else if (Td > Range - 0.1 || !bClear) WalkTo(P, X->GetActorLocation(), Sp * 1.2, Dt); else { Stand(); Look(To, 14); }
		if (Td > Range + 0.2 || !bClear || P->Cooldown > 0 || (To.GetSafeNormal2D() | P->GetActorForwardVector()) < 0.9) return true;
		if (!bGun) { const double Rt = Num(W, TEXT("rate"), 1.4) * 0.85, Len = P->Style() == EDSStyle::None ? 0.6 : FMath::Min(double(FDSStrike::Longest(P->Style())), 1 / Rt); P->Cooldown = 1 / Rt; P->Swing(float(Len)); P->MeleeAt = Len * P->Contact(); Play(TEXT("swing"), &L, 0.6f); return true; }
		P->Cooldown = 1.6 / Num(W, TEXT("rate"), 1); P->Fire(); const bool bHit = FMath::FRand() < FMath::Clamp(0.95 - 0.45 * Td / FMath::Max(1.0, Range) + 0.06 * SkillOf(P->Id, TEXT("shooting")), 0.35, 0.98); Tracer(P->Muzzle(), X->Chest() + (bHit ? FVector::ZeroVector : FVector(Rnd(-90, 90), Rnd(-90, 90), Rnd(-40, 60)))); Play(Str(W, TEXT("model")) == TEXT("rifle") ? TEXT("rifle") : TEXT("gunshot"), &L); Noise(L, Num(W, TEXT("noise"), 25));
		if (bHit) Hurt(X, Num(W, TEXT("damage"), 30) * Affinity(P->Id, W) * 0.8 * FMath::Max(1.0, Num(W, TEXT("pellets"), 1) * 0.6), To, 1); return true;
	}
	case EDSDo::Shelter: P->Hold(Mine); if (TakePost(P, TEXT("farmhouse"), TEXT("stand")) || TakePost(P, TEXT("farmhouse"), TEXT("sleep"))) { if (AtPost(P, Sp * 1.35, Dt)) Look(ToWorld({ 0, 1 })); } else { FVector C = L; Works->Find(TEXT("farmhouse"), C); if (GoTo(P, C, Sp * 1.35, Dt)) Stand(); } return true;
	case EDSDo::Stay: if (P->Phase == 0) { P->Phase = 1; P->Goal = L; } P->Hold(Mine); if (D2(L, P->Goal) > 1.2) GoTo(P, P->Goal, Sp, Dt); else Stand(); return true;
	case EDSDo::Follow:
	{
		P->Hold(Mine); P->bPost = false; Works->Free(P); const TArray<FString> F = S().Followers(); const int32 I = F.IndexOfByKey(P->Id); const FVector A = Player->GetActorLocation(); const double Far = D2(L, A); if (Far > 32) { P->SetActorLocation(Area->Grid.Nearest(A - Lead * 300)); return true; }
		const FVector G = Area->Grid.Nearest(A - Lead * 170 + FVector(-Lead.Y, Lead.X, 0) * (I > 0 ? 140 : -140)); const double D = D2(L, G); if (P->bWalking ? D < 0.5 : D > 2.2 || Far < 0.9) P->bWalking = !P->bWalking;          // settle, don't jitter
		if (P->bWalking) WalkTo(P, G, Sp * (D > 5 ? 1.5 : D > 1.5 ? 1.05 : 0.6), Dt); else { Stand(); if (Now - P->LookT > 0) { P->LookT = Now + Rnd(3, 7); P->Gaze = Lead.RotateAngleAxis(Rnd(-80, 80), FVector::UpVector); } Look(P->Gaze, 3); } return true;
	}
	case EDSDo::Work: return ActWork(P, Easy, Dt);
	case EDSDo::Sleep:
	{
		P->Hold(TEXT("fists")); if (!TakePost(P, TEXT("bunkhouse"), TEXT("sleep")) && !TakePost(P, TEXT("farmhouse"), TEXT("sleep"))) return ActRest(P, true, Easy, Dt);
		if (!AtPost(P, Easy, Dt, true)) return true; P->SetActorRotation(P->Post.GetRotation().Rotator()); P->Lie(true); return true;
	}
	default: P->Hold(TEXT("fists")); return ActRest(P, M.Job == TEXT("rest") || S().Hour() >= 20 || S().Weather != TEXT("clear"), Easy, Dt);
	}
}
/** Nothing to do: stand about by the fire or indoors, and now and then move to another spot. */
bool ADSWorld::ActRest(ADSPerson* P, bool bIndoors, double Speed, float Dt)
{
	const FString Place = bIndoors ? TEXT("farmhouse") : TEXT("yard"); if ((P->PhaseT -= Dt) <= 0) { if (P->Phase) { Works->Free(P); P->bPost = false; P->PostKey.Empty(); } P->Phase = 1; P->PhaseT = Rnd(25, 60); }
	if (!TakePost(P, Place, TEXT("stand"))) { FVector C = P->GetActorLocation(); Works->Find(Place, C); const double A = P->GetUniqueID() * 2.4; if (!GoTo(P, C + FVector(FMath::Cos(A), FMath::Sin(A), 0) * (bIndoors ? 900 : 380), Speed, Dt)) return true; P->Move(FVector2D::ZeroVector, 0, Dt, Area); return true; }
	if (AtPost(P, Speed, Dt)) P->Face(P->Post.GetRotation().GetForwardVector(), Dt, 5); return true;
}
/** A shift: to the spot, do the act for a while, carry something where it belongs, and back. */
bool ADSWorld::ActWork(ADSPerson* P, double Speed, float Dt)
{
	const FJson J = FDSState::JobDef(S().Roster[P->Id].Job); const FString Place = Str(J, TEXT("place")), ActId = Str(J, TEXT("act")); const FJson A = Entry(TEXT("acts"), ActId); if (!A) return false; const FString Tool = Str(A, TEXT("tool"), TEXT("fists")), Load = Str(A, TEXT("carry")), To = Str(A, TEXT("to")), From = Str(A, TEXT("from")); FVector C = P->GetActorLocation();
	if (!TakePost(P, Place, ActId)) { Works->Find(Place, C); const double An = P->GetUniqueID() * 2.4; P->Hold(TEXT("fists")); if (GoTo(P, C + FVector(FMath::Cos(An), FMath::Sin(An), 0) * 420, Speed, Dt)) P->Move(FVector2D::ZeroVector, 0, Dt, Area); return true; }
	const FString Other = To.IsEmpty() ? From : To;
	switch (P->Phase)
	{
	case 0: P->Hold(P->Load.IsEmpty() ? Tool : TEXT("fists")); if (AtPost(P, Speed, Dt)) { P->Carry(FString()); P->Phase = 1; P->PhaseT = Num(A, TEXT("for"), Rnd(18, 32)); P->BeatT = Rnd(0.2, 1); } return true;
	case 1:
		P->Hold(Tool); P->Move(FVector2D::ZeroVector, 0, Dt, Area); P->Face(P->Post.GetRotation().GetForwardVector(), Dt, 6);
		if (const double E = Num(A, TEXT("every")); E > 0 && (P->BeatT -= Dt) <= 0) { P->BeatT = E * Rnd(0.9, 1.25); P->HitT = Num(A, TEXT("swing"), 0.9) * P->Contact(); P->Swing(float(Num(A, TEXT("swing"), 0.9))); }
		if (P->HitT > 0 && (P->HitT -= Dt) <= 0) if (const FString Sn = Str(A, TEXT("sound")); !Sn.IsEmpty() && D2(P->GetActorLocation(), CamAt) < 22) { const FVector At = P->GetActorLocation(); Play(*Sn, &At, 0.3f); }
		if ((P->PhaseT -= Dt) <= 0) { if (Other.IsEmpty() || !Works->Find(Other, C)) { P->PhaseT = Rnd(18, 32); P->Face(P->GetActorRightVector(), Dt); return true; } P->Phase = 2; P->HitT = 0; if (!To.IsEmpty()) P->Carry(Load); } return true;
	case 2: P->Hold(TEXT("fists")); if (!Works->Find(Other, C)) { P->Phase = 0; return true; } if (GoTo(P, C + ToWorld({ double(int32(P->GetUniqueID() % 3) - 1) * 0.9, 1.3 }), Speed, Dt)) { P->Phase = 3; P->PhaseT = 1.1; P->Carry(FString()); } return true;
	default: P->Move(FVector2D::ZeroVector, 0, Dt, Area); if (Works->Find(Other, C)) P->Face(C - P->GetActorLocation(), Dt, 6); if ((P->PhaseT -= Dt) <= 0) { P->Phase = 0; if (To.IsEmpty()) P->Carry(Load); } return true;
	}
}
/** What somebody is doing, in a few words. */
FString ADSWorld::DoingText(const FString& Id) const
{
	const FDSSurvivor* M = S().Roster.Find(Id); if (!M) return FString(); if (M->Away > 0) return FString::Printf(TEXT("Out scavenging. Back in about %d h."), FMath::Max(1, FMath::CeilToInt32(M->Away))); const ADSPerson* P = BodyOf(Id); if (!P || P->bRemote) return Str(FDSState::JobDef(M->Job), TEXT("name"));
	switch (P->Doing) { case EDSDo::Watch: return TEXT("Keeping watch"); case EDSDo::Fight: return TEXT("Fighting"); case EDSDo::Shelter: return TEXT("Taking shelter"); case EDSDo::Stay: return TEXT("Waiting here"); case EDSDo::Follow: return TEXT("With you"); case EDSDo::Work: return Str(FDSState::JobDef(M->Job), TEXT("name")); case EDSDo::Sleep: return TEXT("Asleep"); default: return TEXT("Off work"); }
}
/** Orders to those with you. No name means all of them. */
void ADSWorld::Tell(const FString& Id, bool bStay)
{
	if (Net->Guest()) { Net->Ask(TEXT("order"), Id, bStay); return; } int32 N = 0; for (auto& P : People) if (P->Kind == EDSKind::Friend && !P->bRemote && !P->bGone && S().Roster[P->Id].Job == TEXT("expedition") && (Id.IsEmpty() || P->Id == Id)) { P->bStay = bStay; P->Order.Reset(); ++N; }
	if (N) { Toast(bStay ? TEXT("\"Wait here.\"") : TEXT("\"With me.\"")); Play(TEXT("click")); }
}
void ADSWorld::CallOut()          // the order button: aim at one of the dead to send them at it, otherwise wait here or come along
{
	TArray<ADSPerson*> L; for (auto& P : People) if (P->Kind == EDSKind::Friend && !P->bRemote && !P->bGone && S().Roster[P->Id].Job == TEXT("expedition")) L.Add(P); if (!L.Num()) { if (!Net->Guest()) Toast(TEXT("Nobody is with you.")); return; }
	if (In.Down(EDS::Aim)) { ADSPerson* Best = nullptr; double Bd = 0.96; for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone && D2(Z->GetActorLocation(), Player->GetActorLocation()) < 20) if (const double C = (Z->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D() | AimDir; C > Bd) { Bd = C; Best = Z; } if (Best) { for (ADSPerson* P : L) P->Order = P->Target = Best; Toast(TEXT("\"Get that one!\"")); Play(TEXT("click")); return; } }
	Tell(FString(), L.ContainsByPredicate([](const ADSPerson* P) { return !P->bStay; }));
}
