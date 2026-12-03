"""通过 UE 编辑器建立海岸巡行系列，并挂到主关卡已有的村长和铁匠。"""
import unreal as u
import json

folder = '/Game/项目内容/功能资产/'
series_id = '任务.海岸巡行'
assets = u.EditorAssetLibrary
factory = u.LxQuestSeriesAssetFactory
registry = u.load_asset(folder + '数据表格/任务表格/表格_任务系列索引')
assert not isinstance(registry, u.CompositeDataTable)
defs, links, replies = [], [], {}
missions = {'村长': [], '铁匠': []}
material = ['物品.材料.' + n for n in ('潮纹石', '林心琥珀', '星砂晶')]
potion = ['物品.消耗品.药剂.生命药剂.' + n for n in ('海盐药露', '琥珀药露', '星砂药露')]
arrow = '物品.消耗品.箭矢'
trophy = '物品.装备.饰品.戒指.守灯人指环'
starter = '物品.装备.武器.剑.单手剑.村里最好的剑'


def tag(name):
    """核对标签已在本次编辑器启动时加载。"""
    value = u.GameplayTag()
    value.import_text('(TagName="' + name + '")')
    assert name in value.export_text(), name
    return value


def quest_id(name):
    """使用不随显示文字或排序改变的存档标识。"""
    return tag(series_id + '.' + name)


def gear(prefix):
    """所有路线均可用自己的武器、防具或戒指完成换装。"""
    return ['物品.装备.' + slot + '.' + prefix + kind for slot, kind in (
        ('武器.剑.单手剑','长剑'), ('武器.法杖.单手法杖','法杖'),
        ('武器.弓','猎弓'), ('胸甲','胸甲'), ('饰品.戒指','戒指'))]


def add(name, before, tier, story, goal, count, targets, instruction, reply, xp, gold, gifts=(), side=False):
    """填写单个委托的目标、回报和并行或串行的前置关系。"""
    owner = '铁匠' if side else '村长'
    items = list(gifts) + [('物品.材料.货币.金币', gold)]
    node = u.LxQuestNodeDefinition(
        quest_id=quest_id(name), developer_name=name, display_name=name,
        display_description=('工坊委托' if side else '海岸巡行') + ' · ' + story,
        quest_content=instruction + ' 向' + owner + '提交。',
        goal=getattr(u.LxQuestGoal, goal), goal_count=count, field_tier=tier,
        goal_items=[tag(n) for n in targets], combat_experience=xp,
        reward_item_list=[u.LxItemQuote(item_id_tag=tag(n), item_count=v) for n, v in items])
    if name == '巡行名册':
        node.reward_profession = tag('职业.战斗.海岸游侠')
    defs.append(node)
    missions[owner].append(name)
    replies[name] = reply
    for parent in before.split():
        link = u.LxQuestNodeLink()
        link.set_editor_properties(dict(from_quest_id=quest_id(parent), to_quest_id=quest_id(name)))
        links.append(link)


add('巡行名册','',1,'山道的灯已经暗了三夜。村长正在招募巡行者陪工匠上山。','DIALOGUE',1,[],
    '从城门外的出生点朝小地图东面进城，约 44.00 米可见村长。选择“提交 · 巡行名册”，领取海岸游侠职业、长剑和药露。',
    '名册上有你了。打开技能背包（默认 P），把风行矢拖到快捷栏，按数字键选中，用鼠标左键施放。它不消耗箭矢。',40,12,[(starter,1),(potion[0],2)])
add('守住草径','巡行名册',1,'灯油车还停在城门下，先让车夫有路可走。','FIELD_KILL',8,[],
    '从城门向小地图南方走，在城郊草地击败 8 只 1 至 4 级怪。拾取潮纹石和金币。可先去铁匠处接工坊委托。',
    '灯油车出发了。城里的代工铁匠正等你挑第一件海风装备。',90,14,[(material[0],3)])
add('海风初装','守住草径',1,'代工铁匠会把潮纹石磨出细槽，让海风从甲片间穿过。','EQUIP',1,gear('海风'),
    '在铁匠旁找“委托打造”，制作并穿戴任一海风装备。已有的也算。想学魔法可找铁匠。',
    '林地还有两件事，两个委托可以一起接。记得捡起怪物掉的琥珀。',50,18,[(potion[1],2)])
add('林地护送','海风初装',2,'赶在运送灯罩的队伍出发前，把南坡的兽群赶离商道。','FIELD_KILL',12,[],
    '从城门向南约 90.00 米，在南坡林地击败 12 只 5 至 8 级怪。和“琥珀灯芯”一起做。',
    '工匠们能进林地了。还有灯芯的样品要验，两件事都办好就来换装。',240,30)
add('琥珀灯芯','海风初装',2,'树脂里的金色细纹能导光，工匠要照着它切磨灯芯。','COLLECT',4,[material[1]],
    '拾取南坡林地怪物掉落的林心琥珀，背包内集齐 4 颗即可。达标后可直接用来打造。',
    '这光能穿过海雾。样品留给你，去工坊试试琥珀系列吧。',110,20)
add('行装换季','林地护送 琥珀灯芯',2,'云层遮住了最后一段山道，该换上适合登高的行装了。','EQUIP',1,gear('琥珀'),
    '找代工铁匠，用林心琥珀制作并穿戴任一琥珀装备。长剑、猎弓、法杖、胸甲或戒指都可以。',
    '山脊上的怪物更强。把新技能放进快捷栏，顺路去铁匠处看看新的委托。',170,36,[(potion[2],2)])
add('重开山道','行装换季',3,'修灯队听到了狼嚎。沿山道逐段清出一条安全的归路。','FIELD_KILL',16,[],
    '沿南坡继续向南，在狼脊高地击败 16 只 9 至 12 级怪。先从边缘营地逐个引出，拾取星砂晶。',
    '观灯台就在前面了。先用星砂晶打件好装备，再去对付头目。',260,60,[(material[2],5)])
add('星耀行装','重开山道',3,'铸在装备上的星砂能映出山道上的灯光。','EQUIP',1,gear('星耀'),
    '在代工铁匠处制作并穿戴任一星耀装备。建议优先换武器或胸甲。',
    '你已准备好挑战头目。游侠达到 12 级后，记得把流星雨放上快捷栏。',220,48,[(potion[2],3)])
add('狼脊决战','星耀行装',3,'赶走最后的威胁，让山上的灯重新照见海港。','ELITE_KILL',1,[],
    '击败 1 只高地头目或首领。城门南偏东约 123.00 米有灰狼首领，也可往南偏西找头目。',
    '从港口到狼脊，三盏灯都亮了。戴上这枚守灯人指环吧，山道上的人会记得你。',50,90,[(trophy,1)])

add('随身药箱','巡行名册',1,'新药露换了瓶口，想请你在路上试试。','USE',1,potion,
    '受伤后在背包使用 1 瓶药露。用完可在材料加工师处补充。三种药露都算。',
    '带上备用的两瓶。遇到头目时，可把药露也放上快捷栏。',15,4,[(potion[0],2)],True)
add('北岸巡哨','巡行名册',1,'巡哨发现了比寻常野兽大得多的脚印。','ELITE_KILL',1,[],
    '击败 1 只城郊头目。城门北偏东约 109.00 米有固定营地，建议换上海风装备再去。',
    '北岸平安了。把这几颗潮纹石拿去打一枚戒指吧。',20,8,[(material[0],2)],True)
add('破营试锋','海风初装',2,'南坡的野兽跟随头目出没，清理头目能让伐木工安心。','ELITE_KILL',1,[],
    '击败 1 只南坡头目。沿城门东南方向走约 116.00 米，有一处固定营地。',
    '我会告诉伐木工，明日可以复工了。',30,18,[(material[1],3)],True)
add('弓手补给','海风初装',2,'跟车弓手想知道工坊的箭束能不能装进一只箭囊。','COLLECT',16,[arrow],
    '背包里备齐 16 支箭矢。找材料加工师，用 1 颗潮纹石和 2 金币换一束。验看后归你。',
    '正好装得下。留着试弓吧，普通射击要用箭矢。',20,6,[(potion[1],1)],True)
add('观星镜片','行装换季',3,'观星台要磨一片新透镜，想比一比各处的晶体。','COLLECT',6,[material[2]],
    '拾取高地怪物掉落的星砂晶，背包集齐 6 颗即可。看过后仍可用来打造。',
    '透光度正合适。这些晶石你留着，我让学徒去采些回来。',35,32,[(potion[2],2)],True)
add('工坊联展','行装换季',3,'港口的匠人们想给巡行者画一幅全身像，挂在工坊里。','EQUIP',2,gear('星耀'),
    '同时穿戴 2 件星耀装备，如长剑和胸甲。戒指也算，其他部位自由搭配。',
    '行装齐整，人也精神。港口有了值得纪念的新画。',45,60,[(material[2],3)],True)

jobs = [tag('职业.战斗.魔法师.' + n + '魔法师') for n in ('见习','初级','中级','高级')]
jobs.append(tag('职业.战斗.元素使.火焰使者'))
directory = folder + '任务配置'
path = directory + '/海岸巡行'
series = u.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    '海岸巡行', directory, u.LxQuestSeriesAsset, factory())
assert series and registry
if not series.contains_quest_node(defs[0].quest_id):
    assert factory.configure_series(series,registry,tag(series_id),defs,links)
else:
    assert all(series.contains_quest_node(d.quest_id) for d in defs)
    # 总表从子表派生，已有系列也应登记在真实源表上。
    lib = u.DataTableFunctionLibrary
    rows = json.loads(lib.export_data_table_to_json_string(registry))
    if all(row['QuestSeriesId']['TagName'] != series_id for row in rows):
        rows.append(dict(Name=series_id, QuestSeriesId=dict(TagName=series_id), QuestSeriesAsset=series.get_path_name()))
        registry.modify()
        assert lib.fill_data_table_from_json_string(registry, json.dumps(rows, ensure_ascii=False))

trees = []
for role, names in missions.items():
    tree = u.load_asset(folder + '交互配置/新手村/' + role + '交互')
    assert factory.append_commissions(tree,series,[quest_id(n) for n in names],[replies[n] for n in names],
                                      jobs if role == '铁匠' else []), role
    entry = next(n for n in u.ObjectIterator(u.LxInteractionTreeNodeData)
                 if n.get_outer() == tree and n.get_editor_property('type') == u.LxInteractionActionType.ENTRANCE)
    entry.modify()
    entry.set_editor_property('npc_dialogue_text',
        '欢迎来到海港。想出城冒险就加入海岸巡行队，先在我这里登记，再去铁匠那儿看看工坊委托。'
        if role == '村长' else
        '做新装备找旁边的代工铁匠。想学魔法也可以问我，实习升到 5 级、初级和中级各升到 3 级，就能学下一阶。')
    trees.append(tree)
for asset in [series,registry]+trees:
    assert assets.save_loaded_asset(asset,False)
total = u.load_asset(folder + '玩法配置/任务索引总表')
assert series_id in u.DataTableFunctionLibrary.export_data_table_to_json_string(total)
assert assets.save_loaded_asset(total,False)
[len(defs),len(links),len(jobs)]
