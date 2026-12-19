#include "LxExternalConfig.h"

#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "LxExternalAssetRows.h"
#include "LxARPG/LxSource/Model/Item/Crafting/LxEquipmentCraftingSettings.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntryTableConfig.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxCharacterBaseAttributeConfig.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentAssetRow.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"

namespace
{
    /** 外部角色属性保留数值与关联 ID，图标由资产表提供。 */
    struct FExternalCharacterConfig
    {
        /** 对应角色属性资产表的行名。 */
        FName AssetId;

        /** 从 JSON 读取的数值和展示文本。 */
        FLxCharacterBaseAttributeConfig Values;
    };

    /** 已读取的角色基础属性，键为原有角色 ID。 */
    TMap<FGameplayTag, FExternalCharacterConfig> CharacterConfigs;

    /** 编辑器蓝图可能在游戏开始前查询，首次查询时也会读取配置。 */
    bool bCharacterConfigsLoaded = false;

    /** 读取外部配置文件，解析为调用者需要的 JSON 对象或数组。 */
    template<typename JsonType>
    bool ReadConfigJson(const TCHAR* FileName, JsonType& OutJson, const TCHAR* Fallback = TEXT("原数据表"))
    {
        const FString Path = FPaths::ProjectContentDir() / TEXT("外部配置") / FileName;
        FString Json;
        if (FFileHelper::LoadFileToString(Json, *Path)
            && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), OutJson))
        {
            return true;
        }

        UE_LOG(LogTemp, Warning, TEXT("无法读取外部配置 %s，使用%s。"), *Path, Fallback);
        return false;
    }

    /** 统一读取外部行对象和资产配置 ID。 */
    bool ReadRow(const TSharedPtr<FJsonValue>& Value, const TSharedPtr<FJsonObject>*& OutRow, FName& OutAssetId)
    {
        FString Id;
        if (!Value->TryGetObject(OutRow) || !OutRow || !OutRow->IsValid()
            || !(*OutRow)->TryGetStringField(TEXT("AssetConfigId"), Id))
        {
            return false;
        }

        Id.TrimStartAndEndInline();
        OutAssetId = FName(*Id);
        return !OutAssetId.IsNone();
    }

    /** 复用现有配置行的数值字段，阻止 JSON 直接导入引擎资产及图标绑定。 */
    template<typename RowType>
    bool ParseValues(const TSharedRef<FJsonObject>& Json, RowType& OutValues)
    {
        bool bContainsAsset = false;
        const auto Import = FJsonObjectConverter::CustomImportCallback::CreateLambda(
            [&bContainsAsset](const TSharedPtr<FJsonValue>&, FProperty* Property, void*)
            {
                const FStructProperty* Struct = CastField<FStructProperty>(Property);
                if (Property->IsA<FObjectPropertyBase>()
                    || (Struct && Struct->Struct == FLxAttributeIconConfig::StaticStruct()))
                {
                    bContainsAsset = true;
                    return true;
                }
                return false;
            });
        return FJsonObjectConverter::JsonObjectToUStruct(Json, &OutValues, 0, CPF_Transient,
            false, nullptr, &Import) && !bContainsAsset;
    }

    /** 同一类型使用原结构和写入接口，现有词条工厂继续按 ID 创建运行对象。 */
    template<typename EntryType, void (*SetEntry)(const EntryType&)>
    bool LoadEntry(const TSharedRef<FJsonObject>& Row, TSet<FGameplayTag>& LoadedEntries)
    {
        EntryType Entry;
        const ELxEntryType ExpectedType = Entry.EntryType;
        if (!ParseValues(Row, Entry) || Entry.EntryType != ExpectedType
            || !Entry.EntryID.MatchesTag(LxTag_Entry) || Entry.EntryID == LxTag_Entry
            || LoadedEntries.Contains(Entry.EntryID))
        {
            return false;
        }

        SetEntry(Entry);
        LoadedEntries.Add(Entry.EntryID);
        return true;
    }

    /** 按外部行的类型选择原词条结构；外部字段由相应结构进行解析。 */
    bool LoadEntryRow(const TSharedRef<FJsonObject>& Row, TSet<FGameplayTag>& LoadedEntries)
    {
        FString TypeName;
        if (!Row->TryGetStringField(TEXT("EntryType"), TypeName))
        {
            return false;
        }

        const auto Type = static_cast<ELxEntryType>(StaticEnum<ELxEntryType>()->GetValueByNameString(TypeName));
        switch (Type)
        {
        case ELxEntryType::AttributeGain:
            return LoadEntry<FLxEntryAttributeGain, LxEntryConfig::SetAttributeGainEntryData>(Row, LoadedEntries);
        case ELxEntryType::AttributeInfluence:
            return LoadEntry<FLxEntryAttributeInfluence, LxEntryConfig::SetAttributeInfluenceEntryData>(Row, LoadedEntries);
        case ELxEntryType::AttributeRecovery:
            return LoadEntry<FLxEntryAttributeRecovery, LxEntryConfig::SetAttributeRecoveryEntryData>(Row, LoadedEntries);
        case ELxEntryType::ChangeState:
            return LoadEntry<FLxEntryChangeState, LxEntryConfig::SetChangeStateEntryData>(Row, LoadedEntries);
        case ELxEntryType::CreateBuff:
            return LoadEntry<FLxEntryCreateBuff, LxEntryConfig::SetCreateBuffEntryData>(Row, LoadedEntries);
        case ELxEntryType::MultiTarget:
            return LoadEntry<FLxEntryMultiTarget, LxEntryConfig::SetMultiTargetEntryData>(Row, LoadedEntries);
        case ELxEntryType::DisplayText:
            return LoadEntry<FLxEntryDisplayText, LxEntryConfig::SetDisplayTextEntryData>(Row, LoadedEntries);
        case ELxEntryType::GrantSkill:
            return LoadEntry<FLxEntryGrantSkill, LxEntryConfig::SetGrantSkillEntryData>(Row, LoadedEntries);
        case ELxEntryType::GrantProfession:
            return LoadEntry<FLxEntryGrantProfession, LxEntryConfig::SetGrantProfessionEntryData>(Row, LoadedEntries);
        case ELxEntryType::Damage:
            return LoadEntry<FLxEntryDamage, LxEntryConfig::SetDamageEntryData>(Row, LoadedEntries);
        default:
            return false;
        }
    }

    /** 按用途加载并校验编辑器中配置的数据表。 */
    template<typename RowType>
    UDataTable* LoadAssetTable(const TSoftObjectPtr<UDataTable>& Reference)
    {
        if (Reference.IsNull())
        {
            return nullptr;
        }

        UDataTable* Table = Reference.LoadSynchronous();
        if (Table && Table->GetRowStruct() == RowType::StaticStruct())
        {
            return Table;
        }

        UE_LOG(LogTemp, Error, TEXT("外部配置资产表不存在或行结构不匹配：%s。"), *Reference.ToString());
        return nullptr;
    }

    /** 将装备表绑定的图标、可选手持模型和持有配置传给现有装备系统。 */
    bool BindAssets(FLxEquipmentInformation& Item, const FLxEquipmentAssetRow& Assets)
    {
        // 旧配置用装备枚举的占位值表示没有可穿戴部位的背包扩展。
        if (Item.EquipmentType > ELxEquipmentType::TwoHandedWeapon
            || (!Assets.Mesh.IsNull() && Assets.VisualDefinition.IsNull()))
        {
            return false;
        }

        Item.ItemIcon = Assets.Icon;
        Item.ResolvedAssetMesh = Assets.Mesh;
        Item.VisualDefinition = Assets.VisualDefinition;
        return true;
    }

    /** 消耗品、材料和增益只需要关联图标。 */
    bool BindAssets(FLxItemInformationBase& Item, const FLxItemAssetRow& Assets)
    {
        Item.ItemIcon = Assets.Icon;
        return true;
    }

    /** 技能物品沿用现有流程资产和运行时执行对象。 */
    bool BindAssets(FLxSkillItemInformation& Item, const FLxItemAssetRow& Assets)
    {
        if (!Assets.SkillFlow)
        {
            return false;
        }

        Item.ItemIcon = Assets.Icon;
        Item.SkillFlow = Assets.SkillFlow;
        return true;
    }

    /** 逐行加载某类物品，有效外部定义覆盖同 ID 的旧表行。 */
    template<typename ItemType, typename AssetType>
    void LoadItemRows(const TCHAR* FileName, const UDataTable* AssetTable,
        void (*SetItem)(const ItemType&))
    {
        TArray<TSharedPtr<FJsonValue>> Rows;
        if (!AssetTable || !ReadConfigJson(FileName, Rows))
        {
            return;
        }

        const ItemType Defaults;
        TSet<FGameplayTag> LoadedItems;
        for (int32 Index = 0; Index < Rows.Num(); ++Index)
        {
            const TSharedPtr<FJsonObject>* Row = nullptr;
            FName AssetId;
            ItemType Item;
            if (!ReadRow(Rows[Index], Row, AssetId) || !ParseValues(Row->ToSharedRef(), Item)
                || !Item.ItemIDTag.MatchesTag(Defaults.ItemIDTag) || Item.ItemIDTag == Defaults.ItemIDTag
                || Item.ItemType != Defaults.ItemType || LoadedItems.Contains(Item.ItemIDTag))
            {
                UE_LOG(LogTemp, Error, TEXT("%s 第 %d 行的物品配置无效或 ID 重复，保留已加载的定义。"), FileName, Index + 1);
                continue;
            }

            const AssetType* Assets = AssetTable->FindRow<AssetType>(AssetId, FileName, false);
            if (!Assets || !BindAssets(Item, *Assets))
            {
                UE_LOG(LogTemp, Error, TEXT("%s 的物品 %s 使用了缺失或无效的资产配置 %s。"),
                    FileName, *Item.ItemIDTag.ToString(), *AssetId.ToString());
                continue;
            }

            SetItem(Item);
            LoadedItems.Add(Item.ItemIDTag);
        }

        UE_LOG(LogTemp, Log, TEXT("外部配置 %s 已加载 %d/%d 条物品。"), FileName, LoadedItems.Num(), Rows.Num());
    }

    /** 将属性资产表中的图标应用到相应属性，资源属性还可绑定恢复和输出图标。 */
    bool BindAttributeIcons(FLxCharacterBaseAttributeConfig& Config, const FLxCharacterAttributeAssetRow& Assets)
    {
        for (TFieldIterator<FStructProperty> It(FLxCharacterBaseAttributeConfig::StaticStruct()); It; ++It)
        {
            const FStructProperty& Property = **It;
            if (!Property.Struct->IsChildOf(FLxCharacterAttributeCommonData::StaticStruct()))
            {
                continue;
            }

            auto* Attribute = Property.ContainerPtrToValuePtr<FLxCharacterAttributeCommonData>(&Config);
            const FLxCharacterAttributeIcons* Icons = Assets.AttributeIcons.Find(Attribute->AttributeIDTag.GetTagName());
            // 旧角色资产表只配置了攻速图标。施法速度可独立配置，未指定时共用该图标。
            if (!Icons && Attribute->AttributeIDTag == LxTag_Attribute_Combat_CastSpeed)
                Icons = Assets.AttributeIcons.Find(LxTag_Attribute_Combat_AttackSpeed.GetTag().GetTagName());
            if (!Icons)
            {
                UE_LOG(LogTemp, Error, TEXT("角色 %s 的资产配置缺少属性图标条目 %s。"),
                    *Config.CharacterTag.ToString(), *Attribute->AttributeIDTag.ToString());
                return false;
            }

            Attribute->ShowInfo.IconConfig = Icons->Icon;
            if (Property.Struct == FLxResourceAttributeData::StaticStruct())
            {
                auto* Resource = static_cast<FLxResourceAttributeData*>(Attribute);
                Resource->RecoveryIconConfig = Icons->RecoveryIcon;
                Resource->OutputIconConfig = Icons->OutputIcon;
            }
        }
        return true;
    }
}

void LxExternalConfig::ReloadGameplaySettings()
{
    LxEquipmentCrafting::SetSettings({});
    const TCHAR* FileName = TEXT("游戏设定.json");
    TSharedPtr<FJsonObject> Json;
    if (!ReadConfigJson(FileName, Json, TEXT("内置打造规则")))
    {
        return;
    }

    const TSharedPtr<FJsonObject>* Crafting = nullptr;
    if (!Json->TryGetObjectField(TEXT("EquipmentCrafting"), Crafting))
    {
        UE_LOG(LogTemp, Warning, TEXT("%s 的 EquipmentCrafting 不是对象，使用内置打造规则。"), FileName);
        return;
    }

    bool bValidIntegerFields = true;
    const auto ValidateInteger = FJsonObjectConverter::CustomImportCallback::CreateLambda(
        [&bValidIntegerFields](const TSharedPtr<FJsonValue>& Value, FProperty* Property, void*)
        {
            const auto* NumericProperty = CastField<FNumericProperty>(Property);
            if (NumericProperty && NumericProperty->IsInteger())
            {
                double Number;
                if (Value->Type != EJson::Number || !Value->TryGetNumber(Number) || !FMath::IsFinite(Number)
                    || Number < 0.0 || Number >= MAX_int32 || FMath::FloorToDouble(Number) != Number)
                {
                    bValidIntegerFields = false;
                    return true;
                }
            }
            return false;
        });
    FLxEquipmentCraftingSettings Settings;
    TArray<FJsonImportDiagnostic> Diagnostics;
    if (!FJsonObjectConverter::JsonObjectToUStruct(Crafting->ToSharedRef(), &Settings, 0, 0,
        false, nullptr, &ValidateInteger, &Diagnostics) || !bValidIntegerFields || !Diagnostics.IsEmpty()
        || !LxEquipmentCrafting::SetSettings(Settings))
    {
        UE_LOG(LogTemp, Warning, TEXT("%s 包含无效的打造参数，使用内置打造规则。"), FileName);
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("外部配置 %s 已加载装备打造规则。"), FileName);
}

void LxExternalConfig::LoadEntries()
{
    const TCHAR* FileName = TEXT("物品词条.json");
    TArray<TSharedPtr<FJsonValue>> Rows;
    if (!ReadConfigJson(FileName, Rows))
    {
        return;
    }

    TSet<FGameplayTag> LoadedEntries;
    for (int32 Index = 0; Index < Rows.Num(); ++Index)
    {
        const TSharedPtr<FJsonObject>* Row = nullptr;
        if (!Rows[Index]->TryGetObject(Row) || !Row || !Row->IsValid()
            || !LoadEntryRow(Row->ToSharedRef(), LoadedEntries))
        {
            UE_LOG(LogTemp, Warning, TEXT("%s 第 %d 行的词条类型或 ID 无效、重复，保留已加载的定义。"), FileName, Index + 1);
        }
    }
    UE_LOG(LogTemp, Log, TEXT("外部配置 %s 已加载 %d/%d 条词条。"), FileName, LoadedEntries.Num(), Rows.Num());
}

UDataTable* LxExternalConfig::LoadItems()
{
    const ULxGameSettings& Settings = *GetDefault<ULxGameSettings>();
    const UDataTable* EquipmentAssets = LoadAssetTable<FLxEquipmentAssetRow>(Settings.EquipmentAssetTable);
    UDataTable* ItemAssets = LoadAssetTable<FLxItemAssetRow>(Settings.ItemAssetTable);

    LoadItemRows<FLxEquipmentInformation, FLxEquipmentAssetRow>(TEXT("装备物品.json"), EquipmentAssets, LxItemConfig::SetEquipmentItemData);
    LoadItemRows<FLxConsumableInformation, FLxItemAssetRow>(TEXT("消耗物品.json"), ItemAssets, LxItemConfig::SetConsumableItemData);
    LoadItemRows<FLxMaterialInformation, FLxItemAssetRow>(TEXT("材料物品.json"), ItemAssets, LxItemConfig::SetMaterialItemData);
    LoadItemRows<FLxBuffInformation, FLxItemAssetRow>(TEXT("增益物品.json"), ItemAssets, LxItemConfig::SetBuffItemData);
    LoadItemRows<FLxSkillItemInformation, FLxItemAssetRow>(TEXT("技能物品.json"), ItemAssets, LxItemConfig::SetSkillItemData);
    return ItemAssets;
}

void LxExternalConfig::ReloadCharacterAttributes()
{
    bCharacterConfigsLoaded = true;
    CharacterConfigs.Reset();

    const UDataTable* AssetTable =
        LoadAssetTable<FLxCharacterAttributeAssetRow>(GetDefault<ULxGameSettings>()->CharacterAttributeAssetTable);
    const TCHAR* FileName = TEXT("角色基础属性.json");
    TArray<TSharedPtr<FJsonValue>> Rows;
    if (!AssetTable || !ReadConfigJson(FileName, Rows))
    {
        return;
    }

    for (int32 Index = 0; Index < Rows.Num(); ++Index)
    {
        const TSharedPtr<FJsonObject>* Row = nullptr;
        FExternalCharacterConfig Config;
        if (!ReadRow(Rows[Index], Row, Config.AssetId) || !ParseValues(Row->ToSharedRef(), Config.Values)
            || !Config.Values.CharacterTag.IsValid() || CharacterConfigs.Contains(Config.Values.CharacterTag)
            || !AssetTable->GetRowMap().Contains(Config.AssetId))
        {
            UE_LOG(LogTemp, Error, TEXT("%s 第 %d 行的角色属性、角色 ID 或资产配置 ID 无效。"), FileName, Index + 1);
            continue;
        }

        CharacterConfigs.Add(Config.Values.CharacterTag, MoveTemp(Config));
    }

    UE_LOG(LogTemp, Log, TEXT("外部配置 %s 已加载 %d/%d 条角色。"), FileName, CharacterConfigs.Num(), Rows.Num());
}

bool LxExternalConfig::GetCharacterAttributes(FGameplayTag CharacterId, FLxCharacterBaseAttributeConfig& OutConfig)
{
    if (!bCharacterConfigsLoaded)
    {
        ReloadCharacterAttributes();
    }

    const FExternalCharacterConfig* Config = CharacterConfigs.Find(CharacterId);
    if (!Config)
    {
        return false;
    }

    const UDataTable* Table =
        LoadAssetTable<FLxCharacterAttributeAssetRow>(GetDefault<ULxGameSettings>()->CharacterAttributeAssetTable);
    const auto* Assets = Table ? Table->FindRow<FLxCharacterAttributeAssetRow>(Config->AssetId, TEXT("加载角色属性资产")) : nullptr;
    FLxCharacterBaseAttributeConfig Resolved = Config->Values;
    if (!Assets || !BindAttributeIcons(Resolved, *Assets))
    {
        return false;
    }

    OutConfig = MoveTemp(Resolved);
    return true;
}
