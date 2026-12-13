#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "PondLegends.h"
#include "CoveTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"

FString ALurePawn::LegendName(int32 Id){
 return Id>=0 && Id<=PondLegends::GiantId?PondLegends::Profile(Id).Name:TEXT("");
}

void ALurePawn::UpdateFishWater(){
 UpdateBaitfish();
 UpdateGiant();
 for(int32 Id=0;Id<UE_ARRAY_COUNT(PondLegends::Fish);++Id){
  // Previous encounters recover in game time even while fishing elsewhere.
  const int32 Index=PondLegends::Fish[Id].Spot;
  if(Spot==Index || (SaveData && SaveData->LegendMemory.Contains(Id)))EnsurePondFish(Index);
 }
 for(auto* Resident:Fish){
  if(!IsValid(Resident) || Resident->HabitatIndex<0 || Resident==ActiveFish)continue;
  if(Resident==LakeGiant)continue;
  if(Resident->HabitatIndex<3){
   // All three original locations share the same continuous lake.
   if(Resident->IsHidden()!=(Spot>=3))Resident->SetActorHiddenInGame(Spot>=3);
   continue;
  }
  // A change of light never takes a hooked fish away. Hidden residents
  // continue to swim and recover so revisiting cannot bypass their rest.
  const int32 Id=Resident->LegendId;
  const bool Visible=Resident->HabitatIndex==Spot &&
   (Id<0 || PondLegends::Fish[Id].IsPresent(TimeOfDay,Weather));
  if(Resident->IsHidden()==Visible)Resident->SetActorHiddenInGame(!Visible);
  if(Visible && Phase==EFishingPhase::Retrieving && PhaseTime==0.f && SplashTime==Clock)
   Resident->StartleAt(SplashPosition,CastPath.Velocity.Size2D());
 }
}

void ALurePawn::StoreLegendMemory(){
 if(!SaveData)return;
 for(const auto* Resident:Fish){
  if(!IsValid(Resident) || Resident->LegendId<0)continue;
  FLegendMemory Snapshot=Resident->CaptureMemory();
  // Saving from the net or quitting during a fight happens before ResetCast.
  // Reserve the same rest interval that a normal release or loss would start.
  if(Resident==ActiveFish && Resident->Behavior!=EFishBehavior::Escaping){
   const bool Landed=Phase==EFishingPhase::Landed || Phase==EFishingPhase::Releasing;
   ++Snapshot.Meetings;Snapshot.Bait=LureType;Snapshot.Recognition=1.f;
   Snapshot.Rest=Resident->RestAfterEncounter(Landed);
   Snapshot.Caution=FMath::Min(1.f,Snapshot.Caution+(Landed?.8f:.55f));
  }
  if(Snapshot.Meetings>0)SaveData->LegendMemory.Add(Resident->LegendId,Snapshot);
 }
}

void ALurePawn::UpdateBaitfish(){
 const float Age=Clock-ShoalTime;
 if(Baitfish.IsEmpty()){
  // Reuse four small silver swimmers. Components have no collision and
  // never enter the resident list, lure selection or catch statistics.
  auto* BodyMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fishing/JourneyFish/SM_TroutBody.SM_TroutBody"));
  auto* TailMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fishing/JourneyFish/SM_TroutTail.SM_TroutTail"));
  auto* Silver=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/JourneyFish/M_GhostPike.M_GhostPike"));
  if(!BodyMesh || !TailMesh)return;
  for(int32 I=0;I<4;++I){
   auto MakePart=[&](USceneComponent* Parent,UStaticMesh* Mesh,bool Independent){
    auto* Part=NewObject<UStaticMeshComponent>(this);
    Part->SetupAttachment(Parent);
    Part->SetAbsolute(Independent,Independent,Independent);
    Part->SetStaticMesh(Mesh);
    if(Silver)Part->SetMaterial(0,Silver);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);Part->SetCastShadow(false);
    Part->SetVisibility(false);Part->RegisterComponent();
    return Part;
   };
   auto* Fry=MakePart(RootComponent,BodyMesh,true);
   auto* Fin=MakePart(Fry,TailMesh,false);
   Fin->SetRelativeLocation(FVector(-21.4,0,0));
   Baitfish.Add(Fry);
  }
 }
 if(Age<0 || Age>=.85f || bObserve || bMenuOpen ||
    (Phase==EFishingPhase::Ready && !FeedingActive())){
  for(auto* Fry:Baitfish)if(Fry->IsVisible())Fry->SetVisibility(false,true);
  return;
 }
 for(int32 I=0;I<Baitfish.Num();++I){
  auto* Fry=Baitfish[I];
  const float T=Age-.041f*I;
  const float Lift=202.f+22.f*((I*3)%4);
  const bool Flying=T>=0.f && T<2.f*Lift/980.f;
  if(Fry->IsVisible()!=Flying)Fry->SetVisibility(Flying,true);
  if(!Flying)continue;
  const float Heading=ShoalHeading-53.f+34.f*I;
  const FVector Out=FRotator(0,Heading,0).Vector();
  const FVector Velocity=Out*(168.f+23.f*I)+FVector(0,0,Lift);
  const FVector P=ShoalOrigin+Out*(9.f+4.f*I)+Velocity*T-FVector(0,0,490.f*T*T);
  FRotator Angle=(Velocity-FVector(0,0,980.f*T)).Rotation();
  Angle.Roll=FMath::Sin(T*18+I)*31;
  const float Scale=.26f+.036f*I;
  Fry->SetWorldTransform(FTransform(Angle,P,FVector(Scale)));
  if(!Fry->GetAttachChildren().IsEmpty())
   Fry->GetAttachChildren()[0]->SetRelativeRotation(FRotator(0,24.f*FMath::Sin(31.f*T+I),0));
 }
}

void ALurePawn::ShowPursuit(ALureFish* Resident,bool bAttack){
 const auto State=Resident->Behavior;
 const bool Pursuing=Phase==EFishingPhase::Retrieving && !Resident->IsHidden() &&
  (State==EFishBehavior::Following || State==EFishBehavior::Hesitating || State==EFishBehavior::Attacking);
 if(!Pursuing){
  const bool SurfacePass=!bObserve && !Resident->IsHidden() &&
   ((Resident->IsSurfaceForaging() && (Phase==EFishingPhase::Ready || Phase==EFishingPhase::Charging)) || Resident->IsStartled());
  Resident->ShowWake(SurfacePass?.7f*FMath::SmoothStep(-80.f,-18.f,float(Resident->GetActorLocation().Z)):0.f);
  return;
 }
 const FVector P=Resident->GetActorLocation();
 const float Proximity=1.f-FMath::SmoothStep(400.f,850.f,float(FVector::Dist2D(P,LurePosition)));
 const float Shallow=1.f-FMath::SmoothStep(28.f,132.f,float(-P.Z));
 const float Strength=Proximity*Shallow*(State==EFishBehavior::Hesitating?.72f:1.f);
 Resident->ShowWake(bObserve || bAttack?0.f:Strength);
 if(!bObserve && Clock-ShoalTime>=7.f &&
    ((Strength>.59f && Resident->InterestLevel>.4f) || (bAttack && P.Z>-60.f))){
  ShoalOrigin=Cove::Constrain(P,Resident->HabitatIndex,195.f);ShoalOrigin.Z=0;
  ShoalHeading=(LurePosition-P).Rotation().Yaw;
  ShoalTime=Clock;
  UpdateBaitfish();
 UpdateGiant();
 }
 if(bAttack && (P.Z>-60.f || LurePosition.Z>-12.f)){
  SurfaceCue(LurePosition,1.f);
 }else if(Strength>.6f && Resident->InterestLevel>.25f && Clock-CueTime>1.2f){
  SurfaceCue(P,State==EFishBehavior::Attacking?.78f:.36f);
 }
 if(Resident->LegendId<0 || !SaveData)return;
 const int32 Bit=1<<Resident->LegendId;
 if(!(SaveData->LegendsSeen&Bit) && (bAttack || (Proximity>.6f && Resident->InterestLevel>.23f))){
  SaveData->LegendsSeen|=Bit;
  SaveSession();
 }
}

int32 ALurePawn::RunLegendTest(){
 int32 Failures=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  if(!Pass)++Failures;
  UE_LOG(LogTemp,Display,TEXT("LURE_LEGEND_TEST %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
 };
 if(!SaveData)return 1;
 bMenuOpen=false;ResetCast();Clock+=8.f;
 for(int32 Id=0;Id<UE_ARRAY_COUNT(PondLegends::Fish);++Id){
  const auto& Legend=PondLegends::Fish[Id];
  const int32 Bit=1<<Id;
  Spot=Legend.Spot;SetActorLocation(BankLocation(Spot));EquipLure(Legend.Lure);
  RetrieveGear=Id==0?1:2;
  Weather=Id==0?0:2;TimeOfDay=1;
  UpdateFishWater();EnsurePondFish(Spot);
  ALureFish* Named=nullptr;
  int32 Residents=0,NamedCount=0,SpeciesMask=0;
  bool Layout=true;
  for(auto* Candidate:Fish)if(IsValid(Candidate) && Candidate->HabitatIndex==Spot){
   ++Residents;SpeciesMask|=1<<Candidate->Species;
   const FVector H=Candidate->Home;
   Layout&=Cove::Basin(Spot).Distance(H.X,H.Y)<-150 && H.Z>Cove::Height(H.X,H.Y)+30.f;
   if(Candidate->LegendId==Id){Named=Candidate;++NamedCount;}
  }
  Check(Layout && Residents==10 && NamedCount==1 && SpeciesMask==(Id==0?7:14),
   TEXT("repeat visits retain nine residents, three species and a unique individual"));
  if(!Named)continue;
  const FVector Home=Named->Home;
  Check(Named->IsHidden() && !Named->CanRespondToLure(Home),TEXT("absent in the afternoon"));
  TimeOfDay=Legend.Time;
  if(Id==1){
   Weather=0;UpdateFishWater();
   Check(Named->IsHidden() && !Named->CanRespondToLure(Home),TEXT("a clear morning does not reveal the ghost"));
   Weather=2;
  }
  UpdateFishWater();
  const FVector WrongDepth(Home.X,Home.Y,Id==0?-115.f:-5.f);
  const FVector OtherWater=PondLegends::Fish[1-Id].Home;
  Check(Named->CanRespondToLure(Home) && !Named->CanRespondToLure(WrongDepth) &&
   !Named->CanRespondToLure(OtherWater),TEXT("first contact respects time, weather, depth and water body"));
  FLurePresentation Preferred;Preferred.LureType=Legend.Lure;
  FLurePresentation Other;Other.LureType=0;
  Check(Named->ResponseScore(Home,Preferred)<Named->ResponseScore(Home,Other),
   TEXT("matching presentation wins the resident's attention"));
  auto* Skin=Id==0?Named->Tail->GetMaterial(0):Named->Body->GetMaterial(0);
  Check(Skin && Skin->GetName()==(Id==0?TEXT("M_KingTail"):TEXT("M_GhostPike")) &&
   Named->Weight==Legend.Weight,TEXT("individual scale and variant material loaded"));

  bool SawWake=false,SawFry=false;
  const float BeforeShoal=ShoalTime;
  auto Retrieve=[&](){
   // Use actual lure physics, selection against all neighbours and bite
   // logic. Only the splashdown point is fixed, with no fish state injection.
   LurePosition=TargetWater();SetPhase(EFishingPhase::Retrieving);
   LastReelStop=Clock;LastTwitch=Clock-10;Reeling=false;
   constexpr float Step=1.f/30.f;
   for(int32 Frame=0;Frame<360 && Phase==EFishingPhase::Retrieving;++Frame){
    Clock+=Step;PhaseTime+=Step;
    if(Id==0){
     if(Frame%30==1)Strike();
    }else if(Frame>=68){
     if((Frame-68)%60<35)ReelStart();else ReelStop();
    }
    UpdateLure(Step);UpdateFish(Step);
    SawWake|=Named->WakeVisible();
    for(auto* Fry:Baitfish){
     const FVector At=Fry->GetComponentLocation();
     SawFry|=Fry->IsVisible() && At.Z>4.f && At.Z<38.f && Cove::Basin(Spot).Distance(At.X,At.Y)<0;
    }
   }
   return Phase==EFishingPhase::Bite && ActiveFish==Named;
  };
  const bool First=Retrieve();
  Check(First && (SaveData->LegendsSeen&Bit),TEXT("natural bite among competing residents updates discovery"));
  Check(SawWake && !Named->WakeVisible(),TEXT("a surface shadow follows the approach and clears on contact"));
  if(Id==0){
   Check(SawFry && Baitfish.Num()==4 && ShoalTime-BeforeShoal>=7.f,
    TEXT("a shallow pursuit scatters a bounded group of silver baitfish above the pond"));
   Clock+=1.f;UpdateBaitfish();
   bool Settled=true;
   for(auto* Fry:Baitfish)Settled&=!Fry->IsVisible();
   Check(Settled,TEXT("all four ballistic paths finish underwater without permanent surface props"));
  }
  if(!First){ResetCast();continue;}
  PhaseTime=.43f*BiteWindow;Strike();
  EndFight(false,TEXT("脱钩了"));
  Check(Named->Cooldown>=22 && !Named->CanRespondToLure(Home) && (SaveData->LegendsEscaped&Bit),
   TEXT("escape persists as a sighting and prevents an immediate second strike"));
  TArray<uint8> RecoveryBytes;
  ULureSave* Recovery=UGameplayStatics::SaveGameToMemory(SaveData,RecoveryBytes)?
   Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(RecoveryBytes)):nullptr;
  const auto* Saved=Recovery?Recovery->LegendMemory.Find(Id):nullptr;
  Check(Saved && Saved->Rest==Named->Cooldown && Saved->Bait==Legend.Lure &&
   Saved->Meetings==Named->EncounterCount && Saved->Caution==Named->Wariness,
   TEXT("saving directly after escape preserves the remaining rest and the specific lure"));
  auto* Probe=GetWorld()->SpawnActor<ALureFish>();
  Check(Probe!=nullptr,TEXT("memory replay probe spawned"));
  if(Probe && Saved){
   Probe->Initialize(Home,.6f);Probe->SetSpecies(Legend.Species);
   Probe->ConfigureHabitat(Spot,1100.f,1800.f);Probe->RestoreMemory(*Saved);
   // Both species naturally rate a minnow as highly as the suggested bait.
   // Suppress named priority on this probe to measure learned caution alone.
   Check(!Probe->CanRespondToLure(Home) && Probe->BaitRecognition(Legend.Lure)==1.f &&
    Probe->BaitRecognition(0)==0 && Probe->ResponseScore(Home,Preferred)>Probe->ResponseScore(Home,Other),
    TEXT("reload cannot reset recovery and changing bait avoids learned hesitation"));
   for(int32 Frame=0;Frame<850;++Frame)Probe->Simulate(.1f,Home,false,Preferred);
   Check(Probe->CanRespondToLure(Home) && Probe->BaitRecognition(Legend.Lure)==0 &&
    FMath::IsNearlyEqual(Probe->ResponseScore(Home,Preferred),Probe->ResponseScore(Home,Other)),
    TEXT("rest gradually restores the original response to the previous lure"));
   if(Id==0){
    const FVector Near=Probe->GetActorLocation()+FVector(10,0,0);
    Check(!Probe->StartleAt(Near,1300.f) && !Probe->StartleAt(Near+FVector(200,0,0),3100.f) &&
     Probe->StartleAt(Near,3100.f) && Probe->IsStartled() && !Probe->CanRespondToLure(Home),
     TEXT("only a forceful splash directly above a shallow fish startles it"));
    for(int32 Frame=0;Frame<30;++Frame)Probe->Simulate(.1f,Home,false,Preferred);
    Check(Probe->CanRespondToLure(Home) && !Probe->IsStartled(),
     TEXT("brief flight from a splash does not start a new escape cooldown"));
   }
  }
  if(Probe)Probe->Destroy();
  bool StayedInWater=true;
  for(int32 Step=0;Step<390;++Step){
   Clock+=.1f;UpdateFish(.1f);
   for(auto* Candidate:Fish)if(IsValid(Candidate) && Candidate->HabitatIndex>=3){
    const FVector At=Candidate->GetActorLocation();
    StayedInWater&=Cove::Basin(Candidate->HabitatIndex).Distance(At.X,At.Y)<-90.f &&
     At.Z<0 && At.Z>Cove::Height(At.X,At.Y);
   }
  }
  Check(StayedInWater && Named->Home==Home && Named->CanRespondToLure(Home),
   TEXT("all pond fish remain inside their basin and the same fish recovers"));
  const bool Again=Retrieve();
  Check(Again,TEXT("repeat the approach after recovery for a second natural bite"));
  if(!Again){ResetCast();continue;}
  PhaseTime=.43f*BiteWindow;Strike();
  // The fight has its own regression test. Exercise the real landing,
  // journal and release paths once this second natural bite is hooked.
  EndFight(true,TEXT(""));
  Check(!SaveData->Journal.IsEmpty() && SaveData->Journal[0].LegendId==Id &&
   SaveData->Journal[0].Species==Named->SpeciesName() && SaveData->Journal[0].SpotId==Spot &&
   SaveData->Journal[0].Weight==Legend.Weight && (SaveData->LegendsCaught&Bit),
   TEXT("a named catch retains its species, weight, water and individual journal id"));
  const auto* AtNet=SaveData->LegendMemory.Find(Id);
  Check(AtNet && AtNet->Rest>=55.f,TEXT("saving before release already reserves the rest interval"));
  ResetCast();
  Check(Named->Cooldown>=55 && Named->bLastReleased && Named->Home==Home,
   TEXT("net release returns the original resident to its pond"));
 }
 TArray<uint8> Buffer;
 ULureSave* Reloaded=UGameplayStatics::SaveGameToMemory(SaveData,Buffer)?
  Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Buffer)):nullptr;
 Check(Reloaded && (Reloaded->LegendsSeen&3)==3 && (Reloaded->LegendsEscaped&3)==3 &&
  (Reloaded->LegendsCaught&3)==3 && Reloaded->Journal.Num()>=2 &&
  Reloaded->LegendMemory.Num()==2 && Reloaded->LegendMemory.FindRef(1).Rest>=55.f &&
  Reloaded->Journal[0].LegendId==1 && Reloaded->Journal[1].LegendId==0,
  TEXT("both encounters, escapes and catches survive a save round trip"));
 UE_LOG(LogTemp,Display,TEXT("LURE_LEGEND_TEST COMPLETE failures=%d"),Failures);
 return Failures;
}
