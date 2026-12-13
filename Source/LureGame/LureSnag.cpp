#include "LureSnag.h"
#include "CoveTerrain.h"
#include "LureWorld.h"
#include "HAL/PlatformMisc.h"

namespace {
struct FCoverPatch {
 FVector A,Axis;
 float Radius;
 ELureCover Kind;
};

// The cover meshes are collision-free instanced scenery. Trace the submerged
// footprints once from the same world-space placements as ACoveEnvironment.
// In particular the middle of the reed mesh is an open casting lane.
TArray<FCoverPatch> MakeCover(){
 TArray<FCoverPatch> Patches;
 auto Add=[&](ELureCover Kind,FVector A,FVector B,float R){
  Patches.Add(FCoverPatch{A,B-A,R,Kind});
 };
 auto Wood=[&](FVector Anchor){
  // Branches and root ball in SM_BaySnag's local frame (build_journey_cover.py).
  Add(ELureCover::Wood,Anchor+FVector(-290,-256,0),Anchor+FVector(-110,-88,0),112.f);
  Add(ELureCover::Wood,Anchor+FVector(-110,-88,0),Anchor+FVector(282,238,0),78.f);
 };
 auto Reeds=[&](FVector Anchor,float Scale){
  const FVector Beds[]={{-435,-330,0},{-275,-490,0},{130,-660,0},{330,-750,0},
                        {-180,500,0},{45,600,0},{450,540,0}};
  for(const FVector& Bed:Beds){
   const FVector Centre=Anchor+Bed*Scale,Half(78.f*Scale,0,0);
   Add(ELureCover::Reeds,Centre-Half,Centre+Half,86.f*Scale);
  }
 };
 Wood({1500,-230,0});Wood({-5630,110,0});
 Reeds({700,-1800,0},1.f);
 Reeds({-6620,-1960,0},.7f);Reeds({-6700,1230,0},.7f);Reeds({-5470,6230,0},.7f);
 FRandomStream Stream(774830299);
 for(int32 I=0;I<18;++I){
  const float T=I/17.f;
  const float Height=Stream.FRandRange(48,185)*(1.f-.30f*T);
  const float X=500.f+T*2150.f+Stream.FRandRange(-64,64);
  const float Y=2415.f+T*264.f+Stream.FRandRange(-135,135);
  Stream.FRandRange(-22,22); // Pitch
  const FVector Half=FRotator(0,Stream.FRandRange(0.f,360.f),0).Vector()*(Height*.32f);
  const FVector At(X,Y,0);
  Add(ELureCover::Rock,At-Half,At+Half,Height*.61f+22.f);
 }
 for(int32 I=0;I<10;++I){
  const FVector At(-4710+FMath::Cos(I*2.4f)*I*27,4670+FMath::Sin(I*2.4f)*I*20,0);
  Add(ELureCover::Rock,At,At,95.f);
 }
 return Patches;
}
}

FCoverProbe FCoverProbe::At(const FVector& Position){
 static const TArray<FCoverPatch> Patches=MakeCover();
 FCoverProbe Nearest;
 for(const FCoverPatch& Patch:Patches){
  FVector D=Patch.A-Position;
  D.Z=0;
  const double LenSq=Patch.Axis.SizeSquared();
  if(LenSq>0)D+=Patch.Axis*FMath::Clamp(-D.Dot(Patch.Axis)/LenSq,0.,1.);
  const float Gap=float(D.Size())-Patch.Radius;
  if(Gap<Nearest.Gap)Nearest={Patch.Kind,Gap,D};
 }
 return Nearest;
}

const TCHAR* FCoverProbe::Label(ELureCover Kind){
 switch(Kind){
 case ELureCover::Wood:return TEXT("沉木");
 case ELureCover::Reeds:return TEXT("芦苇");
 case ELureCover::Rock:return TEXT("乱石");
 default:return TEXT("障碍");
 }
}

ESnagEvent FSnagState::Step(float Dt,const FVector& Position,int32 LureType,bool Winding,float LastTwitch,float Resistance){
 const bool Flick=LastTwitch>SeenTwitch && SeenTwitch!=-MAX_flt;
 SeenTwitch=LastTwitch;
 if(bStuck){
  Slack=Winding?0.f:FMath::Min(ReleaseDelay,Slack+Dt);
  if(Winding){
   PullTime+=Dt;
   if(PullTime>.65f)Condition=FMath::Max(0.f,Condition-Dt*.26f/Resistance);
   if(Condition<=0)return ESnagEvent::Broken;
  }else PullTime=0;
  if(!Flick)return ESnagEvent::None;
  if(Slack<ReleaseDelay)return ESnagEvent::TooTight;
  bStuck=false;
  Cover=ELureCover::None;
  ClearanceTime=1.7f;
  return ESnagEvent::Freed;
 }

 ClearanceTime=FMath::Max(0.f,ClearanceTime-Dt);
 if(LureType==3 || ClearanceTime>0)return ESnagEvent::None;
 const FCoverProbe Near=FCoverProbe::At(Position);
 const float Bed=-Cove::Height(Position.X,Position.Y);
 const float Roots=Near.Kind==ELureCover::Wood?116.f:Near.Kind==ELureCover::Rock?88.f:56.f;
 const float HookDepth=FMath::Max(24.f,FMath::Min(Roots,Bed*.72f));
 const float Depth=float(-Position.Z);
 const bool WasWarned=Cover!=ELureCover::None;
 // Leave time to lift a sinking jig, including a cast directly over cover.
 if(Near.Gap>205.f || Depth<HookDepth*(LureType==0?.95f:.55f)){
  Cover=ELureCover::None;Contact=0;
  return ESnagEvent::None;
 }
 Cover=Near.Kind;
 if(Flick){
  Cover=ELureCover::None;Contact=0;ClearanceTime=1.25f;
  return ESnagEvent::Cleared;
 }
 Contact=Near.Gap<=0 && Depth>=HookDepth?Contact+Dt:0.f;
 if(Contact>=(LureType==1?.55f:.34f)){
  bStuck=true;Contact=Slack=PullTime=0;
  return ESnagEvent::Stuck;
 }
 return WasWarned?ESnagEvent::None:ESnagEvent::Warning;
}

FString FSnagState::Hint(bool Winding) const {
 if(!bStuck)return FString::Printf(TEXT("钩饵靠近%s · 按空格抽起越障"),FCoverProbe::Label(Cover));
 if(Winding)return FString::Printf(TEXT("挂底！松开右键 · 线况 %.0f%% · R 放弃"),100.f*Condition);
 if(Slack<ReleaseDelay)return TEXT("等鱼线松下来，再按空格解挂 · R 放弃");
 return TEXT("线已松 · 现在按空格解挂 · R 放弃");
}

void ALurePawn::RunSnagTest(){
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_SNAG_TEST %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Errors+=!Pass;
 };
 constexpr float Dt=1.f/60.f;
 const FVector Areas[]={{1500,-230,-180},{745,-1200,-120},{1452,2598,-160},{-5630,110,-160},{-4710,4670,-165}};
 const ELureCover Types[]={ELureCover::Wood,ELureCover::Reeds,ELureCover::Rock,ELureCover::Wood,ELureCover::Rock};
 for(int32 I=0;I<UE_ARRAY_COUNT(Areas);++I){
  FSnagState Deep,Shallow;
  const bool Warned=Deep.Step(Dt,Areas[I],4,true,-10,1)==ESnagEvent::Warning;
  for(int32 Frame=0;Frame<50;++Frame){
   Deep.Step(Dt,Areas[I],4,true,-10,1);
   Shallow.Step(Dt,FVector(Areas[I].X,Areas[I].Y,-8),2,true,-10,1);
  }
  Check(Warned && Deep.bStuck && Deep.Cover==Types[I] && !Shallow.bStuck,
        *FString::Printf(TEXT("cover at spot %d warns before deep contact and allows shallow passage"),I));
 }
 FSnagState Open;
 for(int32 Frame=0;Frame<120;++Frame)Open.Step(Dt,FVector(700,-1800,-105),4,true,-10,1);
 Check(Open.Cover==ELureCover::None && !Open.bStuck,TEXT("the open lane through the middle of the reed mesh stays clear"));
 auto CrossWood=[](int32 FPS){
  FSnagState State;
  float Warning=-1;
  for(int32 Frame=0;Frame<5*FPS;++Frame){
   const float Time=float(Frame)/FPS;
   const ESnagEvent Event=State.Step(1.f/FPS,FVector(2000-Time*180,-230,-170),4,true,-10,1);
   if(Event==ESnagEvent::Warning)Warning=Time;
   if(Event==ESnagEvent::Stuck && Warning>=0)return Time-Warning;
  }
  return -1.f;
 };
 const float Fast=CrossWood(60),Slow=CrossWood(20);
 Check(Fast>.7f && FMath::Abs(Fast-Slow)<.1f,TEXT("an approaching jig has an actionable warning at 20 and 60 FPS"));

 // Exercise the real retrieval, input, hit and reset paths without allowing
 // a fish to interrupt the deliberately placed deep casts.
 bMenuOpen=false;TravelTo(0);EquipLure(4);
 auto PlaceJig=[&](){
  ResetCast();SetPhase(EFishingPhase::Retrieving);
  LurePosition=Areas[0];Depth=float(-LurePosition.Z*.01);
 };
 auto RetrieveFrames=[&](int32 Count){
  for(int32 I=0;I<Count && Phase==EFishingPhase::Retrieving;++I){
   Clock+=Dt;PhaseTime+=Dt;UpdateLure(Dt);TickEncounter(Dt);
  }
 };
 PlaceJig();RetrieveFrames(6);
 const double Before=LurePosition.Z;
 Strike();ReelStart();RetrieveFrames(60);
 Check(!Snag.bStuck && LurePosition.Z>Before && Snag.Condition==1,TEXT("a pre-emptive twitch lifts the lure over the wood"));
 PlaceJig();RetrieveFrames(40);
 const FVector Pinned=LurePosition;
 ReelStart();Strike();RetrieveFrames(60);
 Check(Snag.bStuck && Pinned.Equals(LurePosition,.01) && Snag.Condition<1 && Snag.Condition>0,
       TEXT("reeling on a snag pins the lure and wears line even if the player twitches"));
 ReelStop();RetrieveFrames(32);Strike();RetrieveFrames(1);
 Check(Phase==EFishingPhase::Retrieving && !Snag.bStuck && LurePosition.Z>Pinned.Z && Tension==0,
       TEXT("a slack line and one twitch free the hook on the same cast"));
 const float Worn=Snag.Condition;
 if(!Fish.IsEmpty()){
  ActiveFish=Fish[0];SetPhase(EFishingPhase::Bite);Strike();
 }
 Check(Phase==EFishingPhase::Fighting && Fight.LineCondition==Worn && Worn<1,
       TEXT("line damage survives into the next fight on this cast"));
 PlaceJig();RetrieveFrames(40);ReleaseOrResetCast();
 Check(Phase==EFishingPhase::Ready && !Snag.bStuck && Snag.Condition==1,TEXT("abandoning a snag leaves the next cast usable"));
 PlaceJig();RetrieveFrames(40);ReelStart();RetrieveFrames(420);
 Check(Phase==EFishingPhase::Ready && Notice.Contains(TEXT("断线")),TEXT("persistent hard retrieval breaks the line"));

 const FCoverProbe Trunk{ELureCover::Wood,-12.f,FVector(0,55,0)};
 FFishingFight West,East;
 West.Start(2.4f,0,.9f,18);East=West;
 West.UpdateCover(Trunk,FVector(0,1,0));East.UpdateCover(Trunk,FVector(0,-1,0));
 Check(West.RequiredSide()==-1 && East.RequiredSide()==1,TEXT("a bass turns toward the same cover from opposite banks"));
 FFishingFight Wrong=West,Strong=West;
 Strong.Tackle.Resistance=1.3f;
 FFightInput Turn;Turn.Drag=.4f;Turn.RodSide=West.RequiredSide();
 FFightInput Push=Turn;Push.RodSide=-Turn.RodSide;
 for(int32 Frame=0;Frame<105;++Frame){
  West.Step(Dt,Turn);Wrong.Step(Dt,Push);Strong.Step(Dt,Push);
 }
 Check(West.CoverRisk>0 && West.LineCondition==1 && West.LineCondition>Strong.LineCondition &&
       Strong.LineCondition>Wrong.LineCondition && West.HookSecurity>Wrong.HookSecurity && West.LateralOffset<Wrong.LateralOffset,
       TEXT("counter-pressure turns a bass away from wood and abrasion resistance limits damage"));
 FFishingFight Starter;Starter.Start(2.f,0,.8f,22);Starter.Move=EFightMove::Recover;
 FFishingFight Upgraded=Starter;
 Upgraded.Tackle.Control=1.15f;Upgraded.Tackle.Retrieve=1.2f;
 FFightInput Reel;Reel.bReeling=true;
 for(int32 Frame=0;Frame<60;++Frame){Starter.Step(Dt,Reel);Upgraded.Step(Dt,Reel);}
 Check(Upgraded.Energy<Starter.Energy && Upgraded.Distance<Starter.Distance,TEXT("control and retrieval gear affect work and line recovery"));
 const float Weights[]={8.6f,1.1f,11.5f,2.7f};
 const EFightMove Signatures[]={EFightMove::Jump,EFightMove::HeadShake,EFightMove::Dive,EFightMove::Jump};
 for(int32 Species=0;Species<4;++Species){
  FFishingFight Trial;Trial.Start(Weights[Species],Species,.75f,24);
  int32 Bursts=0;bool Valid=true;
  for(int32 Frame=0;Frame<7200 && !Trial.bBroken && !Trial.bLost && !Trial.CanNet();++Frame){
   FFightInput Response;
   Response.Drag=Trial.IsSurging()?.4f:.55f;
   Response.bReeling=Trial.Move==EFightMove::Recover;
   Response.RodSide=Trial.Move==EFightMove::HeadShake?1.f:Trial.RequiredSide();
   Response.RodLift=Trial.Move==EFightMove::Dive?1.f:Trial.Move==EFightMove::Jump?-1.f:0.f;
   const bool Previous=Trial.bFinalBurst;
   Trial.Step(Dt,Response);
   Trial.Distance=FMath::Max(Trial.NetDistance-.1f,Trial.Distance);
   if(!Previous && Trial.bFinalBurst)++Bursts;
   if(Trial.bFinalBurst)Valid&=!Trial.CanNet() && Trial.Move==Signatures[Species];
  }
  Check(Valid && Bursts==1 && Trial.CanNet() && !Trial.bBroken && !Trial.bLost,
     *FString::Printf(TEXT("trophy species %d makes one signature burst before netting"),Species));
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_SNAG_TEST COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
