# 角色及项目测试入口

## 目录

| 位置（相对 Project） | 内容 |
| --- | --- |
| Source/LxARPG/Tests/Character | 角色数据、物品、效果、战斗和运动的独立回归用例 |
| Source/LxARPG/Tests | 伙伴、交互、存档、动画、界面及局域网等功能测试 |
| Source/LxARPG/Tests/World | 时间片与热点调度、世界历法、路灯及门窗回归 |
| Source/LxARPG/Development | 游戏运行模块直接引用的开发入口，含场景试运行和专用服联调，保留各自编译开关 |
| Source/LxARPG/Tests/Support | 测试对象访问、编辑器事务调试函数 |
| Source/BraveContinent/Tests | 主模块测试及群体试玩关卡所需的原生类型 |
| Source/BCWardrobe/Private/Tests | 换装和人物预览用例 |
| Source/LxDedicatedAccountRuntime/Private/Tests | 独立专用服测试数据准备 |
| Plugins/CoastalRoad/Source/CoastalRoadEditor/Private/Tests | 道路编辑器用例 |
| Plugins/ContinentTerrainBrush/Source/ContinentTerrainBrush/Private/Tests | 地形接缝用例，使用笔刷实现的私有类型，由插件在开发测试构建中引入 |
| Scripts/Tests | Python 验证、PowerShell 验收和试验场准备脚本 |

## 运行与隔离

游戏目标遵循虚幻引擎 V8 的默认目录规则。常规开发版无需编入整个 Tests 目录。编辑器仍可运行自动化回归。

- 在未加载正式游戏数据的空编辑器进程中运行 Automation RunTests BraveContinent.Character.Independent。需要正式角色与装备配置的用例另起进程。
- WITH_DEV_AUTOMATION_TESTS 控制自动化用例及联机测试辅助代码。角色事务中的发放、职业和模拟伤害操作仅在 WITH_EDITOR 构建中存在。临时角色入口在 Shipping 中禁用。
- 正式 AI 蓝图仍使用事务组件的伤害数字和行为文本事件。事件名沿用蓝图已有绑定，运行时实现位于 LxCharacterPresentationEvents.cpp。
- 地形接缝测试会操作主地图内的笔刷预览和撤销。场景配置脚本可能修改测试资产，物品与任务脚本会改变当前角色数据。请在相应场景或独立测试档案中运行。
