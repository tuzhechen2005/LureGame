#include "LureWorld.h"
#include "FishingVisuals.h"
#include "LureSave.h"
#include "PondLegends.h"
#include "CoveTerrain.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace {
constexpr int32 HabitatCount=3;
constexpr int32 ResidentsPerHabitat=6;
constexpr int32 MaximumPerHabitat=8;
constexpr int32 ReplaySeed=731947;

bool UsesLegacyPopulation(){
 // These fixtures contain indexed fish references and calibrated cast paths.
 // Keep their five homes, offsets and response ranges exactly reproducible.
 const TCHAR* Flags[]={TEXT("LureSmokeTest"),TEXT("LureInputTest"),TEXT("LureSessionTest"),
  TEXT("LureEncounterTest"),TEXT("LureProgressionTest"),TEXT("LureCapture"),
  TEXT("LureMenuCapture"),TEXT("LureRigReview"),TEXT("LureEncounterCapture")};
 for(const TCHAR* Flag:Flags)if(FParse::Param(FCommandLine::Get(),Flag))return true;
 return false;
}

struct FResident {
 FVector Home;
 float Offset=0,NoticeRadius=0,TerritoryRadius=0;
 int32 Species=0,Habitat=0;
};

FVector SafeHabitatPosition(FVector Position){
 Position.X=FMath::Max(Position.X,static_cast<double>(Cove::ShoreX(Position.Y)+450.f));
 // Clearance includes the patrol's small vertical oscillation and body depth.
 Position.Z=FMath::Clamp(Position.Z,static_cast<double>(Cove::Height(Position.X,Position.Y)+65.f),-45.0);
 return Position;
}

TArray<FResident> MakeResidents(int32 Seed){
 FRandomStream Random(Seed);
 // Each recommended bearing crosses shallow cover, a second feeding lane
 // and deeper water. Coordinates are in cm, relative to the lake origin.
 const FVector Homes[HabitatCount][ResidentsPerHabitat]={
  {FVector(1150,-150,-68),FVector(1500,450,-89),FVector(1970,390,-110),
   FVector(2520,-380,-125),FVector(2860,680,-193),FVector(3330,100,-252)},
  {FVector(1020,-1830,-57),FVector(1460,-2040,-65),FVector(1730,-1400,-93),
   FVector(2320,-2290,-102),FVector(2660,-1750,-132),FVector(3020,-2480,-174)},
  {FVector(1230,1600,-89),FVector(1730,2240,-136),FVector(2110,1700,-179),
   FVector(2540,2470,-214),FVector(2880,1890,-187),FVector(3540,2360,-313)}
 };
 const int32 Species[HabitatCount][ResidentsPerHabitat]={{0,1,0,2,1,0},{1,0,1,2,0,2},{3,1,3,2,3,0}};
 TArray<FResident> Residents;
 for(int32 Habitat=0;Habitat<HabitatCount;++Habitat){
  for(int32 Slot=0;Slot<ResidentsPerHabitat;++Slot){
   FResident Resident;
   Resident.Habitat=Habitat;Resident.Species=Species[Habitat][Slot];
   // Separate draws keep replay order independent of function-argument
   // evaluation order across toolchains.
   const double JitterX=Random.FRandRange(-130.f,130.f);
   const double JitterY=Random.FRandRange(-120.f,120.f);
   const double JitterZ=Random.FRandRange(-18.f,18.f);
   Resident.Home=SafeHabitatPosition(Homes[Habitat][Slot]+FVector(JitterX,JitterY,JitterZ));
   Resident.Offset=Random.FRandRange(0.f,1000.f);
   Resident.NoticeRadius=Random.FRandRange(800.f,1000.f);
   Resident.TerritoryRadius=Random.FRandRange(1200.f,1450.f);
   Residents.Add(Resident);
  }
 }
 return Residents;
}

ALureFish* SpawnResident(UWorld* World,const FResident& Resident){
 ALureFish* Fish=World->SpawnActor<ALureFish>();
 if(!Fish)return nullptr;
 Fish->Initialize(Resident.Home,Resident.Offset);
 Fish->SetSpecies(Resident.Species);
 Fish->ConfigureHabitat(Resident.Habitat,Resident.NoticeRadius,Resident.TerritoryRadius);
 return Fish;
}
}

void ALurePawn::PopulateLake(){
 // Safe to call again: population setup never duplicates live actors.
 if(Fish.Num()>0)return;
 const bool bModernFixture=FParse::Param(FCommandLine::Get(),TEXT("LureCurrentCapture")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureRiseCapture")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LurePopulationTest")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureShoreCapture")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureJourneyTest")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureJourneyCapture")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureExpeditionTest")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureTrailTest")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LurePhotoCapture")) ||
  FParse::Param(FCommandLine::Get(),TEXT("LureTrailCapture"));
 const bool bLegacy=!bModernFixture && UsesLegacyPopulation();
 const bool bDeterministic=bLegacy || bModernFixture;
 PopulationSeed=bDeterministic?ReplaySeed:static_cast<int32>(FPlatformTime::Cycles64()&0x7fffffff);
 PopulationGeneration=0;
 if(bLegacy){
  const FVector Homes[]={FVector(900,200,-65),FVector(1850,800,-95),FVector(2900,-500,-140),FVector(4100,1000,-100),FVector(5400,0,-120)};
  for(int32 Index=0;Index<UE_ARRAY_COUNT(Homes);++Index){
   if(ALureFish* Resident=GetWorld()->SpawnActor<ALureFish>()){
    Resident->Initialize(Homes[Index],Index*2.7f);Resident->SetSpecies(Index%4);Fish.Add(Resident);
   }
  }
 }else{
  for(const FResident& Resident:MakeResidents(PopulationSeed)){
   if(ALureFish* Spawned=SpawnResident(GetWorld(),Resident))Fish.Add(Spawned);
  }
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_POPULATION seed=%d fish=%d legacy_fixture=%s"),PopulationSeed,Fish.Num(),bLegacy?TEXT("true"):TEXT("false"));
}

void ALurePawn::EnsurePondFish(int32 Index){
 if(Index!=3 && Index!=4)return;
 for(const ALureFish* Resident:Fish)if(IsValid(Resident) && Resident->HabitatIndex==Index)return;
 // Offsets from each basin's centre. Perch school in the lee of the log,
 // while the cooler pond has trout on the shelves and pike in open water.
 struct FStation {int32 Species;float X,Y,Z;};
 static constexpr FStation Timber[]={
  {0,1030,-170,-57},{1,670,640,-68},{1,550,700,-84},{1,480,570,-61},
  {0,190,-300,-92},{0,-550,470,-104},{2,-840,-440,-174},
  {1,210,-1190,-99},{2,-230,1160,-127}
 };
 static constexpr FStation Mist[]={
  {3,770,270,-72},{2,390,-250,-105},{3,190,580,-121},{3,-110,-370,-142},
  {1,40,850,-82},{1,-80,780,-92},{2,-620,320,-187},
  {3,-630,-540,-137},{2,-270,-890,-88}
 };
 FRandomStream Random(PopulationSeed^(Index*7919));
 const Cove::FPond& Pond=Cove::Basin(Index);
 const TConstArrayView<FStation> Stations=Index==3?MakeArrayView(Timber):MakeArrayView(Mist);
 for(const FStation& Station:Stations){
  FResident Resident;
  Resident.Habitat=Index;Resident.Species=Station.Species;
  const float X=Pond.X+Station.X+Random.FRandRange(-62.f,62.f);
  const float Y=Pond.Y+Station.Y+Random.FRandRange(-76.f,76.f);
  Resident.Home=FVector(X,Y,FMath::Max(Station.Z,Cove::Height(X,Y)+52.f));
  Resident.Offset=Random.FRandRange(0.f,1000.f);
  Resident.NoticeRadius=Random.FRandRange(680.f,940.f);
  Resident.TerritoryRadius=Index==3?1120.f:1360.f;
  if(auto* Spawned=SpawnResident(GetWorld(),Resident))Fish.Add(Spawned);
 }
 const int32 Id=Index-3;
 const auto& Legend=PondLegends::Fish[Id];
 FResident Unique;
 Unique.Habitat=Index;Unique.Species=Legend.Species;Unique.Home=Legend.Home;
 Unique.Offset=Id==0?5.8f:19.3f;
 Unique.NoticeRadius=1100.f;Unique.TerritoryRadius=1800.f;
 if(auto* Spawned=SpawnResident(GetWorld(),Unique)){
  Spawned->MarkLegend(Id);
  if(SaveData){
   if(const auto* Prior=SaveData->LegendMemory.Find(Id))Spawned->RestoreMemory(*Prior);
  }
  Spawned->SetActorHiddenInGame(!Legend.IsPresent(TimeOfDay,Weather));
  Fish.Add(Spawned);
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_POND spot=%d residents=%d legend=%s"),Index,Stations.Num(),Legend.Name);
}

void ALurePawn::ReplenishFish(ALureFish* Released){
 if(!IsValid(Released) || Released->HabitatIndex<0 ||
  Released->EncounterCount<=Released->LastPopulationEncounter)return;
 // One opportunity per actual release/escape, even if reset is called twice.
 Released->LastPopulationEncounter=Released->EncounterCount;
 Released->RememberBait(LureType);
 if(Released->LegendId>=0 || Released->HabitatIndex>=HabitatCount){
  // No immigration across the ridge. Both the resident and its rest timer
  // survive travel and return visits, including after a missed hookset.
  if(Released->LegendId>=0 && SaveData){
   const int32 Bit=1<<Released->LegendId;
   SaveData->LegendsSeen|=Bit;
   if(!Released->bLastReleased)SaveData->LegendsEscaped|=Bit;
   SaveSession();
  }
  return;
 }
 ++PopulationGeneration;
 if(bObserve)return;
 const int32 Habitat=Released->HabitatIndex;
 int32 Count=0,Resting=0;
 for(ALureFish* Resident:Fish)if(IsValid(Resident) && Resident->HabitatIndex==Habitat){
  ++Count;
  if(Resident->Cooldown>0)++Resting;
 }
 if(Count>=MaximumPerHabitat)return;
 const uint32 Seed=static_cast<uint32>(PopulationSeed)+static_cast<uint32>(PopulationGeneration)*196613u;
 FRandomStream Random(static_cast<int32>(Seed&0x7fffffffu));
 if(Resting<2 && Random.FRand()>.55f)return;
 const TArray<FResident> Residents=MakeResidents(static_cast<int32>(Seed&0x7fffffffu));
 // Newcomers enter offshore and physically swim into feeding range. Avoid
 // permanently parking both spares in deep water beyond the usual cast.
 FResident Incoming=Residents[Habitat*ResidentsPerHabitat+Random.RandRange(1,4)];
 const double EntryX=Random.FRandRange(4050.f,4700.f);
 const double EntryY=Incoming.Home.Y+Random.FRandRange(-250.f,250.f);
 const FVector Entry=SafeHabitatPosition(FVector(EntryX,EntryY,-260.f));
 if(FVector::DistSquared(Entry,LurePosition)<FMath::Square(1500.f) ||
  FVector::DistSquared(Entry,GetActorLocation())<FMath::Square(2200.f))return;
 if(ALureFish* Spawned=SpawnResident(GetWorld(),Incoming)){
  Spawned->SetActorLocation(Entry);
  Spawned->Cooldown=FMath::Max(Random.FRandRange(9.f,15.f),FVector::Dist(Entry,Incoming.Home)/190.);
  Spawned->Behavior=EFishBehavior::Escaping;
  Fish.Add(Spawned);
  UE_LOG(LogTemp,Display,TEXT("LURE_POPULATION incoming habitat=%d generation=%d fish=%d"),Habitat,PopulationGeneration,Fish.Num());
 }
}

void ALurePawn::RunPopulationTest(){
 int32 Errors=0;
 auto Check=[&](bool bPass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_POPULATION_TEST %s: %s"),bPass?TEXT("PASS"):TEXT("FAIL"),Label);
  if(!bPass)++Errors;
 };
 const TArray<FResident> First=MakeResidents(ReplaySeed),Replay=MakeResidents(ReplaySeed),Other=MakeResidents(ReplaySeed+1);
 bool bReplayMatches=true,bDifferentSeed=false,bLayoutValid=true;
 int32 Counts[HabitatCount]={0,0,0};
 for(int32 Index=0;Index<First.Num();++Index){
  const FResident& Resident=First[Index];++Counts[Resident.Habitat];
  bReplayMatches&=Resident.Home==Replay[Index].Home && Resident.Offset==Replay[Index].Offset && Resident.Species==Replay[Index].Species;
  bDifferentSeed|=Resident.Home!=Other[Index].Home;
  bLayoutValid&=Resident.Home.Z<-40.f && Resident.Home.Z>Cove::Height(Resident.Home.X,Resident.Home.Y)+40.f;
  bLayoutValid&=(Resident.Habitat==0?FMath::Abs(Resident.Home.Y)<1000.f:
   (Resident.Habitat==1?Resident.Home.Y<-1200.f:Resident.Home.Y>1400.f));
 }
 Check(First.Num()==18 && Counts[0]==6 && Counts[1]==6 && Counts[2]==6 && bLayoutValid,TEXT("three populated habitat patches stay inside water and above the bottom"));
 Check(bReplayMatches && bDifferentSeed,TEXT("same seed reproduces layout; different seed changes residents"));
 // Leave room for the full 210 x 150 cm patrol ellipse when checking that
 // the recommended casts have at least one resident within notice range.
 struct FLane {int32 Habitat;float BankY,Yaw,Near,Far,Depth;};
 const FLane Lanes[]={{0,0,10,20,26,80},{1,-1600,-10,15,21,60},{2,1600,6,25,32,155},{1,-1600,-14,27,33,100}};
 bool bCovered=true;
 for(int32 Trial=0;Trial<32;++Trial){
  const TArray<FResident> Layout=MakeResidents(ReplaySeed+Trial);
  for(const FLane& Lane:Lanes){
   const FVector Origin(-420,Lane.BankY,-Lane.Depth);
   for(float Range=Lane.Near;Range<=Lane.Far;Range+=1.f){
    const FVector Point=Origin+FRotator(0,Lane.Yaw,0).Vector()*(Range*100.f);
    bool bInRange=false;
    for(const FResident& Candidate:Layout){
     if(Candidate.Habitat==Lane.Habitat && FMath::Abs(Candidate.Home.Z-Point.Z)<120.f &&
      FVector::Distance(Candidate.Home,Point)+260.f<Candidate.NoticeRadius){bInRange=true;break;}
    }
    bCovered&=bInRange;
   }
  }
 }
 Check(bCovered,TEXT("recommended casts cross occupied feeding lanes across 32 layouts"));
 const int32 OriginalCount=Fish.Num();PopulateLake();
 Check(OriginalCount==18 && Fish.Num()==OriginalCount,TEXT("population setup is idempotent"));

 ALureFish* Probe=SpawnResident(GetWorld(),First[0]);
 Check(Probe!=nullptr,TEXT("population behavior probe spawned"));
 if(Probe){
  const FVector Home=Probe->Home;const float Weight=Probe->Weight;
  FLurePresentation Presentation;Presentation.LureType=0;Presentation.RetrieveSpeed=180.f;
  Check(!Probe->CanRespondToLure(Home+FVector(0,0,300)) && !Probe->CanRespondToLure(Home+FVector(1600,0,0)),TEXT("wrong depth and distant presentations cannot draw a resident"));
  Probe->SetHooked(Home,0);Probe->Escape(true);
  const float ReleaseRest=Probe->Cooldown;
  bool bRestBite=false,bRestFollow=false;
  for(int32 Frame=0;Frame<1200;++Frame){
   Presentation.TwitchAge=FMath::Fmod(Frame/60.f,1.2f);
   bRestBite|=Probe->Simulate(1.f/60.f,Home,true,Presentation);
   bRestFollow|=Probe->Behavior==EFishBehavior::Following || Probe->Behavior==EFishBehavior::Attacking;
  }
  Check(ReleaseRest>=55.f && Probe->Cooldown>0 && !bRestBite && !bRestFollow && Probe->Wariness>0,
   TEXT("released fish ignores repeated close presentations through its rest period"));
  Check(Probe->Home==Home && Probe->Weight==Weight,TEXT("release preserves resident identity and habitat"));
  for(int32 Frame=0;Frame<12000;++Frame)Probe->Simulate(1.f/60.f,Home,false,Presentation);
  Check(Probe->Cooldown==0 && Probe->Wariness==0 && Probe->CanRespondToLure(Home),TEXT("rest and caution recover without forcing a bite"));
  Probe->Escape(false);
  Check(Probe->Cooldown>=22.f && Probe->Cooldown<ReleaseRest && !Probe->CanRespondToLure(Home),TEXT("escaped fish also rests before another encounter"));

  // Play the same approach from shallow cover with each tackle choice.
  // Depth varies by lure. No attack state or interest value is injected.
  const float Depths[]={80.f,100.f,110.f,0.f,0.f};
  const float Speeds[]={180.f,100.f,270.f,270.f};
  const int32 ShallowSlots[]={0,6,9,12};
  int32 Combinations=0;
  const float Step=1.f/30.f;
  for(int32 Type=0;Type<4;++Type){
   const FResident& Shallow=First[ShallowSlots[Type]];
   Probe->Initialize(Shallow.Home,Shallow.Offset);Probe->SetSpecies(Shallow.Species);
   Probe->ConfigureHabitat(Shallow.Habitat,Shallow.NoticeRadius,Shallow.TerritoryRadius);
   for(int32 Bait=0;Bait<5;++Bait){
    Probe->ResetEncounter();Probe->SetActorLocation(Shallow.Home);
    FVector Aim=Shallow.Home+FVector(350,0,0);Aim.Z=-Depths[Bait];
    FLurePresentation TrialBait;TrialBait.LureType=Bait;
    for(int32 Frame=0;Frame<360;++Frame){
     const int32 Cycle=Frame%75;
     TrialBait.RetrieveSpeed=Cycle<36?Speeds[Type]:0.f;
     TrialBait.PauseSeconds=FMath::Max(0,Cycle-36)*Step;
     TrialBait.TwitchAge=Frame<39?100.f:((Frame-39)%75)*Step;
     Aim.X-=TrialBait.RetrieveSpeed*Step;
     if(Bait==4){
      const float Hop=FMath::Max(0.f,FMath::Min(TrialBait.TwitchAge*270.f,(1.f-TrialBait.TwitchAge)*90.f));
      Aim.Z=Cove::Height(Aim.X,Aim.Y)+7.f+Hop;
     }
     if(Probe->Simulate(Step,Aim,true,TrialBait)){Combinations+=Probe->Species==Type;break;}
    }
   }
  }
  Check(Combinations==20,TEXT("all four species can take all five lures with a moving retrieve and an active cadence"));

  Probe->Initialize(Home,.5f);Probe->SetSpecies(2);Probe->ConfigureHabitat(0,900.f,1300.f);
  FLurePresentation Gear;Gear.LureType=2;
  const FVector Target=Home+FVector(160,0,0);
  bool bIdleBite=false,bShiftBite=false;
  for(int32 Frame=0;Frame<600;++Frame){
   Gear.PauseSeconds=Frame*Step;
   bIdleBite|=Probe->Simulate(Step,Target,true,Gear);
  }
  Check(!bIdleBite && Probe->InterestLevel==0,TEXT("a stationary lure cannot create interest or bites by waiting"));
  Probe->SetActorLocation(Home-FVector(0,0,60));
  const float Matched=Probe->ResponseScore(Target,Gear);
  const float WrongDepth=Probe->ResponseScore(Target-FVector(0,0,120),Gear);
  Gear.LureType=1;
  Check(Matched<Probe->ResponseScore(Target,Gear) && Matched<WrongDepth,
   TEXT("pike prefer a spinner over a worm and respond better in their own water column"));
  Gear.LureType=2;Gear.PauseSeconds=0;
  FVector ShiftAim=Home+FVector(300,0,0);
  for(int32 Frame=0;Frame<150 && !bShiftBite;++Frame){
   Gear.RetrieveSpeed=Frame<60?100.f:270.f;
   ShiftAim.X-=Gear.RetrieveSpeed*Step;
   bShiftBite=Probe->Simulate(Step,ShiftAim,true,Gear);
   if(Frame<60)bIdleBite|=bShiftBite;
  }
  Check(!bIdleBite && bShiftBite,TEXT("changing from slow to fast can trigger a following pike without a pause or twitch"));
  Probe->Destroy();
 }

 if(Fish.Num()>=18){
  LurePosition=FVector(150,0,-30);bObserve=false;
  ALureFish* Resident=Fish[0];Resident->Escape(true);ReplenishFish(Resident);
  const int32 Generation=PopulationGeneration;
  ReplenishFish(Resident);
  Check(PopulationGeneration==Generation,TEXT("duplicate reset cannot grant a second migration opportunity"));
  for(int32 Attempt=0;Attempt<120;++Attempt){
   ALureFish* Released=Fish[(Attempt%HabitatCount)*ResidentsPerHabitat];
   Released->Escape(true);ReplenishFish(Released);
  }
  int32 Totals[HabitatCount]={0,0,0};
  for(ALureFish* ResidentFish:Fish){
   if(IsValid(ResidentFish) && ResidentFish->HabitatIndex>=0 && ResidentFish->HabitatIndex<HabitatCount)
    ++Totals[ResidentFish->HabitatIndex];
  }
  Check(Fish.Num()>18 && Fish.Num()<=24 && Totals[0]<=8 && Totals[1]<=8 && Totals[2]<=8,
   TEXT("repeated sessions allow migration while population remains bounded"));
  bool bJoined=Fish.Num()>OriginalCount;
  for(int32 Index=OriginalCount;Index<Fish.Num();++Index){
   ALureFish* Migrant=Fish[Index];
   bJoined&=Migrant->GetActorLocation().X>=4050.f && Migrant->Cooldown>0;
   for(int32 Frame=0;Frame<600;++Frame)Migrant->Simulate(1.f/30.f,LurePosition,false,FLurePresentation());
   bJoined&=Migrant->Home.X<3100.f && Migrant->CanRespondToLure(Migrant->Home);
  }
  Check(bJoined,TEXT("migrants swim from offshore to fishable cover after settling"));
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_POPULATION_TEST COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
