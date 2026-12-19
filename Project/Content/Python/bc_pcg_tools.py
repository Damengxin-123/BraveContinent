"""草坡 PCG 编辑器菜单；只登记内容浏览与手动烘焙入口。"""
import importlib
import unreal as u


def 打开预设():
    """在内容浏览器定位四种可拖入关卡的景观区域。"""
    root="/Game/项目内容/勇者大陆/PCG景观/区域预设/"
    u.EditorAssetLibrary.sync_browser_to_objects([root+n for n in ("白桦林下","花带草坡","橡树苔石","倒木菌环")])


def 刷新地表():
    """读取当前 PCG 网格位置，刷新独立的景观地表编辑层，不自动保存用户编辑。"""
    result=importlib.import_module("刷新景观地表").刷新景观地表()
    u.log("PCG 景观地表已刷新，请保存关卡。"+str(result))


def 安装菜单():
    """编辑器启动后注册草坡 PCG 预设和地表刷新入口。"""
    tools=u.ToolMenus.get()
    menu=tools.extend_menu("LevelEditor.MainMenu.Tools")
    for key,label,tip,method in [
        ("BCPCGPresets","打开 PCG 景观预设","将区域预设拖入关卡，调整参数后点击重新生成景观。","打开预设"),
        ("BCPCGRefresh","刷新 PCG 景观地表","根据景观实例刷新林下草土、落叶、花带和疏草。","刷新地表")]:
        item=u.ToolMenuEntry(name=key,type=u.MultiBlockType.MENU_ENTRY)
        item.set_label(label);item.set_tool_tip(tip)
        item.set_string_command(u.ToolMenuStringCommandType.PYTHON,"","import bc_pcg_tools; bc_pcg_tools."+method+"()")
        menu.add_menu_entry("BraveContinent",item)
    tools.refresh_all_widgets()
