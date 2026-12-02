# 解释器

Luciole 的 C99 解释器。词法分析、语法分析、抽象语法树、求值、内建函数、
交互式终端全部由一个可执行文件完成。

## 构建

需要 C99 编译器（`cc`、`clang` 或 `gcc`）和 `make`：

```sh
make            # 生成 ./luciole
make test       # 编译并运行 106 项测试
make app        # 生成 Luciole.app
make clean      # 删除对象文件、二进制、测试程序和 app 内容
```

在 macOS 上，`make app` 会额外编译原生启动器，并把解释器复制进
`Luciole.app/Contents/Resources/`。这个包里没有 `.sh`、`.py` 或
`.command` 脚本，只有两个 Mach-O 可执行文件和一个 `Info.plist`。

## 运行

```sh
./luciole                          # 交互式终端
./luciole exécuter ../示例/bonjour.luc
./luciole ../示例/recursion.luc    # 简写
./luciole --aide
./luciole --version
```

交互式终端保留跨行的全局环境：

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

输入 `quitter` 退出。退出码：`0` 成功，`1` 程序错误，`2` 用法错误，
`3` 文件不存在。

## 源码结构

```text
source/
├── principal.c       命令行入口、交互式终端
├── lexeur.c/.h       词法分析：记号、字符串、数字、UTF-8、BOM
├── analyseur.c/.h    递归下降语法分析、优先级、块
├── arbre.c/.h        AST 节点、语句、深拷贝
├── interpreteur.c/.h 作用域、闭包、调用、运算符
├── primitives.c/.h   98 个内建函数
├── valeur.c/.h       数字、文本、列表、字典、函数
├── grand.c/.h        超过 double 精度的十进制定点整数
├── json.c/.h         JSON 解析与序列化
├── empreinte.c/.h    SHA-256、PBKDF2-HMAC-SHA256、随机字节
├── erreur.c/.h       错误类型、位置、法语信息、源码摘录
├── utf8.c/.h         UTF-8 解码、长度、切分
├── luciole.h         公共头文件
└── lanceur.c         macOS 双击启动器
```

`tests/executer.c` 是测试程序本身，由 `make test` 编译；它不参与解释器
的构建，也不影响发布产物。

## 构建产物

```text
解释器/
├── luciole                         解释器
├── Luciole.app/
│   └── Contents/
│       ├── Info.plist
│       ├── MacOS/Luciole           原生启动器
│       └── Resources/luciole       解释器副本
└── tests/executer                  测试程序（make test 生成）
```

`Luciole.app` 的启动器由 `source/lanceur.c` 编译。它用
`_NSGetExecutablePath` 找到自己的位置，检查 `Contents/Resources/luciole`
是否存在，然后通过终端打开交互式会话。整个过程不涉及脚本。

## 实现要点

**值表示。** 数字统一用 `double` 保存；当整数的十进制形式超过 15 位时，
另外保存原始十进制字符串，并把 `+`、`-`、`*`、比较委托给 `grand.c`。
字符串按值复制；列表、字典、函数是带引用计数的对象。

**作用域。** 每个函数有词法作用域；每个块、每次循环迭代创建新作用域。
闭包按引用捕获定义处的作用域，并增加其引用计数，因此函数返回后捕获的
变量仍然有效。

**内存。** 列表、字典、函数、作用域用引用计数管理。函数保存函数体的
深拷贝，所以解析树可以在执行后释放，交互式终端也能保留已定义的函数。
函数与作用域互相引用形成的环不会在会话中途回收，最迟在会话结束时释放；
不含环的程序不会泄漏。

**错误。** 全局只保留第一个错误。每个错误记录类型、位置和消息；输出时
打印源码行和 `^` 指示列。所有面向用户的文本为法语。

**UTF-8。** 标识符从第一个字符起就接受非 ASCII 字母（`é`、`变量`）。
列号按字符计算，不按字节。文件头的 BOM 被忽略；其他位置的 BOM 是非法
字符。解释器不做 Unicode NFC 规范化，源文件应以 NFC 保存。

**递归。** 调用深度上限 500，超过时报告运行错误。

## 测试

```sh
make test
```

输出以这一行结束：

```text
106 tests, 0 échec(s)
```

覆盖范围包括：算术、优先级、比较、布尔、短路、类型、绑定、条件、循环、
函数、递归、闭包、匿名函数、列表、字典、转换、文本、注释、带重音的
标识符、中文标识符、BOM、自由缩进、JSON、哈希、密码、目录、`inclure`
模块、按列排序、环境变量；以及重新赋值 `soit`、未知名字、类型不匹配、
除以零、非法字符、缺少 `fin`、函数外 `retourner` 等错误路径。另有一组
专门测试换行规则、空块、末尾逗号、赋值目标、`sinon` 嵌套、保留字和
词法边界。

## 平台

源码使用 C99、POSIX 文件接口和标准库。macOS 上验证通过；Linux 及其他
POSIX 系统通常只需 `make`。Windows 需要自行处理 `unistd.h` 等差异，
当前未提供构建文件。

## 许可

MIT。见仓库根目录的 `LICENSE`。
