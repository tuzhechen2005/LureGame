#include "LureWorld.h"
#include "CoveEnvironment.h"
#include "LureSave.h"
#include "PondLegends.h"
#include "LureSaveReader.h"
#include "FishingVisuals.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Sound/SoundBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"
namespace {
bool IsTesting(){
 static const TCHAR* const Flags[]={
  TEXT("LureCurrentCapture"),TEXT("LureRiseCapture"),TEXT("LurePadTest"),TEXT("LurePadCapture"),TEXT("LureSmokeTest"),TEXT("LureInputTest"),TEXT("LureSessionTest"),TEXT("LureCapture"),
  TEXT("LureMenuCapture"),TEXT("LureRigReview"),TEXT("LureEncounterTest"),TEXT("LureEncounterCapture"),
  TEXT("LurePopulationTest"),TEXT("LureShoreTest"),TEXT("LureShoreCapture"),
  TEXT("LureProgressionTest"),TEXT("LureJourneyTest"),TEXT("LureJourneyCapture"),
  TEXT("LurePhotoCapture"),TEXT("LureExpeditionTest"),TEXT("LureTrailCapture"),TEXT("LureTrailTest"),TEXT("LureWorkshopTest"),TEXT("LureSnagTest")
 };
 for(const TCHAR* Flag:Flags)if(FParse::Param(FCommandLine::Get(),Flag))return true;
 return false;
}
// Omit properties from the serialized stream to reproduce the old schema.
struct FLegacyFishingSaveArchive : FObjectAndNameAsStringProxyArchive {
 explicit FLegacyFishingSaveArchive(FArchive& Inner):FObjectAndNameAsStringProxyArchive(Inner,false){}
 virtual bool ShouldSkipProperty(const FProperty* Property) const override {
  if(Property && Property->GetFName()==GET_MEMBER_NAME_CHECKED(ULureSave,bFishingAssist)){bSkippedAssist=true;return true;}
  if(Property){
   const FName Field=Property->GetFName();
   if(Field==GET_MEMBER_NAME_CHECKED(ULureSave,bFramePacing)){bSkippedPacing=true;return true;}
   if(Field==GET_MEMBER_NAME_CHECKED(ULureSave,bPadVibration)){bSkippedVibration=true;return true;}
   if(Field==GET_MEMBER_NAME_CHECKED(ULureSave,PairBests) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,CompletedMilestones) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,CaughtSpots) ||
      Field==GET_MEMBER_NAME_CHECKED(ULureSave,TrophyCatches) ||
      Field==GET_MEMBER_NAME_CHECKED(FCatchRecord,SpotId) ||
      Field==GET_MEMBER_NAME_CHECKED(FCatchRecord,bTrophy) ||
      Field==GET_MEMBER_NAME_CHECKED(FCatchRecord,ControlQuality) ||
      Field==GET_MEMBER_NAME_CHECKED(FCatchRecord,LineCondition))return true;
  }
  return FObjectAndNameAsStringProxyArchive::ShouldSkipProperty(Property);
 }
 mutable bool bSkippedAssist=false,bSkippedPacing=false,bSkippedVibration=false;
};
}
FString ALurePawn::LureName() const {return LureLabel(LureType);}
FString ALurePawn::WeatherName() const {const TCHAR* N[]={TEXT("晴朗"),TEXT("阴天"),TEXT("薄雾"),TEXT("小雨")};return N[Weather%4];}
FString ALurePawn::TimeName() const {const TCHAR* N[]={TEXT("清晨 06:30"),TEXT("午后 14:00"),TEXT("黄昏 18:20"),TEXT("夜晚 21:00")};return N[TimeOfDay%4];}
FString ALurePawn::SpotName() const {return SpotLabel(Spot);}
void ALurePawn::SessionInit(){
 bHeadlessSession=IsTesting();
 if(!bHeadlessSession){
  if(!UGameplayStatics::DoesSaveGameExist(SessionSlot,0) &&
     UGameplayStatics::DoesSaveGameExist(TEXT("WildwaterRecoveryV1"),0)){
   SessionSlot=TEXT("WildwaterRecoveryV1");
   SaveWarning=TEXT("使用上次的备用存档继续。");
  }
  // Never replace an unreadable save when the player clicks Start.
  while(UGameplayStatics::DoesSaveGameExist(SessionSlot,0)){
   SaveData=ReadLureSave(SessionSlot);
   if(SaveData)break;
   if(SessionSlot!=TEXT("WildwaterV1")){
    SessionSlot.Empty();
    SaveWarning=TEXT("两个存档均无法读取，已保留原文件。本次游玩无法保存。");
    break;
   }
   SessionSlot=TEXT("WildwaterRecoveryV1");
   SaveWarning=TEXT("原存档无法读取，已保留文件。本次使用独立备用存档。");
  }
 }
 if(!SaveData){
  SaveData=NewObject<ULureSave>(this);
  // Old careers keep their chosen sky, hour and automatic/manual switch.
  if(!bHeadlessSession){SaveData->bNaturalCycle=true;SaveData->Weather=2;}
 }
 RestoreProgression();
 SaveData->Quality=FMath::Clamp(SaveData->Quality,0,2);
 Sensitivity=FMath::Clamp(SaveData->Sensitivity,.04f,.4f);
 Volume=FMath::Clamp(SaveData->Volume,0.f,1.f);
 Weather=FMath::Clamp(SaveData->Weather,0,3);
 TimeOfDay=FMath::Clamp(SaveData->TimeOfDay,0,3);
 SaveData->RiseMarks&=31;
 SaveData->DiscoveredPonds&=3;
 Spot=Discovered(SaveData->Spot) && (!OnTour() || SaveData->Spot<3)?SaveData->Spot:0;
 Catches=SaveData->TotalCatches;
 if(SaveData->EquippedBait>=0 && SaveData->EquippedBait<5)LureType=SaveData->EquippedBait;
 TravelTo(Spot);
 RestoreWorkshop();
 RestoreFieldNotes();
 if(auto* Audio=LoadObject<USoundBase>(nullptr,TEXT("/Game/Audio/Ambient.Ambient")))AmbientAudio=UGameplayStatics::SpawnSound2D(this,Audio,Volume*.55f,1,0,nullptr,true,false);
 if(auto* Audio=LoadObject<USoundBase>(nullptr,TEXT("/Game/Audio/Reel.Reel"))){ReelAudio=UGameplayStatics::SpawnSound2D(this,Audio,0,1,0,nullptr,true,false);}
 if(auto* Audio=LoadObject<USoundBase>(nullptr,TEXT("/Game/Audio/DragRun.DragRun"))){DragAudio=UGameplayStatics::SpawnSound2D(this,Audio,0,1,0,nullptr,true,false);}
 // Move a volume of fine streaks in the shader. One clock update keeps
 // the fall in step with the paused game and the changing weather.
 Rain=NewObject<UInstancedStaticMeshComponent>(this,TEXT("Rain"));
 Rain->SetupAttachment(RootComponent);
 Rain->SetAbsolute(false,true,true);
 Rain->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
 Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Rain->SetCanEverAffectNavigation(false);
 Rain->SetCastShadow(false);
 Rain->SetAffectDistanceFieldLighting(false);
 Rain->SetVisibleInRayTracing(false);
 Rain->SetReceivesDecals(false);
 Rain->SetBoundsScale(2.f);
 Rain->SetVisibility(false);
 Rain->RegisterComponent();
 if(auto* Drops=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Field/M_FieldDrizzle.M_FieldDrizzle"))){
  Rain->CreateDynamicMaterialInstance(0,Drops);
  FRandomStream Drizzle(41173);
  TArray<FTransform> Streaks;
  Streaks.Reserve(510);
  for(int32 I=0;I<510;++I){
   const float R=Drizzle.FRandRange(-.03f,.03f);
   const FVector Axis=FVector(.1f+R,-.176f+R,-1.f).GetSafeNormal();
   const FQuat Rotation=FQuat(Axis,Drizzle.FRandRange(0,PI))*FQuat::FindBetweenNormals(FVector::RightVector,Axis);
   const float X=Drizzle.FRandRange(-920,920),Y=Drizzle.FRandRange(-920,920);
   const FVector P(X,Y,Drizzle.FRandRange(158,285));
   const float Width=Drizzle.FRandRange(.007f,.013f),Length=Drizzle.FRandRange(.085f,.21f);
   Streaks.Emplace(Rotation,P,FVector(Width,Length,1));
  }
  Rain->AddInstances(Streaks,false,false,false);
 }
 if(!IsTesting() || FParse::Param(FCommandLine::Get(),TEXT("LureMenuCapture"))){
  bMenuOpen=true;MenuPage=0;Rig->SetVisibility(false,true);
  if(auto* PC=Cast<APlayerController>(GetController())){PC->SetInputMode(FInputModeGameAndUI());PC->bShowMouseCursor=true;}
 }
 Pad.bMenu=bMenuOpen;
 for(const auto* Name:{TEXT("Bite"),TEXT("Cast"),TEXT("Escape"),TEXT("HookSet"),TEXT("LineStrain"),TEXT("Splash"),TEXT("Trophy")}){
  if(auto* Sound=LoadObject<USoundBase>(nullptr,*FString::Printf(TEXT("/Game/Audio/%s.%s"),Name,Name)))ShortCues.Add(Name,Sound);
 }
 ApplyGraphics();
 if(!bHeadlessSession && SaveData->bFullscreen){
  if(auto* Settings=UGameUserSettings::GetGameUserSettings()){
   Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
   Settings->ApplyResolutionSettings(false);
  }
 }
 ApplyEnvironment();
}
void ALurePawn::SaveSession(){
 if(!SaveData)return;
 SaveData->EquippedBait=LureType;
 StoreLegendMemory();
 if(IsTesting())return;
 SaveData->Sensitivity=Sensitivity;SaveData->Volume=Volume;SaveData->Weather=Weather;SaveData->TimeOfDay=TimeOfDay;SaveData->Spot=Spot;SaveData->TotalCatches=Catches;
 if(SessionSlot.IsEmpty())return;
 bSaveFailed=!UGameplayStatics::SaveGameToSlot(SaveData,SessionSlot,0);
 if(bSaveFailed)SaveWarning=TEXT("存档写入失败，请检查磁盘空间。再次点保存并退出将重试并退出。");
 else if(SessionSlot==TEXT("WildwaterV1"))SaveWarning.Empty();
 else SaveWarning=TEXT("原存档无法读取，已保留文件。本次使用独立备用存档。");
}
void ALurePawn::PlayCue(const TCHAR* Name){
 if(auto* Sound=ShortCues.Find(Name))UGameplayStatics::PlaySound2D(this,Sound->Get(),Volume*.7f);
}
void ALurePawn::RecordCatch(){
 if(!ActiveFish || !SaveData)return;
 FCatchRecord R;R.Species=ActiveFish->SpeciesName();R.Weight=ActiveFish->Weight;
 R.Length=ActiveFish->LengthCm();
 R.Date=FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"));R.Lure=LureName();
 R.SpotId=Spot;
 R.bFeedingCast=Feeding.bHit && !OnTour();
 if(R.bFeedingCast && Feeding.Spot>=0 && Feeding.Spot<5)R.SpotId=Feeding.Spot;
 R.PumpCount=FMath::Max(0,Fight.PumpCount);
 const int32 Mark=R.bFeedingCast && R.PumpCount>0 && R.SpotId>=0 && R.SpotId<5?1<<R.SpotId:0;
 bNewRiseMark=(Mark & ~SaveData->RiseMarks)!=0;
 SaveData->RiseMarks|=Mark;
 R.LegendId=ActiveFish->LegendId;
 bNewGiant=R.LegendId==PondLegends::GiantId && !(SaveData->LegendsCaught & (1<<PondLegends::GiantId));
 if(R.LegendId>=0 && R.LegendId<=PondLegends::GiantId)SaveData->LegendsCaught|=1<<R.LegendId;
 const float PreviousBest=SaveData->SpeciesBests.FindRef(R.Species);
 bNewSpecies=PreviousBest<=0.f;
 bPersonalBest=!bNewSpecies && R.Weight>PreviousBest+.005f;
 R.HookQuality=FMath::Clamp(HookQuality,0.f,1.f);R.FightSeconds=FMath::Max(0.f,Fight.Time);
 R.ControlQuality=Fight.Time>0?FMath::Clamp(Fight.CleanSeconds/Fight.Time,0.f,1.f):0.f;
 R.LineCondition=FMath::Clamp(Fight.LineCondition,0.f,1.f);
 const float Skill=R.HookQuality*.4f+R.ControlQuality*.6f;
 CatchGrade=Skill>=.88f?TEXT("S 级"):(Skill>=.7f?TEXT("A 级"):(Skill>=.45f?TEXT("B 级"):TEXT("C 级")));
 CatchScore=FMath::Max(0,FMath::RoundToInt(R.Weight*100+R.HookQuality*300+R.ControlQuality*400+R.LineCondition*100));
 CatchScore+=FMath::RoundToInt(60.f*FMath::Clamp(LastCastQuality,0.f,1.f));
 // Keep the nine-cast competition comparable with existing high scores.
 if(!OnTour())CatchScore+=20*FMath::Min(3,R.PumpCount);
 CatchXP=50+CatchScore/15+(bNewSpecies?75:0)+(bPersonalBest?50:0);R.Score=CatchScore;
 SaveData->Experience+=CatchXP;SaveData->TotalCatches=Catches;
 SaveData->Journal.Insert(R,0);if(SaveData->Journal.Num()>100)SaveData->Journal.SetNum(100);
 UpdateProgression();
 const int32 Earned=2+int32(bTrophy)+(bNewRiseMark?3:0)+(bNewGiant?6:0);
 SaveData->WorkshopPoints=FMath::Clamp(SaveData->WorkshopPoints,0,MAX_int32-Earned)+Earned;
 RecordFieldNotes();
 LastCatch=FString::Printf(TEXT("%s  ·  %.2f kg  ·  %.0f cm"),*(R.LegendId>=0?LegendName(R.LegendId):R.Species),R.Weight,R.Length);
 RecordTourCatch();
 SaveSession();
 PlayCue(TEXT("Trophy"));
}
void ALurePawn::MenuAction(const FString& A){
 if(A==TEXT("play")){
  PadPage=-1;bMenuOpen=false;bStarted=true;
  UpdateGraphics(0);
  UpdatePerspective();
  Rig->SetVisibility(!bObserve && !UsingThirdPerson() && Phase!=EFishingPhase::Landed && Phase!=EFishingPhase::Releasing,true);
  CaptureMouse();
 }else if(A==TEXT("settings")){MenuPage=1;return;}
 else if(A==TEXT("journal")){MenuPage=2;return;}
 else if(A==TEXT("notes")){OpenFieldNotes();return;}
 else if(A==TEXT("workshop")){OpenWorkshop();return;}
 else if(A==TEXT("map")){ToggleMap();return;}
 else if(A==TEXT("trail3") || A==TEXT("trail4")){FollowTrail(A[5]-'0');return;}
 else if(A==TEXT("help")){MenuPage=3;return;}
 else if(A==TEXT("collection")){MenuPage=4;return;}
 else if(A==TEXT("back")){MenuPage=0;return;}
 else if(A==TEXT("quit")){
  const bool Warned=bSaveFailed;
  SaveSession();
  if(!bSaveFailed || Warned)FPlatformMisc::RequestExit(false);
  return;
 }
 else if(A==TEXT("cycle")){ToggleDayCycle();return;}
 else if(A==TEXT("weather") || A==TEXT("time")){
  SaveData->bNaturalCycle=false;SaveData->CycleSeconds=0;
  if(A==TEXT("weather"))Weather=(Weather+1)%4;
  else TimeOfDay=(TimeOfDay+1)%4;
  // Leaving the underwater view already restores the new lighting and fog.
  if(bObserve && Phase!=EFishingPhase::Landed)ToggleObserve();
  else ApplyEnvironment();
  if(bMenuOpen)Rig->SetVisibility(false,true);
 }else if(A==TEXT("spot") || A==TEXT("spot0") || A==TEXT("spot1") || A==TEXT("spot2") || A==TEXT("spot3") || A==TEXT("spot4")){
  const int32 Destination=A==TEXT("spot")?(Spot+1)%3:A[4]-'0';
  if(Phase!=EFishingPhase::Ready || !Discovered(Destination) || (Destination>=3 && OnTour()))return;
  if(Destination==Spot && FVector::Dist2D(GetActorLocation(),BankLocation(Spot))<1.)return;
  TravelTo(Destination);
  if(bMenuOpen)Rig->SetVisibility(false,true);
 }else if(A==TEXT("sens+"))Sensitivity=FMath::Min(.4f,Sensitivity+.02f);
 else if(A==TEXT("sens-"))Sensitivity=FMath::Max(.04f,Sensitivity-.02f);
 else if(A==TEXT("volume+"))Volume=FMath::Min(1.f,Volume+.1f);
 else if(A==TEXT("volume-"))Volume=FMath::Max(0.f,Volume-.1f);
 else if(A==TEXT("fishing-assist")){
  // Return the underwater camera before disabling its entry permission.
  // A landed-fish close-up remains available in either mode.
  if(SaveData->bFishingAssist && bObserve && Phase!=EFishingPhase::Landed)ToggleObserve();
  SaveData->bFishingAssist=!SaveData->bFishingAssist;
  if(bMenuOpen)Rig->SetVisibility(false,true);
 }
 else if(A==TEXT("quality")){SaveData->Quality=(SaveData->Quality+1)%3;GraphicsDelay=.45f;}
 else if(A==TEXT("pacing")){SaveData->bFramePacing=!SaveData->bFramePacing;GraphicsDelay=.45f;}
 else if(A==TEXT("vibration")){SaveData->bPadVibration=!SaveData->bPadVibration;}
 else if(A==TEXT("fullscreen")){SaveData->bFullscreen=!SaveData->bFullscreen;auto* Q=UGameUserSettings::GetGameUserSettings();Q->SetFullscreenMode(SaveData->bFullscreen?EWindowMode::WindowedFullscreen:EWindowMode::Windowed);Q->ApplyResolutionSettings(false);}
 SaveSession();
}
void ALurePawn::UpdateEnvironment(float Dt){
 UpdateDayCycle(Dt);
 UpdateTrailAudio(Dt);
 if(ReelAudio){
  ReelAudio->SetVolumeMultiplier(Reeling && !bMenuOpen?Volume*.55f:0);
  ReelAudio->SetPitchMultiplier(Phase==EFishingPhase::Retrieving?.7f+RetrieveGear*.3f:1.f);
 }
 if(DragAudio && bMenuOpen)DragAudio->SetVolumeMultiplier(0);
 if(!Rain)return;
 const bool Drizzling=RainStrength>.01f && !bObserve;
 if(Rain->IsVisible()!=Drizzling)Rain->SetVisibility(Drizzling);
 if(Drizzling){
  if(auto* Drops=Cast<UMaterialInstanceDynamic>(Rain->GetMaterial(0))){
   Drops->SetScalarParameterValue(TEXT("RainTime"),Clock);
   Drops->SetScalarParameterValue(TEXT("RainStrength"),RainStrength);
  }
 }
}
void ALurePawn::RunSessionTest(){
 int Errors=0;auto Check=[&](bool B,const TCHAR* N){UE_LOG(LogTemp,Display,TEXT("LURE_SESSION %s: %s"),B?TEXT("PASS"):TEXT("FAIL"),N);if(!B)++Errors;};
 Check(SaveData!=nullptr,TEXT("session save object initialized"));
 Check(SaveData && !SaveData->bFishingAssist,TEXT("new session defaults to shore fishing without assist"));
 MenuAction(TEXT("fishing-assist"));Check(SaveData->bFishingAssist,TEXT("fishing assist can be enabled from settings"));
 MenuAction(TEXT("weather"));Check(Weather==1,TEXT("weather selection"));MenuAction(TEXT("time"));Check(TimeOfDay==1,TEXT("time selection"));
 bMenuOpen=true;MenuAction(TEXT("collection"));Check(MenuPage==4,TEXT("collection page opens"));
 MenuAction(TEXT("back"));MenuAction(TEXT("settings"));
 MenuAction(TEXT("spot2"));Check(Spot==2 && bMenuOpen && MenuPage==1,TEXT("direct travel stays in the open settings page"));
 MenuAction(TEXT("spot0"));MenuAction(TEXT("spot1"));MenuAction(TEXT("spot0"));
 MenuAction(TEXT("spot"));Check(Spot==1 && FMath::Abs(GetActorLocation().Y+1600)<1,TEXT("spot change moves player"));
 MenuAction(TEXT("play"));
 for(int i=0;i<100;++i)MenuAction(TEXT("sens+"));Check(Sensitivity<=.4f,TEXT("sensitivity capped"));
 for(int i=0;i<100;++i)MenuAction(TEXT("volume-"));Check(Volume==0,TEXT("volume floor"));
 ActiveFish=Fish[0];HookQuality=.9f;Fight.Time=42;Fight.CleanSeconds=33.6f;Fight.LineCondition=.85f;++Catches;RecordCatch();
 Check(SaveData->Journal.Num()==1 && SaveData->Journal[0].Weight>0,TEXT("catch journal records fish"));
 Check(bNewSpecies && !bPersonalBest && CatchXP>0 && CatchScore>0,TEXT("first species awards discovery and experience"));
 Check(CatchXP==SaveData->Experience && MilestoneXP==150 && CollectionXP==25 && SaveData->CaughtSpots==2,
  TEXT("catch award includes first fish, hook timing, actual spot and first lure pairing"));
 const int32 FirstXP=SaveData->Experience;const float FirstWeight=ActiveFish->Weight;
 SaveData->SpeciesBests.Empty();RestoreProgression();
 Check(SaveData->Experience==FirstXP,TEXT("loading recovers a lost best without granting duplicate awards"));
 ActiveFish->Weight=FirstWeight*1.25f;++Catches;RecordCatch();
 Check(!bNewSpecies && bPersonalBest && SaveData->Experience>FirstXP,TEXT("legacy journal retains discovery and recognizes a heavier personal best"));
 ++Catches;RecordCatch();
 Check(!bNewSpecies && !bPersonalBest,TEXT("equal weight cannot repeatedly claim a personal best"));
 ActiveFish->Weight=FirstWeight;
 Phase=EFishingPhase::Fighting;ActiveFish=Fish[0];ToggleObserve();
 Check(bObserve,TEXT("enabled assist permits underwater observation"));
 bMenuOpen=true;MenuAction(TEXT("weather"));
 Check(!bObserve && bMenuOpen && Phase==EFishingPhase::Fighting,TEXT("changing weather exits underwater view and keeps the paused fight"));
 Notice=TEXT("paused fight");MenuAction(TEXT("play"));
 Check(!bMenuOpen && Phase==EFishingPhase::Fighting && Notice==TEXT("paused fight"),TEXT("resuming keeps the current phase and feedback"));
 ToggleObserve();
 bMenuOpen=true;MenuAction(TEXT("fishing-assist"));
 Check(!SaveData->bFishingAssist && !bObserve && bMenuOpen,TEXT("disabling assist returns underwater view to shore without closing settings"));
 bMenuOpen=false;ToggleObserve();Check(!bObserve,TEXT("shore mode cannot enter underwater observation"));
 MenuAction(TEXT("fishing-assist"));ToggleObserve();bMenuOpen=true;ResetCast();Check(!bObserve && Phase==EFishingPhase::Ready,TEXT("reset from paused fish camera returns to shore"));bMenuOpen=false;
 const FString Slot=TEXT("Wildwater_AutomatedTest_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
 bool W=UGameplayStatics::SaveGameToSlot(SaveData,Slot,0);auto* Read=Cast<ULureSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
 Check(W && Read && Read->Journal.Num()==3 && Read->BestWeight>0,TEXT("save and reload round trip with personal best"));
 Check(W && Read && Read->bFishingAssist,TEXT("enabled fishing assist survives save and reload"));
 if(Read && Read->Journal.Num()==3){
  const FCatchRecord& Latest=Read->Journal[0];
  Check(Latest.Score==CatchScore && FMath::IsNearlyEqual(Latest.HookQuality,.9f) && FMath::IsNearlyEqual(Latest.FightSeconds,42.f),TEXT("catch skill and duration survive reload"));
  Check(Latest.ControlQuality==SaveData->Journal[0].ControlQuality && FMath::IsNearlyEqual(Latest.ControlQuality,.8f,1.e-6f),TEXT("computed control fraction survives exact float round trip"));
  Check(Latest.SpotId==1 &&
   FMath::IsNearlyEqual(Latest.LineCondition,.85f) && Read->PairBests.Num()==1 && Read->CompletedMilestones==3,
   TEXT("collection, awards and catch conditions survive reload"));
  Check(Read->Experience==SaveData->Experience && Read->TotalCatches==Catches && FMath::IsNearlyEqual(Read->SpeciesBests.FindRef(Latest.Species),FirstWeight*1.25f),TEXT("experience and species best survive reload"));
 }
 // Write values opposite to the new defaults. The legacy archive omits both
 // switches but keeps the existing quality choice and catch history.
 SaveData->Quality=1;SaveData->bFramePacing=false;SaveData->bPadVibration=false;
 TArray<uint8> LegacyBytes;bool bOmittedAssist=false,bOmittedSwitches=false;
 {
  FMemoryWriter Writer(LegacyBytes,true);FLegacyFishingSaveArchive Archive(Writer);
  SaveData->Serialize(Archive);
  bOmittedAssist=Archive.bSkippedAssist;
  bOmittedSwitches=Archive.bSkippedPacing && Archive.bSkippedVibration;
 }
 ULureSave* Legacy=NewObject<ULureSave>(this);
 {FMemoryReader Reader(LegacyBytes,true);FObjectAndNameAsStringProxyArchive Archive(Reader,true);Legacy->Serialize(Archive);}
 Check(bOmittedAssist && !Legacy->bFishingAssist && Legacy->Journal.Num()==SaveData->Journal.Num(),TEXT("legacy save without assist field loads catch history and defaults assist off"));
 Check(bOmittedSwitches && Legacy->Quality==1 && Legacy->bFramePacing && Legacy->bPadVibration,
  TEXT("legacy save retains quality and enables absent pacing and vibration settings"));
 if(!Legacy->Journal.IsEmpty()){
  const FCatchRecord& OldEntry=Legacy->Journal[0];
  Check(Legacy->PairBests.IsEmpty() && OldEntry.SpotId==-1 && OldEntry.LineCondition<0 && OldEntry.ControlQuality<0,
   TEXT("absent catch conditions and location are unknown in old payloads"));
  ULureSave* Modern=SaveData;
  SaveData=Legacy;
  SaveData->Experience=700;
  RestoreProgression();RestoreProgression();
  Check(SaveData->Experience==875 && SaveData->CaughtSpots==0 && SaveData->CompletedMilestones==3 &&
   SaveData->PairBests.Num()==1 && FMath::IsNearlyEqual(SaveData->PairBests.FindRef(LureType),FirstWeight*1.25f),
   TEXT("legacy journal restores proven pair and hook awards once without inventing spot or control"));
  SaveData=Modern;
 }
 SaveData->bFishingAssist=false;
 const bool WOff=UGameplayStatics::SaveGameToSlot(SaveData,Slot,0);
 Read=Cast<ULureSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
 Check(WOff && Read && !Read->bFishingAssist,TEXT("disabled fishing assist survives save and reload"));
 const ULureSave* Reloaded=WOff?ReadLureSave(Slot):nullptr;
 Check(Reloaded && Reloaded->Quality==1 && !Reloaded->bFramePacing && !Reloaded->bPadVibration,
  TEXT("session reader retains quality and both explicitly disabled settings"));
 UGameplayStatics::DeleteGameInSlot(Slot,0);
 UE_LOG(LogTemp,Display,TEXT("LURE_SESSION COMPLETE failures=%d"),Errors);FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
