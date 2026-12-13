#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"

namespace {
// Emit a tagged save with the pre-workshop schema, using the live journal.
struct FBeforeWorkshop : FObjectAndNameAsStringProxyArchive {
 explicit FBeforeWorkshop(FArchive& Inner):FObjectAndNameAsStringProxyArchive(Inner,false){}
 virtual bool ShouldSkipProperty(const FProperty* Property) const override {
  if(Property){
   const FName Field=Property->GetFName();
   if(Field==GET_MEMBER_NAME_CHECKED(ULureSave,EquippedRod) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,EquippedReel) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,EquippedLine) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,EquippedBait) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,WorkshopPoints) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,TackleLevels))return true;
  }
  return FObjectAndNameAsStringProxyArchive::ShouldSkipProperty(Property);
 }
};
}

void ALurePawn::RunWorkshopTest(){
 int32 Failures=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_WORKSHOP %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Failures+=!Pass;
 };
 auto Finish=[&](){
  UE_LOG(LogTemp,Display,TEXT("LURE_WORKSHOP COMPLETE failures=%d"),Failures);
  FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
 };
 auto* PC=Cast<APlayerController>(GetController());
 Check(PC && PC->PlayerInput && InputComponent && SaveData && SaveData->TackleLevels.Num()==9 &&
  !Fish.IsEmpty() && IsValid(Fish[0]),TEXT("live inputs, inventory and fish are initialized"));
 if(Failures){Finish();return;}
 auto Tap=[&](FKey Key){
  PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1));
  PC->PlayerInput->ProcessInputStack({InputComponent},1.f/60.f,false);
  PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0));
  PC->PlayerInput->ProcessInputStack({InputComponent},1.f/60.f,false);
 };
 const FWorkshopStats Initial=TackleStats();
 const double StandardSpeed=PredictCast(1.f).Velocity.Size();
 Check(SaveData->WorkshopPoints==0 && Initial.Launch==1 && Initial.Retrieve==1 &&
  Initial.Control==1 && Initial.Resistance==1 && FMath::Abs(StandardSpeed-3200.)<.01 && RetrieveSpeed()==180,
  TEXT("starter set preserves original casting, retrieve and fight parameters"));

 Tap(EKeys::B);Tap(EKeys::Left);
 Check(bMenuOpen && MenuPage==6 && Workshop.Row==0 && Workshop.Choice[0]==2,TEXT("B opens workshop, left wraps to locked rod"));
 Tap(EKeys::Enter);Tap(EKeys::U);
 Check(SaveData->EquippedRod==0 && SaveData->TackleLevels[2]==0 && SaveData->WorkshopPoints==0,
  TEXT("locked preview cannot be equipped or bought without points"));
 Tap(EKeys::Right);Tap(EKeys::D);
 Tap(EKeys::S);Tap(EKeys::D);
 Tap(EKeys::Down);Tap(EKeys::Right);
 Tap(EKeys::Down);Tap(EKeys::A);
 Check(SaveData->EquippedRod==0 && LureType==0 && RetrieveSpeed()==180,TEXT("browsing four slots leaves live loadout alone"));
 Tap(EKeys::Enter);Tap(EKeys::B);
 Check(!bMenuOpen && SaveData->EquippedRod==1 && SaveData->EquippedReel==1 && SaveData->EquippedLine==1 &&
  LureType==4 && Lure->GetStaticMesh() && Lure->GetStaticMesh()->GetName()==TEXT("SM_Jig"),
  TEXT("Enter applies all four independent choices including the live lure mesh"));
 Check(PredictCast(1.f).Velocity.Size()>StandardSpeed && RetrieveSpeed()>180 &&
  TackleStats().Control<1.f && TackleStats().Resistance<1.f,TEXT("long fast setup trades control and line protection for speed"));
 AlignCast();
 float Low=0,High=0;
 const bool Aimed=AimBand(Low,High);
 PressCast();Charge=(Low+High)*.5f;
 const FVector Preview=PredictCast(Charge).Landing();
 ReleaseCast();PhaseTime=CastPath.Duration;UpdateLure(0);
 Check(Aimed && Phase==EFishingPhase::Retrieving && LurePosition.Equals(Preview,.01) &&
  FVector::Dist2D(LurePosition,TargetWater())<TargetRadius,TEXT("equipped cast, aim band and flight agree at water entry"));
 ResetCast();

 auto Land=[&](bool Trophy){
  ActiveFish=Fish[0];
  const float OldWeight=ActiveFish->Weight;
  ActiveFish->Weight=Trophy?TrophyThreshold(ActiveFish->Species)+.2f:.35f;
  ++Catches;RecordCatch();
  ActiveFish->Weight=OldWeight;
  ActiveFish=nullptr;
 };
 Land(false);
 Check(SaveData->WorkshopPoints==2 && !bTrophy,TEXT("ordinary recorded catch awards two workshop points"));
 Tap(EKeys::B);Tap(EKeys::D);Tap(EKeys::U);
 Check(SaveData->TackleLevels[2]==1 && SaveData->WorkshopPoints==0 && SaveData->EquippedRod==1,
  TEXT("unlock spends earned points and keeps current rod until confirmation"));
 Tap(EKeys::Enter);Tap(EKeys::B);
 RestoreWorkshop();
 Check(SaveData->EquippedRod==2 && SaveData->WorkshopPoints==0,TEXT("zero balance is never credited on restore"));
 const float BeforeUpgrade=TackleStats().Control;
 Land(true);
 Check(SaveData->WorkshopPoints==3 && bTrophy,TEXT("trophy grants one extra point"));
 Tap(EKeys::B);Tap(EKeys::U);Tap(EKeys::B);
 Check(SaveData->TackleLevels[2]==2 && SaveData->WorkshopPoints==0 && TackleStats().Control>BeforeUpgrade,
  TEXT("upgrading equipped rod improves control immediately"));
 Land(true);Land(false);Land(false);
 OpenWorkshop();WorkshopAction(FWorkshopMenu::Upgrade);WorkshopAction(FWorkshopMenu::Upgrade);
 Check(SaveData->TackleLevels[2]==3 && SaveData->WorkshopPoints==2,TEXT("level cap prevents repeated spending"));
 WorkshopAction(FWorkshopMenu::Down);WorkshopAction(FWorkshopMenu::Down);
 WorkshopAction(FWorkshopMenu::Right);WorkshopAction(FWorkshopMenu::Upgrade);WorkshopAction(FWorkshopMenu::Apply);
 OpenWorkshop();
 Check(SaveData->EquippedLine==2 && SaveData->WorkshopPoints==0 &&
  TackleStats().Resistance>1.f && TackleStats().Launch<1.f,TEXT("abrasion-resistant line has a casting penalty"));

 LurePosition=TargetWater();ActiveFish=Fish[0];
 SetPhase(EFishingPhase::Bite);PhaseTime=BiteWindow*.43f;StartFight();
 Check(Fight.Tackle.Control>1 && Fight.Tackle.Retrieve>1 && Fight.Tackle.Resistance>1,
  TEXT("real hook-up copies equipped stats to fight"));
 const int32 BeforeReel=SaveData->EquippedReel;
 OpenWorkshop();WorkshopAction(FWorkshopMenu::Down);WorkshopAction(FWorkshopMenu::Left);
 WorkshopAction(FWorkshopMenu::Apply);OpenWorkshop();
 Check(Phase==EFishingPhase::Fighting && SaveData->EquippedReel==BeforeReel,TEXT("paused fight cannot be re-equipped"));
 // Replay the same fish and controls under the two rigs for a direct A/B test.
 FFightInput Wind;Wind.bReeling=true;Wind.Drag=.55f;
 FFishingFight Geared=Fight;
 Geared.Move=EFightMove::Recover;Geared.MoveDuration=3.f;
 FFishingFight Standard=Geared;Standard.Tackle=FWorkshopStats();
 Standard.Step(.25f,Wind);Geared.Step(.25f,Wind);
 Check(Geared.Energy<Standard.Energy && Geared.Distance<Standard.Distance,
  TEXT("strong rod tires the fish faster and high-ratio reel shortens line"));
 Geared=Fight;Geared.Tension=1.25f;Geared.MoveTime=1.25f;Geared.MoveDuration=3.f;
 Standard=Geared;Standard.Tackle=FWorkshopStats();Wind.Drag=1.f;
 Standard.Step(.2f,Wind);Geared.Step(.2f,Wind);
 Check(Geared.LineCondition>Standard.LineCondition && Geared.LineCondition<1.f,TEXT("tough line mitigates actual overload wear"));
 ResetCast();

 TArray<uint8> Payload;
 const bool Written=UGameplayStatics::SaveGameToMemory(SaveData,Payload);
 ULureSave* Read=Written?Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Payload)):nullptr;
 Check(Read && Read->EquippedRod==2 && Read->EquippedReel==1 && Read->EquippedLine==2 &&
  Read->EquippedBait==4 && Read->TackleLevels==SaveData->TackleLevels && Read->WorkshopPoints==0,
  TEXT("real save serialization preserves all selections, levels and balance"));
 if(Read){
  SaveData=Read;TravelTo(0);RestoreWorkshop();
  Check(LureType==4 && TackleStats().Resistance>1.f && SaveData->WorkshopPoints==0,
   TEXT("restored lure overrides initial spot recommendation without refunding points"));
 }
 TArray<uint8> LegacyBytes;
 {FMemoryWriter Writer(LegacyBytes,true);FBeforeWorkshop Archive(Writer);SaveData->Serialize(Archive);}
 ULureSave* Legacy=NewObject<ULureSave>(this);
 {FMemoryReader Reader(LegacyBytes,true);FObjectAndNameAsStringProxyArchive Archive(Reader,true);Legacy->Serialize(Archive);}
 Check(Legacy->TackleLevels.IsEmpty() && Legacy->WorkshopPoints==-1 && Legacy->EquippedBait==-1 &&
  Legacy->Journal.Num()==5 && Legacy->Experience==SaveData->Experience,TEXT("pre-workshop tagged save retains journal and progression"));
 SaveData=Legacy;TravelTo(1);RestoreProgression();RestoreWorkshop();RestoreWorkshop();
 Check(SaveData->WorkshopPoints==12 && SaveData->EquippedRod==0 && TackleStats().Launch==1 && LureType==1,
  TEXT("old catches and trophies are credited exactly once with local recommended bait"));
 SaveData->EquippedLine=2;SaveData->EquippedRod=55;SaveData->EquippedReel=-1;SaveData->EquippedBait=14;
 SaveData->TackleLevels={-1,25,0};RestoreWorkshop();
 Check(SaveData->EquippedRod==0 && SaveData->EquippedReel==0 && SaveData->EquippedLine==0 &&
  SaveData->EquippedBait==1 && SaveData->TackleLevels.Num()==9 && SaveData->TackleLevels[0]==1 &&
  SaveData->TackleLevels[1]==3,TEXT("malformed or locked selections and partial inventory are repaired"));
 const int32 PreviousPoints=SaveData->WorkshopPoints;
 SaveData->WorkshopPoints=-11;RestoreWorkshop();RestoreWorkshop();
 Check(SaveData->WorkshopPoints==0,TEXT("invalid negative balances do not repeat old catch awards"));
 SaveData->WorkshopPoints=PreviousPoints;
 OpenWorkshop();WorkshopAction(FWorkshopMenu::Right);
 MenuAction(TEXT("back"));MenuAction(TEXT("play"));OpenWorkshop();
 Check(Workshop.Choice[0]==SaveData->EquippedRod && Workshop.Choice[0]==0 &&
  SaveData->WorkshopPoints==PreviousPoints,TEXT("discarding a preview never changes live gear or spends points"));
 OpenWorkshop();
 Failures+=RunTackleLookTest();
 Finish();
}
