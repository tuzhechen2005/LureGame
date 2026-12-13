#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishingVisuals.generated.h"
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
struct FLegendMemory;
// RetrieveSpeed is deliberate horizontal retrieval, not passive sinking speed.
struct FLurePresentation {
 float RetrieveSpeed=0;
 float PauseSeconds=0;
 float TwitchAge=100;
 int32 LureType=0;
};
enum class EFishBehavior : uint8 { Patrol, Following, Attacking, Hooked, Escaping, Hesitating };
UCLASS()
class LUREGAME_API ALureFish : public AActor {
 GENERATED_BODY()
public:
 ALureFish();
 void Initialize(FVector InHome, float Offset);
 void ConfigureHabitat(int32 Index, float InNoticeRadius, float InTerritoryRadius);
 void MarkLegend(int32 Id);
 void RememberBait(int32 Type);
 float BaitRecognition(int32 Type) const;
 float RestAfterEncounter(bool Released) const;
 void RestoreMemory(const FLegendMemory& Memory);
 FLegendMemory CaptureMemory() const;
 void ShowWake(float Strength);
 bool WakeVisible() const;
 void ResetEncounter();
 bool CanRespondToLure(FVector Lure) const;
 // Lower scores win when several residents can see the same lure.
 float ResponseScore(FVector Lure,const FLurePresentation& Presentation) const;
 bool BeginSurfaceForage();
 void FollowFeedingCast(FVector Position);
 bool IsSurfaceForaging() const {return SurfaceForageSeconds>0;}
 bool StartleAt(FVector Splash,float Speed);
 bool IsStartled() const {return FlightSeconds>0;}
 bool Simulate(float Dt, FVector Lure, bool Attractive, const FLurePresentation& Presentation);
 void SetHooked(FVector MouthPosition, float Time);
 void PoseCatch(float Time,float Lift);
 void Escape(bool bReleased=false);
 EFishBehavior Behavior=EFishBehavior::Patrol;
 FVector Home;
 int32 Species=0;
 bool bNaturalPerch=false;
 float SizeFactor=1,Weight=1,Activity=1;
 void SetSpecies(int32 Type);
 FString SpeciesName() const;
 float LengthCm() const;
 float Curiosity=0, Cooldown=0;
 // HabitatIndex < 0 preserves the original five-fish capture/test fixture.
 int32 HabitatIndex=-1, EncounterCount=0, LastPopulationEncounter=0;
 int32 LegendId=-1;
 bool bLastReleased=false;
 float NoticeRadius=1800, TerritoryRadius=0, Wariness=0;
 float InterestLevel=0, StrikeWindow=1, BiteStrength=1;
 UPROPERTY() UStaticMeshComponent* Body;
 UPROPERTY() UStaticMeshComponent* Tail;
private:
 UPROPERTY() UStaticMeshComponent* Wake=nullptr;
 UPROPERTY() UMaterialInstanceDynamic* WakeMaterial=nullptr;
 int32 LastBait=-1;
 float Recognition=0;
 float Age=0, Seed=0;
 // Cosmetic state only. The actor root owns the unmodified simulation pose.
 float StrokePhase=0, SwimEffort=.2f, SwimBank=0, LastPoseTime=-1;
 void AdvanceStroke(float Dt,float Effort,float Turn);
 void PoseSpine(float Strength,float Bank,float Breath,const FRotator& Lean,float PivotX=0);
 float SurfaceForageSeconds=0;
 FVector SurfaceForageTarget=FVector::ZeroVector;
 float FeedingCastSeconds=0;
 FVector FeedingCastOrigin=FVector::ZeroVector;
 float FeedingResponse(FVector Lure,const FLurePresentation& Presentation) const;
 float FlightSeconds=0;
 FVector FlightTarget=FVector::ZeroVector;
 float RetrieveRunSeconds=0, PreviousPauseSeconds=0, PreviousRetrieveSpeed=0;
 float PreviousTwitchAge=100, TwitchReactionCooldown=0;
 float SameCadenceSeconds=0, CommitmentSeconds=0;
 bool bPauseRewarded=false;
};
