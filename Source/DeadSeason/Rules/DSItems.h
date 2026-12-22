#pragma once
#include "CoreMinimal.h"
#include "Rules/DSData.h"

using FDSItems = TMap<FString, int32>;

/** Some of one thing. Remembers what makes it different from others of its kind. */
struct FDSStack
{
	FString Id; int32 Count = 1;
	int32 Expires = 0;       // day it rots, 0 never
	int32 Uses = -1;         // hits left in a weapon, -1 as new
	int32 Rounds = 0;        // loaded in a gun
	bool Same(const FDSStack& O) const { return Id == O.Id && Expires == O.Expires && Uses == O.Uses && Rounds == O.Rounds; }
	double Weight() const; bool Weapon() const; double Condition() const;      // 0 to 1, 1 for things that don't wear
	FJson Json() const; static bool From(const FJson& O, FDSStack& Out);       // refuses unknown things and silly numbers
};
/** A pack, the stash, a cupboard, a bag on the ground: all the same thing. */
struct FDSStore
{
	TArray<FDSStack> All;
	FDSStore() = default; FDSStore(const FDSItems& M) { for (const auto& P : M) Add({ P.Key, P.Value }); }
	int32 Count(const FString& Id) const; int32 Num() const { return All.Num(); } int32 Total() const; double Weight() const; void Sort();
	void Add(FDSStack S); void Add(const FDSStore& O) { for (const FDSStack& S : O.All) Add(S); }
	FDSStore Take(const FString& Id, int32 N);      // what rots first goes first, and the worst of worn things
	FDSStack TakeAt(int32 I, int32 N = 1);
	void Subtract(const FDSStore& O);               // whatever is exactly the same
	int32 Find(const FString& Id) const { return All.IndexOfByPredicate([&](const FDSStack& S) { return S.Id == Id; }); }
	TArray<TSharedPtr<FJsonValue>> Json() const; static FDSStore From(const FJson& O, const TCHAR* Key); FDSItems Counts() const;
};
