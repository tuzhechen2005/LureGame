#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "CoveTerrain.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace ShoreWater {
constexpr int32 DropCount=18;
struct FDrop {
 FVector Velocity;
 float Delay,Radius;
 float FlightTime() const {return 2.f*float(Velocity.Z)/980.f;}
};
// Stable low-discrepancy distribution. Unlike spawning particles in a tick,
// the same splash has the same trajectory at any frame rate or after pause.
FDrop Drop(int32 Index,float Strength,float Heading){
 const float Angle=Heading+Index*2.399963f;
 const float Peak=(12.f+51.f*FMath::Frac(.77f+Index*.4142f))*Strength;
 const float Speed=(63.f+138.f*FMath::Frac(.52f+Index*.731f))*FMath::Sqrt(Strength);
 return {FVector(FMath::Cos(Angle)*Speed,FMath::Sin(Angle)*Speed,FMath::Sqrt(1960.f*Peak)),
         .014f*(Index%5),(1.18f+1.58f*FMath::Frac(.62f+Index*.36f))*Strength};
}
}

bool ALurePawn::HasFishingAssist() const {return SaveData && SaveData->bFishingAssist;}

void ALurePawn::InitializeShorePresentation(){
 // Allocate the small shoal during setup, before the first surface strike.
 UpdateBaitfish();
 auto Make=[&](const TCHAR* Name,const TCHAR* Path){
  auto* M=NewObject<UStaticMeshComponent>(this,Name);M->SetupAttachment(RootComponent);
  M->SetAbsolute(true,true,true);
  M->SetGenerateOverlapEvents(false);
  M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Path));M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  M->SetVisibility(false);M->RegisterComponent();return M;
 };
 CatchNet=Make(TEXT("LandingNet"),TEXT("/Game/Fishing/Shore/SM_LandingNet.SM_LandingNet"));
 // A close, shadowless fill at the net rim keeps nocturnal catches readable.
 // Its small radius leaves the background dark, even in photo mode.
 auto* Lamp=NewObject<UPointLightComponent>(this,TEXT("NetLamp"));
 Lamp->SetupAttachment(CatchNet);
 Lamp->SetRelativeLocation(FVector(-13,8,43));
 Lamp->SetIntensityUnits(ELightUnits::Candelas);
 Lamp->SetIntensity(0.f);Lamp->SetLightColor(FLinearColor(1.f,.88f,.70f));
 Lamp->SetSpecularScale(.38f);Lamp->SetSourceRadius(8.f);Lamp->SetAttenuationRadius(205.f);
 Lamp->SetCastShadows(false);Lamp->SetVolumetricScatteringIntensity(0.f);
 Lamp->SetVisibility(false);Lamp->RegisterComponent();
 auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Shore/M_SurfaceWake.M_SurfaceWake"));
 for(int32 Index=0;Index<5;++Index){
  auto* Cue=Make(*FString::Printf(TEXT("SurfaceCue%d"),Index),TEXT("/Game/LureArt/SM_Guide.SM_Guide"));
  Cue->SetCastShadow(false);if(Material)Cue->SetMaterial(0,Material);SurfaceCues.Add(Cue);
 }
 // Preallocate the spray as children of the first ring, independent of its
 // nonuniform scale. No allocations, particle actors or asset loads per burst.
 UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 for(int32 I=0;I<ShoreWater::DropCount;++I){
  auto* Drop=NewObject<UStaticMeshComponent>(this);
  Drop->SetupAttachment(SurfaceCues[0]);
  Drop->SetAbsolute(true,true,true);
  Drop->SetStaticMesh(Sphere);
  Drop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Drop->SetGenerateOverlapEvents(false);
  Drop->SetCastShadow(false);
  Drop->SetVisibility(false);
  if(Material)Drop->SetMaterial(0,Material);
  Drop->RegisterComponent();
 }
 // The last ring owns a separate, independently scaled sheet of broken water.
 auto* Crown=NewObject<UStaticMeshComponent>(this,TEXT("StrikeCrown"));
 Crown->SetupAttachment(SurfaceCues.Last());Crown->SetAbsolute(true,true,true);
 Crown->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fishing/JourneyFish/SM_StrikeCrown.SM_StrikeCrown")));
 Crown->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Crown->SetGenerateOverlapEvents(false);Crown->SetCastShadow(false);
 Crown->SetVisibility(false);Crown->RegisterComponent();
}

float ALurePawn::RodLoad() const{
 if(Phase==EFishingPhase::Retrieving && Snag.bStuck)return Tension;
 if(Phase==EFishingPhase::Bite){
  const float Progress=BiteProgress();
  const float First=FMath::Exp(-FMath::Square((Progress-.17f)/.075f));
  const float Second=FMath::Exp(-FMath::Square((Progress-.44f)/.11f));
  return .12f+First*.65f+Second*.90f;
 }
 if(Phase==EFishingPhase::Fighting)return Tension+(Fight.Move==EFightMove::HeadShake?.07f*FMath::Sin(Clock*19.f):0.f);
 if(Phase==EFishingPhase::Retrieving)return (Reeling?.045f:.015f)+FMath::Max(0.f,1.f-(Clock-LastTwitch)*4.f)*.13f;
 return Phase==EFishingPhase::Landing?.24f:0.f;
}

FVector ALurePawn::RodBend() const{
 FVector Bend=-Camera->GetUpVector()*RodLoad()*42.f;
 if(Phase==EFishingPhase::Fighting){
  const FVector Pull=(LurePosition-GetActorLocation()).GetSafeNormal2D();
  const float Side=FVector::DotProduct(Pull,Camera->GetRightVector());
  Bend+=Camera->GetRightVector()*Side*FMath::Clamp(Tension,0.f,1.2f)*65.f;
 }
 return Bend;
}

void ALurePawn::SurfaceCue(FVector Position,float Strength){
 const bool Audible=Clock-CueTime>3.f || Strength>=.9f;
 CuePosition=Position;CuePosition.Z=.8f;CueTime=Clock;CueStrength=FMath::Clamp(Strength,.25f,1.f);
 if(CueStrength>=.75f){PlayTrailCue(ETrailCue::Surface,CueStrength);return;}
 // Volume tracks distance. These are small water sounds, separate from the
 // dry, close mechanical drag loop that signals load at the player's reel.
 const float Distance=FVector::Dist2D(GetActorLocation(),Position);
 if(auto* Sound=Audible?LoadObject<USoundBase>(nullptr,TEXT("/Game/Audio/Splash.Splash")):nullptr)
  UGameplayStatics::PlaySoundAtLocation(this,Sound,Position,Volume*.30f*CueStrength*FMath::Clamp(1.f-Distance/5500.f,.08f,1.f),1.25f);
}

void ALurePawn::UpdateShoreCues(float Dt){
 if(bMenuOpen)return;
 UpdateFeeding();
 if(Phase==EFishingPhase::Fighting && ActiveFish && LurePosition.Z>-45.f && LurePosition.Z<=0 && Clock-CueTime>.7f)
  SurfaceCue(LurePosition,Fight.Move==EFightMove::Recover?.3f:.85f);
 if(SurfaceCues.IsEmpty())return;
 const bool Splash=SplashTime>CueTime;
 const float Timestamp=Splash?SplashTime:CueTime;
 const float Elapsed=Clock-Timestamp;
 const float Power=Splash?(ActiveFish?1.f:.70f):CueStrength;
 const float Heading=FMath::Fmod(Timestamp,2.f)*PI;
 FVector Origin=Splash?SplashPosition:CuePosition;
 Origin.Z=.5f;
 const auto& Droplets=SurfaceCues[0]->GetAttachChildren();
 const auto& Sheets=SurfaceCues.Last()->GetAttachChildren();
 const bool Breaking=ActiveFish && LurePosition.Z>-62.f && Power>.74f &&
  (Phase==EFishingPhase::Bite || Phase==EFishingPhase::Fighting);
 if(!Sheets.IsEmpty()){
  auto* Crown=Sheets[0].Get();
  const float Size=Breaking?FMath::Clamp(ActiveFish->LengthCm()/78.f,.62f,1.42f)*Power:1.f;
  const float T=Elapsed/(.54f*FMath::Sqrt(Size));
  const bool Rising=Breaking && !bObserve && T>0.f && T<1.f;
  if(Crown->IsVisible()!=Rising)Crown->SetVisibility(Rising);
  if(Rising){
   // Radial expansion continues while gravity draws the upper rim back down.
   const float Span=(.22f+1.49f*T)*Size;
   const float Lift=4.f*T*(1.f-T)*Size;
   Crown->SetWorldTransform(FTransform(FRotator(0,FMath::RadiansToDegrees(Heading),0),
    Origin-FVector(0,0,5.f*T*T*T),FVector(Span,Span,Lift)));
  }
 }
 // At a surface take the fish rolls around its mouth. SetHooked restores
 // the neutral pose every frame, so neither roll nor displacement accumulates.
 if(ActiveFish && Phase==EFishingPhase::Bite && LurePosition.Z>-14.f &&
    ActiveFish->Behavior==EFishBehavior::Hooked && PhaseTime<.43f){
  const float Roll=FMath::Sin(PI*PhaseTime/.43f);
  FRotator Pose=ActiveFish->GetActorRotation();
  const float Nose=FVector::Distance(ActiveFish->GetActorLocation(),LurePosition);
  Pose.Pitch=-27.f*Roll;Pose.Roll+=43.f*Roll;
  ActiveFish->SetActorLocationAndRotation(LurePosition-Pose.Vector()*Nose,Pose);
 }
 if(bObserve||Elapsed<0||Elapsed>1.7f){
  for(auto* Ring:SurfaceCues)if(Ring->IsVisible())Ring->SetVisibility(false);
  for(const auto& Child:Droplets)if(Child->IsVisible())Child->SetVisibility(false);
  return;
 }
 for(int32 I=0;I<Droplets.Num();++I){
  auto* Particle=Droplets[I].Get();
  const auto D=ShoreWater::Drop(I,Power,Heading);
  const float T=Elapsed-D.Delay;
  const bool Visible=I<ShoreWater::DropCount*Power && T>=0.f && T<D.FlightTime();
  if(Particle->IsVisible()!=Visible)Particle->SetVisibility(Visible);
  if(!Visible)continue;
  const FVector P=Origin+D.Velocity*T-FVector(0,0,490.f*T*T);
  const FVector V=D.Velocity-FVector(0,0,980.f*T);
  const float R=D.Radius*(1.f-.38f*T/D.FlightTime())/50.f;
  const float Stretch=1.f+FMath::Abs(float(V.Z))*.005f;
  Particle->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(V).ToQuat(),P,FVector(R,R,R*Stretch)));
 }
 for(int32 Index=0;Index<SurfaceCues.Num();++Index){
  // Two outward wave fronts. Smaller rings begin where the biggest drops
  // actually land, never directly beneath a fish still in the air.
  const bool Secondary=Index>=2;
  const auto D=ShoreWater::Drop(FMath::Max(0,Index-2),Power,Heading);
  const float Age=Elapsed-(Secondary?D.Delay+D.FlightTime():Index*.19f);
  const float Life=Secondary?.61f:1.42f;
  const bool Visible=Age>=0.f && Age<Life && (!Secondary||Index-2<ShoreWater::DropCount*Power);
  auto* Cue=SurfaceCues[Index];if(Cue->IsVisible()!=Visible)Cue->SetVisibility(Visible);
  if(!Visible)continue;
  const float Fade=FMath::SmoothStep(.15f,1.f,Age/Life);
  const float Radius=(Secondary?2.f+Age*24.f:5.f+Age*(79.f-19.f*Age))*Power*(Breaking?1.76f:1.f);
  FVector Centre=Secondary?Origin+D.Velocity*D.FlightTime():Origin;
  Centre.Z=.58f+.04f*Index-.90f*Fade;
  // SM_Guide's torus is in local YZ. Sink the crests through the surface
  // while they expand instead of collapsing a horizontal diameter.
  const FVector Scale((Secondary?.8f:2.2f)*(1.f-Fade)+.08f,Radius,Radius*.95f);
  Cue->SetWorldTransform(FTransform(FRotator(90,Heading*180.f/PI,0),Centre,Scale));
 }
}

void ALurePawn::StartCatchPresentation(){
 if(!ActiveFish)return;
 PhotoAngle=0;bPhotoQueued=false;
 CatchWaterPosition=LurePosition;CatchWaterPosition.Z=-8;
 SurfaceCue(CatchWaterPosition,.68f);
 // Lift the basket into a clear three-quarter view. Its front lip must
 // stay below the line of sight even when the player netted mid-turn.
 const FRotator View(-9,GetControlRotation().Yaw,0);
 if(AController* PC=GetController())PC->SetControlRotation(View);
 const FRotationMatrix Basis(View);
 const float Length=ActiveFish->LengthCm();
 const float Scale=FMath::Clamp(Length/58.f,.85f,2.4f);
 const float Reach=92.f*Scale;
 const FVector Location=GetActorLocation()+FVector(0,0,170)+Basis.GetUnitAxis(EAxis::X)*Reach+
  Basis.GetUnitAxis(EAxis::Y)*Reach*.28f+Basis.GetUnitAxis(EAxis::Z)*4.f;
 CatchDisplayTransform=FTransform(FRotator(0,View.Yaw+90.f,38.f),Location,FVector(Scale));
 UpdateCatchPresentation(0);
}

void ALurePawn::ReleaseOrResetCast(){
 if(bMenuOpen || Phase==EFishingPhase::Releasing)return;
 if(Phase!=EFishingPhase::Landed || !ActiveFish){ResetCast();return;}
 if(bPhotoQueued){bPhotoQueued=false;PhotoLife=0;}
 if(bObserve)ToggleObserve();
 SetPhase(EFishingPhase::Releasing);Reeling=false;EventLife=0;
}

void ALurePawn::UpdateCatchPresentation(float Dt){
 const bool Presented=ActiveFish && (Phase==EFishingPhase::Landed || Phase==EFishingPhase::Releasing);
 if(CatchNet && CatchNet->IsVisible()!=(Presented && !bMenuOpen))CatchNet->SetVisibility(Presented && !bMenuOpen);
 if(!Presented)return;
 const bool Releasing=Phase==EFishingPhase::Releasing;
 const float T=FMath::SmoothStep(0.f,1.f,FMath::Clamp(PhaseTime/(Releasing?1.65f:1.45f),0.f,1.f));
 FTransform Transform=CatchDisplayTransform;
 const FVector Water=CatchWaterPosition+FVector(0,0,12);
 const float Lift=Releasing?1.f-T:T;
 Transform.SetLocation(FMath::Lerp(Water,CatchDisplayTransform.GetLocation(),Lift));
 FRotator Tilt=CatchDisplayTransform.Rotator();Tilt.Roll*=Lift;
 // Both the net and the supported fish rotate around one pivot. The
 // inspection camera keeps its original axis so the angle stays visible.
 Tilt.Yaw+=PhotoAngle*Lift;
 Transform.SetRotation(Tilt.Quaternion());
 if(CatchNet){
  FTransform NetTransform=Transform;
  // FBX's converted handle extends along -Y; point it back to the angler.
  NetTransform.SetRotation(Transform.GetRotation()*FRotator(0,180,0).Quaternion());
  CatchNet->SetWorldTransform(NetTransform);
  for(const auto& Child:CatchNet->GetAttachChildren()){
   auto* Lamp=Cast<UPointLightComponent>(Child.Get());
   if(!Lamp)continue;
   const bool Lit=TimeOfDay==3 && Lift>.1f && !bMenuOpen;
   if(Lit){
    const float Scale=float(NetTransform.GetScale3D().X);
    Lamp->SetIntensity(.135f*Scale*Scale*FMath::SmoothStep(.1f,.90f,Lift));
   }
   if(Lamp->IsVisible()!=Lit)Lamp->SetVisibility(Lit);
  }
 }
 // The fish lies on its side inside the rubber basket, with its lowest body
 // surface touching the cupped mesh. Camera inspection never moves the prop.
 ActiveFish->Behavior=EFishBehavior::Hooked;
 const FVector FishCentre=Transform.TransformPosition(ActiveFish->Species==1?FVector(0,0,-9.f):FVector(4.f,0,-8.1f));
 const FQuat FishRotation=Transform.GetRotation()*FRotator(0,0,-77.f+FMath::Sin(Clock*1.7f)*1.2f).Quaternion();
 ActiveFish->SetActorLocationAndRotation(FishCentre,FishRotation);
 ActiveFish->PoseCatch(Clock,Lift);
 if(Releasing && PhaseTime>=1.65f){
  PhotoAngle=0;
  const FVector At=CatchWaterPosition;SurfaceCue(At,.9f);ResetCast();
  Notice=TEXT("鱼已放流。换个落点，继续观察水面。");
 }
}

void ALurePawn::RunShoreTest(){
 int32 Errors=0;
 auto Check=[&](bool Good,const TCHAR* Label){UE_LOG(LogTemp,Display,TEXT("LURE_SHORE_TEST %s: %s"),Good?TEXT("PASS"):TEXT("FAIL"),Label);if(!Good)++Errors;};
 Check(CatchNet && CatchNet->GetStaticMesh(),TEXT("authored landing net is available at runtime"));
 Check(!HasFishingAssist(),TEXT("default shore mode does not expose fish state"));
 SetPhase(EFishingPhase::Retrieving);ToggleObserve();Check(!bObserve,TEXT("underwater camera is opt-in"));
 SaveData->bFishingAssist=true;ToggleObserve();Check(bObserve,TEXT("optional assist permits inspection"));
 ToggleObserve();SaveData->bFishingAssist=false;
 SetPhase(EFishingPhase::Bite);BiteWindow=1;PhaseTime=.17f;const float Tug=RodLoad();PhaseTime=.8f;
 Check(Tug>RodLoad()+.4f,TEXT("bite is readable as an actual rod-tip tug"));
 SurfaceCue(FVector(1500,0,-65),.7f);Clock+=.3f;UpdateShoreCues(.3f);
 Check(SurfaceCues.Num()==5 && SurfaceCues[0]->IsVisible() && SurfaceCues[0]->GetComponentLocation().Z>0,TEXT("surface cue renders at the water plane"));
 const auto& Spray=SurfaceCues[0]->GetAttachChildren();
 Check(Spray.Num()==ShoreWater::DropCount&&Spray[0]->IsVisible()&&Spray[0]->GetComponentLocation().Z>2.f,TEXT("spray rises clear of the surface on a ballistic arc"));
 Clock+=.25f;UpdateShoreCues(.25f);
 Check(!Spray[0]->IsVisible()&&SurfaceCues[2]->IsVisible()&&FVector::Dist2D(SurfaceCues[2]->GetComponentLocation(),CuePosition)>5.f,TEXT("droplet landing produces a displaced ripple"));
 Clock+=1.3f;UpdateShoreCues(1.3f);
 Check(!SurfaceCues[0]->IsVisible()&&!SurfaceCues[2]->IsVisible(),TEXT("water effects retire after the wave train"));
 Check(Fish.Num()>=18,TEXT("shore session uses live habitat population"));
 ActiveFish=Fish.Num()>1?Fish[1]:nullptr;
 if(ActiveFish){
  Check(ActiveFish->Species==1 && ActiveFish->Body->GetStaticMesh() && ActiveFish->Body->GetStaticMesh()->GetName()==TEXT("SM_PerchNaturalBody"),TEXT("textured perch asset is available at runtime"));
  LurePosition=FVector(600,0,-12);SetPhase(EFishingPhase::Landed);StartCatchPresentation();PhaseTime=2;UpdateCatchPresentation(0);
  Check(CatchNet->IsVisible() && ActiveFish->GetActorLocation().Z<CatchNet->GetComponentLocation().Z,TEXT("landed fish rests inside the net, below its rim"));
  const FVector Before=ActiveFish->GetActorLocation();ToggleObserve();UpdateCatchPresentation(0);
  Check(bObserve && Before.Equals(ActiveFish->GetActorLocation(),.01),TEXT("inspection camera cannot move the supported catch"));
  const int32 BeforeCatches=Catches;auto* Released=ActiveFish;
  ReleaseOrResetCast();Check(Phase==EFishingPhase::Releasing && !bObserve,TEXT("release returns to first person and begins lowering the net"));
  PhaseTime=1.7f;UpdateCatchPresentation(0);
  Check(Phase==EFishingPhase::Ready && !ActiveFish && Released->Cooldown>=55 && Released->GetActorLocation().Z<0,TEXT("release returns fish underwater with recovery time"));
  Check(Catches==BeforeCatches && !CatchNet->IsVisible(),TEXT("release neither repeats catch rewards nor leaves floating props"));
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_SHORE_TEST COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
