#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CoveEnvironment.generated.h"
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
UCLASS()
class LUREGAME_API ACoveEnvironment : public AActor {
 GENERATED_BODY()
public:
 ACoveEnvironment();
 void ClearTrunks(FVector& Point) const;
 bool TrailsLoaded() const;
private:
 TArray<FVector3f> Trunks;
 void PlantWoodland();
 void PlantPondFlora();
public:
 virtual void BeginPlay() override;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) UStaticMeshComponent* Terrain;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) UStaticMeshComponent* Water;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TArray<UInstancedStaticMeshComponent*> Groups;
};
