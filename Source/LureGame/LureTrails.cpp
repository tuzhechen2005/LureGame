#include "LureWorld.h"
#include "CoveEnvironment.h"
#include "CoveTerrain.h"
#include "LureSave.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

bool ALurePawn::Discovered(int32 Index) const {
 if(Index<0 || Index>4)return false;
 return Index<3 || (SaveData && (SaveData->DiscoveredPonds&(1<<(Index-3))));
}
bool ALurePawn::AtBank() const {
 const FVector P=GetActorLocation();
 return Cove::Basin(Spot).Distance(P.X,P.Y)<(Spot>=3?740.f:1200.f);
}
bool ALurePawn::CanLandAt(const FVector& P) const {
 // A powerful cast from the watershed must never enter a second lake.
 return OpenWater(P) && Cove::Basin(Spot).Distance(P.X,P.Y)<0 && Discovered(Spot) && (!OnTour() || Spot<3);
}

void ALurePawn::Walk(FVector Direction){
 if(bMenuOpen || bObserve || Phase==EFishingPhase::Fighting || Phase==EFishingPhase::Landing ||
    Phase==EFishingPhase::Landed || Phase==EFishingPhase::Releasing || Phase==EFishingPhase::Bite)return;
 const auto* PC=Cast<APlayerController>(GetController());
 const bool Running=Phase==EFishingPhase::Ready && ((PC && PC->IsInputKeyDown(EKeys::LeftShift)) || (bUsingPad && Pad.bSprint));
 const float Distance=(Running?445.f:220.f)*FMath::Min(FrameDelta,.14f);
 const FVector Before=GetActorLocation();
 FVector P=Before;
 const int32 Steps=FMath::Max(1,FMath::CeilToInt(Distance/14));
 for(int32 I=0;I<Steps;++I){
  FVector Next=P+Direction*(Distance/Steps);
  if(Landscape)Landscape->ClearTrunks(Next);
  // Keep a low shore lip around the lake and the entire perimeter of
  // both ponds. Radial projection lets diagonal input slide along a bank.
  for(int32 Index:{0,3,4}){
   const auto& B=Cove::Basin(Index);
   const float D=B.Distance(Next.X,Next.Y);
   const float Rim=Index==0?205.f:105.f;
   if(D>=Rim)continue;
   const float Ratio=(B.RX+Rim)/(B.RX+D);
   Next.X=B.X+(Next.X-B.X)*Ratio;
   Next.Y=B.Y+(Next.Y-B.Y)*Ratio;
  }
  Next.X=FMath::Clamp(Next.X,-9310.,OnTour()?560.:940.);
  Next.Y=FMath::Clamp(Next.Y,-3720.,7780.);
  // Stay within casting distance while a lure is out. The tournament
  // is restricted to the original bank even if trails are unlocked.
  const float Bank=Cove::Basin(Spot).Distance(Next.X,Next.Y);
  if(OnTour() && (Bank>1170 || FMath::Abs(Next.Y)>3100))break;
  if(Phase!=EFishingPhase::Ready && Bank>=(Spot>=3?740:1200))break;
  Next.Z=Cove::Height(Next.X,Next.Y);
  P=Next;
 }
 const float Moved=FVector::Dist2D(P,Before);
 if(Moved<.01f)return;
 SetActorLocation(P);
 TrailFootstep(Moved,Running);
}

void ALurePawn::UpdateDiscovery(){
 const FVector P=GetActorLocation();
 int32 Best=P.Y< -800?1:P.Y>800?2:0;
 if(!OnTour()){
  for(int32 Index:{3,4}){
   if(Cove::Basin(Index).Distance(P.X,P.Y)<740.f){Best=Index;break;}
  }
 }
 if(Best==Spot && Discovered(Best))return;
 Spot=Best;
 Feeding=FLureFeeding{};NextHabitatCue=Clock+3.f;
 if(Best>=3){
  NextHabitatCue=Clock+1.f;
  const bool First=!Discovered(Spot);
  if(First)SaveData->DiscoveredPonds|=1<<(Spot-3);
  if(Tracking==Best)Tracking=0;
  if(First){
   EnsurePondFish(Spot);
   PlayTrailCue(ETrailCue::Discovery);
   Announce(TEXT("发现新水域　")+SpotName(),FString::Printf(TEXT("按 %d 快速返回   /   M 查看传说鱼线索"),Spot+1),4.f);
   SaveSession();
  }
 }
 Notice=HabitatHint();
}

void ALurePawn::GoHidden(){FollowTrail(3);}
void ALurePawn::GoMist(){FollowTrail(4);}
void ALurePawn::ToggleMap(){
 if(bMenuOpen && MenuPage==7){
  MenuPage=0;if(bMapFromPlay)MenuAction(TEXT("play"));return;
 }
 bMapFromPlay=!bMenuOpen;
 if(!bMenuOpen)ReleaseMouse();
 MenuPage=7;
}
void ALurePawn::FollowTrail(int32 Index){
 if(Index<3 || Index>4 || Phase!=EFishingPhase::Ready || (bMenuOpen && MenuPage!=7))return;
 if(OnTour()){
  if(!bMenuOpen)Announce(TEXT("正在九竿巡钓"),TEXT("结算巡钓后可以进山探索"),2.f);
  return;
 }
 if(bMenuOpen){MenuPage=0;MenuAction(TEXT("play"));}
 if(Discovered(Index)){QuickTravel(Index);return;}
 Tracking=Tracking==Index?0:Index;
 if(!Tracking){Announce(TEXT("已收起路线"),TEXT("M 可再次选择林道"),1.8f);return;}
 AlignCast();
 Announce(Index==3?TEXT("沿橙色路桩进林"):TEXT("岔路口转入蓝色林道"),TEXT("W 前进   /   Shift 奔跑   /   F 对准下一段路"),3.f);
}

FVector ALurePawn::TrailWaypoint() const {
 const FVector P=GetActorLocation();
 if(!Tracking){
  int32 Nearest=0;
  for(int32 Id:{1,2,3,4})if(FVector::DistSquared2D(P,BankLocation(Id))<FVector::DistSquared2D(P,BankLocation(Nearest)))Nearest=Id;
  return BankLocation(Nearest);
 }
 // Walk the common first leg before turning north at the blue blaze.
 const auto Path=Cove::Route(Tracking);
 const FVector2f Here(P.X,P.Y);
 const int32 Prefix=Tracking==4?2:0;
 auto Node=[&](int32 I){return I<Prefix?Cove::Amber[I]:Path[I-Prefix];};
 float Best=MAX_flt;
 FVector2f Goal=Path.Last();
 for(int32 I=1;I<Path.Num()+Prefix;++I){
  const FVector2f A=Node(I-1),B=Node(I),D=B-A;
  const float T=FMath::Clamp((Here-A).Dot(D)/D.SizeSquared(),0.f,1.f);
  const float Gap=(Here-(A+D*T)).SizeSquared();
  if(Gap>Best)continue;
  Best=Gap;
  // The blue turn is nearly perpendicular. Leaving the fork's circular
  // radius can point us back at it while the incoming leg is still nearest.
  // Use progress along that leg and keep the same lateral tolerance.
  const bool NearEnd=Tracking==4 && I==Prefix
   ?(1.f-T)*D.Size()<170.f && Gap<FMath::Square(170.f)
   :(Here-B).SizeSquared()<FMath::Square(170.f);
  Goal=NearEnd && I+1<Path.Num()+Prefix?Node(I+1):B;
 }
 // Starting on the other pond's trail, retrace its blazes to the fork.
 // Near the fork, prefer the onward route to avoid turning back and forth.
 const FVector2f Fork=Cove::Blue[0];
 if((Here-Fork).SizeSquared()>FMath::Square(185.f)){
  const auto Return=Cove::Route(Tracking==4?3:4);
  const int32 Branch=Tracking==4?2:0;
  for(int32 I=Branch+1;I<Return.Num();++I){
   const FVector2f A=Return[I-1],D=Return[I]-A;
   const float T=FMath::Clamp((Here-A).Dot(D)/D.SizeSquared(),0.f,1.f);
   // Require a clear advantage before directing a player back to the fork.
   const float Gap=(Here-A-D*T).SizeSquared()+FMath::Square(180.f);
   if(Gap>=Best)continue;
   Best=Gap;
   Goal=(I>Branch+1 && (Here-A).SizeSquared()<FMath::Square(170.f))?Return[I-2]:A;
  }
 }
 return FVector(Goal.X,Goal.Y,Cove::Height(Goal.X,Goal.Y));
}

FString ALurePawn::TrailHint() const {
 if(!Tracking)return TEXT("M 查看林道图    /    选一条路，或者自由探索");
 const FVector P=GetActorLocation();
 const FVector Goal=TrailWaypoint();
 const float Turn=FMath::FindDeltaAngleDegrees(GetControlRotation().Yaw,(Goal-P).Rotation().Yaw);
 const TCHAR* Direction=FMath::Abs(Turn)>125?TEXT("转身"):Turn>18?TEXT("向右"):Turn< -18?TEXT("向左"):TEXT("直行");
 const double Metres=FVector::Dist2D(P,BankLocation(Tracking))*.01;
 return FString::Printf(TEXT("%s   /   %s   /   距水边约 %.0f m"),Tracking==3?TEXT("橙色林道"):TEXT("蓝色林道"),Direction,Metres);
}
