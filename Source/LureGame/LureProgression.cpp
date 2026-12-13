#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformMisc.h"

namespace {
constexpr int32 AllMilestones=63;
constexpr int32 SpeciesCount=4;
constexpr int32 LureCount=5;
constexpr int32 PairCount=SpeciesCount*LureCount;
const TCHAR* const SpeciesNames[]={TEXT("大口黑鲈"),TEXT("河鲈"),TEXT("白斑狗鱼"),TEXT("虹鳟")};
const TCHAR* const LureNames[]={TEXT("悬浮米诺"),TEXT("软虫"),TEXT("旋转亮片"),TEXT("水面波爬"),TEXT("铅头钩")};
const TCHAR* const MilestoneNames[]={TEXT("第一尾鱼"),TEXT("把握咬口"),TEXT("从容控鱼"),TEXT("读懂湖湾"),TEXT("四种相遇"),TEXT("奖杯时刻")};
const int32 Bonuses[]={50,100,150,250,300,350};
const int32 RankXP[]={0,400,1000,2200,4500};
const TCHAR* const Ranks[]={TEXT("初探者"),TEXT("识水者"),TEXT("追猎者"),TEXT("熟练钓手"),TEXT("湖湾大师")};

int32 SpeciesIndex(const FString& Name){
 for(int32 I=0;I<SpeciesCount;++I)if(Name==SpeciesNames[I])return I;
 return INDEX_NONE;
}
int32 LureIndex(const FString& Name){
 for(int32 I=0;I<LureCount;++I)if(Name==LureNames[I])return I;
 return INDEX_NONE;
}
int32 KnownSpecies(const ULureSave& Save){
 int32 Count=0;
 for(const TCHAR* Species:SpeciesNames)Count+=Save.SpeciesBests.FindRef(Species)>0;
 return Count;
}
int32 SpeciesOnLure(const ULureSave& Save,int32 Type){
 int32 Count=0;
 for(int32 I=0;I<SpeciesCount;++I)Count+=Save.PairBests.Contains(I*LureCount+Type);
 return Count;
}
int32 CaughtSpotCount(const ULureSave& Save){
 int32 Count=0;
 for(int32 I=0;I<3;++I)Count+=(Save.CaughtSpots>>I)&1;
 return Count;
}
int32 NextMilestone(const ULureSave* Save){
 for(int32 I=0;I<6;++I)if(!Save || !(Save->CompletedMilestones&(1<<I)))return I;
 return INDEX_NONE;
}
int32 RankIndex(int32 XP){
 int32 I=0;
 while(I<4 && XP>=RankXP[I+1])++I;
 return I;
}
float ControlProgress(const FCatchRecord& Record){
 return FMath::Clamp(FMath::Min3(Record.ControlQuality/.8f,Record.LineCondition/.9f,Record.FightSeconds/8.f),0.f,1.f);
}

struct FCareerBonus {
 int32 Goals=0;
 int32 GoalsXP=0;
 int32 PairsXP=0;
};

FCareerBonus AwardMilestones(ULureSave& Save,const FCatchRecord* Record=nullptr){
 FCareerBonus Bonus;
 const int32 Known=KnownSpecies(Save);
 const bool Met[]={
  Save.TotalCatches>0 || Known>0,
  Record && Record->HookQuality>=.85f,
  Record && ControlProgress(*Record)>=1.f-1.e-6f,
  (Save.CaughtSpots&7)==7,
  Known==SpeciesCount,
  Save.TrophyCatches>0
 };
 for(int32 I=0;I<UE_ARRAY_COUNT(Met);++I){
  if(!Met[I] || (Save.CompletedMilestones&(1<<I)))continue;
  Bonus.Goals|=1<<I;
  Bonus.GoalsXP+=Bonuses[I];
 }
 Save.CompletedMilestones|=Bonus.Goals;
 Save.Experience+=Bonus.GoalsXP;
 return Bonus;
}

// Both a new catch and the retained part of an old journal use this path.
// The bests and award bits persist independently of the rolling journal.
// Replaying a record cannot grant base XP or claim a completed goal again.
FCareerBonus RegisterCatch(ULureSave& Save,FCatchRecord& Record){
 if(Record.Weight<=0.f || Record.Species.IsEmpty())return {};
 float& Best=Save.SpeciesBests.FindOrAdd(Record.Species);
 Best=FMath::Max(Best,Record.Weight);
 Save.BestWeight=FMath::Max(Save.BestWeight,Best);
 if(Record.SpotId>=0 && Record.SpotId<3)Save.CaughtSpots|=1<<Record.SpotId;

 const int32 Species=SpeciesIndex(Record.Species);
 const int32 Type=LureIndex(Record.Lure);
 if(Species!=INDEX_NONE && Record.Weight>=ALurePawn::TrophyThreshold(Species) && !Record.bTrophy){
  Record.bTrophy=true;
  ++Save.TrophyCatches;
 }
 FCareerBonus Bonus=AwardMilestones(Save,&Record);
 if(Species!=INDEX_NONE && Type!=INDEX_NONE){
  float& PairBest=Save.PairBests.FindOrAdd(Species*LureCount+Type);
  const bool bNewPair=PairBest<=0.f;
  PairBest=FMath::Max(PairBest,Record.Weight);
  if(bNewPair){
   Bonus.PairsXP=25;
   if(SpeciesOnLure(Save,Type)==SpeciesCount)Bonus.PairsXP+=100;
   if(Save.PairBests.Num()==PairCount)Bonus.PairsXP+=300;
  }
 }
 Save.Experience+=Bonus.PairsXP;
 return Bonus;
}
}

FString ALurePawn::SpeciesLabel(int32 Type){
 return Type>=0 && Type<SpeciesCount?SpeciesNames[Type]:TEXT("");
}
FString ALurePawn::LureLabel(int32 Type){
 return Type>=0 && Type<LureCount?LureNames[Type]:TEXT("");
}
float ALurePawn::TrophyThreshold(int32 Species){
 return FFishingFight::TrophyThreshold(Species);
}
FString ALurePawn::RankName() const {
 return Ranks[RankIndex(SaveData?SaveData->Experience:0)];
}
float ALurePawn::RankProgress() const {
 const int32 XP=SaveData?SaveData->Experience:0,I=RankIndex(XP);
 return I==4?1.f:FMath::Clamp(float(XP-RankXP[I])/float(RankXP[I+1]-RankXP[I]),0.f,1.f);
}
FString ALurePawn::ProgressTitle() const {
 const int32 I=NextMilestone(SaveData);
 if(I!=INDEX_NONE)return FString::Printf(TEXT("湖湾目标 · %s"),MilestoneNames[I]);
 if(SaveData->PairBests.Num()<PairCount)return FString::Printf(TEXT("五饵图鉴 · %d/20"),SaveData->PairBests.Num());
 return TEXT("五饵全通 · 挑战个人纪录");
}
FString ALurePawn::ProgressDetail() const {
 switch(NextMilestone(SaveData)){
 case 0:return TEXT("抄起第一尾鱼 · 奖励 50 XP");
 case 1:return TEXT("第二次顿口时刺鱼，时机达到 85% · 奖励 100 XP");
 case 2:return TEXT("搏鱼 8 秒以上，控鱼率 80%、线况 90% 以上 · 奖励 150 XP");
 case 3:{
  FString Missing;
  for(int32 I=0;I<3;++I)if(!(SaveData->CaughtSpots&(1<<I))){
   if(!Missing.IsEmpty())Missing+=TEXT("、");
   Missing+=SpotLabel(I);
  }
  return FString::Printf(TEXT("标点 %d/3 · 还差%s · 奖励 250 XP"),CaughtSpotCount(*SaveData),*Missing);
 }
 case 4:return FString::Printf(TEXT("鱼种 %d/4 · 集齐黑鲈、河鲈、狗鱼、虹鳟 · 奖励 300 XP"),KnownSpecies(*SaveData));
 case 5:return TEXT("奖杯鱼 · 黑鲈 2.7 / 河鲈 0.8 / 狗鱼 5.5 / 虹鳟 2.1 kg · 350 XP");
 default:{
  // Prefer a missing pairing for the equipped lure before suggesting a swap.
  for(int32 Offset=0;Offset<LureCount;++Offset){
   const int32 Type=(LureType+Offset)%LureCount;
   for(int32 I=0;I<SpeciesCount;++I){
    if(SaveData->PairBests.Contains(I*LureCount+Type))continue;
    return FString::Printf(TEXT("试用%s钓获%s · 新组合 25 XP，单饵集齐再奖 100 XP"),LureNames[Type],SpeciesNames[I]);
   }
  }
  return FString::Printf(TEXT("六项目标和 20 种组合已集齐 · 累计奖杯 %d 尾"),SaveData->TrophyCatches);
 }
 }
}
float ALurePawn::ProgressFraction() const {
 if(!SaveData)return 0;
 switch(NextMilestone(SaveData)){
 case 0:return 0;
 case 1:return SaveData->Journal.IsEmpty()?0:FMath::Clamp(SaveData->Journal[0].HookQuality/.85f,0.f,1.f);
 case 2:return SaveData->Journal.IsEmpty()?0:ControlProgress(SaveData->Journal[0]);
 case 3:return CaughtSpotCount(*SaveData)/3.f;
 case 4:return KnownSpecies(*SaveData)/float(SpeciesCount);
 case 5:{
  float Best=0;
  for(int32 I=0;I<SpeciesCount;++I)Best=FMath::Max(Best,SaveData->SpeciesBests.FindRef(SpeciesNames[I])/TrophyThreshold(I));
  return FMath::Clamp(Best,0.f,1.f);
 }
 default:return SaveData->PairBests.Num()/float(PairCount);
 }
}
void ALurePawn::RestoreProgression(){
 if(!SaveData)return;
 SaveData->TotalCatches=FMath::Max(SaveData->TotalCatches,SaveData->Journal.Num());
 int32 KnownTrophies=0;
 for(FCatchRecord& Entry:SaveData->Journal){
  RegisterCatch(*SaveData,Entry);
  KnownTrophies+=Entry.bTrophy;
 }
 // A species best can be older than the journal itself. Infer only the
 // minimum proven trophy count, never its location, lure or control skill.
 int32 TrophySpecies=0;
 for(int32 I=0;I<SpeciesCount;++I){
  const float Best=SaveData->SpeciesBests.FindRef(SpeciesNames[I]);
  SaveData->BestWeight=FMath::Max(SaveData->BestWeight,Best);
  TrophySpecies+=Best>=TrophyThreshold(I);
 }
 SaveData->TrophyCatches=FMath::Max3(SaveData->TrophyCatches,KnownTrophies,TrophySpecies);
 AwardMilestones(*SaveData);
}
void ALurePawn::UpdateProgression(){
 MilestoneXP=0;MilestoneText.Empty();bTrophy=false;
 CollectionXP=0;CollectionText.Empty();
 if(!SaveData || SaveData->Journal.IsEmpty())return;
 FCatchRecord& Latest=SaveData->Journal[0];
 const FCareerBonus Bonus=RegisterCatch(*SaveData,Latest);
 bTrophy=Latest.bTrophy;
 MilestoneXP=Bonus.GoalsXP;
 CollectionXP=Bonus.PairsXP;
 CatchXP+=MilestoneXP+CollectionXP;
 if(MilestoneXP){
  int32 Count=0;
  for(int32 I=0;I<6;++I)if(Bonus.Goals&(1<<I)){
   if(++Count==1)MilestoneText=MilestoneNames[I];
  }
  if(Count>1)MilestoneText+=FString::Printf(TEXT(" 等 %d 项"),Count);
 }
 if(CollectionXP){
  const int32 Pairs=SaveData->PairBests.Num();
  if(Pairs==PairCount)CollectionText=TEXT("五饵全通 · 20/20");
  else if(SpeciesOnLure(*SaveData,LureIndex(Latest.Lure))==SpeciesCount)
   CollectionText=FString::Printf(TEXT("%s精通 · %d/20"),*Latest.Lure,Pairs);
  else CollectionText=FString::Printf(TEXT("新组合 · %d/20"),Pairs);
 }
 if(MilestoneXP || CollectionXP){
  UE_LOG(LogTemp,Display,TEXT("LURE_PROGRESSION AWARD goals=%d pairs=%d bonus=%d"),
   SaveData->CompletedMilestones,SaveData->PairBests.Num(),MilestoneXP+CollectionXP);
 }
}

void ALurePawn::RunProgressionTest(){
 int32 Errors=0;auto Check=[&](bool Pass,const TCHAR* Name){UE_LOG(LogTemp,Display,TEXT("LURE_PROGRESSION %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Name);Errors+=!Pass;};
 SaveData=NewObject<ULureSave>(this);CatchXP=0;
 auto Catch=[&](int32 Species,float Weight,int32 AtSpot,float Hook,float Clean,float Seconds,float LineHealth){
  FCatchRecord R;R.Species=SpeciesNames[Species];R.Weight=Weight;R.SpotId=AtSpot;R.HookQuality=Hook;R.FightSeconds=Seconds;
  R.ControlQuality=Clean;R.LineCondition=LineHealth;
  SaveData->Journal.Insert(R,0);++SaveData->TotalCatches;
  CatchXP=0;UpdateProgression();
 };
 Catch(0,1,0,.3f,.4f,20,.95f);
 Check(MilestoneXP==50 && SaveData->CompletedMilestones==1,TEXT("first catch awards only earned objective"));
 const int32 FirstXP=SaveData->Experience;UpdateProgression();
 Check(MilestoneXP==0 && SaveData->Experience==FirstXP && CatchXP==50,TEXT("repeat evaluation cannot farm goal experience"));
 Catch(0,1.4f,0,.9f,.9f,7,.98f);
 Check(MilestoneXP==100 && SaveData->CompletedMilestones==3,TEXT("perfect hook awards once; short fight does not count as clean control"));
 Catch(0,1.4f,0,.9f,.9f,20,.89f);
 Check(MilestoneXP==0 && !(SaveData->CompletedMilestones&4),TEXT("damaged line prevents clean control milestone"));
 Catch(0,1.4f,0,.9f,.9f,20,.98f);
 Check(MilestoneXP==150 && (SaveData->CompletedMilestones&4),TEXT("sustained clean control earns objective"));
 Catch(1,.5f,1,.3f,.4f,20,.95f);Catch(2,2,2,.3f,.4f,20,.95f);
 Check(MilestoneXP==250 && SaveData->CaughtSpots==7 && KnownSpecies(*SaveData)==3,TEXT("three actual catch locations complete lake objective"));
 Catch(3,1,2,.3f,.4f,20,.95f);
 Check(MilestoneXP==300 && (SaveData->CompletedMilestones&16),TEXT("four distinct species complete discovery objective"));
 Catch(0,2.7f,0,.3f,.4f,20,.95f);
 Check(bTrophy && MilestoneXP==350 && SaveData->CompletedMilestones==AllMilestones && SaveData->Experience==1200,TEXT("trophy boundary completes all six goals with exact one-time bonus total"));
 UpdateProgression();
 Check(MilestoneXP==0 && SaveData->TrophyCatches==1,TEXT("same trophy cannot be counted twice"));
 Catch(0,3,0,.3f,.4f,20,.95f);
 Check(MilestoneXP==0 && SaveData->TrophyCatches==2,TEXT("new trophy increments collection without repeating milestone reward"));
 const FString Slot=TEXT("Wildwater_ProgressionTest_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
 bool Written=UGameplayStatics::SaveGameToSlot(SaveData,Slot,0);auto* Read=Cast<ULureSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
 Check(Written && Read && Read->CompletedMilestones==63 && Read->CaughtSpots==7 && Read->TrophyCatches==2 && Read->Experience==1200 && Read->Journal[0].bTrophy && Read->Journal[0].SpotId==0,TEXT("goals, trophies, catch location and XP survive isolated save reload"));
 if(Read){SaveData=Read;UpdateProgression();Check(MilestoneXP==0 && SaveData->Experience==1200 && SaveData->TrophyCatches==2,TEXT("reloaded trophy and goals remain idempotent"));}
 UGameplayStatics::DeleteGameInSlot(Slot,0);
 for(int32 I=0;I<4;++I){
  Catch(I,TrophyThreshold(I)-.001f,0,.3f,.4f,20,.95f);Check(!bTrophy,TEXT("fish below species trophy threshold is not a trophy"));
  Catch(I,TrophyThreshold(I),0,.3f,.4f,20,.95f);Check(bTrophy,TEXT("fish at species trophy threshold qualifies"));
 }
 for(int32 I=0;I<5;++I){SaveData->Experience=RankXP[I];Check(RankName()==Ranks[I] && FMath::IsNearlyEqual(RankProgress(),I==4?1.f:0.f),TEXT("rank threshold and progress boundary"));}
 SaveData=NewObject<ULureSave>(this);FCatchRecord Legacy;Legacy.Species=SpeciesNames[0];Legacy.Weight=1;SaveData->Journal.Add(Legacy);Fight=FFishingFight();
 UpdateProgression();Check(SaveData->CaughtSpots==0 && SaveData->CompletedMilestones==1,TEXT("legacy journal does not invent spot or skill achievements"));
 SaveData->Experience=500;SaveData->SpeciesBests.Add(SpeciesNames[2],6.f);
 RestoreProgression();RestoreProgression();
 Check(SaveData->TrophyCatches==1 && SaveData->Experience==850 && SaveData->PairBests.IsEmpty() &&
  SaveData->BestWeight==6.f && SaveData->CaughtSpots==0,TEXT("legacy best outside the journal proves a trophy but no spot or lure"));

 // Exercise the same path as a landed fish. This fixture includes one fish
 // of each species in order, and the test flag disables player-slot writes.
 Check(Fish.Num()>=SpeciesCount,TEXT("live species fixtures available"));
 if(Fish.Num()>=SpeciesCount){
  SaveData=NewObject<ULureSave>(this);Catches=0;
  HookQuality=.92f;Fight.Time=16;Fight.CleanSeconds=14;Fight.LineCondition=.98f;
  LastCastQuality=.5f;
  int32 CollectionTotal=0;
  bool bCorrectRewards=true;
  for(int32 Type=0;Type<LureCount;++Type){
   LureType=Type;
   for(int32 Species=0;Species<SpeciesCount;++Species){
    Spot=Species%3;
    ActiveFish=Fish[Species];ActiveFish->Weight=TrophyThreshold(Species);
    const int32 BeforeXP=SaveData->Experience;
    ++Catches;RecordCatch();
    const int32 Expected=25+(Species==3?100:0)+(Species==3 && Type==4?300:0);
    CollectionTotal+=CollectionXP;
    const FCatchRecord& Entry=SaveData->Journal[0];
    bCorrectRewards&=SaveData->Experience==BeforeXP+CatchXP && CollectionXP==Expected &&
     !CollectionText.IsEmpty() && Entry.bTrophy && Entry.SpotId==Spot && Entry.Score==CatchScore &&
     Entry.Species==SpeciesLabel(Species) && Entry.Lure==LureLabel(Type) &&
     SaveData->PairBests.FindRef(Species*LureCount+Type)==Entry.Weight;
   }
  }
  Check(bCorrectRewards && CollectionTotal==1300 && SaveData->PairBests.Num()==20,
   TEXT("RecordCatch grants 20 first pairings, 5 lure masteries and a single completion award"));
  Check(SaveData->CompletedMilestones==AllMilestones && SaveData->TrophyCatches==20 &&
   SaveData->TotalCatches==20 && ProgressFraction()==1.f,TEXT("live catches feed milestones, trophies and collection progress"));
  const int32 PriorScore=CatchScore;
  LastCastQuality=1.f;
  ++Catches;RecordCatch();
  Check(CatchScore==PriorScore+30 && SaveData->Journal[0].Score==CatchScore &&
   CollectionXP==0 && MilestoneXP==0 && CollectionText.IsEmpty(),TEXT("same pairing can improve cast score without duplicating bonus XP"));
  ActiveFish->Weight+=.5f;
  ++Catches;RecordCatch();
  const float PairRecord=ActiveFish->Weight;
  Check(bPersonalBest && SaveData->PairBests.FindRef(19)==PairRecord && CollectionXP==0,
   TEXT("improved pair weight updates the record without a second discovery award"));

  // Simulate older records having fallen out of the rolling journal.
  const FCatchRecord Recent=SaveData->Journal[0];
  SaveData->Journal.Init(Recent,100);
  SaveData->TotalCatches=Catches=125;SaveData->TrophyCatches=125;
  ActiveFish->Weight=.5f;
  ++Catches;RecordCatch();
  const int32 SavedXP=SaveData->Experience;
  const bool bSaved=UGameplayStatics::SaveGameToSlot(SaveData,Slot,0);
  auto* Career=Cast<ULureSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
  Check(bSaved && Career && Career->Journal.Num()==100 && Career->TotalCatches==126,
   TEXT("catch history rolls over while lifetime counts keep increasing"));
  if(Career){
   SaveData=Career;RestoreProgression();
   Check(SaveData->Experience==SavedXP && SaveData->PairBests.Num()==20 &&
    SaveData->PairBests.FindRef(19)==PairRecord && SaveData->TrophyCatches==125 &&
    SaveData->PairBests.FindRef(0)==TrophyThreshold(0),TEXT("pair bests, XP and trophies survive journal rollover and reload"));
  }
  UGameplayStatics::DeleteGameInSlot(Slot,0);
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_PROGRESSION COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
