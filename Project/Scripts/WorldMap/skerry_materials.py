"""仅在创建独立碎岛材质时由 UE 调用，保留上一版本的大陆和群岛海面。"""

import json
from pathlib import Path

import unreal as u
from island_materials import make_expression, tex_object, input_pin, shader, save_material


BASE = "/Game/项目内容/勇者大陆"
ROOT = BASE + "/近岸碎岛"
OUT = Path(__file__).resolve().parents[2] / "Saved/Skerries"
AL, ME = u.EditorAssetLibrary, u.MaterialEditingLibrary


def import_data(title, size, table=False):
    """图谱保留 sRGB 底色、线性水深；查表纹理用无损、最近邻和零级 mip。"""
    task = u.AssetImportTask()
    task.set_editor_property("filename",str(OUT/(title+".png")))
    task.set_editor_property("destination_path",ROOT)
    task.set_editor_property("destination_name",title)
    task.set_editor_property("replace_existing",True)
    task.set_editor_property("automated",True)
    task.set_editor_property("save",True)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = u.load_asset(ROOT+"/"+title)
    assert tex and (tex.blueprint_get_size_x(),tex.blueprint_get_size_y())==tuple(size),title
    tex.set_editor_property("srgb",not table)
    tex.set_editor_property("never_stream",True)
    tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_EDITOR_ICON if table else u.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("compression_no_alpha",table)
    if table:
        tex.set_editor_property("filter",u.TextureFilter.TF_NEAREST)
        tex.set_editor_property("mip_gen_settings",u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    for key in ("address_x","address_y"):
        tex.set_editor_property(key,u.TextureAddress.TA_CLAMP)
    assert AL.save_loaded_asset(tex,False)
    return tex


def sample_code(cfg):
    """区外不采样。区内查找物理图块一次，仅在该图块覆盖浅滩时采样色深图。"""
    ox,oy=cfg["origin"]
    w,h=cfg["index"]
    stride,pad,cell,atlas=cfg["stride"],cfg["pad"],cfg["cell"],cfg["size"]
    inner=stride-2*pad
    return f"""
float2 skXY=(q-float2({ox:.4f},{oy:.4f}))/{cell:.4f};
float2 skTile=floor(skXY);
float4 skVal=float4(0,0,0,0);
float2 skGradX=ddx(q)*{inner/(cell*atlas):.12f};
float2 skGradY=ddy(q)*{inner/(cell*atlas):.12f};
float skClip=min(1.0,{pad*0.75/atlas:.12f}/max(max(length(skGradX),length(skGradY)),1.e-7));
[branch] if(all(skTile>=0) && all(skTile<float2({w},{h}))) {{
    float2 skCellCode=floor(255.0*Texture2DSampleLevel(SkMap,SkMapSampler,(skTile+0.5)/float2({w},{h}),0).rg+0.5);
    [branch] if(all(skCellCode>=1.0)) {{
        float2 skUV=((skCellCode-1.0)*{stride:.1f}+{pad:.1f}+frac(skXY)*{inner:.1f})/{atlas:.1f};
        skVal=Texture2DSampleGrad(SkArt,SkArtSampler,skUV,skGradX*skClip,skGradY*skClip);
    }}
}}
"""


def earth(cfg,tex,index):
    """建立支持网格地形的碎岛地表，湿岩的反光比高处晒白的岩面略强。"""
    dest=ROOT+"/碎岛地"
    mat=u.load_asset(dest) if AL.does_asset_exist(dest) else u.AssetToolsHelpers.get_asset_tools().create_asset("碎岛地",ROOT,u.Material,u.MaterialFactoryNew())
    assert mat and mat.get_outermost().get_name()==dest
    mat.modify()
    ME.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_nanite",True)
    pos=make_expression(mat,u.MaterialExpressionWorldPosition)
    grain=tex_object(mat,u.load_asset(BASE+"/笔触"),True)
    shader(mat,"float2 q=P.xy*0.01;\n"+sample_code(cfg)+"""
float2 s=q+P.z*.004;
float n=Texture2DSample(Grain,GrainSampler,s/18).g;
float f=Texture2DSample(Grain,GrainSampler,s/3.2).r;
float t=Texture2DSample(Grain,GrainSampler,s/.81).r;
float3 base=lerp(float3(.28,.29,.23),skVal.rgb,smoothstep(.001,.025,skVal.a));
return base*(1+(n-.5)*.25+(f-.5)*.32+(t-.5)*.24);""",
        {"P":pos,"Grain":grain,"SkArt":tex_object(mat,tex),"SkMap":tex_object(mat,index,True)},u.MaterialProperty.MP_BASE_COLOR)
    shader(mat,"""float2 s=(P.xy+.49*P.z)/370;
float2 g=Texture2DSample(Grain,GrainSampler,s).rb-.5;
return normalize(float3(g*.34,1));""",{"P":pos,"Grain":grain},u.MaterialProperty.MP_NORMAL)
    wet=make_expression(mat,u.MaterialExpressionCustom,inputs=[input_pin("P")],
        code="return lerp(.43,.85,smoothstep(-20.0,210.0,P.z));",description="湿岩至干岩的粗糙度",
        output_type=u.CustomMaterialOutputType.CMOT_FLOAT1)
    assert ME.connect_material_expressions(pos,"",wet,"P")
    assert ME.connect_material_property(wet,"",u.MaterialProperty.MP_ROUGHNESS)
    save_material(mat)
    return mat


def water(cfg,tex,index):
    """以群岛海面为独立副本，保留所有旧连线、颜色、波浪和海岸，只合并新增海礁水深。"""
    dest=ROOT+"/碎岛海面"
    original_path=BASE+"/群岛/群岛海面"
    src=u.load_asset(original_path)
    assert src,original_path
    prop=u.MaterialProperty.MP_BASE_COLOR
    before=ME.get_material_property_input_node(src,prop)
    code=before.get_editor_property("code")
    anchor="float depth=max(0.0,32-a.a*40);"
    assert anchor in code and "a.a=max(a.a,isl.a);" in code, "上一版群岛的水深逻辑已改变"
    mat=u.load_asset(dest) if AL.does_asset_exist(dest) else AL.duplicate_asset(original_path,dest)
    assert mat and mat.get_outermost().get_name()==dest and mat!=src
    mat.modify()
    node=ME.get_material_property_input_node(mat,prop)
    assert node and node!=before
    pins=list(node.get_editor_property("inputs"))
    names={str(p.get_editor_property("input_name")) for p in pins}
    needed=[k for k in ("SkMap","SkArt") if k not in names]
    if needed:
        node.set_editor_property("inputs",pins+[input_pin(k) for k in needed])
        for k in needed:
            expr=tex_object(mat,index if k=="SkMap" else tex,k=="SkMap")
            assert ME.connect_material_expressions(expr,"",node,k)
    node.set_editor_property("code",code.replace(anchor,sample_code(cfg)+"\na.a=max(a.a,skVal.a);\n"+anchor))
    save_material(mat)
    return mat


def setup():
    """导入局部图块与索引、创建材质并返回资产路径，由关卡建造者显式应用。"""
    cfg=json.loads((OUT/"tiles.json").read_text(encoding="utf-8-sig"))
    AL.make_directory(ROOT)
    tex=import_data("碎岛图谱",(cfg["size"],cfg["size"]))
    index=import_data("浅滩索引",cfg["index"],True)
    return earth(cfg,tex,index).get_path_name(),water(cfg,tex,index).get_path_name()
