# 第三方组件与许可证

本项目使用 GPL-3.0-or-later 发布，许可证全文见 [LICENSE](LICENSE)。`src/include/` 附带编译所需的第三方 SourcePawn 接口 include 文件，其文件头包含适用的上游版权和许可证说明。

- Left 4 DHooks include 来自 [Silvers/Left4DHooks](https://github.com/Silvers/Left4DHooks)，文件头标明 GPLv3 条款。
- NativeVotes include 为 NativeVotes 的 SourcePawn API 声明，用于编译原生投票调用。服务器运行 `lck_vote_mode "native"` 时，还需从该组件的发布渠道单独安装 NativeVotes 插件。
- `left4dhooks_anim.inc`、`left4dhooks_lux_library.inc`、`left4dhooks_silver.inc` 和 `left4dhooks_stocks.inc` 含各自上游作者与许可说明。发布或修改这些文件时，请保留其原始头部声明。

SourceMod、MetaMod:Source、Left 4 DHooks 二进制扩展和 NativeVotes 服务端插件需要管理员从各自项目的正式发布渠道获取。本仓库不包含这些服务端二进制组件。
