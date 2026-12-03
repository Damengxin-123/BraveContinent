#include "LxSkillBackpackComponent.h"

#include "LxRuneSkillCompiler.h"
#include "LxRuneEconomy.h"
#include "TimerManager.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "UObject/StrongObjectPtr.h"
#include "LxARPG/LxSource/Model/Content/Logic/LxCharacterContentComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"

ULxSkillItem* ULxSkillBackpackModule::FindRuneSkill(FGuid Id) const
{
	if (!Id.IsValid()) return nullptr;
	for (ULxSkillItem* Item : SkillItemList)
	{
		if (Item && Item->GetRuneSkillId() == Id && Item->ItemIsValid()) return Item;
	}
	return nullptr;
}

const FLxRuneSkillRecipe* ULxSkillBackpackModule::FindRuneRecipe(FGuid Id) const
{
	return AppliedRuneRecipes.Find(Id);
}

TArray<FLxRuneDisplayData> ULxSkillBackpackModule::GetLearnedRunes() const
{
	return LxRuneSkill::ListLearned(RuneBook.Learned);
}

bool ULxSkillBackpackModule::LearnRune(FName RuneId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !LxRuneSkill::IsKnownRune(RuneId)) return false;
	if (LxRuneSkill::IsLearnedRune(RuneId, RuneBook.Learned)) return true;
	RuneBook.Learned.Add(RuneId);
	OnDataChange.Broadcast();
	GetOwner()->ForceNetUpdate();
	return true;
}

void ULxSkillBackpackModule::ScheduleRuneIntake()
{
	if (GetWorld() && !IntakeTimer.IsValid())
		IntakeTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::ProcessRuneIntake);
}

void ULxSkillBackpackModule::ProcessRuneIntake()
{
	IntakeTimer.Invalidate();
	auto* Bag = GetContentComponent()->GetBackpackModule();
	if (!Bag || !GetOwner()) return;
	if (GetOwner()->HasAuthority())
	{
		TMap<FGameplayTag, int32> Scrolls;
		for (ULxItemSlotData* Slot : Bag->GetAllItems())
		{
			auto* Item = Slot ? Slot->GetItem() : nullptr;
			if (Item && LxRuneSkill::IsKnownRune(LxRuneEconomy::ReadScroll(Item->ItemIDTag())))
				Scrolls.FindOrAdd(Item->ItemIDTag()) += Item->ItemCount();
		}
		for (const auto& Pair : Scrolls)
		{
			const FName Id = LxRuneEconomy::ReadScroll(Pair.Key);
			const bool bNew = !LxRuneSkill::IsLearnedRune(Id, RuneBook.Learned);
			const int32 Surplus = Pair.Value - (bNew ? 1 : 0);
			const TArray<FLxItemQuote> Cost = {FLxItemQuote(Pair.Key, Pair.Value)};
			const bool bAccepted = Surplus > 0
				? LxSafeItemOperations::ExchangeBackpackItems(this, Bag, Cost, FLxItemQuote(LxRuneEconomy::Crystal(), Surplus))
				: LxSafeItemOperations::SpendBackpackItems(this, Bag, Cost);
			if (bAccepted && bNew) LearnRune(Id);
		}
	}
	OnDataChange.Broadcast();
}

int64 ULxSkillBackpackModule::CrystalBalance() const
{
	const auto* Content = GetContentComponent();
	auto* Bag = Content ? Content->GetBackpackModule() : nullptr;
	int64 Total = 0;
	if (Bag)
		for (ULxItemSlotData* Slot : Bag->GetAllItems())
			if (auto* Item = Slot ? Slot->GetItem() : nullptr; Item && Item->ItemIDTag() == LxRuneEconomy::Crystal())
				Total += Item->ItemCount();
	return Total;
}

namespace
{
	/** 按有序孔位的最少插入、移除和替换计算费用，避免一次插入把后续各列重复计费。 */
	template<typename T, typename Weight, typename Difference>
	int32 EditCost(const TArray<T>& Old, const TArray<T>& Next, Weight Size, Difference Change)
	{
		TArray<int32> Row;
		Row.Add(0);
		for (const auto& V : Next) Row.Add(Row.Last() + Size(V));
		for (const auto& V : Old)
		{
			int32 Diagonal = Row[0];
			Row[0] += Size(V);
			for (int32 J = 1; J < Row.Num(); ++J)
			{
				const int32 Above = Row[J];
				Row[J] = FMath::Min3(Above + Size(V), Row[J-1] + Size(Next[J-1]), Diagonal + Change(V, Next[J-1]));
				Diagonal = Above;
			}
		}
		return Row.Last();
	}
}

int32 ULxSkillBackpackModule::CrystalCost(const FLxRuneSkillRecipe& Draft) const
{
	const auto* Previous = FindRuneRecipe(Draft.Id);
	const TArray<FLxRuneSkillStage> Empty;
	const auto Weight = [](const FLxRuneSkillStage& S) { return 2 + S.Modifiers.Num(); };
	const auto Difference = [](const FLxRuneSkillStage& A, const FLxRuneSkillStage& B)
	{
		return (A.Effect == B.Effect ? 0 : 2) + EditCost(A.Modifiers, B.Modifiers,
			[](FName) { return 1; }, [](FName X, FName Y) { return X == Y ? 0 : 1; });
	};
	const int32 Cost = EditCost(Previous ? Previous->Stages : Empty, Draft.Stages, Weight, Difference);
	return Cost == 0 && Previous && Previous->Name != Draft.Name.TrimStartAndEnd() ? 1 : Cost;
}

void ULxSkillBackpackModule::GrantProfessionRunes(FGameplayTag Profession)
{
	const FName Id = Profession.GetTagName();
	if (Id == TEXT("职业.战斗.战士.见习战士")) { LearnRune(TEXT("FleetFoot")); LearnRune(TEXT("FleetStride")); }
	if (Id == TEXT("职业.战斗.魔法师.见习魔法师")) LearnRune(TEXT("ExtraProjectilesI"));
	if (Id == TEXT("职业.战斗.魔法师.初级魔法师")) { LearnRune(TEXT("Ray")); LearnRune(TEXT("RayWidthI")); }
	if (Id == TEXT("职业.战斗.魔法师.中级魔法师")) { LearnRune(TEXT("WindWings")); LearnRune(TEXT("RayLengthI")); }
	if (Id == TEXT("职业.战斗.魔法师.高级魔法师")) { LearnRune(TEXT("StrongWings")); LearnRune(TEXT("SolarLance")); }
}

bool ULxSkillBackpackModule::RequestRuneSkill(const FLxRuneSkillRecipe& Recipe, FGuid RequestId)
{
	if (!GetOwner() || !GetContentComponent() || !RequestId.IsValid()) return false;
	if (GetOwner()->HasAuthority())
	{
		const FText Error = CommitRuneSkill(Recipe);
		OnRuneSkillSubmitted.Broadcast(RequestId, Error);
	}
	else GetContentComponent()->ServerCommitRuneSkill(Recipe, RequestId);
	return true;
}

FText ULxSkillBackpackModule::CommitRuneSkill(FLxRuneSkillRecipe Recipe)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
		return NSLOCTEXT("RuneSkill", "MissingOwner", "角色尚未准备好。");

	if (bCommittingRune) return FText::FromString(TEXT("技能正在封装。"));
	TGuardValue<bool> CommitGuard(bCommittingRune, true);
	FText Error;
	if (!LxRuneSkill::Validate(Recipe, RuneBook.Learned, true, Error)) return Error;
	const int32 Cost = CrystalCost(Recipe);
	Recipe.Name.TrimStartAndEndInline();
	FLxRuneSkillBook Next = RuneBook;
	if (Recipe.Id.IsValid())
	{
		FLxRuneSkillRecipe* Old = Next.Recipes.FindByPredicate([&Recipe](const FLxRuneSkillRecipe& Value) { return Value.Id == Recipe.Id; });
		if (!Old) return NSLOCTEXT("RuneSkill", "MissingRecipe", "找不到要编辑的技能。");
		*Old = MoveTemp(Recipe);
	}
	else
	{
		if (Next.Recipes.Num() >= LxRuneSkill::MaxRecipes)
			return NSLOCTEXT("RuneSkill", "RecipeLimit", "技能背包最多可封装 64 项自制技能。");
		Recipe.Id = FGuid::NewGuid();
		Next.Recipes.Add(MoveTemp(Recipe));
	}
	if (!ApplyRuneBook(Next, true, Error, Cost)) return Error;
	GetOwner()->ForceNetUpdate();
	return FText::GetEmpty();
}

bool ULxSkillBackpackModule::RestoreRuneBook(const FLxRuneSkillBook& Book, bool bApply)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	FText Error;
	FLxRuneSkillBook Migrated = Book;
	if (Migrated.AcquisitionVersion < 1)
	{
		LxRuneSkill::MigrateStarterRunes(Migrated.Learned);
		Migrated.AcquisitionVersion = 1;
	}
	if (!ApplyRuneBook(Migrated, bApply, Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("无法恢复符文技能：%s"), *Error.ToString());
		return false;
	}
	return true;
}

void ULxSkillBackpackModule::OnRep_RuneBook()
{
	FText Error;
	if (!ApplyRuneBook(RuneBook, true, Error))
		UE_LOG(LogTemp, Warning, TEXT("无法同步符文技能：%s"), *Error.ToString());
}

bool ULxSkillBackpackModule::ApplyRuneBook(const FLxRuneSkillBook& Book, bool bApply, FText& Error, int32 Cost)
{
	if (Book.Recipes.Num() > LxRuneSkill::MaxRecipes || Book.Learned.Num() > 64)
	{
		Error = NSLOCTEXT("RuneSkill", "BookLimit", "角色符文记录超出容量。");
		return false;
	}
	TSet<FName> LearnedSet;
	for (FName Rune : Book.Learned)
	{
		if (!LxRuneSkill::IsKnownRune(Rune) || LearnedSet.Contains(Rune))
		{
			Error = NSLOCTEXT("RuneSkill", "InvalidLearned", "角色符文记录含未知或重复技术。");
			return false;
		}
		LearnedSet.Add(Rune);
	}

	/** 暂存编译完成的变更，所有配方验证完毕后才更新实际物品。 */
	struct FPreparedSkill
	{
		/** 对应的背包物品。 */
		TStrongObjectPtr<ULxSkillItem> Item;
		/** 由配方生成的运行流程。 */
		TStrongObjectPtr<ULxSkillFlowAsset> Flow;
		/** 由同一流程生成的界面说明。 */
		FText Description;
		/** 更新目标是否是新物品。 */
		bool bNew = false;
	};

	TMap<FGuid, FPreparedSkill> Prepared;
	TMap<FGuid, FLxRuneSkillRecipe> NextApplied;
	for (const FLxRuneSkillRecipe& Recipe : Book.Recipes)
	{
		if (!Recipe.Id.IsValid() || NextApplied.Contains(Recipe.Id))
		{
			Error = NSLOCTEXT("RuneSkill", "RecipeIdentity", "自制技能标识无效或重复。");
			return false;
		}
		if (!LxRuneSkill::Validate(Recipe, Book.Learned, true, Error)) return false;
		NextApplied.Add(Recipe.Id, Recipe);
		if (const auto* Old = AppliedRuneRecipes.Find(Recipe.Id); Old && *Old == Recipe) continue;

		FPreparedSkill& Skill = Prepared.Add(Recipe.Id);
		ULxSkillItem* Existing = FindRuneSkill(Recipe.Id);
		Skill.bNew = Existing == nullptr;
		Skill.Item.Reset(Existing ? Existing : NewObject<ULxSkillItem>(this));
		Skill.Flow.Reset(LxRuneSkill::Compile(Skill.Item.Get(), Recipe, Skill.Description, Error));
		if (!Skill.Flow.IsValid()) return false;
	}
	if (!bApply) return true;
	if (Cost > 0)
	{
		auto* Bag = GetContentComponent()->GetBackpackModule();
		if (!Bag || !LxSafeItemOperations::SpendBackpackItems(this, Bag, {FLxItemQuote(LxRuneEconomy::Crystal(), Cost)}))
		{
			Error = FText::Format(NSLOCTEXT("RuneSkill","InsufficientCrystal","封装需要 {0} 枚符文水晶，当前材料不足。"), Cost);
			return false;
		}
	}

	TArray<TObjectPtr<ULxSkillItem>> Removed;
	SkillItemList.RemoveAll([&NextApplied, &Removed](ULxSkillItem* Item)
	{
		if (!Item || !Item->GetRuneSkillId().IsValid() || NextApplied.Contains(Item->GetRuneSkillId())) return false;
		Removed.Add(Item);
		return true;
	});
	if (&Book != &RuneBook) RuneBook = Book;
	AppliedRuneRecipes = MoveTemp(NextApplied);
	bool bRebuild = !Removed.IsEmpty();
	for (const FLxRuneSkillRecipe& Recipe : RuneBook.Recipes)
	{
		FPreparedSkill* Skill = Prepared.Find(Recipe.Id);
		if (!Skill) continue;
		Skill->Item->SetRuneSkill(Recipe.Id, FText::FromString(Recipe.Name), Skill->Description,
			LxRuneSkill::LoadIcon(Recipe.Stages[0].Effect), Skill->Flow.Get());
		if (Skill->bNew)
		{
			SkillItemList.Add(Skill->Item.Get());
			bRebuild = true;
		}
	}
	if (bRebuild) RebuildSkillItemSlots();
	for (ULxSkillItem* Item : Removed) Item->InvalidateSkillItem();
	for (const auto& Pair : Prepared)
	{
		if (!Pair.Value.bNew) Pair.Value.Item->BroadcastItemCountChanged();
	}
	OnDataChange.Broadcast();
	return true;
}
