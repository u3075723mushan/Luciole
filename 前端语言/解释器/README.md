# 前端语言解释器与渲染引擎

`luciole-frontend` 把 `.lucp`、`.page`、`.lui` 解析成统一的节点树，计算
状态、样式和布局，输出绘制命令。它同时是浏览器使用的引擎和命令行工具。

## 构建

在 `前端语言/` 根目录执行：

```sh
make              # 生成 解释器/luciole-frontend
make test         # 安全测试、格式测试、40 项集成测试
make propre       # 删除 build/ 与生成的二进制
```

构建会编译：

- `解释器/源代码/`：页面语言的分析器、AST、验证器、样式、布局、绘制、
  运行时、事件、JSON；
- `../后端语言/解释器/source/`：Luciole 的词法、语法、AST、求值、值、
  内建函数；
- `平台/macos/`：CoreGraphics/CoreText 渲染、HTTP(S)、系统能力、WebSocket。

## 命令

```text
luciole-frontend vérifier FICHIER.lucp|.page|.lui
luciole-frontend rendre FICHIER.lucp|.page|.lui SORTIE.png [LARGEUR HAUTEUR]
luciole-frontend arbre FICHIER.lucp|.page|.lui
luciole-frontend scénario FICHIER.lucp SCRIPT SORTIE.png [L H]
luciole-frontend formater FICHIER.lucp [--écrire]
luciole-frontend init DOSSIER
luciole-frontend servir [DOSSIER] [--port N]
luciole-frontend construire FICHIER.lucp|.page|.lui [--sortie APP]
luciole-frontend exécuter FICHIER.lucp|.page|.lui
```

`vérifier` 只做解析和语义检查，不打开窗口，适合放进编辑器或提交钩子。
`rendre` 离屏渲染 PNG，用于文档和回归对比。`scénario` 按脚本回放点击、
输入、滚动和改窗口大小。`construire` 把页面和浏览器二进制打包成
`.app`，双击即可打开。

## 源码结构

```text
解释器/源代码/
├── page_analyseur.c/.h       .lucp 解析（表达式委托给 Luciole 内核）
├── page_formats.c/.h         .page 与 .lui 解析
├── page_grammaire.c/.h       元素、属性、事件名表
├── page_arbre.c/.h           页面 AST
├── page_verifier.c           语义检查：路由、组件、样式、模块、循环
├── page_style.c/.h           主题、样式级联、选择器、状态样式
├── page_runtime.c/.h         状态、派生、节点树、事件、路由、模块
├── page_evenements.c         鼠标、键盘、焦点、输入
├── page_disposition.c/.h     布局：colonne、rangée、grille、empilé、absolu
├── page_dessin.c/.h          节点树 → 绘制命令
├── page_json.c/.h            JSON 与网络数据
└── page_util.c/.h            字符串、缓冲区、路径等工具
```

`平台/macos/` 负责把绘制命令变成像素：

```text
rendu_cg.c      CoreGraphics/CoreText 绘制，PNG 输出
fenetre.c       Cocoa 窗口、事件循环
reseau.m        HTTP(S)、Cookie、系统对话框
systeme.m       剪贴板、通知、文件选择
websocket.c     ws:// 客户端
```

`浏览器/源代码/navigateur.c` 在引擎之上实现标签页、地址栏、历史、书签
和检查器。

## 数据流

```text
.lucp / .page / .lui
        │  词法 + 语法
        ▼
    页面 AST
        │  验证、合并模块
        ▼
   运行时节点树 + 状态 + 样式
        │  布局
        ▼
   绝对坐标与尺寸
        │  绘制命令
        ▼
   CoreGraphics / CoreText → 窗口或 PNG
```

## 测试

```sh
make test
```

测试分三层：

- `测试/test_securite.c`：来源隔离、文件访问边界；
- `测试/test_formats.c`：`.page`/`.lui` 解析与格式化；
- `测试/executer_tests.sh`：40 项集成测试，覆盖示例检查、渲染、交互
  场景、JSON、格式化、`.app` 打包和浏览器离屏截图。

## 平台

引擎的命令行部分依赖 CoreGraphics、CoreText、ImageIO、AppKit 和
Foundation；浏览器还依赖 Cocoa 窗口。当前验证环境为 macOS arm64。
`平台/windows/` 提供 Win32/GDI 的源码，但未编译、未测试。

## 许可

MIT。见仓库根目录的 `LICENSE`。
