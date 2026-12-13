#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "CoveTerrain.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace Journey {
struct FWater {
 const TCHAR* Name;
 const TCHAR* Brief;
 float BankY,Heading,Metres;
 int32 Lure,Gear;
 float BankX=-420.f;
};
constexpr FWater Waters[]={
 {TEXT("沉木湾"),TEXT("黑鲈、河鲈  /  米诺抽停  /  20–26 m"),0,10,23,0,1},
 {TEXT("芦苇浅滩"),TEXT("河鲈、黑鲈  /  软虫慢收  /  14–20 m"),-1600,-10,16.5f,1,0},
 {TEXT("岩石岬角"),TEXT("虹鳟、狗鱼  /  亮片快收  /  25–32 m"),1600,6,28.5f,2,2},
 {TEXT("林隐塘"),TEXT("黑鲈、河鲈  /  波爬短抽  /  16–21 m"),-400,180,18.6f,3,0,-4100},
 {TEXT("白雾潭"),TEXT("狗鱼、虹鳟  /  亮片快收  /  15–20 m"),5200,180,17.8f,2,2,-3350}
};
constexpr float Gravity=980.f;
constexpr int32 CastLimit=9;
}
FString ALurePawn::SpotLabel(int32 Index){return Journey::Waters[FMath::Clamp(Index,0,4)].Name;}
FString ALurePawn::SpotBrief(int32 Index){return Journey::Waters[FMath::Clamp(Index,0,4)].Brief;}
FString ALurePawn::HabitatHint() const {return SpotBrief(Spot);}
FString ALurePawn::TechniqueHint() const {
 const TCHAR* Hints[]={
  TEXT("匀收一秒，轻抽后停住，让米诺悬在水中"),
  TEXT("先沉到半米，慢收一小段再轻抽、停顿"),
  TEXT("沉到一米多，快收后停一下，再次加速"),
  TEXT("沿水面短抽两下，等水花散开再抽"),
  TEXT("沉到底后抽起，等它再次触底时收线")
 };
 return Hints[LureType];
}
FString ALurePawn::SpeedLabel() const {
 const TCHAR* Names[]={TEXT("慢收"),TEXT("匀收"),TEXT("快收")};
 return Names[RetrieveGear];
}
float ALurePawn::RetrieveSpeed() const {
 constexpr float Speeds[]={100.f,180.f,270.f};
 return Speeds[RetrieveGear]*TackleStats().Retrieve;
}
void ALurePawn::GearDown(){
 if(!bMenuOpen && (Phase==EFishingPhase::Ready || Phase==EFishingPhase::Retrieving))RetrieveGear=FMath::Max(0,RetrieveGear-1);
}
void ALurePawn::GearUp(){
 if(!bMenuOpen && (Phase==EFishingPhase::Ready || Phase==EFishingPhase::Retrieving))RetrieveGear=FMath::Min(2,RetrieveGear+1);
}
void ALurePawn::EquipLure(int32 Index){
 const TCHAR* Names[]={TEXT("SM_Minnow"),TEXT("SM_SoftBait"),TEXT("SM_Spinner"),TEXT("SM_Popper"),TEXT("SM_Jig")};
 LureType=FMath::Clamp(Index,0,4);
 if(BaitModels.IsEmpty()){
  for(const auto* Name:Names)BaitModels.Add(LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/LureArt/%s.%s"),Name,Name)));
 }
 Lure->SetStaticMesh(BaitModels[LureType]);
}
FVector ALurePawn::BankLocation(int32 Index){
 const auto& Water=Journey::Waters[FMath::Clamp(Index,0,4)];
 return FVector(Water.BankX,Water.BankY,Cove::Height(Water.BankX,Water.BankY));
}
FVector ALurePawn::TargetWater() const {
 const auto& Water=Journey::Waters[Spot];
 return FVector(Water.BankX,Water.BankY,0)+FRotator(0,Water.Heading,0).Vector()*(Water.Metres*100);
}
void ALurePawn::AlignCast(){
 if(bMenuOpen || Phase!=EFishingPhase::Ready)return;
 const bool Hiking=!AtBank() || Tracking;
 const FRotator View(Hiking?-5:-7,((Hiking?TrailWaypoint():TargetWater())-GetActorLocation()).Rotation().Yaw,0);
 if(auto* PC=Cast<APlayerController>(GetController()))PC->SetControlRotation(View);
 Camera->SetWorldRotation(View);
 Notice=HabitatHint();
}
void ALurePawn::TravelTo(int32 NewSpot){
 if(!Discovered(NewSpot) || (NewSpot>=3 && OnTour()))return;
 Tracking=0;Feeding=FLureFeeding{};
 // Restoring a Ready pawn must not settle a saved ninth cast before
 // RestoreTour validates the score array and equipment has migrated.
 if(Phase!=EFishingPhase::Ready || ActiveFish || bObserve)ResetCast();
 EventLife=0;LastCastQuality=0;
 Spot=NewSpot;
 const auto& Water=Journey::Waters[Spot];
 SetActorLocation(BankLocation(Spot));
 const FRotator View(-7,Water.Heading,0);
 if(auto* PC=Cast<APlayerController>(GetController()))PC->SetControlRotation(View);
 Camera->SetWorldRotation(View);
 EquipLure(Water.Lure);RetrieveGear=Water.Gear;
 CueTime=SplashTime=Clock-10;NextHabitatCue=Clock+3;
 Notice=HabitatHint();
}
void ALurePawn::QuickTravel(int32 Destination){
 if(bMenuOpen || Phase!=EFishingPhase::Ready)return;
 TravelTo(Destination);
 SaveSession();
}
void ALurePawn::GoBay(){QuickTravel(0);}
void ALurePawn::GoReeds(){QuickTravel(1);}
void ALurePawn::GoPoint(){QuickTravel(2);}
void ALurePawn::OpenJournal(){
 if(!bMenuOpen)ReleaseMouse();
 MenuPage=MenuPage==2?0:2;
}
void ALurePawn::OpenCollection(){
 if(!bMenuOpen)ReleaseMouse();
 MenuPage=MenuPage==4?0:4;
}
void ALurePawn::StartFromMenu(){
 if(bMenuOpen && MenuPage==6){WorkshopAction(FWorkshopMenu::Apply);return;}
 if(bMenuOpen && !MenuPage)MenuAction(TEXT("play"));
}

// Use one analytic trajectory for the sight, the actual flight, and the
// instant of water entry. Low frame rates cannot add extra casting range.
FVector FCastPath::Point(float Seconds) const {
 const float T=FMath::Clamp(Seconds,0.f,Duration);
 return Origin+Velocity*T-FVector(0,0,.5f*Journey::Gravity*T*T);
}
FCastPath ALurePawn::PredictCast(float Power) const {
 FCastPath Path;
 FRotator Aim=GetControlRotation().GetNormalized();
 Path.Origin=GetActorLocation()+FVector(0,0,170)+Aim.Vector()*120;
 Aim.Pitch=FMath::Clamp(Aim.Pitch+22.,10.,55.);
 Path.Velocity=Aim.Vector()*FMath::Lerp(1000.f,1000.f+2200.f*TackleStats().Launch,FMath::Clamp(Power,0.f,1.f));
 const double Z=Path.Velocity.Z;
 Path.Duration=(Z+FMath::Sqrt(Z*Z+2*Journey::Gravity*Path.Origin.Z))/Journey::Gravity;
 return Path;
}
bool ALurePawn::OpenWater(const FVector& Position){
 return Cove::Height(Position.X,Position.Y)<-18.f;
}
bool ALurePawn::AimBand(float& Low,float& High) const {
 return AimBandAt(TargetWater(),TargetRadius,Low,High);
}
bool ALurePawn::AimBandAt(const FVector& Target,float Radius,float& Low,float& High) const {
 const FCastPath Base=PredictCast(0);
 const FVector Axis=Base.Velocity.GetSafeNormal2D(),Offset=Target-Base.Origin;
 const double Along=Offset.Dot(Axis);
 const double HalfWidthSq=FMath::Square(Radius)-FMath::Max(0.,Offset.SizeSquared2D()-Along*Along);
 if(Along<=0 || HalfWidthSq<=0)return false;
 // Invert height = z0 + x tan(a) - g x^2 / (2 v^2 cos^2(a)).
 auto PowerAt=[&](double Range){
  const double Slope=Base.Velocity.Z/Base.Velocity.Size2D();
  const double Speed=Range*FMath::Sqrt(Journey::Gravity*(1.+Slope*Slope)/(2.*(Base.Origin.Z+Range*Slope)));
  return FMath::Clamp(float((Speed-1000.)/(2200.*TackleStats().Launch)),0.f,1.f);
 };
 Low=PowerAt(FMath::Max(0.,Along-FMath::Sqrt(HalfWidthSq)));
 High=PowerAt(Along+FMath::Sqrt(HalfWidthSq));
 return High>Low;
}
void ALurePawn::UpdateLure(float Dt){
 if(Phase==EFishingPhase::Flying){
  LurePosition=CastPath.Point(PhaseTime)+CastStartOffset*(1.f-FMath::SmoothStep(0.f,.24f,PhaseTime));
  if(PhaseTime<CastPath.Duration)return;
  if(!CanLandAt(LurePosition)){
   ResetCast();
   Announce(TEXT("落点太浅"),TEXT("按 F 对准标点，蓄力到亮区再松开"),2.6f);
   return;
  }
  LurePosition.Z=0;
  LastCastQuality=FMath::Clamp(1.f-float(FVector::Dist2D(LurePosition,TargetWater()))/TargetRadius,0.f,1.f);
  const float RiseQuality=FeedingQuality(LurePosition);
  Feeding.bHit=RiseQuality>0;
  LastCastQuality=FMath::Max(LastCastQuality,RiseQuality);
  SplashPosition=LurePosition;SplashTime=Clock;LastReelStop=Clock;
  PlayCue(TEXT("Splash"));
  SetPhase(EFishingPhase::Retrieving);
  RecordTourCast();
  if(Feeding.bHit){
   PadPulse(.36f,.105f);
   Announce(TEXT("抛过水花"),TEXT("把饵带回鱼群，搏鱼时试一次扬竿快收"),2.1f);
  }else if(LastCastQuality>0)Announce(TEXT("落在标点内"),FString::Printf(TEXT("距岸 %.1f m   /   上鱼后精准抛投 +%d 分"),DistanceMetres(),FMath::RoundToInt(LastCastQuality*60)),1.65f);
  return;
 }
 if(Phase==EFishingPhase::Bite){
  if(PhaseTime>BiteWindow){
   if(ActiveFish){ActiveFish->Escape();ReplenishFish(ActiveFish);}
   ActiveFish=nullptr;SetPhase(EFishingPhase::Retrieving);PlayCue(TEXT("Escape"));
   Announce(TEXT("鱼吐饵了"),TEXT("这竿还能继续收，下一次顿口按空格刺鱼"),2.5f);
  }
  return;
 }
 if(Phase!=EFishingPhase::Retrieving || Snag.bStuck)return;
 const FVector Toward=(GetActorLocation()-LurePosition).GetSafeNormal2D();
 const FVector Side(-Toward.Y,Toward.X,0);
 const float Speed=Reeling?RetrieveSpeed():0.f;
 const float Flick=FMath::Max(0.f,1.f-TwitchAge()/.26f);
 // Short rod snaps displace the lure even with the reel stopped.
 const float Snap=LureType==3?375.f:205.f;
 LurePosition+=(Toward*(Speed+Snap*Flick)+Side*(TwitchSign*Flick*(LureType==0?220.f:75.f)))*Dt;
 const float Floor=Cove::Height(LurePosition.X,LurePosition.Y)+7.f;
 if(DistanceMetres()<3 || Floor>-8.f){
  ResetCast();Notice=TEXT("拟饵已收回。按住左键再次抛投。");return;
 }
 float Z=LurePosition.Z;
 switch(LureType){
 case 0: // Suspending minnow dives under load and holds its depth on pause.
  if(Reeling)Z=FMath::FInterpTo(Z,-42.f-Speed*.24f,Dt,2.5f);
  else if(Z>-45.f)Z=FMath::FInterpTo(Z,-45.f,Dt,1.35f);
  Z+=Flick*85.f*Dt;
  break;
 case 1:Z+=((Reeling?Speed*.23f-18.f:-34.f)+Flick*180.f)*Dt;break;
 case 2:Z+=((Reeling?Speed*.26f-25.f:-53.f)+Flick*90.f)*Dt;break;
 case 3:Z=-2.f+FMath::Sin(Clock*8.f)*1.4f+Flick*10.f;break;
 default:Z+=((Reeling?Speed*.26f-40.f:-90.f)+Flick*580.f)*Dt;break;
 }
 LurePosition.Z=FMath::Clamp(Z,Floor,LureType==3?10.f:-3.f);
 Depth=FMath::Max(0.f,float(-LurePosition.Z*.01));
 if(LureType==3 && Reeling && Clock-CueTime>.7f)SurfaceCue(LurePosition,.25f);
}

bool ALurePawn::OnTour() const {return SaveData && SaveData->TourCastsLeft>=0;}
int32 ALurePawn::TourTotal() const {
 int32 Total=0;for(int32 Score:SaveData->TourScores)Total+=Score;
 return Total;
}
int32 ALurePawn::TourSpots() const {
 int32 Count=0;for(int32 Score:SaveData->TourScores)Count+=Score>0;
 return Count;
}
void ALurePawn::RestoreTour(){
 if(!OnTour())return;
 if(SaveData->TourScores.Num()!=3 || SaveData->TourCastsLeft>Journey::CastLimit){
  SaveData->TourCastsLeft=-1;SaveData->TourScores.Reset();return;
 }
 // Entering the water spends the cast. Closing with a lure out cannot refund it.
 if(SaveData->TourCastsLeft==0)FinishTour();
}
void ALurePawn::ToggleTour(){
 if(Phase!=EFishingPhase::Ready || !bMenuOpen)return;
 if(OnTour()){FinishTour();return;}
 SaveData->TourScores.Init(0,3);
 SaveData->TourCastsLeft=Journey::CastLimit;
 TourResult.Empty();TravelTo(0);MenuAction(TEXT("play"));
 Announce(TEXT("九竿巡钓"),TEXT("每处取最高分，三个标点都上鱼才记总分"),3.f);
}
void ALurePawn::RecordTourCast(){
 if(!OnTour() || SaveData->TourCastsLeft<=0)return;
 --SaveData->TourCastsLeft;
 SaveSession();
}
void ALurePawn::RecordTourCatch(){
 if(!OnTour() || !SaveData->TourScores.IsValidIndex(Spot))return;
 int32& Best=SaveData->TourScores[Spot];Best=FMath::Max(Best,CatchScore);
 if(SaveData->TourCastsLeft==0)FinishTour();
}
void ALurePawn::FinishTour(){
 if(!OnTour())return;
 const int32 Total=TourTotal(),Spots=TourSpots();
 const bool NewBest=Spots==3 && Total>SaveData->TourBest;
 if(NewBest)SaveData->TourBest=Total;
 TourResult=Spots==3?FString::Printf(TEXT("三湾完成  /  %d 分%s"),Total,NewBest?TEXT("  ·  新纪录"):TEXT("")):
  FString::Printf(TEXT("巡钓结束  /  完成 %d 处，未计总分"),Spots);
 SaveData->TourCastsLeft=-1;
 SaveSession();
 if(!bMenuOpen && Phase==EFishingPhase::Ready)Announce(TourResult,TEXT("已回到自由钓，Esc 可再次挑战"),4.f);
}
