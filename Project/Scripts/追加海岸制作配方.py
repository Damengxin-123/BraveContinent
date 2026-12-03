"""在 UE 编辑器中追加海岸冒险装备与补给，保留旧配方和现有编号。"""
import json
import unreal as u


def item(id_tag, count):
    """直接使用项目注册的物品标签。"""
    tag = u.GameplayTag()
    tag.import_text(f'(TagName="{id_tag}")')
    assert id_tag in tag.export_text(), id_tag
    return u.LxItemQuote(item_id_tag=tag, item_count=count)


def recipe(name, material, quantity, fee, yield_count=1):
    """按单次消耗和单次产出填写配方。"""
    return u.LxItemExchangeRecipe(
        costs=[item('物品.材料.' + material, quantity), item('物品.材料.货币.金币', fee)],
        reward=item(name, yield_count))


def extend(tree_name, plans, greeting):
    """跳过已追加的相同配方，遇到不同报价先停止，避免覆盖手动编辑。"""
    tree = u.load_asset('/Game/项目内容/功能资产/交互配置/' + tree_name)
    assert tree and isinstance(tree, u.LxInteractionTreeAsset)
    nodes = [n for n in u.ObjectIterator(u.LxInteractionTreeNodeData) if n.get_outer() == tree]
    entry = next(n for n in nodes if n.get_editor_property('type') == u.LxInteractionActionType.ENTRANCE)
    existing = {}
    for node in nodes:
        r = node.get_editor_property("item_exchange_recipe")
        if r.reward.item_count:
            existing[r.reward.item_id_tag.export_text()] = r.export_text()
    labels, missing = [], []
    for label, plan in plans.items():
        previous = existing.get(plan.reward.item_id_tag.export_text())
        if previous:
            assert previous == plan.export_text(), label
        else:
            labels.append(label)
            missing.append(plan)
    if missing:
        assert u.LxInteractionTreeAssetFactory.append_exchange_recipes(tree, missing, labels), tree_name
        entry.modify()
        entry.set_editor_property('npc_dialogue_text', greeting)
        assert u.EditorAssetLibrary.save_loaded_asset(tree, False), tree_name
    return len(existing) + len(missing)


equipment, supplies = {}, {}
for tier, prefix in enumerate(('海风', '琥珀', '星耀')):
    material = ('潮纹石', '林心琥珀', '星砂晶')[tier]
    for kind, slot in (('长剑', '武器.剑.单手剑'), ('法杖', '武器.法杖.单手法杖'),
                       ('猎弓', '武器.弓'), ('胸甲', '胸甲'), ('戒指', '饰品.戒指')):
        name = prefix + kind
        units = tier + (2 if kind == '戒指' else 3)
        gold = ((8, 18, 40) if kind == '戒指' else (12, 30, 60))[tier]
        equipment[name] = recipe(f'物品.装备.{slot}.{name}', material, units, gold)
    potion = ('海盐药露', '琥珀药露', '星砂药露')[tier]
    supplies[potion] = recipe('物品.消耗品.药剂.生命药剂.' + potion, material, 1, (4, 7, 12)[tier], 2)
supplies['箭矢'] = recipe('物品.消耗品.箭矢', '潮纹石', 1, 2, 16)
results = {
    '代工打造': extend('代工打造', equipment,
                   '城郊的潮纹石适合打海风装备。去南坡林地和狼脊高地时，带回林心琥珀和星砂晶，我能帮你换上更好的武器和护甲。'),
    '材料加工': extend('材料加工', supplies,
                   '除了冶炼矿锭，我还备了药露和箭矢。潮纹石换一束箭或两瓶药露。琥珀和星砂的药效更好。')
}
json.dumps(results, ensure_ascii=False)
