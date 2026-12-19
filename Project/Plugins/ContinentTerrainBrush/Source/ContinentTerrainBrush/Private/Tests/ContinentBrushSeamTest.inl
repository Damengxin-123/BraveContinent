// 测试使用笔刷实现的私有类型，只在所属翻译单元的开发测试区段引入。
/** 在主地图的四个实际区块上执行预览笔画，退出时丢弃测试笔画。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FContinentBrushSeamTest, "BraveContinent.TerrainBrush.SharedEdges",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FContinentBrushSeamTest::RunTest(const FString&)
{
    UWorld* World = GEditor->GetEditorWorldContext().World();
    if (!World || World->GetOutermost()->GetName() != TEXT("/Game/项目内容/关卡/勇者大陆地图"))
    { AddError(TEXT("测试需要勇者大陆主地图")); return false; }
    FContinentBrushMode Mode;
    ON_SCOPE_EXIT { Mode.Finish(false); Mode.RestoreFarTiles(); };
    Mode.Collect(World);
    TArray<FBrushTile*> Four;
    const TSet<FString> Names{TEXT("地形_03_04"), TEXT("地形_03_05"), TEXT("地形_04_04"), TEXT("地形_04_05")};
    FVector Center = FVector::ZeroVector;
    for (FBrushTile& Tile : Mode.Tiles)
    {
        const FString Label = Tile.Source.IsValid() ? Tile.Source->GetOwner()->GetActorLabel()
            : Tile.Handle.IsValid() ? Tile.Handle->GetActorLabel().ToString() : FString();
        if (!Names.Contains(Label) || !Mode.Resolve(Tile)) continue;
        Four.Add(&Tile);
        Center += Tile.Source->ComputeBounds()[0].GetCenter() * 0.25;
    }
    if (!TestEqual(TEXT("实际相邻区块数"), Four.Num(), 4)) return false;
    // 沿对角线跨过四块交点，调用生产笔刷相同的分发和预览路径。
    for (int32 Step = -3; Step <= 3; ++Step)
        Mode.Paint(Center + FVector(Step * 800.0, Step * 800.0, 0), 100.0);
    TMap<FInt64Vector, TArray<FVector>> Shared;
    for (auto* Tile : Four)
    {
        if (!TestTrue(TEXT("四块均有笔画预览"), Tile->Preview.IsValid())) continue;
        const auto& T = Tile->Source->GetComponentTransform();
        const auto& Source = *Tile->Source->GetMesh();
        for (int32 Id : Source.VertexIndicesItr())
        {
            if (!Source.IsBoundaryVertex(Id)) continue;
            const FVector Before = T.TransformPosition(Source.GetVertex(Id));
            const FVector After = T.TransformPosition(Tile->Preview->GetMesh()->GetVertex(Id));
            if (After.Z > Before.Z)
                Shared.FindOrAdd(FInt64Vector(FMath::RoundToInt64(Before.X * 100), FMath::RoundToInt64(Before.Y * 100),
                    FMath::RoundToInt64(Before.Z * 100))).Add(After);
        }
    }
    int32 Pairs = 0, Corners = 0;
    double Gap = 0;
    for (const auto& Entry : Shared)
    {
        const auto& Points = Entry.Value;
        TestTrue(TEXT("受影响的内部边缘均有对侧顶点"), Points.Num() >= 2);
        if (Points.Num() == 4) ++Corners;
        for (int32 I = 1; I < Points.Num(); ++I) { ++Pairs; Gap = FMath::Max(Gap, FVector::Dist(Points[0], Points[I])); }
    }
    TestTrue(TEXT("跨边连续雕刻"), Pairs > 3);
    TestEqual(TEXT("四块共享交点"), Corners, 1);
    TestTrue(TEXT("边缘空间偏差小于 0.000001 米"), Gap < 0.0001);
    AddInfo(FString::Printf(TEXT("Checked %d shared vertex pairs, %d four-way corner, max gap %.12f m"), Pairs, Corners, Gap / 100.0));
    // 只给共享交点加尖峰，再从四个区块读取同一次平滑的结果。
    Mode.Radius=500.0;
    Mode.Paint(Center,10000.0);
    TArray<FVector> Peaks;
    TArray<int32> CornerIDs;
    for (auto* Tile : Four)
    {
        const auto& T=Tile->Source->GetComponentTransform();
        const auto* Mesh=Tile->Preview->GetMesh();
        for (int32 V : Mesh->VertexIndicesItr())
        {
            const FVector P=T.TransformPosition(Mesh->GetVertex(V));
            if (FVector::Dist2D(P,Center)>0.01) continue;
            CornerIDs.Add(V);
            Peaks.Add(P);
            break;
        }
    }
    Mode.Radius=5000.0;
    Mode.Kind=EBrushKind::Smooth;
    Mode.Paint(Center,0.0);
    if (TestEqual(TEXT("四块共享平滑交点"),CornerIDs.Num(),4))
    {
        FVector First=FVector::ZeroVector;
        for (int32 I=0;I<4;++I)
        {
            const auto P=Four[I]->Source->GetComponentTransform().TransformPosition(Four[I]->Preview->GetMesh()->GetVertex(CornerIDs[I]));
            TestTrue(TEXT("平滑削低尖峰且保持水平位置"),P.Z<Peaks[I].Z-100.0 && FVector::Dist2D(P,Peaks[I])<1.e-6);
            if (I==0) First=P;
            else TestTrue(TEXT("平滑后的跨块交点重合"),P.Equals(First,1.e-6));
        }
        AddInfo(FString::Printf(TEXT("Smooth four-way peak reduced by %.2f m"),(Peaks[0].Z-First.Z)/100.0));
    }
    Mode.Kind=EBrushKind::Flatten;
    if (CornerIDs.Num()==4)
    {
        const FVector Plane(Center.X,Center.Y,Peaks[0].Z-20000.0);
        Mode.Paint(Plane,0.0);
        Mode.Paint(Plane+FVector(500,0,20000),0.0);
        for (int32 I=0;I<4;++I)
        {
            const auto& T=Four[I]->Source->GetComponentTransform();
            const double Z=T.TransformPosition(Four[I]->Preview->GetMesh()->GetVertex(CornerIDs[I])).Z;
            TestTrue(TEXT("平整拖动跨四块时沿用落笔标高"),FMath::IsNearlyEqual(Z,Plane.Z,1.e-6));
        }
        Mode.bFixedHeight=true;
        Mode.FixedHeightMeters=(Plane.Z+1234.0)/100.0;
        Mode.StrokeTarget.Reset();
        Mode.FlattenStrength=50.0;
        Mode.Paint(Plane,0.0);
        for (int32 I=0;I<4;++I)
        {
            const auto& T=Four[I]->Source->GetComponentTransform();
            const double Z=T.TransformPosition(Four[I]->Preview->GetMesh()->GetVertex(CornerIDs[I])).Z;
            TestTrue(TEXT("松键前的四块预览按指定强度向固定高度靠拢"),FMath::IsNearlyEqual(Z,Plane.Z+617.0,1.e-6));
        }
        AddInfo(TEXT("Flatten preview verified on four tiles: first-hit plane locked, fixed target at 50% strength."));
    }
    Mode.Kind=EBrushKind::Sculpt;
    Mode.Finish(false);
    Mode.Collect(World);
    // 用户视口中央的近景与远景有高度差，验证下压时近景不会被旧代理遮住。
    const FVector Sample(86757.53, 27680.85, 17916.07);
    Mode.Paint(Sample, -500.0);
    bool bLowered = false;
    for (const auto& Tile : Mode.Tiles)
    {
        if (!Tile.Preview || Tile.Source->GetOwner()->GetActorLabel() != TEXT("地形_09_02")) continue;
        const auto* Original = Tile.Source->GetMesh();
        for (int32 Id : Original->VertexIndicesItr())
            if (Original->GetVertex(Id).Z - Tile.Preview->GetMesh()->GetVertex(Id).Z > 400.0) { bLowered = true; break; }
    }
    TestTrue(TEXT("中央地块按力度下压超过四米"), bLowered);
    bool bMasked = false;
    for (auto Weak : Mode.FarParts)
        if (auto* Part = Weak.Get(); Part && Part->Bounds.GetBox().IsInsideOrOnXY(Sample)) bMasked = true;
    TestTrue(TEXT("当前地块的旧远景被临时遮蔽"), bMasked);
    Mode.Finish(false);
    if (World->GetWorldSettings()->ActorHasTag(TEXT("群岛已并入大陆")))
    {
        // 在原双线屿落笔，岛面应只由大陆区块接收和预览。
        Mode.Collect(World);
        Mode.Paint(FVector(103200.0,-18800.0,974.1),200.0);
        int32 Modified=0;
        bool bMoved=false;
        for (const auto& Tile : Mode.Tiles)
            if (Tile.Preview)
            {
                ++Modified;
                if (Tile.Source->GetOwner()->GetActorLabel()!=TEXT("地形_09_02")) continue;
                const auto& Mesh=*Tile.Source->GetMesh();
                for(int32 Id:Mesh.VertexIndicesItr())
                    if(Tile.Preview->GetMesh()->GetVertex(Id).Z - Mesh.GetVertex(Id).Z > 190.0) { bMoved=true;break; }
            }
        TestEqual(TEXT("旧岛位置只有一块大陆地表接收笔印"),Modified,1);
        TestTrue(TEXT("统一后的岛面顶点发生抬升"),bMoved);
        Mode.Finish(false);
    }
    Mode.RestoreFarTiles();
    // 写回及撤销验证仅在专用测试进程执行，保护交互编辑器的历史记录。
    if (FParse::Param(FCommandLine::Get(), TEXT("ContinentBrushCommitTest")))
    {
        /** 独立测试视口，在给定像素落笔，不移动系统鼠标。 */
        struct FBrushViewport final : FDummyViewport
        {
            /** 从交点左侧开始拖动。 */
            int32 GetMouseX() const override { return 420; }
            /** 沿视口中线拖动。 */
            int32 GetMouseY() const override { return 512; }
        } View;
        FEditorViewportClient Client(&GLevelEditorModeTools());
        View.SetInitialSize(FIntPoint(1024, 1024));
        Client.Viewport = &View;
        ON_SCOPE_EXIT { Client.Viewport = nullptr; };
        // 海平面下连续转镜头，再向上悬停，检查源区块加载路径。
        Client.SetViewLocation(FVector(Center.X,Center.Y,-2000));
        Client.SetViewRotation(FRotator(65,0,0));
        const double StartNavigation=FPlatformTime::Seconds();
        for(int32 I=0;I<200;++I) Mode.CapturedMouseMove(&Client,&View,400+I,500);
        TestFalse(TEXT("导航不排队拾取"),Mode.PendingHover.IsSet());
        for(int32 I=0;I<200;++I) Mode.MouseMove(&Client,&View,400+I,500);
        TestTrue(TEXT("悬停合并至最后一个像素"),Mode.PendingHover.IsSet() && *Mode.PendingHover==FIntPoint(599,500));
        Mode.RefreshHover(&Client,&View,FIntPoint(599,500));
        TestTrue(TEXT("水下悬停不加载源区块"),Mode.Tiles.IsEmpty());
        AddInfo(FString::Printf(TEXT("Underwater: 200 captured motions, 200 hover motions and one scene query: %.2f ms"),(FPlatformTime::Seconds()-StartNavigation)*1000));
        Client.SetViewLocation(Center + FVector(0, 0, 16000));
        Client.SetViewRotation(FRotator(-90, 0, 0));
        TestTrue(TEXT("左键开始笔画"), Mode.InputKey(&Client, &View, EKeys::LeftMouseButton, IE_Pressed));
        TestTrue(TEXT("拖动跨过交点"), Mode.CapturedMouseMove(&Client, &View, 604, 512));
        TArray<FWorldPartitionReference> Pins;
        TArray<UMeshProviderModifier*> Sources;
        TArray<int32> IDs;
        TArray<FVector> Original, Expected;
        for (auto& Tile : Mode.Tiles)
        {
            if (!Tile.Preview || !Names.Contains(Tile.Source->GetOwner()->GetActorLabel())) continue;
            UMeshProviderModifier* Source = Tile.Source.Get();
            Pins.Emplace(World->GetWorldPartition(), Source->GetOwner()->GetActorGuid());
            const auto& T = Source->GetComponentTransform();
            for (int32 Id : Source->GetMesh()->VertexIndicesItr())
            {
                const FVector P = Source->GetMesh()->GetVertex(Id);
                if (FVector::Dist2D(T.TransformPosition(P), Center) > 1.0) continue;
                Sources.Add(Source);
                IDs.Add(Id);
                Original.Add(P);
                Expected.Add(Tile.Preview->GetMesh()->GetVertex(Id));
                break;
            }
        }
        TestEqual(TEXT("一次左键拖动覆盖四块"), Sources.Num(), 4);
        TestTrue(TEXT("松开左键提交"), Mode.InputKey(&Client, &View, EKeys::LeftMouseButton, IE_Released));
        for (int32 I = 0; I < Sources.Num(); ++I)
        {
            const FVector P = Sources[I]->GetMesh()->GetVertex(IDs[I]);
            TestTrue(TEXT("正式顶点采用笔画结果"), P.Equals(Expected[I], 1.e-6) && P.Z > Original[I].Z);
            const FVector W = Sources[I]->GetComponentTransform().TransformPosition(P);
            const FVector First = Sources[0]->GetComponentTransform().TransformPosition(Expected[0]);
            TestTrue(TEXT("松键后四块角点重合"), W.Equals(First, 1.e-6));
        }
        if (!Sources.IsEmpty())
        {
            GEditor->UndoTransaction();
            for (int32 I = 0; I < Sources.Num(); ++I)
                TestTrue(TEXT("一次撤销还原全部区块"), Sources[I]->GetMesh()->GetVertex(IDs[I]).Equals(Original[I], 1.e-6));
        }
        AddInfo(FString::Printf(TEXT("Viewport drag, release and undo checked on %d corner vertices"), Sources.Num()));
    }
    return true;
}
