#include "AI/DSWork.h"
#include "Engine/World.h"
#include "Rules/DSState.h"
#include "SmartObjectRequestTypes.h"
#include "SmartObjectSubsystem.h"
#include "World/DSArea.h"
#include "World/DSPerson.h"

using namespace DSData;

USmartObjectSubsystem* UDSWorkplaces::Sub() const { const UWorld* W = GetWorld(); return W ? USmartObjectSubsystem::GetCurrent(W) : nullptr; }
void UDSWorkplaces::Clear()
{
	if (USmartObjectSubsystem* O = Sub()) { for (auto& C : Claims) O->MarkSlotAsFree(C.Value); for (auto& M : Made) O->DestroySmartObject(M.Value); }
	Claims.Empty(); Made.Empty(); Defs.Empty(); Centres.Empty();
}
void UDSWorkplaces::Rebuild(const ADSArea& Area, const FDSState& S)
{
	Clear(); USmartObjectSubsystem* O = Sub(); if (!O) return; TMap<FString, FTransform> Plots; FString Site;
	for (const FJson& P : Objs(Area.Def, TEXT("plots"))) { const FString B = Str(P, TEXT("building")); Plots.Add(B, FTransform(FRotator(0, ToYaw(Num(P, TEXT("rot"))), 0), ToWorld(Vec2(P, TEXT("pos"))))); }
	for (const auto& B : S.Buildings) if (B.Value.Target > B.Value.Level) { Site = B.Key; break; }
	for (const FJson& W : List(TEXT("work")))
	{
		FString Id = Str(W, TEXT("id")); FTransform T; const int32 Min = int32(Num(W, TEXT("min_level")));
		if (Id.StartsWith(TEXT("site"))) { const FString Own = TEXT("site_") + Site; if (Site.IsEmpty() || Id != (Entry(TEXT("work"), Own) ? Own : TEXT("site"))) continue; Id = TEXT("site"); T = Has(W, TEXT("pos")) ? FTransform(ToWorld(Vec2(W, TEXT("pos")))) : Plots.FindRef(Site); }
		else if (Has(W, TEXT("pos"))) T = FTransform(ToWorld(Vec2(W, TEXT("pos")))); else if (const FTransform* P = Plots.Find(Id)) { if (S.Level(Id) < Min) continue; T = *P; } else continue;
		Centres.Add(Id, T.GetLocation()); TMap<FString, USmartObjectDefinition*> By;
		for (const FJson& Q : Objs(W, TEXT("spots")))
		{
			const FString Act = Str(Q, TEXT("act")); USmartObjectDefinition*& D = By.FindOrAdd(Act); if (!D) { D = NewObject<USmartObjectDefinition>(this); Defs.Add(D); }
			FSmartObjectSlotDefinition& L = D->DebugAddSlot(); L.Offset = FVector3f(ToWorld(Vec2(Q, TEXT("pos")), Num(Q, TEXT("height")))); L.Rotation = FRotator3f(FRotator(0, ToWorld(Vec2(Q, TEXT("face"))).Rotation().Yaw, 0));
			UDSWork* B = NewObject<UDSWork>(D); B->Act = *Act; L.BehaviorDefinitions.Add(B);
		}
		for (const auto& D : By) if (const FSmartObjectHandle H = O->CreateSmartObject(*D.Value, T, FConstStructView()); H.IsValid()) Made.Add(Id + TEXT("/") + D.Key, H); else UE_LOG(LogTemp, Error, TEXT("No Smart Object for %s/%s"), *Id, *D.Key);
	}
}
bool UDSWorkplaces::Find(const FString& Place, FVector& Out) const { const FVector* C = Centres.Find(Place); if (C) Out = *C; return C != nullptr; }
void UDSWorkplaces::Free(const ADSPerson* P) { FSmartObjectClaimHandle C; if (Claims.RemoveAndCopyValue(P, C)) if (USmartObjectSubsystem* O = Sub()) O->MarkSlotAsFree(C); }
bool UDSWorkplaces::Claim(const ADSPerson* P, const FString& Place, const FString& Act, FTransform& Out)
{
	Free(P); USmartObjectSubsystem* O = Sub(); const FSmartObjectHandle* H = Made.Find(Place + TEXT("/") + Act); if (!O || !H) return false;
	FSmartObjectRequestFilter F; F.BehaviorDefinitionClasses = { UDSWork::StaticClass() }; TArray<FSmartObjectSlotHandle> Open; O->FindSlots(*H, F, Open); double Bd = 1e12; FSmartObjectSlotHandle Best;
	for (const FSmartObjectSlotHandle& L : Open) if (O->CanBeClaimed(L)) if (const TOptional<FTransform> T = O->GetSlotTransform(L)) if (const double D = FVector::DistSquared2D(T->GetLocation(), P->GetActorLocation()); D < Bd) { Bd = D; Best = L; Out = *T; }
	if (!Best.IsValid()) return false; const FSmartObjectClaimHandle C = O->MarkSlotAsClaimed(Best, ESmartObjectClaimPriority::Normal); if (!C.IsValid()) return false; O->MarkSlotAsOccupied<UDSWork>(C); Claims.Add(P, C); return true;
}
