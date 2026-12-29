#include "RoadSpawnerManager.h"
#if WITH_EDITOR
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Editor.h"
#include "StaticMeshCompiler.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "ScopedTransaction.h"
#include "Math/RotationMatrix.h"

static double HalfWidth(int32 Lanes)
{
    return Lanes==4?870.:Lanes==2?500.:280.;
}
static bool NearRoad(const FVector& P,const FLampRoute& Route,double Extra)
{
    const double Radius=HalfWidth(Route.Lanes)+Extra;
    for(int I=1;I<Route.Points.Num();++I)
    {
        const FVector A=Route.Points[I-1], B=Route.Points[I];
        if (P.X<FMath::Min(A.X,B.X)-Radius || P.X>FMath::Max(A.X,B.X)+Radius) continue;
        if(FMath::PointDistToSegmentSquared(FVector(P.X,P.Y,0),FVector(A.X,A.Y,0),FVector(B.X,B.Y,0))<Radius*Radius) return true;
    }
    return false;
}

struct FRoadPlacementContext
{
    TArray<UStaticMeshComponent*> Decks;
    TArray<const FLampRoute*> Routes;
    UWorld* World;
    ARoadSpawnerManager* Manager;
    explicit FRoadPlacementContext(ARoadSpawnerManager* Owner):World(Owner->GetWorld()),Manager(Owner)
    {
        for(AActor* Actor:Owner->GetLevel()->Actors)
            if(auto* MeshActor=Cast<AStaticMeshActor>(Actor))
                if(IsValid(Actor) && (Actor->ActorHasTag(TEXT("RoadSpawner.Baked.v1")) || Actor->ActorHasTag(TEXT("RoadSpawner.ExternalDeck"))) &&
                    MeshActor->GetStaticMeshComponent()->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
                    Decks.Add(MeshActor->GetStaticMeshComponent());
        if(Decks.IsEmpty()) { UE_LOG(LogTemp,Warning,TEXT("RoadSpawner: no road deck found")); return; }

        TArray<UStaticMesh*> Meshes;
        for(auto* Deck:Decks) Meshes.Add(Deck->GetStaticMesh());
        FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);
        if(auto* Scene=World->GetPhysicsScene()) Scene->ProcessDeferredCreatePhysicsState();
        for(auto& R:Manager->ImportedRoutes) Routes.Add(&R);
        for(auto& R:Manager->BakedRoutes) Routes.Add(&R);
    }
    bool HitRoad(FVector P,FHitResult& Hit) const
    {
        FCollisionQueryParams Q(SCENE_QUERY_STAT(LampBase),true);
        for(auto* Deck:Decks)
            if(Deck->IsPhysicsStateCreated() && Deck->LineTraceComponent(Hit,P+FVector(0,0,100000),P-FVector(0,0,100000),Q)) return true;
        Q.AddIgnoredActor(Manager);
        if(World->LineTraceSingleByChannel(Hit,P+FVector(0,0,100000),P-FVector(0,0,100000),ECC_Visibility,Q))
            return Decks.Contains(Cast<UStaticMeshComponent>(Hit.GetComponent()));
        return false;
    }

    static bool BlocksWalk(FVector Base,const TArray<FVector>& Points)
    {
        Base.Z=0;
        for(int J=1;J<Points.Num();J+=2)
        {
            FVector A=Points[J-1], B=Points[J];
            const double Radius=A.Z;
            A.Z=B.Z=0;
            if (FMath::PointDistToSegmentSquared(Base,A,B)<Radius*Radius) return true;
        }
        return false;
    }
};
#endif

void ARoadSpawnerManager::ClearStreetLights()
{
#if WITH_EDITOR
    if(GetWorld()->WorldType!=EWorldType::Editor || GEditor->PlayWorld) return;
    FScopedTransaction Undo(FText::FromString(TEXT("Clear street lights")));
    PreviewDay();
    Modify();
    Poles->Modify();
    Poles->ClearInstances();
    MarkPackageDirty();
#endif
}

void ARoadSpawnerManager::RebuildStreetLights()
{
#if WITH_EDITOR
    auto* World=GetWorld();
    if(World->WorldType!=EWorldType::Editor || GEditor->PlayWorld) return;
    if(!bEnableStreetLights) { ClearStreetLights(); return; }
    if(!StreetLightMesh) return;
    FRoadPlacementContext Context(this);
    auto& Decks=Context.Decks;
    auto& Routes=Context.Routes;
    if(Decks.IsEmpty()) return;
    TArray<FTransform> Bases;
    int Skipped=0,Centers=0,Feet=0;
    for(const auto* Route:Routes)
    {
        const auto& O=Route->Options;
        const auto& P=Route->Points;
        if(!O.bEnabled || P.Num()<2) continue;
        int N=Route->Lanes;
        const float DefaultScale=N==4?FourLaneLampScale:N==2?TwoLaneLampScale:SingleLaneLampScale;
        const double Scale=O.Scale>0?O.Scale:DefaultScale;
        double Spacing=100.*FMath::Max(5.f,O.Spacing>0?O.Spacing:(N==4?FourLaneSpacing:N==2?TwoLaneSpacing:SingleLaneSpacing));
        TArray<double> Stations={0};
        for(int I=1;I<P.Num();++I) Stations.Add(Stations.Last()+FVector::Dist(P[I-1],P[I]));
        double Length=Stations.Last();
        if(!FMath::IsFinite(Length) || Length<500 || Length>5000000) continue;
        bool Loop=P[0].Equals(P.Last(),1.);
        // Walk endpoints are ordered across the approach, facing the intersection.
        // Project the centre onto this route, preserving the outward direction.
        struct FCut { double Station, Offset; bool Starts; };
        TArray<FCut> Cuts;
        auto Project=[&](const TArray<FVector>& Walks)
        {
            for(int J=1;J<Walks.Num();J+=2)
            {
                FVector C=(Walks[J]+Walks[J-1])*.5;
                const FVector Across=Walks[J]-Walks[J-1];
                if(FMath::Abs(Across.Size2D()*.5-300-HalfWidth(N))>10) continue;
                const FVector In=FVector(Across.Y,-Across.X,0).GetSafeNormal();
                double Best=100.;
                FCut Cut{};
                for(int T=1;T<P.Num();++T)
                {
                    FVector D=P[T]-P[T-1];
                    if(D.SizeSquared2D()<.01) continue;
                    const double F=FMath::Clamp(((C.X-P[T-1].X)*D.X+(C.Y-P[T-1].Y)*D.Y)/D.SizeSquared2D(),0.,1.);
                    const double Dist=FVector::Dist2D(C,P[T-1]+F*D);
                    const double Alignment=In|D.GetSafeNormal2D();
                    if(Dist>=Best || FMath::Abs(Alignment)<.85) continue;
                    Best=Dist;
                    Cut={FMath::Lerp(Stations[T-1],Stations[T],F),C.Z+100.*(CrosswalkSetback-4.),Alignment<0};
                }
                if(Best<100.) Cuts.Add(Cut);
            }
        };
        Project(ImportedWalks);
        Project(BakedWalks);
        Cuts.Sort([](const FCut& A,const FCut& B){return A.Station<B.Station;});
        TArray<double> Positions;
        auto Add=[&](double S){Positions.Add(Loop?FMath::Fmod(S+Length,Length):S);};
        auto Span=[&](double Start,double End)
        {
            if(End<Start) return;
            if(End-Start<Spacing*.45){Add((Start+End)*.5);return;}
            const int Steps=FMath::Max(1,FMath::RoundToInt32((End-Start)/Spacing));
            for(int K=0;K<=Steps;++K) Add(FMath::Lerp(Start,End,double(K)/Steps));
        };
        if(Cuts.IsEmpty())
        {
            int Count=FMath::Max(1,FMath::RoundToInt32(Length/Spacing));
            if(Loop) Spacing=Length/Count;
            for(int K=0;K<Count;++K) Add((Length-(Count-1)*Spacing)*.5+K*Spacing);
        }
        else
        {
            for(int J=0;J<Cuts.Num();++J)
            {
                const auto& A=Cuts[J];
                const auto& B=Cuts[(J+1)%Cuts.Num()];
                if(!A.Starts && !Loop && J==0)
                    for(double S=A.Station-A.Offset;S>=0;S-=Spacing) Add(S);
                if(!A.Starts) continue;
                if(!Loop && J+1==Cuts.Num())
                {
                    for(double S=A.Station+A.Offset;S<=Length;S+=Spacing) Add(S);
                }
                else if(!B.Starts)
                    Span(A.Station+A.Offset,B.Station+(J+1==Cuts.Num()?Length:0.)-B.Offset);
            }
        }
        Positions.Sort();
        int I=1;
        for(double S:Positions)
        {
            while(I<P.Num()-1 && Stations[I]<S) ++I;
            FVector Dir=(P[I]-P[I-1]).GetSafeNormal2D();
            if(Dir.IsNearlyZero()) continue;
            FVector Center=FMath::Lerp(P[I-1],P[I],(S-Stations[I-1])/(Stations[I]-Stations[I-1]));
            FVector Right(-Dir.Y,Dir.X,0);
            const int Before=Bases.Num();
            for(int Side=0;Side<(N==1?1:2);++Side)
            {
                ++Skipped;
                FVector Out=Right*((Side || (N==1 && O.bFlipSingleSide))?-1.:1.);
                FVector Base=Center+Out*(HalfWidth(N)+100.*RoadEdgeOffset);
                if(Context.BlocksWalk(Base,ImportedWalks) || Context.BlocksWalk(Base,BakedWalks)) continue;
                if(Routes.ContainsByPredicate([&](const FLampRoute* Other){
                    return Other!=Route && (NearRoad(Base,*Other,JunctionClearance*100.) || NearRoad(Center,*Other,JunctionClearance*100.));
                })) continue;
                if(Bases.ContainsByPredicate([&](const FTransform& T){return FVector::DistSquared2D(Base,T.GetLocation())<FMath::Square(480.);})) continue;
                FHitResult Road,Foot;
                if(!Context.HitRoad(Center,Road)) continue;
                ++Centers;
                if(!Context.HitRoad(Base,Foot) || FMath::Abs(Foot.ImpactPoint.Z-Road.ImpactPoint.Z)>65)
                {
                    continue;
                }
                ++Feet;
                Base.Z=Foot.ImpactPoint.Z-2;
                FCollisionQueryParams Q(SCENE_QUERY_STAT(LampObstruction),false,this);
                for(auto* D:Decks) Q.AddIgnoredActor(D->GetOwner());
                if(World->OverlapBlockingTestByChannel(Base+FVector(0,0,380*Scale),FQuat::Identity,ECC_Visibility,
                    FCollisionShape::MakeCapsule(28*Scale,330*Scale),Q)) continue;
                Bases.Emplace((-Out).Rotation(),Base,FVector(Scale));
                --Skipped;
            }
            if(N!=1 && Bases.Num()==Before+1) { Bases.Pop(); ++Skipped; }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("LAMP Centers=%d Feet=%d"),Centers,Feet);
    if (Skipped>0 && Centers==0 && Routes.Num() && !Decks[0]->IsPhysicsStateCreated())
    {
        UE_LOG(LogTemp,Warning,TEXT("RoadSpawner: road collision is still loading. Rebuild when ready."));
        return;
    }
    FScopedTransaction Undo(FText::FromString(TEXT("Place street lights")));
    ClearStreetLights();
    Poles->SetStaticMesh(StreetLightMesh);
    Poles->SetForcedLodModel(bEnableDistanceLOD?0:1);
    Poles->AddInstances(Bases,false,true,false);
    UE_LOG(LogTemp,Display,TEXT("LAMP placed=%d skipped=%d routes=%d"),Bases.Num(),Skipped,Routes.Num());
    GEditor->RedrawLevelEditingViewports();
#endif
}

void ARoadSpawnerManager::RebuildGuardrails()
{
#if WITH_EDITOR
    if(GetWorld()->WorldType!=EWorldType::Editor || GEditor->PlayWorld) return;
    TArray<FTransform> Posts[2], Beams[2], Terminals;
    int Misses=0;
    if(bEnableGuardrails)
    {
        const FRoadPlacementContext Context(this);
        if(Context.Decks.IsEmpty()) return;
        for(const FLampRoute* Route:Context.Routes)
        {
            const int Lanes=Route->Lanes;
            if(Lanes!=2 && Lanes!=4) continue;
            const int Type=Lanes==4?1:0;
            EGuardrailSide Side=Route->GuardrailSide;
            if(Side==EGuardrailSide::Inherit) Side=Type?FourLaneGuardrails:TwoLaneGuardrails;
            if(Side==EGuardrailSide::Off) continue;

            TArray<FVector> Line;
            for(FVector P:Route->Points)
                if(Line.IsEmpty() || FVector::DistSquared2D(P,Line.Last())>1.) Line.Add(P);
            if(Line.Num()<2) continue;
            const bool Closed=Line.Num()>3 && Line[0].Equals(Line.Last(),1.);
            if(Closed) Line.Pop();
            const int Count=Line.Num();
            const double Inset=FMath::Clamp(Type?FourLaneGuardrailInset:TwoLaneGuardrailInset,-150.f,250.f);
            const double Offset=HalfWidth(Lanes)-Inset;
            for(int Sign:{-1,1})
            {
                if((Side==EGuardrailSide::Left && Sign>0) || (Side==EGuardrailSide::Right && Sign<0)) continue;

                // Measure each shoulder separately so the inside of a bend doesn't bunch up.
                TArray<FVector> Edge;
                TArray<double> Dist;
                auto Append=[&](FVector P)
                {
                    const double D=Edge.IsEmpty()?0.:FVector::Dist2D(P,Edge.Last());
                    if(!Edge.IsEmpty() && D<1.) return;
                    Dist.Add(Edge.IsEmpty()?0.:Dist.Last()+D);
                    Edge.Add(P);
                };
                for(int I=0;I<Count;++I)
                {
                    FVector A=(Line[I]-Line[(I+Count-1)%Count]).GetSafeNormal2D();
                    FVector B=(Line[(I+1)%Count]-Line[I]).GetSafeNormal2D();
                    if(!Closed && I==0) A=B;
                    if(!Closed && I==Count-1) B=A;
                    const FVector Axis=(A+B).GetSafeNormal2D();
                    Append(Line[I]+FVector(-Axis.Y,Axis.X,0)*(Sign*Offset/FMath::Max(.95,Axis|B)));
                }
                if(Closed) Append(Edge[0]);
                if(Edge.Num()<2 || Dist.Last()<400. || Dist.Last()>6000000.) continue;
                const int Spans=FMath::RoundToInt32(Dist.Last()/200.);
                TArray<FVector> Feet;
                TArray<bool> Valid;
                int Segment=1;
                for(int I=0;I<=Spans;++I)
                {
                    const double S=I*Dist.Last()/Spans;
                    while(Segment<Edge.Num()-1 && S>Dist[Segment]) ++Segment;
                    const double T=(S-Dist[Segment-1])/(Dist[Segment]-Dist[Segment-1]);
                    FVector P=FMath::Lerp(Edge[Segment-1],Edge[Segment],T);
                    bool Ok=(Closed || (S>=150 && Dist.Last()-S>=150))
                        && !Context.BlocksWalk(P,ImportedWalks) && !Context.BlocksWalk(P,BakedWalks)
                        && !Context.Routes.ContainsByPredicate([&](const FLampRoute* Other)
                        { return Other!=Route && NearRoad(P,*Other,675.); });
                    if(Ok)
                    {
                        FHitResult Hit;
                        // Outside the asphalt, sample the same shoulder without moving the post.
                        const FVector Along=(Edge[Segment]-Edge[Segment-1]).GetSafeNormal2D();
                        const FVector Inward=FVector(Along.Y,-Along.X,0)*Sign;
                        const FVector Support=P+Inward*FMath::Max(0.,15.-Inset);
                        Ok=Context.HitRoad(Support,Hit) && Hit.ImpactNormal.Z>.86;
                        // Retry beside a triangle seam, never across an unsupported opening.
                        if(!Ok)
                        {
                            for(double Shift:{-2.,2.})
                            {
                                const FVector Probe=Support+Shift*Along;
                                if(!Context.HitRoad(Probe,Hit) || Hit.ImpactNormal.Z<=.86) continue;
                                P+=Shift*Along;
                                Ok=true;
                                break;
                            }
                        }
                        if(Ok) P.Z=Hit.ImpactPoint.Z;
                        else ++Misses;
                    }
                    Feet.Add(P);
                    Valid.Add(Ok);
                }
                TArray<uint8> Degree;
                Degree.Init(0,Spans+1);
                for(int I=0;I<Spans;++I)
                {
                    if(!Valid[I] || !Valid[I+1]) continue;
                    FVector A=Feet[I],B=Feet[I+1];
                    // FBX +Y is the traffic face. Reverse the right-hand beam without mirroring it.
                    if(Sign>0) Swap(A,B);
                    const FVector D=B-A;
                    if(D.Size2D()<120 || FMath::Abs(D.Z)>60) continue;
                    const FQuat Rotation=D.Rotation().Quaternion();
                    // Rotate around the centre of the rail, keeping each post plumb on grades.
                    const FVector Pivot(0,0,Type?59.5:52.5);
                    const FVector Origin=A+Pivot-Rotation.RotateVector(Pivot)+Rotation.GetRightVector()*(Type?6.:0.);
                    Beams[Type].Emplace(Rotation,Origin,FVector(D.Size()/200.,1,1));
                    ++Degree[I];
                    ++Degree[I+1];
                }
                if(Closed) Degree[0]+=Degree[Spans];
                for(int I=0;I<Feet.Num()-int(Closed);++I)
                {
                    if(!Degree[I]) continue;
                    Posts[Type].Emplace(Feet[I]);
                    if(Type && Degree[I]==1)
                    {
                        const int Prev=I==0?(Closed?Spans-1:0):I-1;
                        const int Next=FMath::Min(Spans,I+1);
                        const FVector Axis=(Feet[Next]-Feet[Prev]).GetSafeNormal2D()*(-Sign);
                        Terminals.Emplace(Axis.Rotation(),Feet[I]);
                    }
                }
            }
        }
        if(Misses && Beams[0].IsEmpty() && Beams[1].IsEmpty())
        {
            UE_LOG(LogTemp,Warning,TEXT("No guardrail supports found. Keeping previous output."));
            return;
        }
    }
    UStaticMesh* RailMesh=bTwoLaneFourthRail?FourRails.Get():ThreeRails.Get();
    UStaticMesh* PostMesh=bTwoLaneFourthRail?FourPost.Get():ThreePost.Get();
    if(!Beams[0].IsEmpty() && (!RailMesh || !PostMesh))
    {
        UE_LOG(LogTemp,Error,TEXT("Missing tube guardrail meshes. Keeping previous output."));
        return;
    }
    FScopedTransaction Undo(FText::FromString(TEXT("Rebuild guardrails")));
    Modify();
    auto Replace=[](UHierarchicalInstancedStaticMeshComponent* Batch,const TArray<FTransform>& Data,UStaticMesh* Mesh=nullptr)
    {
        Batch->Modify();
        Batch->ClearInstances();
        if(Mesh) Batch->SetStaticMesh(Mesh);
        if(!Data.IsEmpty()) Batch->AddInstances(Data,false,true,false);
    };
    Replace(TubePosts,Posts[0],PostMesh);
    Replace(TubeRails,Beams[0],RailMesh);
    Replace(WavePosts,Posts[1]);
    Replace(WaveRails,Beams[1]);
    Replace(WaveTerminals,Terminals);
    MarkPackageDirty();
    UE_LOG(LogTemp,Display,TEXT("GUARDRAILS tube=%d wave=%d posts=%d misses=%d"),
        Beams[0].Num(),Beams[1].Num(),Posts[0].Num()+Posts[1].Num(),Misses);
    GEditor->RedrawLevelEditingViewports();
#endif
}
