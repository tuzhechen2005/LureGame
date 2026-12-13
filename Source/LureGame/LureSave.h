#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LureSave.generated.h"
USTRUCT()
struct FCatchRecord {
 GENERATED_BODY()
 UPROPERTY() FString Species;
 UPROPERTY() float Weight=0;
 UPROPERTY() float Length=0;
 UPROPERTY() FString Date;
 UPROPERTY() FString Lure;
 UPROPERTY() int32 Score=0;
 UPROPERTY() bool bFeedingCast=false;
 UPROPERTY() int32 PumpCount=0;
 UPROPERTY() float HookQuality=0;
 UPROPERTY() float FightSeconds=0;
 // Earlier journals did not record either value. Missing data must not
 // qualify a catch for an award when an old save is upgraded.
 UPROPERTY() float ControlQuality=-1;
 UPROPERTY() float LineCondition=-1;
 UPROPERTY() int32 SpotId=-1;
 UPROPERTY() int32 LegendId=-1;
 UPROPERTY() bool bTrophy=false;
};
USTRUCT()
struct FLegendMemory {
 GENERATED_BODY()
 UPROPERTY() int32 Meetings=0;
 UPROPERTY() int32 Bait=-1;
 UPROPERTY() float Rest=0;
 UPROPERTY() float Caution=0;
 UPROPERTY() float Recognition=0;
};
UCLASS()
class LUREGAME_API ULureSave : public USaveGame {
 GENERATED_BODY()
public:
 UPROPERTY() TArray<FCatchRecord> Journal;
 UPROPERTY() float Sensitivity=.16f;
 UPROPERTY() float Volume=.65f;
 UPROPERTY() int32 Quality=2;
 UPROPERTY() bool bFramePacing=true;
 UPROPERTY() bool bPadVibration=true;
 UPROPERTY() int32 Weather=0;
 UPROPERTY() bool bNaturalCycle=false;
 UPROPERTY() float CycleSeconds=0;
 UPROPERTY() int32 FishingDayIndex=0;
 UPROPERTY() int32 TimeOfDay=0;
 UPROPERTY() int32 Spot=0;
 UPROPERTY() bool bFullscreen=false;
 // Missing fields in older tagged saves retain this shore-fishing default.
 UPROPERTY() bool bFishingAssist=false;
 UPROPERTY() bool bThirdPerson=false;
 UPROPERTY() int32 TotalCatches=0;
 UPROPERTY() float BestWeight=0;
 UPROPERTY() int32 Experience=0;
 UPROPERTY() TMap<FString,float> SpeciesBests;
 // Best kilograms per species / lure combination, beyond the 100-entry log.
 // The key is Species * 5 + Lure, independent of the displayed names.
 UPROPERTY() TMap<int32,float> PairBests;
 UPROPERTY() int32 CompletedMilestones=0;
 UPROPERTY() int32 CaughtSpots=0;
 UPROPERTY() int32 TrophyCatches=0;
 UPROPERTY() int32 TourCastsLeft=-1;
 UPROPERTY() TArray<int32> TourScores;
 UPROPERTY() int32 TourBest=0;
 // One bit per bank, independent of the capped journal.
 UPROPERTY() int32 RiseMarks=0;
 UPROPERTY() int32 CompletedNotes=0;
 UPROPERTY() int32 MainLakeTargets=0;
 UPROPERTY() int32 PinnedNote=-1;
 UPROPERTY() int32 DiscoveredPonds=0;
 UPROPERTY() TMap<int32,FLegendMemory> LegendMemory;
 UPROPERTY() int32 LegendsSeen=0;
 UPROPERTY() int32 LegendsEscaped=0;
 UPROPERTY() int32 LegendsCaught=0;
 UPROPERTY() int32 EquippedRod=0;
 UPROPERTY() int32 EquippedReel=0;
 UPROPERTY() int32 EquippedLine=0;
 UPROPERTY() int32 EquippedBait=-1;
 UPROPERTY() int32 WorkshopPoints=-1;
 UPROPERTY() TArray<int32> TackleLevels;
};
