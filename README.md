# Luciole

Luciole（法语“萤火虫”）是一门以法语为表层语言的编程语言，附带一套
原生的界面语言和专用浏览器。整个发布版只有 C99 实现：解释器、渲染引擎
和浏览器都是本机可执行程序，不依赖 Python、Node.js、JVM、WebKit、
Chromium 或 Electron。

```text
Luciole-0.2.0/
├── README.md
├── LICENSE
├── 后端语言/          .luc 通用编程语言
│   ├── README.md
│   ├── 文档/          语言规范、语法速查、内建函数、教程、错误参考
│   ├── 解释器/        C99 解释器、源码、测试、Luciole.app
│   └── 示例/          五个可直接运行的程序
└── 前端语言/          .lucp 界面语言
    ├── README.md
    ├── 文档/          语言规范、语法、组件、样式、浏览器、构建
    ├── 解释器/        渲染引擎与 luciole-frontend
    ├── 浏览器/        Navigateur Luciole 与源码
    ├── 平台/          macOS 窗口/绘制/网络，Windows 端口
    ├── 工具/          命令行入口、窗口演示
    ├── 测试/          集成、格式、安全测试
    ├── 示例/          登录、仪表盘、表单、主题、模块、简化页面
    └── 截图/          实际运行截图
```

## 两个项目

| | 后端语言 | 前端语言 |
|---|---|---|
| 源文件 | `.luc` | `.lucp`、`.page`、`.lui` |
| 用途 | 通用程序、脚本、服务端逻辑 | 声明式界面、桌面页面 |
| 实现 | C99 | C99 |
| 入口 | `后端语言/解释器/luciole` | `前端语言/解释器/luciole-frontend`、`前端语言/浏览器/navigateur` |
| 运行方式 | 终端、脚本、双击 `.app` | 原生窗口、PNG 渲染、专用浏览器 |
| 依赖 | 无外部运行时 | 复用后端语言的 C 内核与 macOS 系统框架 |

前端语言复用后端语言的词法、语法和求值内核，但两者可以独立阅读和
构建。发布树中不存在第三种解释器实现。

## 快速开始

### 运行 Luciole 程序

```sh
cd 后端语言/解释器
./luciole exécuter ../示例/bonjour.luc
./luciole ../示例/demonstration.luc
```

交互式终端：

```sh
./luciole
```

```text
luciole> soit prénom = "Camille"
luciole> afficher("Bonjour, " + prénom)
Bonjour, Camille
```

### 打开界面页面

```sh
cd 前端语言
./浏览器/navigateur 示例/tableau_de_bord.lucp
```

或者渲染成图片：

```sh
./解释器/luciole-frontend rendre 示例/connexion.lucp /tmp/connexion.png 1100 760
```

### 从源码构建

```sh
cd 后端语言/解释器 && make && make test
cd ../../前端语言 && make && make navigateur && make test
```

## 语言一瞥

后端语言：

```luciole
fonction carré(nombre)
    retourner nombre * nombre
fin

soit prénom = "Camille"
afficher("Bonjour, " + prénom)

variable compteur = 0
tant que compteur < 3 faire
    afficher(carré(compteur))
    compteur = compteur + 1
fin
```

前端语言：

```luciole
page "Bonjour" thème "sombre"
  état nom = "Camille"
  état message = ""

  fonction saluer()
      message = "Bonjour " + nom + " !"
  fin

  colonne marge 40 espace 16
    titre "Bonjour" taille 32
    champ ("Votre nom") lié nom
    bouton "Saluer" au_clic (saluer())
    texte (message)
  fin
fin
```

## 文档

每一门语言都有一份完整的规范、一份语法速查和一份教程：

| 文档 | 位置 |
|---|---|
| 后端语言规范 | [后端语言/文档/语言规范.md](后端语言/文档/语言规范.md) |
| 后端语法速查 | [后端语言/文档/语法速查.md](后端语言/文档/语法速查.md) |
| 后端入门教程 | [后端语言/文档/入门教程.md](后端语言/文档/入门教程.md) |
| 后端内建函数 | [后端语言/文档/内建函数.md](后端语言/文档/内建函数.md) |
| 前端语言规范 | [前端语言/文档/01-界面语言规范.md](前端语言/文档/01-界面语言规范.md) |
| 前端语法参考 | [前端语言/文档/02-语法参考.md](前端语言/文档/02-语法参考.md) |
| 前端 EBNF | [前端语言/文档/12-语法EBNF.md](前端语言/文档/12-语法EBNF.md) |
| 前端快速开始 | [前端语言/文档/03-快速开始.md](前端语言/文档/03-快速开始.md) |

## 截图

![登录页](前端语言/截图/01-connexion.png)

![仪表盘](前端语言/截图/02-tableau-de-bord.png)

![浏览器](前端语言/截图/05-navigateur-accueil.png)

## 平台

随附的二进制为 macOS arm64：

- `后端语言/解释器/luciole`
- `后端语言/解释器/Luciole.app`
- `前端语言/解释器/luciole-frontend`
- `前端语言/浏览器/navigateur`
- `前端语言/浏览器/Navigateur.app`

后端解释器是纯 C99 + POSIX，其他平台重新 `make` 即可。前端依赖
Cocoa/CoreGraphics/CoreText，目前只验证 macOS；Windows 端口只有源码。

## 许可

MIT。见 [LICENSE](LICENSE)。
