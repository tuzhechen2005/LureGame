#include "LureTrailAudio.h"
#include "LureWorld.h"
#include "CoveTerrain.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

namespace TrailSound {
constexpr const TCHAR* Ground[]={TEXT("Path"),TEXT("Leaves"),TEXT("Shingle"),TEXT("Marsh")};
constexpr const TCHAR* Beds[]={TEXT("Canopy"),TEXT("Lapping"),TEXT("Dawn")};
constexpr const TCHAR* Cues[]={TEXT("Snag"),TEXT("Free"),TEXT("Discovery")};
constexpr int32 FeetPerSurface=5,SurfaceTakes=3;
bool PlaybackAvailable(const UWorld* World){
 return GEngine && GEngine->UseSound() && World && World->AllowAudioPlayback() && World->GetAudioDeviceRaw();
}
}

USoundWave* FTrailAudioState::Wave(const FString& Name){
 if(auto* Found=Waves.Find(Name))return Found->Get();
 const FString Path=FString::Printf(TEXT("/Game/Audio/Trail/%s.%s"),*Name,*Name);
 USoundWave* Sound=LoadObject<USoundWave>(nullptr,*Path);
 Waves.Add(Name,TStrongObjectPtr<USoundWave>(Sound));
 return Sound;
}

bool FTrailAudioState::HasMissingSounds(){
 using namespace TrailSound;
 bool Missing=false;
 auto Check=[&](const FString& Name,bool Loop=false){
  const USoundWave* Sound=Wave(Name);
  if(!Sound || Sound->bLooping!=Loop || Sound->NumChannels!=(Loop?2:1)){
   UE_LOG(LogTemp,Warning,TEXT("TRAIL_AUDIO invalid wave %s"),*Name);
   Missing=true;
  }
 };
 for(const TCHAR* Prefix:Ground)for(int32 I=0;I<FeetPerSurface;++I)Check(FString::Printf(TEXT("%s%d"),Prefix,I));
 for(int32 I=0;I<SurfaceTakes;++I)Check(FString::Printf(TEXT("Surface%d"),I));
 for(const TCHAR* Name:Cues)Check(Name);
 for(const TCHAR* Name:Beds)Check(Name,true);
 return Missing;
}

int32 FTrailAudioState::Variation(int32 Group,int32 Count){
 int32& Last=Previous[Group];
 Last=Last<0?Random.RandRange(0,Count-1):(Last+Random.RandRange(1,Count-1))%Count;
 return Last;
}

void FTrailAudioState::OneShot(const UObject* Context,const FString& Name,float Volume,float Gain,float Pitch,const FVector* Place){
 if(Volume<=0 || Gain<=0)return;
 if(auto* Sound=Wave(Name)){
  auto* Component=Place?
   UGameplayStatics::SpawnSoundAtLocation(Context,Sound,*Place,FRotator::ZeroRotator,Volume*Gain,Pitch):
   UGameplayStatics::SpawnSound2D(Context,Sound,Volume*Gain,Pitch);
  if(Component)Voices.Add(FVoice{Component,Gain});
 }
}

void ALurePawn::TrailFootstep(float TravelCm,bool Running){
 if(bMenuOpen || TravelCm<=.01f)return;
 FTrailAudioState& Audio=TrailAudio;
 // Integrate actual travel, including diagonal and blocked motion. Carry
 // partial strides through changes of gait without playing a burst of steps.
 if(Clock-Audio.LastMotion>.7f)Audio.StepProgress=.47f;
 Audio.LastMotion=Clock;
 Audio.StepProgress+=TravelCm/((Running?139.f:91.f)*Audio.StepSize);
 if(Audio.StepProgress<1.f)return;
 Audio.StepProgress=FMath::Frac(Audio.StepProgress);
 Audio.StepSize=Audio.Random.FRandRange(.946f,1.054f);
 ++Audio.Steps;
 if(Volume<=0 || !TrailSound::PlaybackAvailable(GetWorld()))return;
 const FVector P=GetActorLocation();
 const int32 Ground=AtBank()?(Spot>=3?3:2):(Cove::PathDistance(P.X,P.Y)<120.f?0:1);
 const int32 I=Audio.Variation(Ground,TrailSound::FeetPerSurface);
 const FString Name=FString::Printf(TEXT("%s%d"),TrailSound::Ground[Ground],I);
 const float Gain=(Running?.49f:.345f)*Audio.Random.FRandRange(.87f,1.02f);
 const float Pitch=(Running?1.085f:1.f)*Audio.Random.FRandRange(.944f,1.048f);
 Audio.OneShot(this,Name,Volume,Gain,Pitch);
}

void ALurePawn::PlayTrailCue(ETrailCue Cue,float Strength){
 if(bMenuOpen || Volume<=0 || !TrailSound::PlaybackAvailable(GetWorld()))return;
 FTrailAudioState& Audio=TrailAudio;
 if(Cue==ETrailCue::Surface){
  // The ripple system can emit several rings per jump. A full breach can
  // interrupt a quieter wake but a continuing run will not retrigger it.
  if(Clock-Audio.LastSurface<(Strength>=.97f?.45f:1.52f))return;
  Audio.LastSurface=Clock;
  const float Distance=float(FVector::Dist2D(GetActorLocation(),CuePosition));
  const float Gain=.77f*FMath::Clamp(Strength,0.f,1.f)*FMath::Clamp(1.f-Distance/5600.f,.12f,1.f);
  const int32 I=Audio.Variation(4,TrailSound::SurfaceTakes);
  Audio.OneShot(this,FString::Printf(TEXT("Surface%d"),I),Volume,Gain,Audio.Random.FRandRange(.87f,1.11f),&CuePosition);
  return;
 }
 const int32 Index=Cue==ETrailCue::Snag?0:Cue==ETrailCue::Free?1:2;
 const float Pitch=Cue==ETrailCue::Discovery?1.f:Audio.Random.FRandRange(.94f,1.05f);
 Audio.OneShot(this,TrailSound::Cues[Index],Volume,Cue==ETrailCue::Discovery?.47f:.64f,Pitch);
}

void ALurePawn::UpdateTrailAudio(float Dt){
 FTrailAudioState& Audio=TrailAudio;
 // Short tails also respond if the player lowers the volume in settings.
 for(int32 I=Audio.Voices.Num()-1;I>=0;--I){
  auto& Voice=Audio.Voices[I];
  if(auto* Component=Voice.Playback.Get())Component->SetVolumeMultiplier(Volume*Voice.Gain);
  else Audio.Voices.RemoveAtSwap(I);
 }
 if(TrailBeds.IsEmpty() && !bMenuOpen && Volume>0 && TrailSound::PlaybackAvailable(GetWorld())){
  for(const TCHAR* Name:TrailSound::Beds){
   auto* Sound=Audio.Wave(Name);
   TrailBeds.Add(Sound?UGameplayStatics::SpawnSound2D(this,Sound,.001f,1.f,0.f,nullptr,false,false):nullptr);
  }
 }
 // Menus pause the new beds in place. Resuming does not restart the
 // birdsong or the water loops, and already playing short tails can end.
 if(Audio.bBedsPaused!=bMenuOpen){
  Audio.bBedsPaused=bMenuOpen;
  for(auto* Layer:TrailBeds)if(IsValid(Layer))Layer->SetPaused(bMenuOpen);
 }
 const FVector P=GetActorLocation();
 auto Distance=[&](int32 Basin){return Cove::Basin(Basin).Distance(P.X,P.Y);};
 const float Lake=Distance(0),Pond=FMath::Min(Distance(3),Distance(4));
 const float Shore=1.f-FMath::SmoothStep(440.f,1580.f,FMath::Min(Lake,Pond));
 const float Woods=1.f-FMath::SmoothStep(380.f,1530.f,Pond);
 const bool Morning=TimeOfDay==0,Fog=Weather==2;
 const float Light=Morning?(Fog?.35f:.19f):TimeOfDay==3?0.f:(Fog?.095f:.04f);
 const float Target[]={
  .065f+(1.f-Shore)*.275f+Woods*.125f,
  Shore*(Weather==3?.335f:.26f)*(1.f-.32f*Woods),
  Light*(Weather==3?.34f:1.f),
  .035f+.24f*Shore*(1.f-Woods) // Original lake ambience recedes into the woods.
 };
 const float Focus=bMenuOpen?.14f:bObserve?.29f:Phase==EFishingPhase::Fighting?.62f:1.f;
 for(int32 I=0;I<4;++I){
  Audio.Mix[I]=FMath::FInterpTo(Audio.Mix[I],Target[I]*Focus,Dt,bMenuOpen?5.f:1.65f);
  UAudioComponent* Bed=I==3?AmbientAudio:TrailBeds.IsValidIndex(I)?TrailBeds[I]:nullptr;
  if(IsValid(Bed))Bed->SetVolumeMultiplier(Volume*Audio.Mix[I]);
 }
}
