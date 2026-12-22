#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

using FJson = TSharedPtr<FJsonObject>;

/** The game's JSON content (Content/Data), read once and looked up by id. */
namespace DSData
{
	void Load();
	struct FMods { TArray<FString> Loaded, Problems; };
	const FMods& Mods();                                            // what was loaded on top, and anything wrong with it
	TArray<FString> ModFolders();                                   // each subfolder of these is a mod: JSON only, never code
	FString Fingerprint();                                          // the same for two players only if all their content is the same
	void Reload();                                                  // forgets everything read so far; only while no game is running
	const TArray<FJson>& List(const FString& Kind);                 // "items", "weapons", "areas", ...
	FJson Entry(const FString& Kind, const FString& Id);            // null when unknown
	FJson Item(const FString& Id);                                  // items, and weapons as items
	inline FJson Weapon(const FString& Id) { return Entry(TEXT("weapons"), Id); }
	FString ItemName(const FString& Id);

	double Num(const FJson& O, const TCHAR* Key, double Default = 0);
	FString Str(const FJson& O, const TCHAR* Key, const FString& Default = FString());
	bool Flag(const FJson& O, const TCHAR* Key, bool Default = false);
	bool Has(const FJson& O, const TCHAR* Key);
	FJson Obj(const FJson& O, const TCHAR* Key);                    // null when missing
	TArray<FJson> Objs(const FJson& O, const TCHAR* Key);
	TArray<FString> Strs(const FJson& O, const TCHAR* Key);
	TArray<double> Nums(const FJson& O, const TCHAR* Key);
	FVector2D Vec2(const FJson& O, const TCHAR* Key, FVector2D Default = FVector2D::ZeroVector);  // metres, (x, z)
	TMap<FString, int32> Counts(const FJson& O, const TCHAR* Key);

	/** Data metres (x east, z south) to Unreal centimetres. */
	inline FVector ToWorld(FVector2D P, double HeightM = 0) { return FVector(-P.Y * 100, P.X * 100, HeightM * 100); }
	inline FVector2D ToData(const FVector& V) { return FVector2D(V.Y / 100, -V.X / 100); }
	/** Data rotation (degrees, counter-clockwise from above) to an Unreal yaw. */
	inline double ToYaw(double Deg) { return -Deg; }
}
