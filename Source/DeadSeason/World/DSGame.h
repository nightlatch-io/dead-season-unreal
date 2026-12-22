#pragma once
#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Rules/DSState.h"
#include "DSGame.generated.h"

struct FDSOptions { int32 Volume = 80, Music = 60, Quality = 2, MaxFps = 60, Zoom = 18; bool bFullscreen = true, bShake = true, bAssist = true, bRumble = true, bVoice = true, bGuide = true, bUpdate = true, bMetric = false; FString LastHost; };
struct FDSSave { FString Slot, Text; bool bGood = false; };

/** Lives as long as the program: the game state, saves and options. */
UCLASS()
class UDSGame : public UGameInstance
{
	GENERATED_BODY()
public:
	virtual void Init() override;
	FDSState State; FDSOptions Opt; bool bGuest = false;      // playing in a friend's game: never saved here
	static FString Folder(); bool Save(const FString& Slot); bool Load(const FString& Slot); TArray<FDSSave> Saves() const; void SaveOptions() const; void ApplyOptions(); static bool WriteSafely(const FString& Path, const FString& Text);
	/** Tests set this so they never touch the player's own saves or options. */
	static FString TestFolder;
};
