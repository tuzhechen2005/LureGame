#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "FishingEncounter.h"
#include "LureTrailAudio.h"
#include "LureSnag.h"
#include "LureWorkshop.h"
#include "LurePad.h"
#include "LureFeeding.h"
#include "LureWorld.generated.h"

class UCameraComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class ALureFish;
class ULureSave;
class UAudioComponent;
class UFont;
struct FCastPath {
 FVector Origin=FVector::ZeroVector,Velocity=FVector::ZeroVector;
 float Duration=0;
 FVector Point(float Seconds) const;
 FVector Landing() const { return Point(Duration); }
};

enum class EFishingPhase : uint8 { Ready, Charging, Flying, Retrieving, Bite, Fighting, Landed, Landing, Releasing };

UCLASS()
class LUREGAME_API ALurePawn : public APawn {
 GENERATED_BODY()
public:
 ALurePawn();
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
 EFishingPhase Phase = EFishingPhase::Ready;
 float Charge=0, Tension=0, Stamina=1, Depth=0, Drag=0.55f;
 int32 Catches=0, LureType=0;
 FString Notice,SaveWarning;
 bool bSaveFailed=false;
 FVector LurePosition=FVector::ZeroVector;
 float DistanceMetres() const;
 bool bObserve=false, bCleanView=false;
 bool FreeLook() const;
 bool UsingThirdPerson() const;
 void TogglePerspective();
 FString FishStatus() const;
 bool bMenuOpen=false,bStarted=false;
 bool bUsingPad=false;
 int32 PadFocus=0,PadPage=-1;
 void PadMenu(const FKey& Key);
 void SyncPadMenu();
 const TCHAR* PadMenuAction() const;
 void ToggleNotePin(int32 Id);
 FString ControlHint(const FString& Text) const;
 int32 MenuPage=0,Weather=0,TimeOfDay=0,Spot=0;
 float Sensitivity=.16f,Volume=.65f;
 FString LastCatch;
 FFishingFight Fight;
 float BiteWindow=1.f,HookQuality=0,EventLife=0,EventDuration=1;
 FString EventTitle,EventDetail,CatchGrade;
 int32 CatchScore=0,CatchXP=0;
 bool bPersonalBest=false,bNewSpecies=false;
 float BiteProgress() const { return Phase==EFishingPhase::Bite?FMath::Clamp(PhaseTime/BiteWindow,0.f,1.f):0.f; }
 float LandingProgress() const { return Phase==EFishingPhase::Landing?FMath::Clamp(PhaseTime/4.f,0.f,1.f):0.f; }
 FString CadenceHint() const;
 bool HasFishingAssist() const;
 FString ProgressTitle() const;
 FString ProgressDetail() const;
 float ProgressFraction() const;
 FString RankName() const;
 float RankProgress() const;
 FString CollectionText;
 int32 CollectionXP=0;
 static FString LureLabel(int32 Type);
 static FString SpeciesLabel(int32 Type);
 static FString SpotLabel(int32 Index);
 static FString SpotBrief(int32 Index);
 FString HabitatHint() const;
 FString TechniqueHint() const;
 FString SpeedLabel() const;
 int32 RetrieveGear=1;
 float RetrieveSpeed() const;
 bool IsReeling() const { return Reeling; }
 float PauseAge() const { return Clock-LastReelStop; }
 float TwitchAge() const { return Clock-LastTwitch; }
 FLureFeeding Feeding;
 bool FeedingActive() const;
 float FeedingQuality(FVector Landing) const;
 FVector FeedingTarget() const;
 FString FeedingHint() const;
 float FeedingSeconds() const {return FMath::Max(0.f,Feeding.Until-Clock);}
 bool bNewRiseMark=false;
 bool AimBandAt(const FVector& Target,float Radius,float& Low,float& High) const;
 float PumpLift() const;
 float CastQuality() const { return LastCastQuality; }
 FVector TargetWater() const;
 static constexpr float TargetRadius=365.f;
 FCastPath PredictCast(float Power) const;
 bool AimBand(float& Low,float& High) const;
 static bool OpenWater(const FVector& Position);
 void TravelTo(int32 NewSpot);
 bool OnTour() const;
 int32 TourTotal() const;
 int32 TourSpots() const;
 FString TourResult;
 void ToggleTour();
 void OpenJournal();
 void OpenCollection();
 static float TrophyThreshold(int32 Species);
 FString MilestoneText;
 int32 MilestoneXP=0;
 bool bTrophy=false;
 UPROPERTY() ULureSave* SaveData;
 void SessionInit();
 void SaveSession();
 void MenuAction(const FString& Action);
 void ApplyEnvironment();
 void UpdateEnvironment(float Dt);
 void RecordCatch();
 void PlayCue(const TCHAR* Name);
 FString LureName() const;
 FString WeatherName() const;
 FString TimeName() const;
 FString SpotName() const;
 void RunSessionTest();
 bool bFreedThisCast=false;
 FString NoteReward;
 void OpenFieldNotes();
 void RestoreFieldNotes();
 void RecordFieldNotes();
 FString NoteHint() const;
 int32 RunFieldNotesTest();
 bool bTakingPhoto=false;
 float PhotoLife=0,PhotoAngle=0;
 FString PhotoNotice;
 FString CycleForecast() const;
 FString NextPeriodHint() const;
 FString WaterReport(int32 Index) const;
 FString FishBrief() const;
 FString GiantHint() const;
 bool GiantWeather() const;
 bool bNewGiant=false;
 void ToggleDayCycle();
 void UpdateDayCycle(float Dt);
 int32 RunDayCycleTest();
 FWorkshopMenu Workshop;
 FWorkshopStats TackleStats() const;
 void OpenWorkshop();
 void WorkshopAction(int32 Action);
 void BindWorkshop(class UInputComponent* Input);
 void RestoreWorkshop();
 void ApplyTackleLook();
 int32 RunTackleLookTest();
 void RunWorkshopTest();
 FSnagState Snag;
 static FString LegendName(int32 Id);
 static FVector BankLocation(int32 Index);
 bool Discovered(int32 Index) const;
 bool CanLandAt(const FVector& Position) const;
 bool AtBank() const;
 void ToggleMap();
 void FollowTrail(int32 Index);
 int32 Tracking=0;
 FVector TrailWaypoint() const;
 FString TrailHint() const;

private:
 FLurePad Pad;
 void BindPad(UInputComponent* Input);
 void PadPressed(FKey Key);
 void DesktopPressed(FKey Key);
 void PadReleased(FKey Key);
 void PadActive(bool Active);
 void PadInterrupted();
 void TickPad(float Dt);
 void PadPulse(float Power,float Seconds,bool Heavy=false);
 void RunPadTest();
 void RunPadCapture(float Dt);
 void ApplyGraphics();
 void UpdateGraphics(float Dt);
 int32 AppliedQuality=-1;
 bool bAppliedPacing=false;
 float GraphicsDelay=0;
 void UpdateFeeding();
 int32 RunFeedingTest();
 int32 RunRiseTest();
 int32 RunBitePlanTest();
 int32 RunCurrentTest();
 void RunCurrentCapture(float Dt);
 void UpdateGiant();
 float GiantPulseAt=0;
 UPROPERTY() ALureFish* LakeGiant=nullptr;
 void RunRiseCapture(float Dt);
 bool bHeadlessSession=false;
 UPROPERTY() TArray<TObjectPtr<UStaticMesh>> BaitModels;
 UPROPERTY() TMap<FString,TObjectPtr<USoundBase>> ShortCues;
 UPROPERTY() UCameraComponent* Camera;
 UPROPERTY() TArray<UStaticMeshComponent*> AnglerParts;
 FVector AnglerTip=FVector::ZeroVector, AnglerLastPosition=FVector::ZeroVector;
 FVector AnglerStride=FVector::ZeroVector;
 float AnglerStep=0, AnglerWalk=0, AnglerCast=0;
 float OrbitYaw=0, OrbitPitch=0, OrbitRange=304, OrbitZoom=0, ShowTime=0, CastLift=0;
 FVector CastStartOffset=FVector::ZeroVector;
 void ToggleCleanView();
 void ShowAngler(float Dt);
 bool bAnglerAvailable=false;
 bool InitializeAngler();
 void UpdateAngler(float Dt,bool bVisible);
 void UpdatePerspective();
 UPROPERTY() UAudioComponent* AmbientAudio;
 UPROPERTY() UAudioComponent* ReelAudio;
 UPROPERTY() UAudioComponent* DragAudio;
 UPROPERTY() class UInstancedStaticMeshComponent* Rain;

 UPROPERTY() UStaticMeshComponent* Rod;
 UPROPERTY() UStaticMeshComponent* Lure;
 UPROPERTY() USceneComponent* Rig;
 UPROPERTY() UStaticMeshComponent* RightArm;
 UPROPERTY() UStaticMeshComponent* LeftArm;
 UPROPERTY() UStaticMeshComponent* Crank;
 UPROPERTY() USkeletalMeshComponent* AuthoredRig;
 bool bUseAuthoredRig=false;
 void InitializeAuthoredRig();
 FVector RodTip() const;
 UPROPERTY() TArray<UStaticMeshComponent*> Blank;
 UPROPERTY() TArray<UStaticMeshComponent*> Guides;
 UPROPERTY() TArray<UStaticMeshComponent*> RunningLine;
 FVector RollerLocal=FVector::ZeroVector;
 UPROPERTY() TArray<UStaticMeshComponent*> Line;
 UPROPERTY() UStaticMeshComponent* CatchNet;
 UPROPERTY() TArray<UStaticMeshComponent*> SurfaceCues;
 FVector CuePosition=FVector::ZeroVector;
 float CueTime=-100,CueStrength=0,NextHabitatCue=8;
 FVector CatchWaterPosition=FVector::ZeroVector;
 FTransform CatchDisplayTransform;
 void InitializeShorePresentation();
 void StartCatchPresentation();
 void UpdateCatchPresentation(float Dt);
 void ReleaseOrResetCast();
 void UpdateShoreCues(float Dt);
 void SurfaceCue(FVector Position,float Strength);
 float RodLoad() const;
 FVector RodBend() const;
 void RunShoreTest();
 void RunShoreCapture(float Dt);
 UPROPERTY() TArray<ALureFish*> Fish;
 UPROPERTY() ALureFish* ActiveFish=nullptr;
 FVector SplashPosition=FVector::ZeroVector;
 float SplashTime=-10, CrankAngle=0;
 void UpdateRig(float Dt);
 void UpdateFish(float Dt);
 void ToggleObserve();
 void CaptureMouse();
 void ReleaseMouse();
 void RunInputTest();
 FCastPath CastPath;
 void EquipLure(int32 Index);
 void AlignCast();
 void QuickTravel(int32 Destination);
 void GoBay();
 void GoReeds();
 void GoPoint();
 void GearUp();
 void GearDown();
 void StartFromMenu();
 void UpdateLure(float Dt);
 FString SessionSlot=TEXT("WildwaterV1");
 void RestoreProgression();
 void RestoreTour();
 void RecordTourCast();
 void RecordTourCatch();
 void FinishTour();
 void RunJourneyTest();
 void EnsurePondFish(int32 Index);
 void UpdateFishWater();
 void ShowPursuit(ALureFish* Resident,bool bAttack);
 int32 RunLegendTest();
 void RunSnagTest();
 void RunTrailTest();
 int32 RunPondBalanceTest();
 float CycleRenderAge=0,RainStrength=0;
 void RenderDayCycle(bool Recapture);
 FString PendingPhoto,LastPhotoFile;
 double PhotoRequestedAt=0;
 bool bPhotoQueued=false;
 void TakeCatchPhoto();
 void TickPhoto(float Dt);
 void RunPhotoCapture(float Dt);
 void RunExpeditionTest();
 UPROPERTY() TObjectPtr<class ACoveEnvironment> Landscape;
 void RunTrailCapture(float Dt);
 void UpdateDiscovery();
 void Walk(FVector Direction);
 void GoHidden();
 void GoMist();
 bool bMapFromPlay=false;
 FTrailAudioState TrailAudio;
 UPROPERTY() TArray<UAudioComponent*> TrailBeds;
 void UpdateTrailAudio(float Dt);
 void TrailFootstep(float TravelCm,bool Running);
 void PlayTrailCue(ETrailCue Cue,float Strength=1.f);
 void StoreLegendMemory();
 void UpdateBaitfish();
 UPROPERTY() TArray<UStaticMeshComponent*> Baitfish;
 FVector ShoalOrigin=FVector::ZeroVector;
 float ShoalHeading=0,ShoalTime=-100;
 void RunJourneyCapture(float Dt);
 float TwitchSign=1;
 float FrameDelta=1.f/60.f;
 float PhaseTime=0, Interest=0, LastTwitch=-10, Clock=0;
 float LastReelStop=-10,LastFollowCue=-10,Impact=0,HookFacingYaw=0,HookFacingPitch=0;
 float LastCastQuality=0;
 float RodSideInput=0,RodLiftInput=0;
 FVector FightBearing=FVector::ForwardVector;
 void Announce(const FString& Title,const FString& Detail,float Seconds,float Punch=0);
 void StartFight();
 void EndFight(bool bSuccess,const FString& Reason);
 void TickEncounter(float Dt);
 void RunEncounterTest();
 void RunEncounterCapture(float Dt);
 void UpdateProgression();
 void RunProgressionTest();
 void PopulateLake();
 void ReplenishFish(ALureFish* Released);
 void RunPopulationTest();
 int32 PopulationSeed=0,PopulationGeneration=0;
 bool Reeling=false;
 void MoveForward(float V);
 void MoveRight(float V);
 void LookYaw(float V);
 void LookPitch(float V);
 void PressCast();
 void ReleaseCast();
 void ReelStart();
 void ReelStop();
 void Strike();
 void ResetCast();
 void SwitchLure();
 void DragUp();
 void DragDown();
 void SetPhase(EFishingPhase Next);
 void RunSmokeTest();
};

UCLASS()
class LUREGAME_API ALureHUD : public AHUD {
 GENERATED_BODY()
public:
 virtual void DrawHUD() override;
private:
 UPROPERTY() UFont* ChineseFont;
 void DrawWorkshop(ALurePawn& Pawn);
 void DrawFieldNotes(ALurePawn& Pawn);
};

UCLASS()
class LUREGAME_API ALureGameMode : public AGameModeBase {
 GENERATED_BODY()
public:
 ALureGameMode();
 virtual void BeginPlay() override;
};
