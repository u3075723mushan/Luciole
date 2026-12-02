# 页面语言（.page）与渲染文档（.lui）

本文说明 Luciole 引擎在完整界面语言 `.lucp` 之外还能加载的两种**简化**格式。

```text
.page ──┐
        ├──▸ 原生解析 → 节点树 → 布局 → 绘制
.lui  ──┘
```

两种格式都不生成 HTML、CSS 或 JavaScript。

---

## 1. 来源与定位

页面语言和 `.lui` 文档都由前端语言的原生引擎直接解析。`.page` 是供人编写、也方便人阅读的静态页面源文件；`.lui` 是以行为单位的节点文档格式，主要用作传输格式，也可以由其他工具生成。发布版不附带任何生成器：引擎直接读取这两种格式，并像处理 `.lucp` 一样构建相同的原生节点树。

| 格式 | 编写者 | 读取者 | 用途 |
|---|---|---|---|
| `.luc` | 用户 | `luciole` | 程序 |
| `.page` | 用户（或其他工具） | `luciole-frontend`、浏览器 | 可读的静态页面 |
| `.lui` | 其他工具 | `luciole-frontend`、浏览器 | 逐行节点文档 |
| `.lucp` | 用户 | `luciole-frontend`、浏览器 | 完整界面 |

---

## 2. `.lui` 格式

每个节点一行，三个字段用 `|` 分隔：

```text
CODE|options|cellules
```

- `options`：`clé=valeur` 形式，用逗号分隔；
- `cellules`：文本，用 `U+001F`（单元分隔符）分隔；
- `FIN` 关闭最近打开的容器；
- `FINPAGE` 结束文档。

选项值中的 `%`、`,` 和 `=` 会转义为 `%25`、`%2C`、`%3D`：像 `champs=compte%2Cmot_de_passe` 这样的列表仍然是一个值。引擎在读取文档时解码这些序列。

| 代码 | 引擎中的元素 | 容器 |
|---|---|---|
| `PAGE` | 根节点、文档标题 | 是（由 `FINPAGE` 关闭） |
| `COL` | `colonne` | 是 |
| `LIG` | `rangée` | 是 |
| `CARTE` | `carte` | 是 |
| `TITRE` | `titre` | 否 |
| `TEXTE` | `texte` | 否 |
| `ETIQ` | `étiquette` | 否 |
| `METRIQUE` | 由三段文本组成的 `carte` | 否 |
| `BTN` | `bouton` | 否 |
| `CHAMP` | `champ`（`secret=1` → `champ_secret`） | 否 |
| `TAB` | `tableau`（列 + `source`） | 块，直到 `FIN` |
| `RANGEE` | 表格行 | 否 |
| `FILET` | `séparateur` | 否 |
| `VIDE` | `vide`（`hauteur`） | 否 |

完整示例：

```text
PAGE|fond=#0b1020|Connexion
COL|marge=28,espace=14
TITRE|taille=30,gras=1|Bonjour
CHAMP|nom=compte,placeholder=请输入账号|账号
BTN|action=/connexion,methode=post|进入平台
FIN
FINPAGE
```

---

## 3. `.page` 格式

`.page` 是可读的源文件；引擎直接解析它，不经过任何生成器，语法与页面语言规范一致。

```text
page "Connexion" fond "#0b1020"
  colonne marge 28 espace 14
    titre "Bonjour" taille 30 gras
    champ "账号" nom compte placeholder "请输入账号"
    bouton "进入平台" action /connexion methode post ton primaire
  fin
```

与渲染有关的规则：

- 选项写成 `nom valeur`；当裸词表示的是符号时，可以只写裸词（`nom compte`、`action /connexion`、`ton primaire`）；
- `gras`、`centre`、`secret`、`italique`、`enrouler` 是标志位；
- `#0b1020` 是裸颜色，单独的 `#` 仍然是注释；
- `12px` 原样保留；
- `carte` 的内容会成为一个子 `titre`，以便引擎绘制卡片标题。

引擎识别的布局选项：

| 选项 | 效果 |
|---|---|
| `marge`、`marge_haut/bas/gauche/droite` | **内**边距；只给一个值时应用到四条边 |
| `espace` | 容器子元素之间的间隔 |
| `interligne` | 行高；`1.35` 是常规取值 |
| `taille`、`couleur`、`fond`、`bord`、`bord_couleur`、`rayon` | 排版与表面 |
| `largeur`、`hauteur` | 强制尺寸 |

`marge` 是 padding：在带颜色的元素（`filet`、`carte`）上，绘制出的表面包含这段边距。要让两个兄弟块拉开距离，请使用 `espace` 或 `vide`，绝不要在 `filet` 上用 `marge`——否则线条会变粗。

### 3 bis. 表单按钮

同时带有 `action` 和 `champs` 的 `bouton`（或 `lien`）是一个声明式表单：

```text
CHAMP|nom=compte,valeur=admin|账号
CHAMP|nom=mot_de_passe|口令
BTN|action=/connexion.lui,methode=post,champs=compte%2Cmot_de_passe|进入
```

点击时，引擎会：

1. 收集 `champs` 中每个命名字段的当前值（绑定的状态、`valeur` 属性，或输入的文本）；
2. 以 `application/x-www-form-urlencoded` 向 `action` 发送请求，方法为指定的方法（默认为 `post`）；
3. 如果响应是一个页面文档（`.lui` 或 `.page`），就**替换当前页面**；如果服务返回错误（状态码 ≥ 400），则显示其消息；
4. 没有 `champs` 时，按钮只做普通导航：内部路由（`/chemin`）或绝对地址（`http(s)://…`）。

文档可以是响应本身，也可以放在 JSON 信封的 `corps` 字段中（`{"statut":200,"corps":"PAGE|…"}`）：两种形式都接受，嵌套信封也接受。

既没有 `lié` 也没有 `valeur` 的字段**初始为空**：它的 `texte` 是标签，绘制在上方，永远不是值。输入的取值在节点树一次次重建之间保留。

截图：`截图/15-formulaire-soumission.png`（填好的表单，以及随后从服务收到的确认页面）。

收到的页面在事件处理**之后**加载，以免在遍历节点树时释放它。

---

## 4. 格式检测

`page_analyser_auto()` 按以下顺序选择：

1. 扩展名 `.lui` → `.lui` 分析器；
2. 扩展名 `.page` → `.page` 分析器；
3. 扩展名 `.lucp` → 完整分析器，**不做启发式猜测**：`.lucp` 文件即使看起来像页面，也仍按 `.lucp` 处理；
4. 没有已知扩展名（HTTP、标准输入）→ 按内容检测：开头是 `PAGE|` → `.lui`；`page "…"` 且不含 `=`、不含 `.lucp` 保留字（`thème`、`état`、`dérivé`、`style`、`vue`、`route`、`composant`、`fonction`、`inclure`）→ `.page`；否则 `.lucp`。

显式扩展名始终优先：那是作者的意图，不是猜测。

---

## 5. 与引擎的对应关系

页面语言中的名称会转换为 `page_grammaire.h` 里的词汇：`filet` → `séparateur`，`ligne`/`rangee` → `rangée`，`etiquette` → `étiquette`，`metrique` → `métrique`。

有两种构造会转换为引擎已经会绘制的元素，而不是新增绘制代码：

| 源写法 | 转换 |
|---|---|
| `metrique "a" "b" "c"` | 包含 `etiquette`、`titre`、`texte` 的 `carte` |
| `tableau "a" "b"` + `rangee …` | `colonnes`（列表）和 `source`（字典列表）属性，由 `dessiner_tableau` 读取 |
| `bouton "…" action /route` | `au_clic` 属性，值为 `(naviguer("/route"))` |
| `carte "Titre"` | `carte` + 子 `titre` |

---

## 6. 限制

- 没有状态、命名样式、路由和组件：这些概念只存在于 `.lucp`。
- `.page` 中不能写表达式：该格式描述的是静态页面。
- `.lui` 是传输格式，不面向手工编辑，但仍然可读，便于诊断。
- `action` 缺少开头的 `/` 时不会被转换为导航：按钮保持无处理器状态，什么也不做。

---

## 7. 截图

| 文件 | 内容 |
|---|---|
| `截图/13-connexion-page-lui.png` | 从 `.lui` 渲染的登录页面 |
| `截图/14-tableau-de-bord-page.png` | 从 `.page` 渲染的仪表盘 |
| `截图/15-formulaire-soumission.png` | 填好并提交的 `.lui` 表单，以及渲染出的响应页面 |

以上截图来自 `示例/connexion-page.*` 和 `示例/tableau-page.*` 两个示例，由 `luciole-frontend rendre` 渲染。前端语言当前版本 1.1，配套 Luciole 解释器 0.2.0。
