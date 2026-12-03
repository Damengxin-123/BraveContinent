"""只在编辑器内生成群岛专用材质和图集，保留大陆的原材质、纹理和海面实例配置。"""
import json
from pathlib import Path

import unreal as u


BASE="/Game/项目内容/勇者大陆"
ROOT=BASE+"/群岛"
OUT=Path(__file__).resolve().parents[2]/"Saved"/"Islands"
AL=u.EditorAssetLibrary
ME=u.MaterialEditingLibrary
AT=u.AssetToolsHelpers.get_asset_tools()


def reimport_atlas():
    """导入或更新同一张群岛图谱，重画步道路面后只需调用此函数。"""
    p=OUT/"群岛图谱.png"
    assert p.is_file(),str(p)
    AL.make_directory(ROOT)
    task=u.AssetImportTask()
    task.set_editor_property("filename",str(p))
    task.set_editor_property("destination_path",ROOT)
    task.set_editor_property("destination_name","群岛图谱")
    task.set_editor_property("replace_existing",True)
    task.set_editor_property("automated",True)
    task.set_editor_property("save",True)
    AT.import_asset_tasks([task])
    tex=u.load_asset(ROOT+"/群岛图谱")
    assert tex and tex.blueprint_get_size_x()==4096 and tex.blueprint_get_size_y()==4096
    tex.set_editor_property("srgb",True)
    tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("compression_no_alpha",False)
    tex.set_editor_property("never_stream",True)
    for axis in ("address_x","address_y"):
        tex.set_editor_property(axis,u.TextureAddress.TA_CLAMP)
    assert AL.save_loaded_asset(tex,False)
    return tex


def sampling(layout):
    """把世界坐标转换到一个海区的纹素块，仅采样一次，区外返回完全透明的深海。"""
    code=["float4 isl=float4(0,0,0,0);",
          "float2 qx=ddx(q), qy=ddy(q);"]
    for i,cfg in enumerate(layout.values()):
        x0,y0,x1,y1=cfg["bounds"]
        u0,v0,w,h=cfg["tile"]
        # 整组布局只有这一个纹理查找会生效，无关区域不会受到深度图的边缘拉伸影响。
        code.append(("if" if i==0 else "else if")+
                    f"(all(q>=float2({x0},{y0})) && all(q<=float2({x1},{y1}))) {{")
        code.append(f"float2 inv=1.0/float2({x1-x0},{y1-y0});")
        code.append(f"float2 st=(q-float2({x0},{y0}))*inv;")
        sw=".yx" if cfg["rotated"] else ".xy"
        code.append(f"float2 tileScale=float2({w},{h})/4096.0;")
        code.append(f"float2 uvIsland=float2({u0},{v0})/4096.0+st{sw}*tileScale;")
        code.append(f"isl=Texture2DSampleGrad(Isles,IslesSampler,uvIsland,(qx*inv){sw}*tileScale,(qy*inv){sw}*tileScale);")
        code.append("}")
    return "\n".join(code)


def make_expression(m,cls,**fields):
    """新增并设置材质节点，所有修改仅落到群岛目录。"""
    node=ME.create_material_expression(m,cls)
    assert node
    for key,value in fields.items():
        node.set_editor_property(key,value)
    return node


def tex_object(m,tex,linear=False):
    """纹理对象负责 sRGB 底色或者现有线性笔触纹理。"""
    assert tex
    return make_expression(m,u.MaterialExpressionTextureObject,texture=tex,
        sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR if linear else u.MaterialSamplerType.SAMPLERTYPE_COLOR)


def input_pin(key):
    """定义 Custom 节点的命名输入。"""
    p=u.CustomInput()
    p.set_editor_property("input_name",key)
    return p


def shader(m,code,nodes,prop):
    """建立地形颜色或法线计算图并检查所有连线。"""
    node=make_expression(m,u.MaterialExpressionCustom,inputs=[input_pin(k) for k in nodes],
        code=code,description="岛岸与地表笔触",output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    for key,expr in nodes.items():
        assert ME.connect_material_expressions(expr,"",node,key),key
    assert ME.connect_material_property(node,"",prop)
    return node


def save_material(m):
    """布局并编译材质，发现报错时让调用方得到具体诊断。"""
    ME.layout_material_expressions(m)
    errors=ME.recompile_material(m)
    if errors:
        raise RuntimeError(f"{m.get_name()} 编译失败：{errors}")
    assert AL.save_loaded_asset(m,False)


def earth(tex,layout):
    """生成岛地材质，复用大陆原笔触，保留草地、陆路、湿沙和海底的细节。"""
    dest=ROOT+"/岛地"
    m=u.load_asset(dest) if AL.does_asset_exist(dest) else AT.create_asset("岛地",ROOT,u.Material,u.MaterialFactoryNew())
    assert m and m.get_outermost().get_name()==dest
    m.modify()
    ME.delete_all_material_expressions(m)
    m.set_editor_property("used_with_nanite",True)
    p=make_expression(m,u.MaterialExpressionWorldPosition)
    grain=tex_object(m,u.load_asset(BASE+"/笔触"),linear=True)
    isl=tex_object(m,tex)
    shader(m,"float2 q=P.xy*.01;\n"+sampling(layout)+"""
float2 s=q+P.z*.004;
float n=Texture2DSample(Grain,GrainSampler,s/35).g;
float f=Texture2DSample(Grain,GrainSampler,s/8).r;
float t=Texture2DSample(Grain,GrainSampler,s/1.3).r;
float3 base=lerp(float3(.33,.30,.19),isl.rgb,smoothstep(0,.025,isl.a));
return base*(1+(n-.5)*.29+(f-.5)*.44+(t-.5)*.40);""",
           {"P":p,"Grain":grain,"Isles":isl},u.MaterialProperty.MP_BASE_COLOR)
    shader(m,"""float2 q=(P.xy+.4*P.z)/470;
float2 g=Texture2DSample(Grain,GrainSampler,q).rb-.5;
return normalize(float3(g*.36,1));""",{"P":p,"Grain":grain},u.MaterialProperty.MP_NORMAL)
    rough=make_expression(m,u.MaterialExpressionConstant,r=.85)
    assert ME.connect_material_property(rough,"",u.MaterialProperty.MP_ROUGHNESS)
    save_material(m)
    return m


def water(tex,layout):
    """复制宽版碧海，只增加较浅岛岸水深；原颜色、波浪、法线和自发光保持一致。"""
    source=BASE+"/大世界/碧海"
    dest=ROOT+"/群岛海面"
    original=u.load_asset(source)
    assert original
    color=u.MaterialProperty.MP_BASE_COLOR
    old_expression=ME.get_material_property_input_node(original,color)
    code=old_expression.get_editor_property("code")
    anchor="float depth=max(0.0,32-a.a*40);"
    assert anchor in code and "25600,32000" in code,"大陆海面已修改，请复核水深读取代码"
    m=u.load_asset(dest) if AL.does_asset_exist(dest) else AL.duplicate_asset(source,dest)
    assert m and m.get_outermost().get_name()==dest and m!=original
    m.modify()
    node=ME.get_material_property_input_node(m,color)
    assert node and node!=old_expression
    # 现有输入和连接一并保留。重复调用时只更新图集布局，不叠加纹理节点。
    pins=list(node.get_editor_property("inputs"))
    keys=[str(pin.get_editor_property("input_name")) for pin in pins]
    if "Isles" not in keys:
        node.set_editor_property("inputs",pins+[input_pin("Isles")])
        assert ME.connect_material_expressions(tex_object(m,tex),"",node,"Isles")
    node.set_editor_property("code",code.replace(anchor,
        sampling(layout)+"\na.a=max(a.a,isl.a);\n"+anchor))
    save_material(m)
    return m


def setup():
    """生成图集和两种新材质并返回资产路径。关卡海面由调用方显式赋材质。"""
    layout=json.loads((OUT/"island-uv.json").read_text(encoding="utf-8-sig"))
    tex=reimport_atlas()
    return earth(tex,layout).get_path_name(),water(tex,layout).get_path_name()
