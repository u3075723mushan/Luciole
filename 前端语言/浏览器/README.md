# Navigateur Luciole

Luciole 前端语言的专用浏览器。它只打开 `.lucp`、`.page`、`.lui` 页面和
Luciole 应用的 `.app` 包，不解析 HTML，也不嵌入任何 Web 引擎。窗口、
标签页、地址栏、历史、书签和检查器都由 C 与 Cocoa 实现。

## 运行

```sh
./浏览器/navigateur                              # 首页
./浏览器/navigateur ../示例/connexion.lucp       # 打开本地页面
./浏览器/navigateur http://127.0.0.1:8788/app.lucp
open 浏览器/Navigateur.app                       # 双击启动
```

双击 `Navigateur.app` 时打开的是内置首页，不会自动加载示例。要打开某个
页面，把它拖到窗口、粘贴到地址栏，或用命令行传入路径。

## 构建

在 `前端语言/` 根目录：

```sh
make navigateur   # 生成 浏览器/navigateur
make app          # 生成 浏览器/Navigateur.app
```

浏览器复用 `解释器/源代码/` 的引擎、`平台/macos/` 的窗口与绘制层，以及
`../后端语言/解释器/source/` 的语言内核。`make app` 生成的包只包含
`Contents/MacOS/navigateur` 和 `Info.plist`，没有脚本。

## 功能

- 多标签页：新建、关闭、切换。
- 地址栏：本地路径、`file://`、`luciole://`、`http://`、`https://`。
- 前进、后退、刷新、停止。
- 历史记录与书签。
- 页面检查器：节点树、样式、状态、事件。
- 本地页面、远程页面、`.app` 包内的 `app.lucp`。
- 离屏截图：`--capture 宽 高 输出.png URL`，用于自动化和文档。

地址栏输入目录时，浏览器依次查找 `index.lucp`、`index.page`、
`index.lui`。远程地址只接受 Luciole 页面；返回 HTML 会被拒绝并显示
错误，而不是交给 Web 引擎。

## 键盘

| 快捷键 | 动作 |
|---|---|
| `Cmd+L` | 聚焦地址栏并选中当前 URL |
| `Cmd+O` | 选择本地文件打开 |
| `Cmd+S` | 保存当前页面源码 |
| `Esc` | 关闭地址栏编辑或设置面板 |
| `Enter` | 在地址栏中确认导航 |
| `←` / `→` | 地址栏内移动光标 |

其余按键（包括输入框中的字符、方向键、回车）会转发给页面运行时，
由当前焦点元素处理。

## 目录

```text
浏览器/
├── README.md
├── navigateur             可执行文件（arm64）
├── Navigateur.app/        macOS 应用包
└── 源代码/
    └── navigateur.c       窗口、标签、地址栏、历史、书签、检查器
```

窗口与渲染的实现位于 `../平台/macos/`，页面引擎位于
`../解释器/源代码/`。

## 已知限制

- 每次状态变化都重建节点树并整体重绘，没有脏矩形增量渲染。
- `image`/`icône` 只显示占位框，未解码图片。
- 文本选择、复制/粘贴、输入法组合文本的完整显示尚未实现。
- 仅支持 `ws://`，未实现 `wss://`。
- 历史记录和书签在退出后不持久化。
- Windows 端口只有源码，未编译、未测试。

## 平台

当前二进制为 macOS arm64，依赖 Cocoa、CoreGraphics、CoreText、ImageIO
和 Foundation。其他平台需要实现 `平台/` 下对应的窗口与绘制层。

## 许可

MIT。见仓库根目录的 `LICENSE`。
