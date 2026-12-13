#pragma once
#include "CoreMinimal.h"

enum class ELureCover : uint8 { None, Wood, Reeds, Rock };
enum class ESnagEvent : uint8 { None, Warning, Cleared, Stuck, TooTight, Freed, Broken };

// Signed distance in centimetres from the edge of the nearest cover.
// Offset points from the lure to the centreline of the branch or rock.
struct FCoverProbe {
 ELureCover Kind=ELureCover::None;
 float Gap=MAX_flt;
 FVector Offset=FVector::ZeroVector;
 static FCoverProbe At(const FVector& Position);
 static const TCHAR* Label(ELureCover Kind);
};

struct FSnagState {
 ELureCover Cover=ELureCover::None;
 bool bStuck=false;
 float Condition=1.f;
 float Slack=0;
 static constexpr float ReleaseDelay=.45f;
 ESnagEvent Step(float Dt,const FVector& Position,int32 LureType,bool Winding,float LastTwitch,float Resistance);
 FString Hint(bool Winding) const;
private:
 float Contact=0,PullTime=0,ClearanceTime=0;
 float SeenTwitch=-MAX_flt;
};
