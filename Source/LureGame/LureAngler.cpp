#include "LureWorld.h"
#include "CoveTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"

namespace Angler {
enum EPart : int32 {
 Body,Head,LeftUpper,LeftFore,LeftThigh,LeftShin,LeftBoot,
 RightUpper,RightFore,RightThigh,RightShin,RightBoot,
 Grip,ReelHand,Handle,Spindle,Shaft,Count=Shaft+8
};
constexpr int32 ShaftCount=Count-Shaft;

// Intersect the two reach spheres, then choose the point on their circle
// nearest the preferred bend direction. Projecting the pole onto that plane
// keeps elbows and knees on the same side of the limb throughout the stroke.
FVector Joint(const FVector& Start,const FVector& End,const FVector& Pole,double Upper,double Lower){
 const FVector Delta=End-Start;
 const double Distance=FMath::Max(Delta.Size(),.001);
 const FVector Axis=Delta/Distance;
 const FVector Bend=(Pole-Axis*FVector::DotProduct(Axis,Pole)).GetSafeNormal();
 const double Along=(Upper*Upper-Lower*Lower+Distance*Distance)/(2.*Distance);
 const double Radius=FMath::Sqrt(FMath::Max(0.,Upper*Upper-Along*Along));
 return Start+Axis*Along+Bend*Radius;
}
}

bool ALurePawn::InitializeAngler(){
 if(!AnglerParts.IsEmpty())return AnglerParts.Num()==Angler::Count;
 static const TCHAR* const Names[]={
  TEXT("Body"),TEXT("Head"),
  TEXT("Upper"),TEXT("Fore"),TEXT("Thigh"),TEXT("Shin"),TEXT("Boot"),
  TEXT("Upper"),TEXT("Fore"),TEXT("Thigh"),TEXT("Shin"),TEXT("Boot"),
  TEXT("Grip"),TEXT("ReelHand"),TEXT("Handle"),TEXT("Crank"),TEXT("Shaft")
 };
 static_assert(UE_ARRAY_COUNT(Names)==Angler::Shaft+1);
 UStaticMesh* Meshes[UE_ARRAY_COUNT(Names)]={};
 for(int32 I=0;I<=Angler::Shaft;++I){
  const FString Package=FString::Printf(TEXT("/Game/Fishing/JourneyAngler/SM_Angler%s"),Names[I]);
  const FString Path=Package+TEXT(".SM_Angler")+Names[I];
  if(FPackageName::DoesPackageExist(Package))Meshes[I]=LoadObject<UStaticMesh>(nullptr,*Path);
  if(!Meshes[I]){
   UE_LOG(LogTemp,Warning,TEXT("JOURNEY_ANGLER missing %s"),*Path);
   return false;
  }
 }
 for(int32 I=0;I<Angler::Count;++I){
  auto* Piece=NewObject<UStaticMeshComponent>(this,FName(*FString::Printf(TEXT("AnglerPart_%02d"),I)));
  Piece->SetupAttachment(RootComponent);
  Piece->SetMobility(EComponentMobility::Movable);
  Piece->SetStaticMesh(Meshes[FMath::Min(I,int32(Angler::Shaft))]);
  Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Piece->SetCanEverAffectNavigation(false);
  Piece->SetVisibility(false);
  Piece->RegisterComponent();
  AnglerParts.Add(Piece);
 }
 AnglerLastPosition=GetActorLocation();
 UE_LOG(LogTemp,Display,TEXT("JOURNEY_ANGLER ready parts=%d"),AnglerParts.Num());
 return true;
}

void ALurePawn::UpdateAngler(float Dt,bool bVisible){
 if(AnglerParts.Num()!=Angler::Count)return;
 const FVector Ground=GetActorLocation();
 FVector Travel=Ground-AnglerLastPosition;
 AnglerLastPosition=Ground;Travel.Z=0;
 if(AnglerParts[0]->IsVisible()!=bVisible){
  for(auto* Piece:AnglerParts)Piece->SetVisibility(bVisible);
 }
 if(!bVisible || Travel.SizeSquared()>FMath::Square(90.)){
  // Jumping to another fishing spot must not be interpreted as a giant step.
  AnglerWalk=AnglerStep=AnglerCast=0;
  AnglerStride=Travel=FVector::ZeroVector;
 }
 if(!bVisible)return;
 const FRotator View=GetControlRotation().GetNormalized();
 const FQuat Facing=FRotator(0,View.Yaw,0).Quaternion();
 const float MetresMoved=Travel.Size2D()*.01f;
 const float Speed=Dt>0?MetresMoved/Dt:0.f;
 AnglerWalk=FMath::FInterpTo(AnglerWalk,FMath::Clamp(Speed/1.9f,0.f,1.f),Dt,12.f);
 AnglerStep=FMath::Fmod(AnglerStep+MetresMoved*(2.f*PI/1.42f),2.f*PI);
 AnglerStride=FMath::VInterpTo(AnglerStride,Facing.UnrotateVector(Travel.GetSafeNormal()),Dt,13.f);
 const float Step=FMath::Sin(AnglerStep)*AnglerWalk;
 const float Swing=FMath::Cos(AnglerStep)*AnglerWalk;
 const float Breath=FMath::Sin((bMenuOpen && !bStarted?ShowTime:Clock)*2.7f);
 const float Load=FMath::Clamp(RodLoad(),0.f,1.3f);
 const bool bPlayingFish=Phase==EFishingPhase::Fighting || Phase==EFishingPhase::Landing;
 const float Brace=bPlayingFish?Load:0.f;
 const float TargetCast=Phase==EFishingPhase::Charging?.20f+.8f*Charge:0.f;
 AnglerCast=FMath::FInterpTo(AnglerCast,TargetCast,Dt,Phase==EFishingPhase::Flying?15.f:7.f);
 const float Follow=Phase==EFishingPhase::Flying?
  FMath::Sin(PI*FMath::Clamp(PhaseTime/.46f,0.f,1.f))*FMath::Exp(-PhaseTime*2.2f):0.f;
 const float Twitch=Phase==EFishingPhase::Retrieving?
  FMath::Sin(PI*FMath::Clamp(TwitchAge()/.32f,0.f,1.f)):0.f;
 const float Side=RodSideInput;
 const float Lift=RodLiftInput;


 // Bind-space coordinates are in cm. Some FBX importers reflect Y while
 // converting handedness. The asymmetric crank provides an unambiguous test.
 const double YSign=AnglerParts[Angler::Spindle]->GetStaticMesh()->GetBoundingBox().GetCenter().Y<0?1.:-1.;
 auto Place=[&](int32 Index,const FVector& P,const FQuat& Q,FVector Scale=FVector::OneVector){
  Scale.Y*=YSign;
  AnglerParts[Index]->SetWorldTransform(FTransform(Facing*Q,Ground+Facing.RotateVector(P),Scale));
 };
 auto Limb=[&](int32 Index,const FVector& Start,const FVector& End,double BindLength){
  const FVector D=End-Start;
  // The two limbs share one pattern. Its +Y outseam, including the
  // trouser pocket, faces outward on the right and mirrors on the left.
  const bool bLeft=Index==Angler::LeftUpper || Index==Angler::LeftFore ||
                   Index==Angler::LeftThigh || Index==Angler::LeftShin;
  Place(Index,Start,FQuat::FindBetweenNormals(FVector::DownVector,D.GetSafeNormal()),
   FVector(1,bLeft?-1.:1.,D.Size()/BindLength));
 };
 const FVector Hips(-Brace*2.6f,2.f*Step,94.f-AnglerWalk*3.5f-1.55f*Swing*Swing-3.f*Brace);
 const FQuat Pose=FRotator(-2.f+Brace*5.f+AnglerCast*5.f-Follow*8.f-2.f*AnglerWalk+.48f*Breath,
  -3.f-4.8f*Swing+15.f*AnglerCast+Side*10.f-5.f*Follow,Step*2.2f+Side*3.f).Quaternion();
 Place(Angler::Body,Hips,Pose);
 const float Gaze=FMath::Clamp(float(View.Pitch),-32.f,24.f);
 Place(Angler::Head,Hips+Pose.RotateVector(FVector(3,0,56)),
  FRotator(Gaze*.58f+AnglerCast*4.f,Side*7.f+AnglerCast*4.f,-Step).Quaternion());

 for(int32 Index=0;Index<2;++Index){
  const int32 Start=Index==0?Angler::LeftThigh:Angler::RightThigh;
  const float S=Index==0?-1.f:1.f;
  const FVector Socket=Hips+FVector(0,9.6f*S,0);
  const float Air=FMath::Max(0.f,S*Swing);
  // Alternating stance and swing with a smaller lateral stride. Sample the
  // bank beneath both ends of each sole, including during backwards motion.
  FVector Foot(-4*S+23*S*Step*AnglerStride.X,16*S+10*S*Step*AnglerStride.Y,10);
  const FVector Sample=Ground+Facing.RotateVector(Foot);
  const FVector ShoeAxis=FRotator(0,View.Yaw+S*10.f,0).Vector();
  const FVector Toe=Sample+ShoeAxis*17,Heel=Sample-ShoeAxis*8;
  const float H0=Cove::Height(Heel.X,Heel.Y),H1=Cove::Height(Toe.X,Toe.Y);
  Foot.Z+=H0+(H1-H0)*.32f-Ground.Z+Air*10.f;
  const float Slope=FMath::RadiansToDegrees(FMath::Atan2(H1-H0,25.f));
  const FVector Knee=Angler::Joint(Socket,Foot,FVector(1,.16f*S,0),42,43);
  Limb(Start,Socket,Knee,42);Limb(Start+1,Knee,Foot,43);
  Place(Start+2,Foot,FRotator(Slope-10.f*Air,S*10.f,0).Quaternion());
 }

 // The rod grip and the crank spindle are the two independent hand targets.
 // The knob spins around the reel's transverse axis, not around the blank.
 const float Pitch=18.f+Gaze*.33f+AnglerCast*68.f-Follow*27.f+Twitch*13.f+
  (bPlayingFish?21.f:0.f)+Lift*18.f+PumpLift()*12.f-Load*8.f+1.6f*Step+Breath*.48f;
 const FQuat RodFrame=FRotator(Pitch,3.f+Side*23.f+AnglerCast*16.f+
   TwitchSign*Twitch*5.f,8.f*Side).Quaternion();
 const FQuat ReelFrame=RodFrame*FRotator(CrankAngle,0,0).Quaternion();
 const FVector Axle=RodFrame.RotateVector(FVector(-1,0,-7.5));
 const FVector Knob=Axle+ReelFrame.RotateVector(FVector(5.42,-9.5,0));
 FVector Grasp=Hips+FVector(43-17*AnglerCast+6*Follow-3*Brace,
  12+6*AnglerCast+8*Side+Step,26+29*AnglerCast+3*Follow+4*Twitch+5*Brace+
  6*Lift+Breath*.55f);
 FVector Shoulders[2],WristOffsets[2];
 for(int32 Index=0;Index<2;++Index){
  const float S=Index==0?-1.f:1.f;
  Shoulders[Index]=Hips+Pose.RotateVector(FVector(2,20.4f*S,46));
  WristOffsets[Index]=(Index==0?Knob:FVector::ZeroVector)+RodFrame.RotateVector(FVector(-6,3.7f*S,-2));
  // If the handle would exceed reach, bring the entire rod towards the
  // near shoulder. Keeping one rigid frame preserves both hand contacts.
  const FVector Reach=Grasp+WristOffsets[Index]-Shoulders[Index];
  Grasp+=Reach.GetClampedToMaxSize(56.5)-Reach;
 }
 for(int32 Index=0;Index<2;++Index){
  const int32 Start=Index==0?Angler::LeftUpper:Angler::RightUpper;
  const float S=Index==0?-1.f:1.f;
  const FVector Wrist=Grasp+WristOffsets[Index];
  const FVector Elbow=Angler::Joint(Shoulders[Index],Wrist,FVector(-.18,.71*S,-1),31,26);
  Limb(Start,Shoulders[Index],Elbow,31);Limb(Start+1,Elbow,Wrist,26);
 }
 Place(Angler::Handle,Grasp,RodFrame);
 Place(Angler::Grip,Grasp,RodFrame);
 Place(Angler::Spindle,Grasp+Axle,ReelFrame);
 Place(Angler::ReelHand,Grasp+Knob,RodFrame);

 // Integrate the bend along equal-length segments. Under load the blank
 // changes curvature without stretching, and the line starts at the last eye.
 const FVector Pull=Facing.UnrotateVector((LurePosition-Ground).GetSafeNormal2D());
 FVector Point=Grasp+RodFrame.RotateVector(FVector(19,0,0));
 for(int32 Section=0;Section<Angler::ShaftCount;++Section){
  const float U=(Section+.5f)/Angler::ShaftCount;
  const float Flex=Load*U*U;
  const FVector Tangent=FVector(1,bPlayingFish?Pull.Y*Flex*.86:0.,-Flex*1.08).GetSafeNormal();
  const FQuat Axis=RodFrame*FQuat::FindBetweenNormals(FVector::ForwardVector,Tangent);
  const float Radius=1.f-Section*.076f;
  Place(Angler::Shaft+Section,Point,Axis,FVector(1,Radius,Radius));
  Point+=Axis.RotateVector(FVector(25,0,0));
  if(Section==Angler::ShaftCount-1){
   const FVector Eye=Point+Axis.RotateVector(FVector(0,0,-2.24f*Radius));
   AnglerTip=Ground+Facing.RotateVector(Eye);
  }
 }
}
