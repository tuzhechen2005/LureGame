#pragma once
#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class UAudioComponent;
class USoundWave;

enum class ETrailCue : uint8 { Snag,Free,Surface,Discovery };

// Keep the audio random stream independent from fish AI and habitat generation.
struct FTrailAudioState {
 FRandomStream Random{73261};
 float StepProgress=.47f,StepSize=1.f,LastMotion=-1.f,LastSurface=-5.f;
 int32 Previous[5]={-1,-1,-1,-1,-1};
 int32 Steps=0;
 bool bBedsPaused=false;
 float Mix[4]={};
 struct FVoice {
  TWeakObjectPtr<UAudioComponent> Playback;
  float Gain;
 };
 TArray<FVoice> Voices;
 TMap<FString,TStrongObjectPtr<USoundWave>> Waves;
 USoundWave* Wave(const FString& Name);
 bool HasMissingSounds();
 int32 Variation(int32 Group,int32 Count);
 void OneShot(const UObject* Context,const FString& Name,float Volume,float Gain,float Pitch,const FVector* Place=nullptr);
};
