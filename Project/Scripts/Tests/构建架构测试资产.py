"""通过虚幻官方 MCP 调用本项目的资产构建接口。"""
import unreal
result = unreal.LxMigrationAssetLibrary.build_sample_assets()
print(result)
assert result.startswith('成功'), result
