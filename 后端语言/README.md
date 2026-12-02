# Luciole 后端语言

Luciole 是一门以法语为表层语言的通用编程语言。关键字、内建函数、错误信息
和示例全部使用法语，源文件扩展名为 `.luc`。

这个目录只包含**语言本身**：C99 解释器、语言规范、教程和示例。解释器不依赖
Python、Node.js、JVM、WebKit 或任何其他语言运行时，编译后得到一个独立的
本机可执行文件。

## 目录

```text
后端语言/
├── README.md
├── 文档/
│   ├── README.md          文档索引与阅读顺序
│   ├── 语言规范.md        词法、语法、语义的完整定义
│   ├── 语法速查.md        EBNF、优先级、关键字与符号表
│   ├── 内建函数.md        98 个内建函数的签名与行为
│   ├── 入门教程.md        从第一个程序到闭包的渐进教程
│   └── 错误参考.md        错误分类、定位与常见排查
├── 解释器/
│   ├── README.md          构建、运行与源码结构
│   ├── luciole            已编译的 arm64 可执行文件
│   ├── Luciole.app        macOS 双击启动包
│   ├── Makefile
│   ├── source/            C99 源码
│   └── tests/             C 测试程序
└── 示例/                  五个可直接运行的 .luc 程序
```

## 快速开始

在 macOS 上可以直接运行随附的二进制：

```sh
cd 解释器
./luciole exécuter ../示例/bonjour.luc
```

从源码构建：

```sh
cd 解释器
make            # 生成 ./luciole
make test       # 编译并运行 106 项测试
make app        # 生成 Luciole.app
```

运行一个程序：

```sh
./luciole exécuter ../示例/demonstration.luc
./luciole ../示例/recursion.luc
```

不带参数启动交互式终端：

```sh
./luciole
```

```text
luciole> soit prénom = "Camille"
luciole> afficher("Bonjour, " + prénom)
Bonjour, Camille
luciole> fonction double(v)
      ..> retourner v * 2
      ..> fin
luciole> afficher(double(21))
42
```

## 语言一瞥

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

pour chaque fruit dans ["pomme", "poire"] faire
    afficher(fruit)
fin
```

- 动态类型，类型属于值而不属于变量。
- `soit` 声明不可重新赋值的名字，`variable` 声明可修改的名字。
- 函数是一等值，支持递归、匿名函数和闭包。
- 列表与字典是内建值；字符串、列表、字典都支持索引。
- 除法始终得到小数：`10 / 2` 的结果是 `5.0`。
- 条件必须是布尔值，`si 1 alors` 会被拒绝。
- 缩进没有语法意义；换行只在特定位置参与语法。

## 文档怎么读

第一次接触这门语言：

1. [入门教程](文档/入门教程.md) —— 按顺序写出并运行程序。
2. [语法速查](文档/语法速查.md) —— 写代码时放在手边。
3. [语言规范](文档/语言规范.md) —— 需要精确语义时查阅。
4. [内建函数](文档/内建函数.md) —— 查函数签名。
5. [错误参考](文档/错误参考.md) —— 程序报错时对照。

解释器内部结构见 [解释器/README.md](解释器/README.md)。

## 平台

解释器是纯 C99，只用 POSIX 与标准 C 库。当前随附的二进制为 macOS arm64；
在其他平台上执行 `make` 重新编译即可。`Luciole.app` 是 macOS 的双击启动包，
内部只有原生启动器和解释器两个可执行文件，没有脚本。

## 许可

MIT，见仓库根目录的 `LICENSE`。
