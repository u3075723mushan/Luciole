# `.lucp` 语言的 EBNF 语法

记法：`*` 表示零或多次，`+` 表示一次或多次，`?` 表示可选，`|` 表示选择，
`(` `)` 表示分组。引号内的字面量是关键字或符号。`IDENT` 是 Unicode 标识符，
`CHAÎNE` 是 Luciole 字符串，`NOMBRE` 是整数或小数，`EXPR` 是完整的 Luciole
表达式。

```ebnf
document        = "page" CHAÎNE ( "thème" CHAÎNE )? NEWLINE
                  déclaration*
                  "fin" EOF ;

déclaration     = inclusion
                | thème
                | style
                | vue
                | route
                | état
                | dérivé
                | fonction
                | composant
                | cycle_de_vie
                | nœud_ui ;

inclusion       = "inclure" CHAÎNE NEWLINE ;
état            = ( "état" | "etat" ) IDENT "=" EXPR NEWLINE ;
dérivé          = ( "dérivé" | "derive" ) IDENT "=" EXPR NEWLINE ;

fonction        = "fonction" IDENT "(" paramètres? ")" NEWLINE
                  instruction*
                  "fin" ;
paramètres      = IDENT ( "," IDENT )* ;
cycle_de_vie    = ( "au_démarrage" | "au_demarrage"
                  | "au_démontage" | "au_demontage" )
                  NEWLINE instruction* "fin" ;

thème           = ( "thème" | "theme" ) CHAÎNE NEWLINE
                  entrée_thème*
                  "fin" ;
entrée_thème    = IDENT valeur+ NEWLINE ;

style           = "style" CHAÎNE NEWLINE
                  ( déclaration_style | état_style )*
                  "fin" ;
déclaration_style = IDENT valeur+ NEWLINE ;
état_style      = ( "au_survol" | "au_focus" | "au_actif"
                  | "au_désactivé" | "au_desactive"
                  | "au_sélectionné" | "au_selectionne"
                  | "au_erreur" | "au_succès" | "au_succes" ) NEWLINE
                  déclaration_style*
                  "fin" ;

vue             = "vue" CHAÎNE NEWLINE nœud_ui* "fin" ;
route           = "route" CHAÎNE "vers" CHAÎNE NEWLINE ;

composant       = "composant" IDENT "(" paramètres? ")" NEWLINE
                  nœud_ui*
                  "fin" ;

nœud_ui         = condition
                | boucle
                | utilisation
                | élément ;
condition       = "si" EXPR "alors" NEWLINE nœud_ui*
                  ( "sinon" NEWLINE nœud_ui* )?
                  "fin" ;
boucle          = "pour" "chaque" IDENT "dans" EXPR "faire" NEWLINE
                  nœud_ui*
                  "fin" ;
utilisation     = "utiliser" IDENT "(" arguments? ")" attributs? NEWLINE ;
arguments       = EXPR ( "," EXPR )* ;

élément         = IDENT ( "(" EXPR ")" )? attributs? ( NEWLINE bloc )? ;
bloc            = nœud_ui* "fin" ;
attributs       = attribut* ;
attribut        = IDENT valeur+ ;
valeur          = CHAÎNE | NOMBRE | "vrai" | "faux" | IDENT
                | "(" EXPR ")" ;
```

## 上下文约束

1. 容器元素（`colonne`、`rangée`、`grille`、`empilé`、`défilement`、`carte`、
   `panneau`、`section`、`barre`、`onglets`、`onglet`、`accordéon`、`arbre`、
   `modal`、`tiroir`、`menu`、`infobulle`、`formulaire`、`groupe`）必须打开一个
   以 `fin` 结束的块。
2. 简单元素（`titre`、`texte`、`bouton`、`champ`、`tableau`、`liste`、
   `pagination`、`graphique` 等）占一行，没有 `fin`。
3. 元素的属性与它的开头写在同一行。
4. `lié`、`lie`、`nom`、`id` 恰好读取一个值，即使这个值恰好是另一个属性的名字。
5. `utiliser` 的参数是表达式；可以是字面量、调用、列表或字典。
6. 第一条指令不是 `page` 的文档会被拒绝。
7. 被包含的模块必须是完整文档（`page` … `fin`）；只会合并它的组件、样式、
   主题、视图、路由、状态和函数。

## 表达式优先级

优先级沿用 Luciole：`ou` < `et` < `non` < 比较 < `+ -` < `* /` < 一元 <
后缀（调用、索引）。

## 完整示例

```luciole
page "Exemple" thème "sombre"
  état nom = ""
  fonction saluer()
      nom = "Bonjour " + nom
  fin
  style "page"
    fond "@fond"
  fin
  colonne marge 24
    champ ("Nom") lié nom
    bouton "Saluer" au_clic (saluer())
    texte (nom)
  fin
fin
```
