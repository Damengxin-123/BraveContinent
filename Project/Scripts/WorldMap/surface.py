"""仅在 UE 编辑器中执行。制作地表、水面、逐实例着色材质。"""
import unreal as u
from pathlib import Path

ROOT='/Game/项目内容/勇者大陆'
SRC=Path(__file__).resolve().parents[2]/'Saved/WorldBuild'
AT=u.AssetToolsHelpers.get_asset_tools()
ME=u.MaterialEditingLibrary
AL=u.EditorAssetLibrary

def texture(filename,name,color):
    """导入一张独立新纹理并配置色彩空间与寻址方式。"""
    dest=ROOT+'/'+name
    if AL.does_asset_exist(dest):
        return u.load_asset(dest)
    t=u.AssetImportTask()
    t.filename=str(SRC/filename)
    t.destination_path=ROOT
    t.destination_name=name
    t.automated=True
    AT.import_asset_tasks([t])
    tex=u.load_asset(t.imported_object_paths[0])
    if tex.get_name()!=name:
        assert AL.rename_asset(tex.get_path_name(),dest)
    tex.set_editor_property('srgb',color)
    tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_BC7)
    if color:
        for key in ('address_x','address_y'):
            tex.set_editor_property(key,u.TextureAddress.TA_CLAMP)
    AL.save_loaded_asset(tex,False)
    return tex

def material(name,expanded=False,wide=False):
    """建立原生材质及其可编辑节点。"""
    dest=ROOT+'/'+name
    m=u.load_asset(dest) if AL.does_asset_exist(dest) else AT.create_asset(name,ROOT,u.Material,u.MaterialFactoryNew())
    assert m and name in ('地表','碧海','彩绘','岩层','远色','晶光')
    ME.delete_all_material_expressions(m)
    m.set_editor_property('used_with_nanite',True)
    m.set_editor_property('used_with_instanced_static_meshes',True)
    nodes={}

    def node(cls,**values):
        """创建并配置输入节点。"""
        n=ME.create_material_expression(m,cls)
        for k,v in values.items(): n.set_editor_property(k,v)
        return n

    def shader(code,inputs,prop):
        """把短着色函数接入指定材质引脚。"""
        pins=[]
        for key in inputs:
            pin=u.CustomInput()
            pin.set_editor_property('input_name',key)
            pins.append(pin)
        n=node(u.MaterialExpressionCustom,code=code,description=name,
               output_type=u.CustomMaterialOutputType.CMOT_FLOAT3,
               inputs=pins)
        for key in inputs:
            assert ME.connect_material_expressions(nodes[key],'',n,key),key
        assert ME.connect_material_property(n,'',prop)
        return n

    nodes['P']=node(u.MaterialExpressionWorldPosition)
    nodes['Grain']=node(u.MaterialExpressionTextureObject,texture=u.load_asset('/Game/项目内容/勇者大陆/笔触'),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    color=u.MaterialProperty.MP_BASE_COLOR
    normal=u.MaterialProperty.MP_NORMAL
    if name in ('地表','碧海','岩层'):
        nodes['Atlas']=node(u.MaterialExpressionTextureObject,texture=u.load_asset(ROOT+('/山海' if wide else '/地貌')),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR)
    sample="""
float2 q=P.xy*0.01;
float2 uv=(q+float2(1152,896))/float2(5120,6400);
float4 a=Texture2DSample(Atlas,AtlasSampler,uv);
"""
    if wide:
        sample=sample.replace('1152,896','10112,1536').replace('5120,6400','25600,32000')
    elif expanded:
        sample=sample.replace('1152,896','3712,1536').replace('5120,6400','15360,32000')
    if name=='地表':
        geo=['P','Atlas','Grain']
        road=''
        if expanded:
            nodes['Lane']=node(u.MaterialExpressionTextureObject,texture=u.load_asset(ROOT+('/山路' if wide else '/驿道')),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
            geo.append('Lane')
            road="""
float d=Texture2DSample(Lane,LaneSampler,uv).r*18.0;
float e=.77;
float k=1-smoothstep(4.9-e,4.9+e,d+n*.42);
float3 paving=lerp(float3(.55,.39,.215),float3(.31,.355,.40),smoothstep(73000,83000,P.z));
a.rgb=lerp(a.rgb,paving,k*.94);
"""
        shader(sample+"""
float2 s=q+P.z*0.004;
float n=Texture2DSample(Grain,GrainSampler,s/35).g;
float m=Texture2DSample(Grain,GrainSampler,s/8).r;
float g=Texture2DSample(Grain,GrainSampler,s/1.3).r;
"""+road+"""
float tint=1-.46*smoothstep(56000,84000,P.z);
return a.rgb*(1+tint*((n-.5)*.29+(m-.5)*.44+(g-.5)*.40));
""",geo,color)
        shader("""
float2 q=(P.xy+.4*P.z)/470;
float2 g=Texture2DSample(Grain,GrainSampler,q).rb-.5;
return normalize(float3(g*.36,1));
""",['P','Grain'],normal)
    elif name=='岩层':
        shader(sample+"""
float2 s=q+P.z*.0064;
float n=Texture2DSample(Grain,GrainSampler,s/28).g;
float f=Texture2DSample(Grain,GrainSampler,s/4).r;
float vein=sin(P.z*.045+q.x*.42+6*n);
float3 stone=lerp(float3(.225,.246,.23),float3(.41,.265,.13),saturate((a.r-a.g)*3.5));
stone=lerp(stone,float3(.37,.43,.52),smoothstep(76000,91000,P.z));
return stone*(.70+.32*n+.26*f+.055*vein);
""",['P','Atlas','Grain'],color)
    elif name=='碧海':
        nodes['T']=node(u.MaterialExpressionTime)
        sea=shader(sample+"""
float depth=max(0.0,32-a.a*40);
float n=Texture2DSample(Grain,GrainSampler,q/54+T*float2(.001,-.006)).g;
float r=Texture2DSample(Grain,GrainSampler,q/25+T*float2(.003,.009)).b;
float3 col=lerp(float3(.032,.52,.46),float3(.006,.105,.26),smoothstep(.8,26,depth));
float shore=1-smoothstep(.12,.60,depth+.32*n);
float surf=smoothstep(.87,.99,sin(depth*3.6+n*3+T*1.4))*saturate(1-depth/3);
float flecks=smoothstep(.79,.94,r)*smoothstep(.54,.79,n);
return lerp(col*(.86+.18*n+.13*r),float3(.76,.94,.89),saturate(shore*.84+surf*.64+flecks*.7));
""",['P','Atlas','Grain','T'],color)
        ME.connect_material_property(sea,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
        shader("""
float2 q=P.xy*0.01;
float2 a=Texture2DSample(Grain,GrainSampler,q/38+T*float2(.004,.013)).gb-.5;
float2 b=Texture2DSample(Grain,GrainSampler,q.yx/14-T*float2(.02,.008)).bg-.5;
return normalize(float3(a*.29+b*.13,1));
""",['P','Grain','T'],normal)
        m.set_editor_property('two_sided',True)
    else:
        for i,key in enumerate(('Red','Green','Blue')):
            n=node(u.MaterialExpressionPerInstanceCustomData,data_index=i,const_default_value=.5)
            nodes[key]=node(u.MaterialExpressionVertexInterpolator)
            assert ME.connect_material_expressions(n,'',nodes[key],'')
        shader("""
float v=Texture2DSample(Grain,GrainSampler,(P.xy+P.z*.63)/512).r;
return float3(Red,Green,Blue)*(.92+.16*v);
""",['P','Grain','Red','Green','Blue'],color)
        if expanded and name in ('彩绘','晶光'):
            m.set_editor_property('two_sided',True)
            shader('return float3(Red,Green,Blue)*'+('2.8;' if name=='晶光' else '.075;'),
                   ['Red','Green','Blue'],u.MaterialProperty.MP_EMISSIVE_COLOR)
        if name=='远色':
            nodes['Eye']=node(u.MaterialExpressionCameraPositionWS)
            # 分散各组切换距离。逐片显露树冠，近处完全剔除。
            m.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED)
            shader("""
float3 pointWS=P*.01;
float3 v=(Eye-P)*.01;
float offset=sin(pointWS.x*.074+pointWS.y*.043)*95.0;
float m=smoothstep(1190,1540,length(v)+offset);
return float3(m,m,m);
""",['Eye','P'],u.MaterialProperty.MP_OPACITY_MASK)
    rough=node(u.MaterialExpressionConstant,r=.23 if name=='碧海' else .85)
    ME.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
    ME.layout_material_expressions(m)
    ME.recompile_material(m)
    assert AL.save_loaded_asset(m,False)
    return m.get_path_name()
