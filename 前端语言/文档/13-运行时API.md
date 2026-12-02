# 运行时与引擎 API

公开头文件位于 `解释器/源代码/`。内部 API 在 `page_runtime_interne.h`。

## 1. 页面生命周期

```c
PageRuntime *rt = page_runtime_creer(&hote);
page_runtime_activer(rt);
if (!page_runtime_charger_fichier(rt, "page.lucp")) {
    fprintf(stderr, "%s\n", page_runtime_message_erreur(rt));
}
page_runtime_definir_taille(rt, 1100, 760);
page_disposer_arbre(rt, page_cg_backend(rendu));
PageListeDessin liste;
page_liste_dessin_init(&liste);
page_peindre_arbre(rt, &liste, page_cg_backend(rendu));
page_cg_executer(rendu, &liste, 0, 0, 1100, 760);
…
page_liste_dessin_liberer(&liste);
page_runtime_liberer(rt);
```

主要函数：

| 函数 | 作用 |
|---|---|
| `page_runtime_creer(const PageHote *)` | 创建运行时；调用方接口可选（可传 `NULL`） |
| `page_runtime_charger_source/fichier` | 分析、初始化、构建、启动 |
| `page_runtime_definir_taille` | 调整页面尺寸 |
| `page_runtime_construire` | 重建节点树 |
| `page_runtime_naviguer` | 切换内部路由 |
| `page_runtime_evenement` | 处理事件 |
| `page_runtime_action` | 执行事件处理器 |
| `page_runtime_demarrer/arreter` | 生命周期 |
| `page_runtime_avancer` | 时钟与定时器 |
| `page_runtime_est_sale` / `marquer_propre` | 渲染标志 |
| `page_runtime_liberer` | 释放全部资源 |

## 2. 调用方接口

```c
typedef struct {
    void *contexte;
    char *(*requete)(void *, const char *methode, const char *url,
                     const char *corps, const char *entetes);
    char *(*lire_stockage)(void *, const char *cle);
    bool (*ecrire_stockage)(void *, const char *cle, const char *valeur);
    void (*naviguer)(void *, const char *chemin);
    void (*journal)(void *, const char *message);
    char *(*choisir_fichier)(void *, const char *filtre);
    void (*route_changee)(void *, const char *route);
    void *(*ws_ouvrir)(void *, const char *url, char **erreur);
    bool (*ws_envoyer)(void *, void *client, const char *texte);
    char *(*ws_recevoir)(void *, void *client);
    void (*ws_fermer)(void *, void *client);
    bool autoriser_fichiers;
    bool autoriser_reseau;
    const char *origine;
} PageHote;
```

`requete` 返回 JSON 字符串 `{"statut":200,"corps":"…","entetes":{…}}`。
`ws_recevoir` 返回已分配的消息，或 `NULL`。

## 3. 节点

```c
const Valeur *page_noeud_attribut(const PageNoeud *, const char *nom);
const char *page_noeud_texte_attribut(const PageNoeud *, const char *nom);
double page_noeud_nombre_attribut(const PageNoeud *, const char *nom, double defaut);
bool page_noeud_bool_attribut(const PageNoeud *, const char *nom);
Noeud *page_noeud_expression_attribut(const PageNoeud *, const char *nom);
PageNoeud *page_arbre_trouver_id(PageNoeud *, const char *id);
PageNoeud *page_arbre_trouver_cle(PageNoeud *, uint64_t cle);
void page_arbre_parcourir(PageNoeud *, void (*)(PageNoeud *, void *), void *);
```

`PageNoeud` 的常用字段：`type`、`id`、`classes`、`texte`、`style`、
`x`、`y`、`largeur`、`hauteur`、`cx`、`cy`、`cw`、`ch`、`defile_x`、
`defile_y`、`focus`、`survol`、`actif`、`nombre_enfants`、`enfants`。

## 4. 样式

```c
void page_style_initialiser(PageStyleCalcule *style, const char *type);
bool page_style_appliquer(PageStyleCalcule *style, const char *propriete,
                          PageValeur *valeurs, size_t nombre,
                          PageResolveurTheme resolveur, void *contexte);
bool page_couleur_analyser(const char *texte, PageCouleur *sortie);
bool page_selecteur_analyser(const char *texte, PageSelecteur *sortie);
```

## 5. 布局

```c
void page_disposer_arbre(PageRuntime *rt, const PageBackend *backend);
void page_mesurer_noeud(PageNoeud *noeud, double largeur_disponible,
                        double *largeur, double *hauteur,
                        const PageBackend *backend);
```

`PageBackend` 提供 `largeur_texte` 和 `hauteur_ligne`。macOS 渲染器用
CoreText 实现它们。

## 6. 绘制

```c
void page_liste_dessin_init(PageListeDessin *liste);
void page_liste_dessin_liberer(PageListeDessin *liste);
void page_peindre_arbre(PageRuntime *rt, PageListeDessin *liste,
                        const PageBackend *backend);
```

`PageCommande`：`type`、矩形、颜色、圆角半径、边框、不透明度、文本、
字体、字号、对齐、点集、图像路径。

## 7. macOS 渲染器

```c
PageRenduCg *page_cg_creer(double largeur, double hauteur, double echelle);
const PageBackend *page_cg_backend(PageRenduCg *);
void page_cg_executer(PageRenduCg *, const PageListeDessin *,
                      double sale_x, double sale_y,
                      double sale_largeur, double sale_hauteur);
void page_cg_executer_decale(PageRenduCg *, const PageListeDessin *,
                             double dx, double dy, …);
bool page_cg_ecrire_png(PageRenduCg *, const char *chemin);
```

## 8. macOS 窗口

```c
FenetreMac *fenetre_creer(const char *titre, double l, double h,
                          FenetreCallbacks callbacks);
void fenetre_definir_image(FenetreMac *, void *cgimage);
void fenetre_boucle(FenetreMac *);
void fenetre_liberer(FenetreMac *);
```

`FenetreCallbacks`：`evenement`、`tick`、`contexte`。

## 9. 校验

```c
bool page_verifier_document(const PageDocument *, PageDiagnostics *);
void page_diagnostics_liberer(PageDiagnostics *);
bool page_document_inclure_modules(PageRuntime *, PageDocument *, const char *);
```

## 10. 暴露给语言的函数

| 名称 | 签名 | 作用 |
|---|---|---|
| `naviguer` | `(chemin)` | 内部路由或调用方导航 |
| `journal` | `(message)` | 写入检查器日志 |
| `requête` | `(url [, méthode [, corps [, en-têtes]]])` | HTTP(S) |
| `depuis_json` | `(texte)` | JSON → Luciole 值 |
| `vers_json` | `(valeur)` | Luciole 值 → JSON |
| `lire_fichier` | `(chemin)` | 仅限本地 |
| `choisir_fichier` | `([filtre])` | 原生对话框 |
| `lire_stockage` | `(clé)` | 按源隔离的本地存储 |
| `écrire_stockage` | `(clé, valeur)` | 本地存储 |
| `ouvrir_websocket` | `(url)` | 返回标识符 |
| `envoyer_websocket` | `(id, texte)` | 发送 |
| `recevoir_websocket` | `(id)` | 返回消息或 `rien` |
| `fermer_websocket` | `(id)` | 关闭 |
| `définir_intervalle` | `(ms, fonction)` | 定时器 |
| `annuler_intervalle` | `(id)` | 停止 |

## 11. 工具返回码

`0` 成功，`1` 页面错误或执行错误，`2` 用法错误，`3` 文件不存在。
