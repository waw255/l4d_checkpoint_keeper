# L4D Checkpoint Keeper

`l4d_checkpoint_keeper` 是面向 Left 4 Dead 2 专用服务器的 SourceMod 插件。它把玩家与游戏状态保存到 SQLite，并提供由玩家投票或管理员操作触发的记录点恢复。

## 功能

- 定时保存 SQLite 正式记录点，并按配置保留历史对局和记录点。安全屋事件保存默认关闭，通关切图不会额外保存。
- 保存真人玩家的生命、倒地、位置、武器与弹药。玩家掉线状态优先留在内存，创建正式记录点时一并持久化，供之后重连使用。
- 重连时的正式记录点回退和跨章节个人状态恢复可单独配置，默认关闭。当前地图内存快照仍可恢复。
- 可选保存独立的幸存者 AI 状态、受支持的地面补给和地图机关。
- 提供普通记录点和独立特殊记录点列表。玩家可发起恢复投票，管理员可直接恢复或删除记录。
- 恢复前显示战役、章节、进度、玩家和感染者信息。锁定模式默认不暂停游戏，可配置启用原生暂停；也可选择安全区或无保护。
- 通过 `!cpk` 打开玩家菜单，通过 `!cpkk` 打开管理员菜单。
- 使用独立的 `cpk_messages.cfg` 自定义插件提示、菜单和投票文本，聊天模板可使用内置颜色标记，管理员可用 `!ck_messages_reload` 即时重载。

恢复内容受游戏原生状态、地图脚本、导航网格和其他插件影响。特感控制关系、投掷物、酸液与通用机关会尽力重建，不能保证每张地图都完全一致。见[技术细节](docs/技术细节.md)。

## 快速安装

服务端需要 MetaMod:Source、SourceMod 1.12、Left 4 DHooks。默认使用 SourceMod 自带 SQLite。`lck_vote_mode "native"` 需要另外安装 NativeVotes 插件。详细步骤见[安装指南](docs/安装.md)。

从项目根目录编译：

```powershell
./build.ps1 -SourceModPath "<SourceMod 安装目录>/addons/sourcemod" -WarningsAsErrors
```

编译并生成可部署压缩包：

```powershell
./package.ps1 -SourceModPath "<SourceMod 安装目录>/addons/sourcemod"
```

脚本会从 `PLUGIN_VERSION` 读取版本号，先以警告视为错误的方式编译，再生成 `build/l4d_checkpoint_keeper-<版本号>.zip`。压缩包包含插件、默认配置和项目文档。重复运行会覆盖同版本压缩包。

将 `build/l4d_checkpoint_keeper.smx` 复制到 `left4dead2/addons/sourcemod/plugins/`，将 `configs/l4d_checkpoint_keeper.cfg` 复制到 `left4dead2/cfg/sourcemod/`。首次加载会在 SourceMod 配置目录生成配置文件。

将 `configs/cpk_messages.cfg` 复制到 `left4dead2/addons/sourcemod/configs/`。修改消息模板后，具有配置权限的管理员执行 `!ck_messages_reload` 即可立即生效。动态字段可用 `{match_id}`、`{sequence}` 等命名占位符并自由调换顺序。聊天颜色只支持 `{default}`、`{green}` 和 `{olive}` 三种稳定标记。游戏聊天使用内建颜色，不能指定 RGB。菜单会移除颜色标记。

## 常用命令

| 命令 | 权限 | 说明 |
| --- | --- | --- |
| `!cpk` | 所有玩家 | 打开恢复、救援以及可用的保存选项。 |
| `!cpkk` | 管理员 | 打开管理菜单，可保存、直接恢复和删除记录。 |
| `!ck_restore` | 所有玩家 | 打开普通记录点恢复菜单。 |
| `!ck_rescue` | 所有玩家 | 发起重开当前章节的救援投票。 |
| `!ck_save` | 管理员 | 保存普通记录点。 |
| `!ck_save_special` | 管理员 | 保存独立特殊记录点。 |
| `!ck_force_restore` | 管理员 | 选择记录并直接恢复。 |
| `!ck_delete` | 管理员 | 管理普通记录点。 |
| `!ck_world` | 管理员 | 预览受支持的机关快照信息。 |
| `!ck_messages_reload` | 具有配置权限的管理员 | 重载 `cpk_messages.cfg` 中的玩家可见消息模板。 |

`!ck_crash` 是仅限 Root 管理员的真实服务端崩溃命令，只用于可重启的测试环境。

## 文档

- [安装与升级](docs/安装.md)
- [使用与恢复](docs/使用与恢复.md)
- [配置参考](docs/配置参考.md)
- [技术细节与兼容范围](docs/技术细节.md)
- [现行设计说明](L4D2防崩溃数据丢失插件-设计文档.md)
- [版本更新记录](CHANGELOG.md)
- [第三方组件声明](NOTICE.md)

## 地图机关

机关记录默认关闭。要启用，请在服务器配置中设置：

```cfg
lck_save_world_progress "1"
lck_restore_world_progress "1"
```

这只影响新建记录点。恢复同一地图章节会重载该章节，再应用所选记录点。通用实体状态由插件按当前可识别属性恢复，地图脚本私有进度不一定能还原。操作步骤见[地图机关说明](docs/使用与恢复.md#地图机关)。

## 许可证

项目以 GPL-3.0-or-later 发布，详见 [LICENSE](LICENSE)。
