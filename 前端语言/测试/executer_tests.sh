#!/bin/sh
# ============================================================
# Tests d’intégration du front-end Luciole
# ============================================================
set -eu

RACINE=$(cd "$(dirname "$0")/.." && pwd)
OUTIL="$RACINE/解释器/luciole-frontend"
NAVIGATEUR="$RACINE/浏览器/navigateur"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/luciole-tests.XXXXXX")
trap 'rm -rf "$TMP"' EXIT INT TERM

reussis=0
echecs=0

ok() {
    reussis=$((reussis + 1))
    printf '  ok   %s\n' "$1"
}

echec() {
    echecs=$((echecs + 1))
    printf '  ÉCHEC %s\n' "$1"
}

verifier_png() {
    fichier=$1
    if [ ! -s "$fichier" ]; then
        echec "PNG absent : $fichier"
        return 1
    fi
    if [ "$(dd if="$fichier" bs=1 count=8 2>/dev/null | od -An -tx1 | tr -d ' \n')" != "89504e470d0a1a0a" ]; then
        echec "PNG invalide : $fichier"
        return 1
    fi
    ok "PNG $(basename "$fichier")"
}

echo "== Vérification des exemples =="

for page in "$RACINE"/示例/*.lucp "$RACINE"/示例/*.page "$RACINE"/示例/*.lui "$RACINE"/示例/modules/page.lucp; do
    [ -f "$page" ] || continue
    if "$OUTIL" vérifier "$page" >/dev/null 2>"$TMP/err"; then
        ok "vérifier $(basename "$page")"
    else
        cat "$TMP/err" >&2
        echec "vérifier $(basename "$page")"
    fi
done

echo "== Détection des erreurs =="

if "$OUTIL" vérifier "$RACINE/测试/fixtures/syntaxe-invalide.lucp" >/dev/null 2>&1; then
    echec "syntaxe invalide acceptée"
else
    ok "syntaxe invalide refusée"
fi

if "$OUTIL" vérifier "$RACINE/测试/fixtures/cycle-a.lucp" >/dev/null 2>&1; then
    echec "cycle d’inclusion accepté"
else
    ok "cycle d’inclusion détecté"
fi

echo "== Rendu natif =="

"$OUTIL" rendre "$RACINE/示例/connexion.lucp" "$TMP/connexion.png" 1100 760 >/dev/null
verifier_png "$TMP/connexion.png"
"$OUTIL" rendre "$RACINE/示例/tableau_de_bord.lucp" "$TMP/tdb.png" 1280 900 >/dev/null
verifier_png "$TMP/tdb.png"
"$OUTIL" rendre "$RACINE/示例/annuaire.lucp" "$TMP/annuaire.png" 1100 800 >/dev/null
verifier_png "$TMP/annuaire.png"
"$OUTIL" rendre "$RACINE/示例/modules/page.lucp" "$TMP/modules.png" 1000 700 >/dev/null
verifier_png "$TMP/modules.png"
"$OUTIL" rendre "$RACINE/示例/formulaire.lucp" "$TMP/formulaire.png" 1100 900 >/dev/null
verifier_png "$TMP/formulaire.png"
"$OUTIL" rendre "$RACINE/示例/theme_animation.lucp" "$TMP/theme.png" 1100 800 >/dev/null
verifier_png "$TMP/theme.png"
# fenêtre étroite : la disposition doit rester calculable
"$OUTIL" rendre "$RACINE/示例/tableau_de_bord.lucp" "$TMP/tdb-etroit.png" 760 900 >/dev/null
verifier_png "$TMP/tdb-etroit.png"

# formats simplifiés : la même page doit se dessiner en .page et en .lui
"$OUTIL" rendre "$RACINE/示例/connexion-page.page" "$TMP/connexion-page.png" 900 700 >/dev/null
verifier_png "$TMP/connexion-page.png"
"$OUTIL" rendre "$RACINE/示例/connexion-page.lui" "$TMP/connexion-lui.png" 900 700 >/dev/null
verifier_png "$TMP/connexion-lui.png"
"$OUTIL" rendre "$RACINE/示例/tableau-page.page" "$TMP/tableau-page.png" 900 700 >/dev/null
verifier_png "$TMP/tableau-page.png"
"$OUTIL" rendre "$RACINE/示例/tableau-page.lui" "$TMP/tableau-lui.png" 900 700 >/dev/null
verifier_png "$TMP/tableau-lui.png"

echo "== Scénarios d’interaction =="

cat > "$TMP/connexion.txt" <<'SCENARIO'
clic 300 220
taper observateur
capturer /tmp/luciole-test-connexion-1.png
clic 300 282
taper secret123
capturer /tmp/luciole-test-connexion-2.png
clic 160 355
capturer /tmp/luciole-test-connexion-3.png
redimensionner 760 600
capturer /tmp/luciole-test-connexion-4.png
SCENARIO

cp "$RACINE/示例/connexion.lucp" "$TMP/connexion-copie.lucp"
"$OUTIL" scénario "$TMP/connexion-copie.lucp" "$TMP/connexion.txt" "$TMP/connexion-final.png" 1100 760 >/dev/null
verifier_png /tmp/luciole-test-connexion-1.png
verifier_png /tmp/luciole-test-connexion-3.png
if cmp -s /tmp/luciole-test-connexion-1.png /tmp/luciole-test-connexion-3.png; then
    echec "la connexion ne change pas l’affichage"
else
    ok "saisie + clic modifient l’affichage"
fi

cat > "$TMP/annuaire.txt" <<'SCENARIO'
clic 300 190
taper Observation
capturer /tmp/luciole-test-annuaire-filtre.png
SCENARIO
"$OUTIL" scénario "$RACINE/示例/annuaire.lucp" "$TMP/annuaire.txt" "$TMP/annuaire-final.png" 1100 800 >/dev/null
if cmp -s "$TMP/annuaire.png" /tmp/luciole-test-annuaire-filtre.png; then
    echec "le filtre de l’annuaire ne change pas l’affichage"
else
    ok "filtre dérivé appliqué"
fi

cat > "$TMP/route.txt" <<'SCENARIO'
clic 1200 50
capturer /tmp/luciole-test-route.png
SCENARIO
"$OUTIL" scénario "$TMP/dashboard.lucp" "$TMP/route.txt" "$TMP/route-final.png" 1280 900 >/dev/null 2>&1 || true

cat > "$TMP/formulaire.txt" <<'SCENARIO'
clic 300 185
taper Aya Benali
clic 917 173
capturer /tmp/luciole-test-formulaire.png
SCENARIO
cp "$RACINE/示例/formulaire.lucp" "$TMP/form-copie.lucp"
"$OUTIL" scénario "$TMP/form-copie.lucp" "$TMP/formulaire.txt" "$TMP/formulaire-final.png" 1100 900 >/dev/null
if cmp -s "$TMP/formulaire.png" /tmp/luciole-test-formulaire.png; then
    echec "l’ajout dans le formulaire ne change pas l’affichage"
else
    ok "formulaire : validation + ajout"
fi

echo "== JSON =="

cat > "$TMP/json.lucp" <<'LUCJSON'
page "JSON" thème "x"
  état données = depuis_json("{\"a\": 1, \"b\": [true, \"ok\"]}")
  style "page"
    fond "#000000"
  fin
  colonne marge 20
    texte (vers_json(données)) taille 14
  fin
fin
LUCJSON
if "$OUTIL" rendre "$TMP/json.lucp" "$TMP/json.png" 800 600 >/dev/null 2>"$TMP/json.err"; then
    verifier_png "$TMP/json.png"
else
    cat "$TMP/json.err" >&2
    echec "rendu JSON"
fi

echo "== Formateur =="
cp "$RACINE/示例/annuaire.lucp" "$TMP/format.lucp"
"$OUTIL" formater "$TMP/format.lucp" --écrire >/dev/null
"$OUTIL" vérifier "$TMP/format.lucp" >/dev/null
cp "$TMP/format.lucp" "$TMP/format1.lucp"
"$OUTIL" formater "$TMP/format.lucp" --écrire >/dev/null
if cmp -s "$TMP/format.lucp" "$TMP/format1.lucp"; then
    ok "formateur idempotent"
else
    echec "formateur non idempotent"
fi

echo "== Empaquetage .app =="

# le paquet doit conserver le format de la page et un binaire non vide
for entree in "$RACINE/示例/connexion.lucp" "$RACINE/示例/connexion-page.page" "$RACINE/示例/connexion-page.lui"; do
    base=$(basename "$entree")
    paquet="$TMP/Paquet-$base.app"
    if "$OUTIL" construire "$entree" --sortie "$paquet" >/dev/null 2>"$TMP/err"; then
        case "$base" in
            *.page) extension=.page ;;
            *.lui) extension=.lui ;;
            *) extension=.lucp ;;
        esac
        if [ ! -s "$paquet/Contents/MacOS/navigateur" ]; then
            echec "binaire vide dans le paquet $base"
        elif [ ! -s "$paquet/Contents/Resources/app$extension" ]; then
            cat "$TMP/err" >&2
            echec "ressource app$extension absente du paquet $base"
        else
            ok "paquet $base (app$extension)"
        fi
    else
        cat "$TMP/err" >&2
        echec "construire $base"
    fi
done

if "$OUTIL" construire "$RACINE/浏览器" --sortie "$TMP/Refus.app" >/dev/null 2>&1; then
    echec "répertoire accepté comme page"
else
    ok "répertoire refusé comme page ou binaire"
fi

echo "== Navigateur (capture hors fenêtre) =="
if [ -x "$NAVIGATEUR" ]; then
    "$NAVIGATEUR" --capture 1280 860 "$TMP/nav-accueil.png" luciole://accueil >/dev/null 2>&1
    verifier_png "$TMP/nav-accueil.png"
    "$NAVIGATEUR" --capture 1280 900 "$TMP/nav-local.png" "$RACINE/示例/connexion.lucp" >/dev/null 2>&1
    verifier_png "$TMP/nav-local.png"
    "$NAVIGATEUR" --capture 1280 900 "$TMP/nav-page.png" "$RACINE/示例/connexion-page.page" >/dev/null 2>&1
    verifier_png "$TMP/nav-page.png"
    "$NAVIGATEUR" --capture 1280 900 "$TMP/nav-lui.png" "$RACINE/示例/connexion-page.lui" >/dev/null 2>&1
    verifier_png "$TMP/nav-lui.png"

    # index de dossier : index.page puis index.lui
    mkdir -p "$TMP/site-page" "$TMP/site-lui"
    cp "$RACINE/示例/connexion-page.page" "$TMP/site-page/index.page"
    cp "$RACINE/示例/connexion-page.lui" "$TMP/site-lui/index.lui"
    "$NAVIGATEUR" --capture 900 700 "$TMP/nav-index-page.png" "$TMP/site-page" >/dev/null 2>&1
    verifier_png "$TMP/nav-index-page.png"
    "$NAVIGATEUR" --capture 900 700 "$TMP/nav-index-lui.png" "$TMP/site-lui" >/dev/null 2>&1
    verifier_png "$TMP/nav-index-lui.png"
else
    echec "navigateur non construit (make navigateur)"
fi

echo
printf '%s test(s) réussi(s), %s échec(s)\n' "$reussis" "$echecs"
[ "$echecs" -eq 0 ]
