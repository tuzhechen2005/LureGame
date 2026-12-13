#include "LureWorld.h"
#include "CoveTerrain.h"
#include "FishingVisuals.h"
#include "LureSave.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace {
// Moving along the bank changes how much of the line is over land. Intersect
// the original cast with the 30 cm contour once, keeping the net in the lake.
float ShoreReach(const FVector& Angler,const FVector& Bearing,float Metres){
 float Dry=0.f,Water=Metres;
 for(int32 I=0;I<14;++I){
  const float Mid=(Dry+Water)*.5f;
  const FVector P=Angler+Bearing*(Mid*100.f);
  if(Cove::Height(P.X,P.Y)<-30.f)Water=Mid;
  else Dry=Mid;
 }
 return Water;
}
}

void ALurePawn::Announce(const FString& Title,const FString& Detail,float Seconds,float Punch){
 EventTitle=Title;EventDetail=Detail;EventLife=EventDuration=Seconds;Impact=FMath::Max(Impact,Punch);
}
void ALurePawn::StartFight(){
 if(!ActiveFish)return;
 const float Timing=FMath::Clamp(PhaseTime/BiteWindow,0.f,1.f);
 HookQuality=FMath::Clamp(1.f-FMath::Abs(Timing-.43f)/.48f,.15f,1.f);
 Fight.Start(ActiveFish->Weight,ActiveFish->Species,HookQuality,DistanceMetres());
 Fight.Tackle=TackleStats();
 Fight.LineCondition=Snag.Condition;
 HookFacingYaw=GetControlRotation().Yaw;HookFacingPitch=GetControlRotation().Pitch;
 FightBearing=(LurePosition-GetActorLocation()).GetSafeNormal2D();RodSideInput=RodLiftInput=0;
 Fight.UpdateCover(FCoverProbe::At(LurePosition),FVector(-FightBearing.Y,FightBearing.X,0));
 Fight.NetDistance=FMath::Max(Fight.NetDistance,ShoreReach(GetActorLocation(),FightBearing,Fight.Distance));
 Tension=Fight.Tension;Stamina=Fight.Energy;Reeling=false;SetPhase(EFishingPhase::Fighting);
 Announce(HookQuality>.8f?TEXT("漂亮刺鱼！"):TEXT("中鱼！"),HasFishingAssist()?Fight.Instruction():
          HookQuality>.8f?TEXT("钩口扎实，留意出线声"):TEXT("挂钩偏浅，别让鱼线松掉"),1.5f,1.f);
 PlayCue(TEXT("HookSet"));
 UE_LOG(LogTemp,Display,TEXT("ENCOUNTER_HOOK quality=%.3f weight=%.2f distance=%.1f"),HookQuality,ActiveFish->Weight,Fight.Distance);
}
void ALurePawn::EndFight(bool Success,const FString& Reason){
 if(Success){
  if(Phase==EFishingPhase::Landed)return;
  if(bObserve)ToggleObserve();
  ++Catches;SetPhase(EFishingPhase::Landed);Reeling=false;StartCatchPresentation();
  RecordCatch();Announce(TEXT("拿下了！"),LastCatch,2.5f,.65f);
  UE_LOG(LogTemp,Display,TEXT("ENCOUNTER_LANDED time=%.2f score=%d xp=%d"),Fight.Time,CatchScore,CatchXP);
 }else{
  const FString Lost=Reason;
  FString Tip;
  if(Fight.bCoverCut)Tip=TEXT("靠近障碍时松开右键，向鱼急冲的反方向压竿");
  else if(Fight.bBroken)Tip=Drag>.65f?TEXT("泄力过紧，滚轮向下调松再抛"):TEXT("鱼发力时先松开右键，等拉力缓下来再收");
  else if(Fight.Distance>95.f)Tip=TEXT("鱼缓下来时按住右键，及时收回余线");
  else if(Fight.Tension<.20f)Tip=TEXT("鱼线松了，下次调紧泄力并及时收线");
  else if(Fight.Move==EFightMove::Jump)Tip=TEXT("鱼跃出水面时松开右键，按 S 压低竿尖");
  else if(Fight.Move==EFightMove::HeadShake)Tip=TEXT("鱼甩头时停止收线，向一侧压竿");
  else Tip=TEXT("鱼还在发力，先让它出线再收");
  const bool bFinalCast=OnTour()&&SaveData->TourCastsLeft==0;
  ResetCast();PlayCue(TEXT("Escape"));
  Announce(bFinalCast?TourResult:Lost,bFinalCast?Lost+TEXT(" · ")+Tip:Tip,bFinalCast?5.f:3.5f,.35f);
  Notice=Lost;
  UE_LOG(LogTemp,Display,TEXT("ENCOUNTER_LOST %s"),*Lost);
 }
}
FString ALurePawn::CadenceHint() const{
 if(Snag.Cover!=ELureCover::None)return Snag.Hint(Reeling);
 if(TwitchAge()<.75f){
  if(LureType==3)return TEXT("水面炸开了，等波纹散去再抽");
  if(LureType==4)return TEXT("铅头钩跳起，松手让它重新触底");
  return TEXT("拟饵刚变向，停一下，留意竿尖");
 }
 if(Reeling){
  const TCHAR* Tips[]={TEXT("轻抽后停一下"),TEXT("收一小段再停"),TEXT("短暂停顿再加速"),TEXT("停下来短抽两下"),TEXT("收回余线再抽起")};
  return SpeedLabel()+TEXT("中 · ")+Tips[LureType];
 }
 if(LureType==1&&Depth<.45f)return TEXT("先让软虫下沉到半米左右");
 if(LureType==2&&Depth<1.f)return TEXT("等亮片下沉到一米左右");
 return TechniqueHint();
}
void ALurePawn::TickEncounter(float Dt){
 if(bMenuOpen)return;
 EventLife=FMath::Max(0.f,EventLife-Dt);Impact=FMath::FInterpTo(Impact,0.f,Dt,7.f);
 Camera->SetFieldOfView(80.f+Impact*4.f);
 if(DragAudio){
  const bool Run=Phase==EFishingPhase::Fighting&&Fight.LineSpeed>.04f;
  DragAudio->SetVolumeMultiplier(Run?Volume*FMath::Clamp(.17f+Fight.LineSpeed*.22f,.15f,.65f):0.f);
  DragAudio->SetPitchMultiplier(FMath::Clamp(.8f+Fight.LineSpeed*.22f,.8f,1.42f));
 }
 if(Phase==EFishingPhase::Retrieving){
  const ESnagEvent Action=Snag.Step(Dt,LurePosition,LureType,Reeling,LastTwitch,TackleStats().Resistance);
  if(Snag.bStuck)Tension=Reeling?1.f:.84f-.72f*Snag.Slack/FSnagState::ReleaseDelay;
  switch(Action){
  case ESnagEvent::Warning:
   Announce(FString::Printf(TEXT("小心%s"),FCoverProbe::Label(Snag.Cover)),TEXT("钩饵过深 · 按空格抽起越障"),1.45f,.07f);
   break;
  case ESnagEvent::Stuck:
   PadPulse(.41f,.15f,true);
   PlayTrailCue(ETrailCue::Snag);
   Announce(FString::Printf(TEXT("挂底 · %s"),FCoverProbe::Label(Snag.Cover)),TEXT("松开右键半秒，再按空格解挂 · R 放弃"),2.4f,.32f);
   break;
  case ESnagEvent::TooTight:
   Announce(TEXT("线还绷着"),TEXT("先松开右键半秒，等线松了再按空格"),1.3f,.21f);
   break;
  case ESnagEvent::Cleared:
  case ESnagEvent::Freed:
   // Lift above the snag before applying the ordinary rod snap. The hook
   // can fall back into this same patch if the player stops retrieving.
   LurePosition.Z=FMath::Min(-3.,LurePosition.Z+95.);
   Depth=float(-LurePosition.Z*.01);Tension=0;
   if(Action==ESnagEvent::Freed){
    bFreedThisCast=true;
    PlayTrailCue(ETrailCue::Free);
    Announce(TEXT("解挂成功"),FString::Printf(TEXT("线况 %.0f%% · 右键收线带离障碍"),Snag.Condition*100.f),1.65f,.21f);
   }else Announce(TEXT("抽饵越障"),TEXT("继续收线，别让拟饵沉回去"),1.1f,.12f);
   break;
  case ESnagEvent::Broken:{
   const bool FinalCast=OnTour() && SaveData->TourCastsLeft==0;
   ResetCast();PlayCue(TEXT("Escape"));
   Notice=TEXT("挂底后硬拽，断线了");
   Announce(FinalCast?TourResult:Notice,FinalCast?Notice:TEXT("下次先松开右键半秒，再按空格解挂"),3.2f,.35f);
   break;
  }
  default:break;
  }
  return;
 }
 if(Phase==EFishingPhase::Landing){
  Reeling=false;
  if(PhaseTime>4.f){
   Fight.MissNet();Stamina=Fight.Energy;SetPhase(EFishingPhase::Fighting);
   Announce(TEXT("它又挣开了一段！"),TEXT("重新稳住，再把它带到岸边"),2.f,.35f);
  }
  return;
 }
 if(Phase!=EFishingPhase::Fighting)return;
 FFightInput Input;Input.Drag=Drag;Input.bReeling=Reeling;
 const float MouseSide=FMath::FindDeltaAngleDegrees(HookFacingYaw,GetControlRotation().Yaw)/30.f;
 const float MouseLift=FMath::FindDeltaAngleDegrees(HookFacingPitch,GetControlRotation().Pitch)/25.f;
 float KeysSide=0,KeysLift=0;
 if(auto* PC=Cast<APlayerController>(GetController())){
  KeysSide=float(PC->IsInputKeyDown(EKeys::D))-float(PC->IsInputKeyDown(EKeys::A));
  KeysLift=float(PC->IsInputKeyDown(EKeys::W))-float(PC->IsInputKeyDown(EKeys::S));
 }
 Input.RodSide=RodSideInput=KeysSide!=0?KeysSide:bUsingPad?float(Pad.Move.X):FMath::Clamp(MouseSide,-1.f,1.f);
 Input.RodLift=RodLiftInput=KeysLift!=0?KeysLift:bUsingPad?float(Pad.Move.Y):FMath::Clamp(MouseLift,-1.f,1.f);
 const EFightMove Before=Fight.Move;const bool WasDanger=Tension>1.f;
 const float BeforeDistance=Fight.Distance;
 const bool WasAirborne=LurePosition.Z>0;
 const bool WasFinal=Fight.bFinalBurst;
 const FVector Side(-FightBearing.Y,FightBearing.X,0);
 Fight.UpdateCover(FCoverProbe::At(LurePosition),Side);
 Fight.Step(Dt,Input);Tension=Fight.Tension;Stamina=Fight.Energy;
 // Distance is radial line distance. Side movement changes bearing without
 // silently adding metres beyond the HUD value or the netting threshold.
 Fight.Distance=FMath::Max(Fight.NetDistance-.1f,Fight.Distance);
 const FVector Centre=GetActorLocation()+FightBearing*(Fight.Distance*100.f);
 const float Room=FMath::Max(0.f,(-Cove::Height(Centre.X,Centre.Y)-18.f)/40.f);
 const float Width=FMath::Min(Fight.Distance*.5f,Room);
 const float Lateral=FMath::Clamp(Fight.LateralOffset,-Width,Width);
 const float Forward=FMath::Sqrt(FMath::Max(0.f,FMath::Square(Fight.Distance)-FMath::Square(Lateral)));
 const float OldZ=LurePosition.Z;
 LurePosition=Cove::Constrain(GetActorLocation()+(FightBearing*Forward+Side*Lateral)*100,Spot,30.f);
 Fight.Distance=DistanceMetres();
 if(Dt>0)Fight.LineSpeed=(Fight.Distance-BeforeDistance)/Dt;
 const float Dive=Fight.Move==EFightMove::Dive?FMath::SmoothStep(0.f,Fight.WindupSeconds+.4f,Fight.MoveTime):0.f;
 const float Bed=Cove::Height(LurePosition.X,LurePosition.Y);
 const float MaxDive=Fight.FishType==2?-185.f:-125.f;
 const float DepthTarget=FMath::Clamp(FMath::Lerp(-25.f,MaxDive,Dive*(Fight.bCountering?.5f:1.f)),FMath::Min(Bed+14.f,-10.f),-10.f);
 LurePosition.Z=Fight.JumpHeight>0?Fight.JumpHeight*100.f-20.f:FMath::FInterpTo(OldZ,DepthTarget,Dt,6.f);
 if(WasAirborne&&LurePosition.Z<=0){SurfaceCue(LurePosition,1.f);Impact=.25f;}
 if(!WasFinal && Fight.bFinalBurst){
  PlayCue(TEXT("LineStrain"));Announce(TEXT("大鱼最后一搏！"),Fight.Instruction(),1.4f,.52f);
 }else if(Before!=Fight.Move){
  Announce(Fight.MoveName(),Fight.Instruction(),1.25f,Fight.Move==EFightMove::Recover?.1f:.35f);
  if(Fight.Move!=EFightMove::Recover && LurePosition.Z>-55.f){SplashPosition=LurePosition;SplashPosition.Z=0;SplashTime=Clock;SurfaceCue(LurePosition,.85f);}
 }
 if(!WasDanger&&Tension>1.f){PlayCue(TEXT("LineStrain"));Impact=.4f;}
 if(Fight.bBroken){EndFight(false,Fight.bCoverCut?TEXT("鱼钻进障碍，磨断线了"):TEXT("断线了"));return;}
 if(Fight.bLost){EndFight(false,Fight.HookSecurity<=0?TEXT("脱钩了"):TEXT("鱼带走了全部余线"));return;}
 if(Fight.CanNet()){
  Fight.JumpHeight=Fight.LineSpeed=0;LurePosition.Z=-12;
  SetPhase(EFishingPhase::Landing);Reeling=false;
  Announce(TEXT("带到岸边了！"),TEXT("按空格抄鱼，完成这场较量"),4.f,.5f);
 }
}

void ALurePawn::RunEncounterTest(){
 int32 Errors=0;auto Check=[&](bool B,const TCHAR* Label){UE_LOG(LogTemp,Display,TEXT("ENCOUNTER_TEST %s: %s"),B?TEXT("PASS"):TEXT("FAIL"),Label);if(!B)++Errors;};
 FFishingFight Blind;Blind.Start(2.5f,0,.95f,24);
 for(int i=0;i<7200&&!Blind.bBroken&&!Blind.bLost;++i){FFightInput I;I.Drag=.75f;I.bReeling=true;Blind.Step(1.f/60.f,I);}
 Check(Blind.bBroken,TEXT("holding hard drag and reeling through runs breaks the line"));
 const FVector Bank(-920,1600,0),Bearing=FVector(1,-.35,0).GetSafeNormal2D();
 const float Reach=ShoreReach(Bank,Bearing,32.f);
 const FVector AtNet=Bank+Bearing*(Reach*100.f);
 Check(Reach>10.f&&Reach<14.f&&Cove::Height(AtNet.X,AtNet.Y)<=-29.f,TEXT("net reaches water from a recessed bank on an angled cast"));
 FFishingFight Counter;Counter.Start(1.5f,0,.95f,24);
 FFishingFight Passive=Counter;
 FFightInput Hold;Hold.Drag=.55f;
 FFightInput Resist=Hold;Resist.RodSide=Counter.RequiredSide();
 for(int32 Frame=0;Frame<120;++Frame){Counter.Step(1.f/60.f,Resist);Passive.Step(1.f/60.f,Hold);}
 Check(Counter.bCountering&&Counter.LineSpeed>0&&Counter.LineSpeed<Passive.LineSpeed*.6f&&Counter.Tension<Passive.Tension&&Counter.Energy<Passive.Energy,
       TEXT("opposite rod pressure reduces line speed, tension and fish energy"));
 for(int32 Frame=0;Frame<2400;++Frame)Passive.Step(1.f/60.f,Hold);
 Check(Passive.Energy>.8f&&Passive.Distance>24,TEXT("waiting without pressure or retrieval cannot exhaust the fish"));
 // Exercise the natural attack -> rest transition, including the shortest
 // trout rest. A delayed first reel still leaves time to react at 20 FPS.
 {
  auto FirstRest=[](int32 Type){
   FFishingFight Trial;Trial.Start(1.5f,Type,.9f,24.f);
   FFightInput Brace;Brace.Drag=.55f;Brace.RodSide=Trial.RequiredSide();
   for(int32 N=0;N<120 && Trial.Move!=EFightMove::Recover;++N)Trial.Step(.05f,Brace);
   return Trial;
  };
  FFightInput Wind;Wind.Drag=.55f;Wind.bReeling=true;
  bool AllWindows=true;
  for(int32 Type=0;Type<4;++Type){
   FFishingFight Rest=FirstRest(Type);
   int32 GreenFrames=0;
   for(int32 N=0;N<50 && Rest.Move==EFightMove::Recover;++N){
    Rest.Step(.05f,N<9?Hold:Wind);
    if(Rest.CanPump() && N>=9)++GreenFrames;
   }
   AllWindows&=GreenFrames>=12;
  }
  Check(AllWindows,TEXT("every species gives at least 0.6 s to lift after a delayed reel at 20 FPS"));
  FFishingFight Window=FirstRest(0);
  FFishingFight Spam=Window,Ordinary=Window;
  bool Blocked=true;
  for(int32 N=0;N<18;++N){
   Blocked&=!Spam.TryPump(true);
   Spam.Step(.05f,Wind);Ordinary.Step(.05f,Wind);
  }
  Check(Blocked && !Spam.PumpCount && Ordinary.CanPump() && Spam.Distance==Ordinary.Distance &&
        Spam.Energy==Ordinary.Energy && Spam.HookSecurity==Ordinary.HookSecurity && Spam.LineCondition==Ordinary.LineCondition,
        TEXT("rapid early taps cannot farm lifts or penalize ordinary winding"));
  Spam.Step(.25f,Wind);
  Check(Spam.TryPump(true),TEXT("pausing after early taps allows one deliberate lift"));
  Window=Ordinary;
  FFishingFight Loose=Window,Tight=Window,Late=Window,Idle=Window;
  Loose.Tension=.27f;Tight.Tension=.89f;Late.MoveTime=Late.PumpCloseTime();
  Check(!Counter.TryPump(true) && !Loose.TryPump(true) && !Tight.TryPump(true) && !Late.TryPump(true) &&
        !Idle.TryPump(false),TEXT("lift requires a recovery window, green tension and an active reel"));
  FFishingFight Lift=Window;
  Check(Lift.TryPump(true) && Lift.PumpRemaining==FFishingFight::PumpDuration &&
        !Lift.TryPump(true) && !Lift.PumpAvailable() && Lift.PumpCount==1,TEXT("one successful lift per recovery"));
  FFishingFight Released=Lift,Unsteady=Lift;
  Released.Step(.05f,Hold);Released.Step(.05f,Wind);
  Unsteady.Tension=1.1f;Unsteady.Step(.05f,Wind);
  Check(Released.PumpRemaining==0 && !Released.TryPump(true) && Unsteady.PumpRemaining==0,
        TEXT("letting go or leaving green cancels the boost without rearming it"));
  FFishingFight SlowLift=Lift;
  for(int32 N=0;N<60;++N){Lift.Step(1.f/60.f,Wind);Ordinary.Step(1.f/60.f,Wind);}
  for(int32 N=0;N<20;++N)SlowLift.Step(.05f,Wind);
  Check(Lift.PumpRemaining==0 && Ordinary.Distance-Lift.Distance>.6f && Ordinary.Energy-Lift.Energy>.006f &&
        Lift.LineCondition==Ordinary.LineCondition && Lift.HookSecurity==Ordinary.HookSecurity,
        TEXT("lift earns real metres and fatigue without changing line or hook condition"));
  Check(FMath::Abs(SlowLift.Distance-Lift.Distance)<.02f && FMath::Abs(SlowLift.Energy-Lift.Energy)<.001f,
        TEXT("20 and 60 FPS give the same lift benefit"));
  // Jump to the next attack and rest without depending on species order.
  Lift.MoveTime=Lift.MoveDuration-.01f;Lift.Step(.05f,Hold);
  const bool DuringAttack=Lift.TryPump(true);
  Lift.MoveTime=Lift.MoveDuration-.01f;Lift.Step(.05f,Hold);
  for(int32 N=0;N<18;++N)Lift.Step(.05f,Wind);
  Check(!DuringAttack && Lift.TryPump(true) && Lift.PumpCount==2,TEXT("a new recovery reopens the lift once"));
  Lift.MissNet();
  Check(Lift.PumpRemaining==0 && Lift.PumpCount==2 && !Lift.CanPump(),TEXT("missed net clears boost but preserves the fight count"));
  Lift.Start(3.5f,0,.9f,24.f);
  Check(Lift.PumpCount==0 && Lift.PumpRemaining==0,TEXT("a new fish starts with no previous lifts"));
  Lift.Move=EFightMove::Recover;Lift.MoveTime=Lift.PumpOpenTime()+.1f;
  Lift.Distance=8.f;Lift.Energy=.25f;
  const bool BeforeBurst=Lift.TryPump(true);
  Lift.Step(.05f,Wind);
  Check(BeforeBurst && Lift.bFinalBurst && !Lift.CanPump() && Lift.PumpRemaining==0,
        TEXT("a trophy fish's final run interrupts the lift"));
 }
 // Give a player 0.45 seconds to read each action, keeping the previous input
 // through the delay. No drag adjustments are required in this test.
 auto DefaultFight=[](int32 Type,float Weight,int32 Fps, bool bAlwaysReel){
  FFishingFight Trial;Trial.Start(Weight,Type,.60f,24);
  FFightInput Response;Response.Drag=.55f;
  for(int32 Frame=0;Frame<90*Fps&&!Trial.bBroken&&!Trial.bLost;++Frame){
   if(bAlwaysReel)Response.bReeling=true;
   else if(Trial.MoveTime>=.45f){
    Response.bReeling=Trial.Move==EFightMove::Recover||Trial.Energy<.1f;
    Response.RodSide=Trial.Move==EFightMove::HeadShake?1.f:Trial.RequiredSide();
    Response.RodLift=Trial.Move==EFightMove::Dive?1.f:Trial.Move==EFightMove::Jump?-1.f:0.f;
   }
   Trial.Step(1.f/Fps,Response);
   Trial.Distance=FMath::Max(Trial.NetDistance-.1f,Trial.Distance);
   if(Trial.Distance<Trial.NetDistance&&Trial.Energy<FFishingFight::NetEnergy)break;
  }
  return Trial;
 };
 const float Weights[]={1.5f,.45f,3.2f,1.15f};
 const EFightMove SecondBurst[]={EFightMove::Jump,EFightMove::HeadShake,EFightMove::Dive,EFightMove::Jump};
 for(int Species=0;Species<4;++Species){
  FFishingFight Good;Good.Start(Species==2?4.f:1.5f,Species,.95f,24);
  bool bSawSignature=false;
  for(int i=0;i<12000&&!Good.bBroken&&!Good.bLost&&!(Good.Distance<3.5f&&Good.Energy<.18f);++i){
   FFightInput I;I.bReeling=Good.Move==EFightMove::Recover||Good.Energy<.1f;
   I.Drag=Good.IsSurging()?.28f:.57f;I.RodSide=Good.RequiredSide();
   I.RodLift=Good.Move==EFightMove::Dive?1.f:(Good.Move==EFightMove::Jump?-1.f:0.f);
   Good.Step(1.f/60.f,I);
   if(Good.MoveIndex==2&&Good.Move==SecondBurst[Species]&&!Good.IsTelegraphing())bSawSignature=true;
  }
  UE_LOG(LogTemp,Display,TEXT("ENCOUNTER_POLICY species=%d time=%.1f distance=%.2f energy=%.3f line=%.3f hook=%.3f"),Species,Good.Time,Good.Distance,Good.Energy,Good.LineCondition,Good.HookSecurity);
  Check(!Good.bBroken&&!Good.bLost&&Good.Distance<3.5f&&Good.Energy<.18f,TEXT("responsive control can land each fish archetype"));
  Check(bSawSignature,TEXT("second burst reflects the species fighting style"));
  const FFishingFight Normal=DefaultFight(Species,Weights[Species],60,false);
  const FFishingFight Slow=DefaultFight(Species,Weights[Species],20,false);
  const FFishingFight Winding=DefaultFight(Species,Weights[Species],60,true);
  Check(!Normal.bBroken&&!Normal.bLost&&Normal.Distance<Normal.NetDistance&&Normal.Energy<FFishingFight::NetEnergy&&Normal.CleanSeconds>.8f*Normal.Time,
        TEXT("default drag permits a clean landing with reaction delay"));
  Check(!Slow.bBroken&&!Slow.bLost&&Slow.Distance<Slow.NetDistance&&Slow.Energy<FFishingFight::NetEnergy&&FMath::Abs(Slow.Time-Normal.Time)<1.f,
        TEXT("20 and 60 FPS give comparable outcomes"));
  Check(Winding.bBroken||Winding.bLost,TEXT("continuous winding at default drag loses the fish"));
 }
 const FFishingFight Small=DefaultFight(2,1.9f,60,false),Large=DefaultFight(2,7.f,60,false);
 Check(Large.Time>Small.Time+2.f&&Large.Distance<Large.NetDistance&&!Large.bBroken&&!Large.bLost,TEXT("heavier pike take longer to tire and remain catchable"));
 auto* F=Fish[0];const FVector Water(2000,0,-75);F->Initialize(Water+FVector(200,0,0),.2f);F->SetSpecies(0);
 FLurePresentation Presentation;Presentation.LureType=0;Presentation.RetrieveSpeed=180;
 bool Attack=false;for(int i=0;i<1800;++i)Attack|=F->Simulate(1.f/60.f,Water,true,Presentation);
 Check(!Attack,TEXT("monotonous retrieve does not guarantee a bite"));
 for(int i=0;i<1800&&!Attack;++i){float Cycle=FMath::Fmod(i/60.f,2.8f);Presentation.RetrieveSpeed=Cycle<1.4f?180:0;Presentation.PauseSeconds=Cycle<1.4f?0:Cycle-1.4f;Presentation.TwitchAge=Cycle;Attack|=F->Simulate(1.f/60.f,Water,true,Presentation);}
 Check(Attack,TEXT("changing retrieve cadence can convert a hesitant follower"));
 UE_LOG(LogTemp,Display,TEXT("ENCOUNTER_TEST COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
