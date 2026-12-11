# Lume-selfdesgin (Personal Custom Edition)

基于开源项目 [`HloongDev/Lumedesktop`](https://github.com/HloongDev/Lumedesktop)（v1.1.6，提交见 [`SOURCE-REVISION.txt`](SOURCE-REVISION.txt)）进行个人定制化改造的 Windows 桌面客户端源码，原生深度内嵌了 **Agent 额度** 液态玻璃桌面监控组件（灵感与数据源格式兼容 [`eros69991-beep/agent-widget`](https://github.com/eros69991-beep/agent-widget)）。

> 本仓库为个人定制修改版（非官方发布），严格遵循原项目 **AGPL-3.0** 许可与第 7 条商标保留声明，仅作个人学习、定制与归档使用。

---

## 本版个人定制内容

### 1. 原生「Agent 额度」液态玻璃桌面组件（方案 B 深度嵌入）
- **「桌面美化」一级页面独立卡片**：直接位于「桌面美化」一级页，与「任务栏美化 / 图标隐藏 / Dock栏美化 / 灵动岛 / 桌面组件」并列，支持独立开关、材质切换（液态玻璃 / 磨砂玻璃 / 无材质）、完整独立的液态玻璃光学参数与圆角调节（`glass_scope::AgentQuota = 16`）、立即刷新及恢复默认。
- **原生磁吸对齐与蓝色提示条纹**：继承 Lume 原生 `NativeWidgetWindow` 并运行于同一 `LumeShell.exe` 进程内，完整复用 Lume 跨组件磁吸协议——靠近「性能 / 日历 / 天气 / 时间」等其他组件时，接触边亮起蓝色提示条纹并自动吸附；继续用力拖动可突破吸附进入重叠，不会被强制阻挡。
- **4×2 对称实时监控 UI（Direct2D / DirectWrite）**：对齐 Lume 原生「性能」组件排版语言：
  - 顶部状态栏：左侧 `Agent 额度`，右侧笔记本电量图标 + 百分比 + 实时状态点。
  - 四行两列展示：`Gemini 5h / 周`、`AG Claude 5h / 周`（Antigravity `3p-*` 专属额度，≤20% 自动珊瑚红预警）、`Codex 5h / 周`、`Claude 5h / 周`（未订阅/为空时柔化显示 `--` 与 `暂未同步`，升级同步后自动呈现）。
- **纯原生 WinHTTP 后台抓取**：直连本地 Antigravity 服务（自动探测主端口与同 PID 监听端口）、Codex 与 Claude 接口；令牌仅在内存中读取使用，不打印日志、不修改凭据；额度缓存写入 `%USERPROFILE%\.agent-widget\`，组件偏好保存于 `%LOCALAPPDATA%\Lume\agent-quota-preferences.json`。

### 2. 便携式构建工具链适配
- 增强 [`build-material.ps1`](native-rebuild/platform/windows/material/build-material.ps1) 与 [`build-minimize-hosts.ps1`](native-rebuild/platform/windows/minimize_animation/build-minimize-hosts.ps1)，除系统安装的 Visual Studio Build Tools 外，亦支持通过环境变量（`VCToolsInstallDir` / `WindowsSdkDir` / `LUME_PORTABLE_VS`）使用便携版 MSVC + Windows SDK 进行免管理员权限编译。

---

## 新增与修改的核心文件

| 类别 | 路径 | 说明 |
|---|---|---|
| 原生额度模型与抓取 | `native-rebuild/platform/windows/agent_quota/agent_quota_model.{h,cpp}`、`agent_quota_cache.h`、`agent_quota_fetch.cpp`、`agent_quota_monitor.{h,cpp}` | 磁盘快照解析、WinHTTP 实时抓取、电量读取与 5s/60s 后台轮询 |
| Direct2D 渲染视图 | `native-rebuild/platform/windows/agent_quota/agent_quota_view.{h,cpp}` | 4×2 液态玻璃前景 Direct2D / DirectWrite 绘制 |
| 原生组件会话 | `native-rebuild/apps/shell/agent_quota_session.{h,cpp}` | `NativeWidgetWindow` 会话封装、偏好持久化、刷新与材质切换 |
| 宿主集成 | `native-rebuild/apps/shell/desktop_application.{h,cpp}`、`diagnostic_operations.cpp`、`core/ui/page_bridge.{h,cpp}`、`platform/windows/material/glass_scope.h`、`local_settings_file_store.{h,cpp}` | 宿主命令路由、独立 `glass_scope`、生命周期与状态广播 |
| 前端设置与测试 | `native-rebuild/ui/agent-quota.js`、`catalog.js`、`pages.js`、`app.js`、`state.js`、`bridge.js`、`component-settings*.js`、`glass-settings-protocol.js`、`ui/tests/native-agent-quota.test.js` | 桌面美化一级卡片、独立液态玻璃设置页与协议单元测试 |
| 构建配置 | `native-rebuild/cmake/LayerPlatform.cmake`、`LayerSessions.cmake`、`build-material.ps1`、`build-minimize-hosts.ps1` | 新增静态库目标与便携工具链环境变量兼容 |

---

## 目录说明

| 入口 | 内容 |
|---|---|
| [`native-rebuild/`](native-rebuild/) | 客户端源码、资源、测试与构建脚本 |
| [`BUILDING.md`](BUILDING.md) | 编译、测试与打包方法 |
| [`THIRD-PARTY.md`](THIRD-PARTY.md) | 第三方组件与许可清单 |
| [`SOURCE-REVISION.txt`](SOURCE-REVISION.txt) | 上游基线版本与提交快照 |
| [`LICENSE`](LICENSE) | GNU Affero General Public License v3.0 全文 |

---

## 快速构建与测试

详细环境依赖见 [`BUILDING.md`](BUILDING.md)。配置好 MSVC x64 + Windows 11 SDK + CMake + Ninja 后：

```powershell
Set-Location native-rebuild
cmake --preset windows-release
cmake --build --preset windows-release --target LumeShell
node --test ui/tests/native-agent-quota.test.js ui/tests/glass-settings-protocol.test.js ui/tests/ui-staging.test.js
```

> **部署提示**：`LumeShell.exe` 内置编译期生成的全部 `ui/` 文件 SHA-256 完整性校验清单（`generated/ui_integrity_manifest.h`）。替换 `LumeShell.exe` 时需同步替换对应的 `ui/` 与 `ui-recovery/` 目录。

---

## 许可与致谢

- 上游项目：[`HloongDev/Lumedesktop`](https://github.com/HloongDev/Lumedesktop) — Copyright (C) 2026 Lume 作者，按 **GNU Affero General Public License v3.0 (AGPL-3.0)** 发布，全文见 [`LICENSE`](LICENSE)。
- 商标保留（AGPL-3.0 第 7 条）：原项目授权不包括使用 “Lume” 名称、标志与图标的权利；本仓库仅作为个人定制源码存档，分发修改版时请使用自有名称与图标。
- 第三方组件清单与对应许可义务完整保留在 [`THIRD-PARTY.md`](THIRD-PARTY.md)（包含 Folia Major、Mineradio、TranslucentTB 2026.1 等）。
- 本程序按“现状”提供，不提供任何明示或默示担保；使用任何第三方平台接口须遵守对应平台用户协议并自行承担风险。
