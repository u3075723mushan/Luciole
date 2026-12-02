# Luciole 前端语言

Luciole 前端语言是一门描述界面的声明式语言，源文件扩展名为 `.lucp`。
它不生成 HTML、CSS 或 JavaScript，也不使用 WebKit、Chromium、Electron
或任何浏览器引擎。界面元素由自带的 C 引擎直接布局和绘制，最终显示在
一个原生窗口里。

这个目录包含三部分：

- **解释器/渲染引擎**：解析 `.lucp`、`.page`、`.lui`，计算状态、样式和
  布局，产出绘制命令；命令行工具 `luciole-frontend` 可以检查、渲染、
  格式化、打包页面。
- **浏览器**：`Navigateur Luciole`，带标签页、地址栏、历史、书签和
  检查器的原生浏览器。它只打开 Luciole 页面，不解析 HTML。
- **示例、文档与截图**：可以直接运行的界面程序，以及语言和工具的手册。

前端引擎复用后端语言 `../后端语言/解释器/source/` 的词法、语法和求值
内核；两个目录需要放在同一发布树中。除此之外没有运行时依赖。

## 目录

```text
前端语言/
├── README.md
├── Makefile               构建解释器、浏览器、测试
├── 解释器/
│   ├── README.md
│   ├── luciole-frontend   命令行工具（arm64）
│   └── 源代码/            .lucp/.page/.lui 解析、样式、布局、绘制、运行时
├── 浏览器/
│   ├── README.md
│   ├── navigateur         浏览器可执行文件（arm64）
│   ├── Navigateur.app     macOS 双击启动包
│   └── 源代码/            navigateur.c
├── 平台/
│   ├── macos/             Cocoa、CoreGraphics、CoreText、HTTP(S)、WebSocket
│   └── windows/           Win32/GDI 端口（未编译、未测试）
├── 工具/                  命令行入口与窗口演示
├── 测试/                  集成测试、格式测试、安全测试
├── 示例/                  登录、仪表盘、表单、主题、模块、简化页面
├── 文档/                  语言规范、组件、样式、浏览器与构建手册
└── 截图/                  实际运行截图
```

## 构建

需要 macOS、clang 和系统自带的 CoreGraphics/CoreText/AppKit 框架。
不需要 Python、Node.js、Qt、WebKit 或 Electron。

```sh
cd 前端语言
make              # 解释器/luciole-frontend
make navigateur   # 浏览器/navigateur
make app          # 浏览器/Navigateur.app
make test         # 安全测试 + 格式测试 + 40 项集成测试
```

`make` 会直接编译 `../后端语言/解释器/source/` 中的内核源码，不会复制
或修改它。

## 运行

```sh
./解释器/luciole-frontend vérifier 示例/connexion.lucp
./解释器/luciole-frontend rendre 示例/tableau_de_bord.lucp /tmp/tableau.png 1280 900

./浏览器/navigateur                              # 浏览器首页
./浏览器/navigateur 示例/tableau_de_bord.lucp    # 打开一个页面
open 浏览器/Navigateur.app                       # 双击启动
```

`luciole-frontend` 的子命令：

```text
vérifier   检查语法与语义
rendre     渲染为 PNG
arbre      打印节点树
scénario   回放点击/输入脚本并截图
formater   格式化源码
init       创建页面骨架
servir     启动本地静态服务
construire 打包成 .app
exécuter   在窗口中打开
```

## 第一个页面

新建 `bonjour.lucp`：

```luciole
page "Bonjour" thème "sombre"
  thème "sombre"
    fond "#0b1220"
    surface "#121c2b"
    accent "#4da3ff"
    texte "#e6edf3"
  fin
  état nom = "Camille"
  état message = ""

  fonction saluer()
      message = "Bonjour " + nom + " !"
  fin

  style "page"
    fond "@fond"
  fin
  style "carte"
    fond "@surface"
    rayon 12
    marge 22
    espace 12
  fin
  style "bouton.primaire"
    fond "@accent"
    couleur "#06121f"
    rayon 8
    marge 10
  fin

  colonne marge 40 espace 16
    titre "Bonjour" taille 32
    carte
      champ ("Votre nom") lié nom placeholder "Camille"
      bouton "Saluer" classe "primaire" au_clic (saluer())
      texte (message) taille 16
    fin
  fin
fin
```

```sh
./解释器/luciole-frontend vérifier bonjour.lucp
./浏览器/navigateur bonjour.lucp
```

## 三种源格式

| 格式 | 用途 | 特点 |
|---|---|---|
| `.lucp` | 完整界面语言 | 状态、派生、样式、主题、视图、路由、组件、模块 |
| `.page` | 静态页面 | 块以 `fin` 结束，适合简单页面和快速原型 |
| `.lui` | 逐行节点文档 | 每行一个节点，三个字段用 `\|` 分隔，适合生成或缓存 |

三种格式由同一个引擎解析成相同的节点树，最终都走同一条布局与绘制
流程。

## 文档

从 [文档索引](文档/README.md) 开始。推荐顺序：

1. [快速开始](文档/03-快速开始.md)
2. [界面语言规范](文档/01-界面语言规范.md)
3. [语法参考](文档/02-语法参考.md)
4. [组件手册](文档/04-组件手册.md)
5. [样式与布局](文档/05-样式与布局.md)
6. [响应式编程](文档/06-响应式编程.md)
7. [网络与数据](文档/07-网络与数据.md)
8. [浏览器手册](文档/09-浏览器手册.md)

需要精确语法时查 [语法EBNF](文档/12-语法EBNF.md)，写 C 扩展时查
[运行时API](文档/13-运行时API.md)。

## 截图

![登录页](截图/01-connexion.png)

![仪表盘](截图/02-tableau-de-bord.png)

![浏览器](截图/05-navigateur-accueil.png)

## 已知限制

- 渲染是整体重算：每次状态变化都会重建节点树、重新布局、重新绘制。
- `image`/`icône` 只画占位框，未解码 PNG/JPEG。
- 文本选择、复制/粘贴、输入法组合文本的完整显示尚未实现。
- `wss://` 未实现，仅支持 `ws://`。
- Windows 端口只有源码，未编译、未测试。

## 平台

当前随附的二进制为 macOS arm64。引擎和浏览器依赖 Cocoa/CoreGraphics/
CoreText，其他平台需要移植平台层。

## 许可

MIT，见仓库根目录的 `LICENSE`。
