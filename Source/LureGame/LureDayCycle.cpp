#include "LureWorld.h"
#include "LureSave.h"
#include "CoveEnvironment.h"
#include "PondLegends.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace FishingDay {
constexpr float Duration=180.f,Fade=20.f,Steady=Duration-Fade;
// Each row is an afternoon, dusk and night following the daily dawn mist.
// The original opening day doubles as the schedule for saves without an index.
constexpr int32 Sunny=0,Overcast=1,Mist=2,Drizzle=3;
constexpr int32 Outlook[][3]={
 {Sunny,Overcast,Drizzle}, {Overcast,Drizzle,Sunny}, {Sunny,Sunny,Mist},
 {Drizzle,Overcast,Sunny}, {Overcast,Sunny,Sunny},    {Drizzle,Drizzle,Overcast},
 {Sunny,Overcast,Mist},    {Overcast,Overcast,Drizzle}, {Drizzle,Sunny,Overcast},
 {Sunny,Drizzle,Mist},     {Drizzle,Drizzle,Sunny},  {Overcast,Sunny,Overcast}
};
constexpr int32 PatternDays=UE_ARRAY_COUNT(Outlook);
// Wrap on a complete pattern, even after an unusually long session or an invalid save.
constexpr int32 CalendarDays=PatternDays*10000;
constexpr const TCHAR* HourNames[]={TEXT("清晨"),TEXT("午后"),TEXT("黄昏"),TEXT("夜晚")};
constexpr const TCHAR* SkyNames[]={TEXT("晴朗"),TEXT("阴天"),TEXT("薄雾"),TEXT("小雨")};

int32 DayIndex(const ULureSave* Save){
 return Save?FMath::Clamp(Save->FishingDayIndex,0,CalendarDays-1):0;
}
int32 ScheduledSky(int32 Day,int32 Hour){
 return Hour==0?Mist:Outlook[Day%PatternDays][Hour-1];
}
struct FPeriod {
 int32 Day,Hour,Sky;
 FPeriod Next(int32 Steps=1) const {
  // A manual override spends the first transition returning to this hour's forecast.
  const int32 Slot=Hour+Steps-(Sky!=ScheduledSky(Day,Hour)?1:0);
  const int32 NewDay=(Day+Slot/4)%CalendarDays;
  return {NewDay,Slot%4,ScheduledSky(NewDay,Slot%4)};
 }
};
float Elapsed(float Value){
 return FMath::IsFinite(Value)?FMath::Clamp(Value,0.f,Duration-.001f):0.f;
}
float Blend(const ULureSave* Save){
 return Save && Save->bNaturalCycle?FMath::SmoothStep(Steady,Duration,Elapsed(Save->CycleSeconds)):0.f;
}
int32 Remaining(const ULureSave* Save){
 return FMath::CeilToInt(Duration-Elapsed(Save->CycleSeconds));
}

// Manual settings and the endpoints of the fade use exactly the same presets.
struct FLight {
 float Pitch,Yaw,Lux,Radius,Waves,Roughness,Fog,Rain,Clear,Night;
 FLinearColor Sun,Horizon,Cloud;
 explicit FLight(FPeriod At){
  constexpr float Pitches[]={-35.f,-58.f,-14.f,-25.f};
  constexpr float Brightness[]={30000.f,55000.f,12000.f,.12f};
  constexpr float WaveStrength[]={.8f,1.25f,.35f,1.9f};
  constexpr float WaterRoughness[]={.13f,.16f,.105f,.21f};
  constexpr float Density[]={.026f,.036f,.085f,.047f};
  const FLinearColor Colors[]={{1,.94f,.84f},{1,.98f,.95f},{1,.5f,.23f},{.38f,.52f,1}};
  const int32 H=At.Hour,W=At.Sky;
  Pitch=Pitches[H];Yaw=H==2?30.f:-95.f;
  Lux=Brightness[H]*(W==0?1.f:.4f);Radius=W==0?1.65f:5.5f;
  Waves=WaveStrength[W];Roughness=WaterRoughness[W];Fog=Density[W];
  Rain=W==3?1.f:0.f;Clear=W==0?1.f:0.f;Night=H==3?1.f:0.f;
  Sun=Colors[H];
  Horizon=H==3?FLinearColor(.012f,.02f,.04f):H==2?FLinearColor(.55f,.23f,.11f):FLinearColor(.48f,.6f,.62f);
  Cloud=H==3?FLinearColor(.015f,.024f,.04f):W==0?FLinearColor(.8f,.82f,.8f):FLinearColor(.21f,.25f,.27f);
 }
};
}

FString ALurePawn::CycleForecast() const {
 using namespace FishingDay;
 if(!SaveData || !SaveData->bNaturalCycle)return TEXT("开启后每段 3 分钟，手动选天气或时段可关闭");
 const FPeriod At={DayIndex(SaveData),TimeOfDay,Weather};
 const FPeriod Next=At.Next(),Later=Next.Next();
 const int32 Seconds=Remaining(SaveData);
 return FString::Printf(TEXT("第%d天  %02d:%02d 后 %s · %s   随后%s · %s"),At.Day+1,Seconds/60,Seconds%60,
  HourNames[Next.Hour],SkyNames[Next.Sky],HourNames[Later.Hour],SkyNames[Later.Sky]);
}

FString ALurePawn::NextPeriodHint() const {
 using namespace FishingDay;
 if(!SaveData || !SaveData->bNaturalCycle)return {};
 const FPeriod Next=FPeriod{DayIndex(SaveData),TimeOfDay,Weather}.Next();
 const int32 Seconds=Remaining(SaveData);
 return FString::Printf(TEXT("%d:%02d 后 %s%s"),Seconds/60,Seconds%60,HourNames[Next.Hour],SkyNames[Next.Sky]);
}

void ALurePawn::ToggleDayCycle(){
 if(!SaveData)return;
 SaveData->bNaturalCycle=!SaveData->bNaturalCycle;
 // A manual morning in sunshine needs a weather transition first, not
 // a twelve-minute wait for the next opportunity at the mist pond.
 const int32 Target=FishingDay::ScheduledSky(FishingDay::DayIndex(SaveData),TimeOfDay);
 SaveData->CycleSeconds=SaveData->bNaturalCycle && Weather!=Target?FishingDay::Steady:0.f;
 if(!bObserve || Phase==EFishingPhase::Landed)ApplyEnvironment();
 SaveSession();
}

void ALurePawn::ApplyEnvironment(){
 if(SaveData){
  SaveData->FishingDayIndex=FishingDay::DayIndex(SaveData);
  SaveData->CycleSeconds=SaveData->bNaturalCycle?FishingDay::Elapsed(SaveData->CycleSeconds):0.f;
 }
 RenderDayCycle(true);
}

void ALurePawn::UpdateDayCycle(float Dt){
 using namespace FishingDay;
 if(!SaveData || !SaveData->bNaturalCycle || bMenuOpen || bCleanView || bObserve || FreeLook() ||
    Phase==EFishingPhase::Bite || Phase==EFishingPhase::Fighting || Phase==EFishingPhase::Landing ||
    Phase==EFishingPhase::Landed || Phase==EFishingPhase::Releasing || !(Dt>0.f) || !FMath::IsFinite(Dt))return;
 float& Seconds=SaveData->CycleSeconds;
 Seconds+=Dt;
 if(Seconds>=Duration){
  // Limit the conversion to int32, carrying whole days and fractional seconds through a long tick.
  constexpr int32 Slots=CalendarDays*4;
  const double Wrapped=FMath::Fmod(double(Seconds),double(Slots)*Duration);
  const int32 Steps=FMath::FloorToInt32(Wrapped/Duration);
  Seconds=float(Wrapped-double(Steps)*Duration);
  const FPeriod At=FPeriod{DayIndex(SaveData),TimeOfDay,Weather}.Next(Steps?Steps:Slots);
  SaveData->FishingDayIndex=At.Day;
  TimeOfDay=SaveData->TimeOfDay=At.Hour;
  Weather=SaveData->Weather=At.Sky;
  RenderDayCycle(true);
  SaveSession();
 }else if(Seconds>=Steady){
  // Sample the twenty-second transition at 20 Hz. Sky captures happen
  // only when the target is settled, never on the interpolation path.
  CycleRenderAge+=Dt;
  if(CycleRenderAge>=.05f)RenderDayCycle(false);
 }
}

// Bind shared scenery before the first sky capture, regardless of pawn
// and map actor BeginPlay order. The empty level keeps its fallback sky.
static void PrepareFieldSky(UWorld* World){
 for(TActorIterator<AStaticMeshActor> It(World);It;++It)if(It->Tags.Contains(TEXT("SkyDome")))return;
 auto* Sky=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Field/M_FieldSky.M_FieldSky"));
 auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 if(!Sky || !Sphere)return;
 auto* Dome=World->SpawnActor<AStaticMeshActor>();
 if(!Dome)return;
 Dome->Tags.Add(TEXT("SkyDome"));
 Dome->Tags.Add(TEXT("FieldSky"));
 auto* Mesh=Dome->GetStaticMeshComponent();
 Mesh->SetMobility(EComponentMobility::Movable);
 Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Mesh->SetGenerateOverlapEvents(false);
 Mesh->SetCastShadow(false);
 Mesh->SetAffectDistanceFieldLighting(false);
 Mesh->SetVisibleInRayTracing(false);
 Mesh->SetReceivesDecals(false);
 Mesh->SetStaticMesh(Sphere);
 Dome->SetActorScale3D(FVector(2300));
 Mesh->CreateDynamicMaterialInstance(0,Sky);
 UE_LOG(LogTemp,Display,TEXT("FIELD_SKY dome=%s"),*GetNameSafe(Sky));
}

void ALurePawn::RenderDayCycle(bool Recapture){
 CycleRenderAge=0;
 const FishingDay::FPeriod At={FishingDay::DayIndex(SaveData),TimeOfDay,Weather};
 const FishingDay::FLight A(At),B(At.Next());
 const float Fade=FishingDay::Blend(SaveData);
 auto Mix=[Fade](float From,float To){return FMath::Lerp(From,To,Fade);};
 auto Color=[Fade](FLinearColor From,FLinearColor To){return From+(To-From)*Fade;};
 const float Night=Mix(A.Night,B.Night);
 RainStrength=Mix(A.Rain,B.Rain);
 const FRotator Direction(Mix(A.Pitch,B.Pitch),Mix(A.Yaw,B.Yaw),0);
 const FLinearColor LightColor=Color(A.Sun,B.Sun);
 // Interpolate exposure in log space so dusk does not fall from daylight
 // to moonlight in a handful of frames at the end of the transition.
 const float Intensity=Fade>0?FMath::Exp(Mix(FMath::Loge(A.Lux),FMath::Loge(B.Lux))):A.Lux;
 for(TActorIterator<ACoveEnvironment> I(GetWorld());I;++I){
  auto* Material=Cast<UMaterialInstanceDynamic>(I->Water->GetMaterial(0));
  if(!Material){
   I->Water->SetMobility(EComponentMobility::Movable);
   auto* Lake=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Field/M_FieldWater.M_FieldWater"));
   Material=I->Water->CreateDynamicMaterialInstance(0,Lake);
   PrepareFieldSky(GetWorld());
   UE_LOG(LogTemp,Display,TEXT("FIELD_LAKE water=%s"),*GetNameSafe(Lake));
  }
  if(Material){
   Material->SetScalarParameterValue(TEXT("RainLevel"),RainStrength);
   Material->SetScalarParameterValue(TEXT("WaveStrength"),Mix(A.Waves,B.Waves));
   Material->SetScalarParameterValue(TEXT("WaterRoughness"),Mix(A.Roughness,B.Roughness));
  }
 }
 for(TActorIterator<ADirectionalLight> I(GetWorld());I;++I){
  I->SetActorRotation(Direction);
  I->GetLightComponent()->SetIntensity(Intensity);
  I->GetLightComponent()->SetLightColor(LightColor);
  if(auto* Sun=Cast<UDirectionalLightComponent>(I->GetLightComponent()))Sun->SetLightSourceAngle(Mix(A.Radius,B.Radius));
 }
 for(TActorIterator<AStaticMeshActor> I(GetWorld());I;++I)if(I->Tags.Contains(TEXT("SkyDome"))){
  if(auto* M=Cast<UMaterialInstanceDynamic>(I->GetStaticMeshComponent()->GetMaterial(0))){
   if(I->Tags.Contains(TEXT("FieldSky"))){
    M->SetScalarParameterValue(TEXT("NightMix"),Night);
    M->SetScalarParameterValue(TEXT("ClearSky"),Mix(A.Clear,B.Clear));
    continue;
   }
   M->SetScalarParameterValue(TEXT("Cloud speed"),.2f+.8f*RainStrength);
   M->SetScalarParameterValue(TEXT("Cloud opacity"),1.5f-1.15f*Mix(A.Clear,B.Clear));
   M->SetScalarParameterValue(TEXT("Stars brightness"),Night);
   M->SetScalarParameterValue(TEXT("Sun brightness"),15.f-14.9f*Night);
   M->SetScalarParameterValue(TEXT("Sun height"),.3f);
   M->SetScalarParameterValue(TEXT("Sun Radius"),.015f);
   M->SetVectorParameterValue(TEXT("Overall Color"),FLinearColor::White);
   M->SetVectorParameterValue(TEXT("Zenith Color"),FMath::Lerp(FLinearColor(.045f,.14f,.27f),FLinearColor(.001f,.003f,.015f),Night));
   M->SetVectorParameterValue(TEXT("Horizon color"),Color(A.Horizon,B.Horizon));
   M->SetVectorParameterValue(TEXT("Cloud color"),Color(A.Cloud,B.Cloud));
   M->SetVectorParameterValue(TEXT("Sun color"),LightColor);
   const FVector D=-Direction.Vector();
   M->SetVectorParameterValue(TEXT("Light direction"),FLinearColor(D.X,D.Y,D.Z));
  }
 }
 for(TActorIterator<AExponentialHeightFog> I(GetWorld());I;++I){
  I->GetComponent()->SetFogDensity(Mix(A.Fog,B.Fog));
  I->GetComponent()->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.33f,.43f,.52f),FLinearColor(.025f,.045f,.08f),Night));
 }
 for(TActorIterator<ASkyLight> I(GetWorld());I;++I){
  I->GetLightComponent()->SetIntensity(1.13f-.88f*Night);
  if(Recapture)I->GetLightComponent()->RecaptureSky();
 }
}

int32 ALurePawn::RunDayCycleTest(){
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Name){
  UE_LOG(LogTemp,Display,TEXT("LURE_DAY_CYCLE %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Name);
  Errors+=!Pass;
 };
 {
  TGuardValue<ULureSave*> Session(SaveData,NewObject<ULureSave>(this));
  TGuardValue<int32> Hour(TimeOfDay,0),Sky(Weather,0);
  TGuardValue<EFishingPhase> Fishing(Phase,EFishingPhase::Ready);
  TGuardValue<bool> Menu(bMenuOpen,false),Photo(bCleanView,false),Underwater(bObserve,false);
  SaveData->bNaturalCycle=false;
  UpdateDayCycle(300);
  Check(!SaveData->bNaturalCycle && !Weather && !TimeOfDay && !SaveData->CycleSeconds && NextPeriodHint().IsEmpty(),
   TEXT("manual weather never advances or promises a change"));
  MenuAction(TEXT("cycle"));
  Check(SaveData->bNaturalCycle && CycleForecast().Contains(TEXT("清晨 · 薄雾")) &&
   CycleForecast().Contains(TEXT("00:20")),TEXT("a sunny morning forecasts a gentle transition to dawn mist"));
  const float Frozen=SaveData->CycleSeconds;
  bMenuOpen=true;UpdateDayCycle(3);bMenuOpen=false;
  bCleanView=true;UpdateDayCycle(3);bCleanView=false;
  bObserve=true;UpdateDayCycle(3);bObserve=false;
  for(EFishingPhase Stop:{EFishingPhase::Bite,EFishingPhase::Fighting,EFishingPhase::Landing,EFishingPhase::Landed,EFishingPhase::Releasing}){
   Phase=Stop;UpdateDayCycle(3);
  }
  Phase=EFishingPhase::Ready;
  Check(SaveData->CycleSeconds==Frozen && Weather==0,TEXT("menus, photos, observation and all hooked phases freeze the forecast"));
  UpdateDayCycle(20.f);
  Check(PondLegends::Fish[1].IsPresent(TimeOfDay,Weather) && CycleForecast().Contains(TEXT("午后 · 晴朗")),
   TEXT("mist pond legend becomes available after a full fade"));
  UpdateDayCycle(159.f);
  Check(TimeOfDay==0 && Weather==2 && FishingDay::Blend(SaveData)==0.f,
   TEXT("the stable fishing window lasts more than two and a half minutes"));
  UpdateDayCycle(21.f);
  Check(TimeOfDay==1 && Weather==0 && CycleForecast().Contains(TEXT("黄昏 · 阴天")),TEXT("clear afternoon forecasts dusk"));
  UpdateDayCycle(180.f);
  Check(PondLegends::Fish[0].IsPresent(TimeOfDay,Weather),TEXT("dusk brings the second fishing window"));
  UpdateDayCycle(170.f);
  Check(TimeOfDay==2 && Weather==1 && FMath::IsNearlyEqual(RainStrength,.5f,.001f),
   TEXT("weather and fish stay in the current slot while rain gradually appears"));

  TArray<uint8> Bytes;
  auto* Restored=UGameplayStatics::SaveGameToMemory(SaveData,Bytes)?
   Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
  Check(Restored && Restored->bNaturalCycle && Restored->CycleSeconds==170.f &&
   Restored->TimeOfDay==2 && Restored->Weather==1,TEXT("the natural calendar and in-progress transition round-trip through the save"));
  if(Restored){
   SaveData=Restored;Weather=Restored->Weather;TimeOfDay=Restored->TimeOfDay;
   ApplyEnvironment();
  }
  UpdateDayCycle(10.25f);
  Check(TimeOfDay==3 && Weather==3 && RainStrength==1.f && SaveData->CycleSeconds==.25f,
   TEXT("restored night rain completes on schedule and keeps fractional time"));
  Check(NextPeriodHint()==TEXT("3:00 后 清晨薄雾") && CycleForecast().Contains(TEXT("午后 · 阴天")),
   TEXT("the night forecast looks through dawn into tomorrow's different afternoon"));
  UpdateDayCycle(179.75f);
  Check(TimeOfDay==0 && Weather==2 && RainStrength==0.f && SaveData->CycleSeconds==0.f &&
   SaveData->FishingDayIndex==1 && NextPeriodHint()==TEXT("3:00 后 午后阴天"),
   TEXT("a full day returns to misty dawn and clears rain"));
  MenuAction(TEXT("time"));UpdateDayCycle(220.f);
  Check(!SaveData->bNaturalCycle && TimeOfDay==1 && Weather==2,TEXT("choosing a time keeps existing weather and restores manual mode"));
  MenuAction(TEXT("cycle"));MenuAction(TEXT("weather"));UpdateDayCycle(220.f);
  Check(!SaveData->bNaturalCycle && TimeOfDay==1 && Weather==3 && !SaveData->CycleSeconds && SaveData->FishingDayIndex==1,
   TEXT("choosing weather leaves natural mode without resetting the day"));
  MenuAction(TEXT("cycle"));
  Check(NextPeriodHint()==TEXT("0:20 后 午后阴天"),TEXT("returning from manual rain forecasts today's actual afternoon"));
  UpdateDayCycle(20.f);
  Check(TimeOfDay==1 && Weather==1 && SaveData->FishingDayIndex==1 && RainStrength==0.f,
   TEXT("manual rain clears on schedule without skipping an hour"));
  UpdateDayCycle(170.f);
  Bytes.Reset();
  Restored=UGameplayStatics::SaveGameToMemory(SaveData,Bytes)?
   Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
  if(Restored){
   SaveData=Restored;Weather=Restored->Weather;TimeOfDay=Restored->TimeOfDay;ApplyEnvironment();
  }
  Check(Restored && Restored->FishingDayIndex==1 && NextPeriodHint()==TEXT("0:10 后 黄昏小雨") &&
   FMath::IsNearlyEqual(RainStrength,.5f,.001f),TEXT("a later day's forecast and half-faded rain survive reload"));
  UpdateDayCycle(2.f*720.f+10.25f);
  Check(SaveData->FishingDayIndex==3 && TimeOfDay==2 && Weather==1 && SaveData->CycleSeconds==.25f,
   TEXT("long frame advances two midnights with the correct residual time"));

  bool Legends=true,Varies=true,Consistent=true;
  for(int32 Day=0;Day<FishingDay::PatternDays;++Day){
   const FishingDay::FPeriod Dawn={Day,0,2};
   const auto Dusk=Dawn.Next(2);
   Legends&=PondLegends::Fish[1].IsPresent(Dawn.Hour,Dawn.Sky) && PondLegends::Fish[0].IsPresent(Dusk.Hour,Dusk.Sky);
   bool Changed=false;
   for(int32 H=1;H<=4;++H){
    const auto Slot=Dawn.Next(H);
    Changed|=Slot.Sky!=Dawn.Next(H+4).Sky;
    Consistent&=Slot.Hour==H%4 && Slot.Day==Day+H/4 && Slot.Sky>=0 && Slot.Sky<4 &&
     Slot.Sky==Dawn.Next(H+4*FishingDay::PatternDays).Sky;
   }
   Varies&=Changed;
  }
  Check(Legends && Varies && Consistent,TEXT("every adjacent day differs and both legends have a window throughout the calendar"));
  SaveData->FishingDayIndex=MAX_int32;SaveData->CycleSeconds=-15.f;ApplyEnvironment();
  Check(!SaveData->CycleSeconds && SaveData->FishingDayIndex==FishingDay::CalendarDays-1,
   TEXT("invalid calendar progress is sanitized before rendering"));
  TimeOfDay=3;Weather=FishingDay::ScheduledSky(SaveData->FishingDayIndex,3);
  UpdateDayCycle(180.f);
  Check(!SaveData->FishingDayIndex && !TimeOfDay && Weather==2,TEXT("the bounded day index wraps on a full weather pattern"));
 }
 RenderDayCycle(true);
 return Errors;
}
