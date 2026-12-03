# 勇者大陆账号与存档服务器

原生 C++ 的独立账号服务，负责登录、在线心跳和 SQLite 角色档。单机和局域网房主继续在本地运行地图、怪物和战斗。

## 构建和启动

```powershell
cmake -S LoginServer -B LoginServer/build
cmake --build LoginServer/build --config Release
& .\启动登录服务器.cmd
```

启动脚本默认使用 `Project/Saved/LoginServer/accounts.db`，HTTP 地址为 `http://127.0.0.1:17880`，与现有 UE 客户端的登录设置一致。使用原账号库即可沿用账号和角色档。停止服务时按 Ctrl+C。

新环境可从标准输入创建账号。账号名使用 3 到 32 个 ASCII 字母、数字、下划线或连字符，密码至少 12 个 UTF-8 字节。

```powershell
$saved = 'Project/Saved/LoginServer'
New-Item -ItemType Directory -Path $saved -Force | Out-Null
$password = Read-Host '输入账号密码' -MaskInput
$password | & .\LoginServer\build\Release\BraveContinentLogin.exe create-account (Join-Path $saved 'accounts.db') player-a
```

## 现有协议

| 接口 | 用途 |
| --- | --- |
| `POST /v1/login` | 验证账号，返回本次会话令牌、角色档与 ETag |
| `POST /v1/heartbeat`、`GET /v1/session` | 刷新或查询在线状态，30.00 秒未更新视为离线 |
| `GET /v1/characters`、`PUT /v1/characters` | 查询和按版本保存角色档 |
| `GET /health` | 检查服务响应 |

UE 客户端通过原账号接口登录和保存。局域网多人游戏使用现有房主联机流程，测试期间可使用独立账号库。需要对外提供账号服务时，HTTPS 入口仍可转发到回环 HTTP 端口。
