/* ============================================================
 * executer.c —— suite de tests de l’interpréteur C
 *
 * Fichier généré depuis l’ancien script shell, puis figé :
 * chaque cas écrit un programme temporaire, lance le binaire
 * et compare la sortie et le code de retour.
 * ============================================================ */

#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    const char *nom;
    const char *programme;
    const char *attendu;   /* NULL pour un test de code seul */
    int code;
} Cas;

static const Cas CAS[] = {
    {"affichage simple", "afficher(\"bonjour\")", "bonjour", 0},
    {"arithmétique", "afficher(2 + 3 * 4)", "14", 0},
    {"parenthèses", "afficher((2 + 3) * 4)", "20", 0},
    {"soustraction à gauche", "afficher(10 - 2 - 3)", "5", 0},
    {"division décimale", "afficher(100 / 4)", "25.0", 0},
    {"négation unaire", "afficher(-3 + 10)", "7", 0},
    {"comparaisons", "afficher(1 < 2)\nafficher(2 <= 2)\nafficher(3 > 4)", "vrai\nvrai\nfaux", 0},
    {"égalité entière et décimale", "afficher(2 == 2.0)", "vrai", 0},
    {"booléens", "afficher(vrai et faux)\nafficher(vrai ou faux)\nafficher(non vrai)", "faux\nvrai\nfaux", 0},
    {"court-circuit et", "afficher(faux et (1 / 0 == 1))", "faux", 0},
    {"court-circuit ou", "afficher(vrai ou (1 / 0 == 1))", "vrai", 0},
    {"types", "afficher(type_de(1))\nafficher(type_de(1.5))\nafficher(type_de(\"x\"))\nafficher(type_de(vrai))\nafficher(type_de([1]))\nafficher(type_de(rien))", "entier\ndécimal\nchaîne\nbooléen\nliste\nrien", 0},
    {"variable modifiable", "variable n = 1\nn = n + 1\nafficher(n)", "2", 0},
    {"condition si", "soit n = 15\nsi n >= 10 alors\n    afficher(\"admis\")\nsinon\n    afficher(\"refusé\")\nfin", "admis", 0},
    {"sinon", "si faux alors\n    afficher(\"a\")\nsinon\n    afficher(\"b\")\nfin", "b", 0},
    {"tant que", "variable i = 3\ntant que i > 0 faire\n    afficher(i)\n    i = i - 1\nfin", "3\n2\n1", 0},
    {"pour chaque liste", "pour chaque x dans [10, 20] faire\n    afficher(x)\nfin", "10\n20", 0},
    {"pour chaque chaîne", "pour chaque c dans \"abc\" faire\n    afficher(c)\nfin", "a\nb\nc", 0},
    {"fonction et retour", "fonction plus(a, b)\n    retourner a + b\nfin\nafficher(plus(2, 3))", "5", 0},
    {"récursion", "fonction f(n)\n    si n <= 1 alors\n        retourner 1\n    fin\n    retourner n * f(n - 1)\nfin\nafficher(f(5))", "120", 0},
    {"liste indexée", "soit l = [1, 2, 3]\nafficher(l[1])", "2", 0},
    {"affectation indexée", "soit l = [1, 2, 3]\nl[1] = 99\nafficher(l)", "[1, 99, 3]", 0},
    {"dictionnaire", "soit d = {\"a\": 1}\nafficher(d[\"a\"])", "1", 0},
    {"ajout de clé", "soit d = {\"a\": 1}\nd[\"b\"] = 2\nafficher(d[\"b\"])", "2", 0},
    {"longueur", "afficher(longueur(\"abc\"))\nafficher(longueur([1, 2]))", "3\n2", 0},
    {"conversions", "afficher(en_texte(42))\nafficher(en_entier(\"42\") + 1)\nafficher(en_décimal(\"3.5\") + 0.5)", "42\n43\n4.0", 0},
    {"texte", "afficher(majuscules(\"abc\"))\nafficher(joindre([\"a\", \"b\"], \"-\"))\nafficher(sous_chaine(\"bonjour\", 1, 3))", "ABC\na-b\nonj", 0},
    {"concaténation", "afficher(\"a\" + \"b\")\nafficher([1] + [2])", "ab\n[1, 2]", 0},
    {"commentaires", "# commentaire\nafficher(1)  # fin de ligne", "1", 0},
    {"indentation libre", "si vrai alors\nafficher(\"ok\")\nfin", "ok", 0},
    {"identifiant accentué initial", "soit é = 5\nafficher(é * 2)", "10", 0},
    {"identifiant unicode initial", "soit 变量 = 7\nafficher(变量)", "7", 0},
    {"identifiant accentué interne", "soit café = 1\nafficher(café)", "1", 0},
    {"fonction anonyme", "soit double = fonction(x) retourner x * 2 fin\nafficher(double(21))", "42", 0},
    {"fermeture retournée", "fonction fabrique(n)\nretourner fonction(x) retourner x + n fin\nfin\nsoit plus10 = fabrique(10)\nafficher(plus10(5))", "15", 0},
    {"fermeture mutable", "fonction compteur()\nvariable n = 0\nretourner fonction()\nn = n + 1\nretourner n\nfin\nfin\nsoit c = compteur()\nafficher(c())\nafficher(c())", "1\n2", 0},
    {"fonction imbriquée retournée", "fonction fabrique(n)\nfonction interne(x)\nretourner x + n\nfin\nretourner interne\nfin\nsoit f = fabrique(10)\nafficher(f(5))", "15", 0},
    {"fonction comme valeur", "fonction carre(x) retourner x * x fin\nsoit f = carre\nafficher(f(4))", "16", 0},
    {"bom utf-8 ignoré", "﻿afficher(1)", "1", 0},
    {"grand entier littéral", "afficher(123456789012345678901234567890)", "123456789012345678901234567890", 0},
    {"addition de grands entiers", "afficher(100000000000000000000 + 100000000000000000000)", "200000000000000000000", 0},
    {"multiplication de grands entiers", "afficher(100000000000000000000 * 100000000000000000000)", "10000000000000000000000000000000000000000", 0},
    {"propagation de retenue", "afficher(999999999999999999999 + 1)", "1000000000000000000000", 0},
    {"soustraction de grands entiers", "afficher(1000000000000000000000 - 1)", "999999999999999999999", 0},
    {"négation de grand entier", "afficher(-123456789012345678901234567890)", "-123456789012345678901234567890", 0},
    {"comparaison de grands entiers", "afficher(123456789012345678901234567890 > 1000)", "vrai", 0},
    {"grand entier négatif", "afficher(-5 + -1234567890123456789012)", "-1234567890123456789017", 0},
    {"réassignation d’un soit", "soit x = 1\nx = 2", NULL, 1},
    {"nom non défini", "afficher(inconnue)", NULL, 1},
    {"addition incompatible", "afficher(1 + \"a\")", NULL, 1},
    {"division par zéro", "afficher(1 / 0)", NULL, 1},
    {"caractère illégal", "afficher(1) @", NULL, 1},
    {"fin manquante", "si vrai alors\nafficher(1)", NULL, 1},
    {"retour hors fonction", "retourner 1", NULL, 1},
    {"fichier introuvable", "afficher(1)", NULL, 0},

    /* --- JSON, empreintes, dossiers, modules (nouveaux natifs) --- */
    {"json_générer compact",
     "afficher(json_générer({\"a\": [1, 2.5, vrai, rien], \"b\": \"é\"}))",
     "{\"a\":[1,2.5,true,null],\"b\":\"é\"}", 0},
    {"json_générer et json_analyser aller-retour",
     "soit texte = json_générer({\"a\": [1, 2.5, vrai, rien], \"b\": \"é\"})\n"
     "afficher(texte)\n"
     "afficher(json_générer(json_analyser(texte)))",
     "{\"a\":[1,2.5,true,null],\"b\":\"é\"}\n"
     "{\"a\":[1,2.5,true,null],\"b\":\"é\"}", 0},
    {"json_analyser types",
     "soit v = json_analyser(\"{\\\"n\\\": 25, \\\"d\\\": 2.0, \\\"s\\\": \\\"ok\\\", "
     "\\\"b\\\": true, \\\"r\\\": null}\")\n"
     "afficher(v[\"n\"])\n"
     "afficher(v[\"d\"])\n"
     "afficher(v[\"s\"])\n"
     "afficher(v[\"b\"])\n"
     "afficher(v[\"r\"])",
     "25\n2.0\nok\nvrai\nrien", 0},
    {"json_générer nombres",
     "afficher(json_générer(25.0))\n"
     "afficher(json_générer(0.1))\n"
     "afficher(json_générer(10000000000000000.0))\n"
     "afficher(json_générer(-0.0))",
     "25.0\n0.1\n1e+16\n-0.0", 0},
    {"json_analyser invalide",
     "afficher(json_analyser(\"{a: 1}\"))", NULL, 1},
    {"empreinte_sha256 connue",
     "afficher(empreinte_sha256(\"abc\"))\n"
     "afficher(empreinte_sha256(\"\"))",
     "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"
     "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", 0},
    {"hacher et vérifier un mot de passe",
     "soit h = hacher_mot_de_passe(\"secret\")\n"
     "soit parties = découper(h, \"$\")\n"
     "afficher(longueur(parties))\n"
     "afficher(parties[0])\n"
     "afficher(parties[1])\n"
     "afficher(longueur(parties[2]))\n"
     "afficher(longueur(parties[3]))\n"
     "afficher(vérifier_mot_de_passe(\"secret\", h))\n"
     "afficher(vérifier_mot_de_passe(\"mauvais\", h))\n"
     "afficher(vérifier_mot_de_passe(\"secret\", \"pasunformat\"))\n"
     "afficher(vérifier_mot_de_passe(\"secret\", \"bcrypt$1$a$b\"))",
     "4\npbkdf2_sha256\n120000\n32\n44\nvrai\nfaux\nfaux\nfaux", 0},
    {"mot de passe compatible",
     "afficher(vérifier_mot_de_passe(\"secret\", \"pbkdf2_sha256$120000$"
     "19c3a601fddf7ee1a833c3d0e58855a2$"
     "GYirVBCYgexJm6tprDc/brfdPWPbPieKghrAe2vVCFg=\"))",
     "vrai", 0},
    {"encoder et décoder url",
     "afficher(encoder_url(\"a b/é+~\"))\n"
     "afficher(décoder_url(encoder_url(\"a b/é+~\")))\n"
     "afficher(décoder_url(\"%2F%C3%A9\"))\n"
     "afficher(décoder_url(\"a+b\"))\n"
     "afficher(décoder_url(\"%zz%\"))",
     "a%20b%2F%C3%A9%2B~\na b/é+~\n/é\na+b\n%zz%", 0},
    {"créer un dossier et vérifier son existence",
     "créer_dossier(\"/tmp/luciole-tests-dossier/sous\")\n"
     "afficher(dossier_existe(\"/tmp/luciole-tests-dossier\"))\n"
     "afficher(dossier_existe(\"/tmp/luciole-tests-dossier/sous\"))\n"
     "afficher(dossier_existe(\"/tmp/luciole-tests-dossier/absent\"))",
     "vrai\nvrai\nfaux", 0},
    {"lister un dossier trié",
     "créer_dossier(\"/tmp/luciole-tests-liste\")\n"
     "écrire_fichier(\"/tmp/luciole-tests-liste/b.txt\", \"\")\n"
     "écrire_fichier(\"/tmp/luciole-tests-liste/a.txt\", \"\")\n"
     "afficher(lister_dossier(\"/tmp/luciole-tests-liste\"))",
     "[a.txt, b.txt]", 0},
    {"lister un dossier absent",
     "afficher(lister_dossier(\"/tmp/luciole-tests-dossier-absent\"))",
     NULL, 1},
    {"chemin absolu et dossier courant",
     "afficher(chemin_absolu(\"/tmp//a/./b/\"))\n"
     "afficher(chemin_absolu(\".\") == dossier_courant())",
     "/tmp/a/b\nvrai", 0},
    {"variable environnement",
     "afficher(variable_environnement(\"LUCIOLE_VARIABLE_ABSENTE_XYZ\", \"défaut\"))\n"
     "afficher(longueur(variable_environnement(\"HOME\", \"\")) > 0)",
     "défaut\nvrai", 0},
    {"trier_lignes et filtrer_rapide",
     "soit lignes = [{\"n\": 3, \"v\": \"c\"}, {\"n\": 1, \"v\": \"a\"}, "
     "{\"n\": 2, \"v\": \"b\"}]\n"
     "afficher(trier_lignes(lignes, \"n\", \"asc\"))\n"
     "afficher(trier_lignes(lignes, \"n\", \"desc\"))\n"
     "afficher(filtrer_rapide(lignes, \"v\", \"b\"))\n"
     "afficher(filtrer_rapide(lignes, \"v\", \"zzz\"))",
     "[{n: 1, v: a}, {n: 2, v: b}, {n: 3, v: c}]\n"
     "[{n: 3, v: c}, {n: 2, v: b}, {n: 1, v: a}]\n"
     "[{n: 2, v: b}]\n[]", 0},
    {"trier_par avec une fonction",
     "soit gens = [{\"n\": 3}, {\"n\": 1}, {\"n\": 2}]\n"
     "afficher(trier_par(gens, fonction(x) retourner x[\"n\"] fin))\n"
     "afficher(trier_par([\"bb\", \"a\", \"ccc\"], longueur))",
     "[{n: 1}, {n: 2}, {n: 3}]\n[a, bb, ccc]", 0},
    {"composantes_date",
     "afficher(composantes_date(analyser_date(\"2024-03-05 10:20:30\")))",
     "{année: 2024, mois: 3, jour: 5, heure: 10, minute: 20, seconde: 30}", 0},
    {"identifiant_unique",
     "soit id = identifiant_unique()\n"
     "afficher(longueur(id))\n"
     "afficher(contient(id, \"-\"))",
     "32\nfaux", 0},
    {"jeton_aléatoire",
     "afficher(longueur(jeton_aléatoire(10)))\n"
     "afficher(longueur(jeton_aléatoire(3)))\n"
     "afficher(jeton_aléatoire(0) == \"\")\n"
     "afficher(jeton_aléatoire(16) == jeton_aléatoire(16))",
     "10\n3\nvrai\nfaux", 0},
    {"inclure un module",
     "écrire_fichier(\"/tmp/luciole-module-test.luc\", "
     "\"soit module_valeur = 42\\n"
     "fonction module_double(x)\\n"
     "retourner x * 2\\n"
     "fin\\n\")\n"
     "inclure(\"/tmp/luciole-module-test.luc\")\n"
     "afficher(module_valeur)\n"
     "afficher(module_double(21))",
     "42\n42", 0},
    {"inclure un module introuvable",
     "inclure(\"/tmp/luciole-module-absent.luc\")", NULL, 1},
    {"lire_json et écrire_json",
     "écrire_json(\"/tmp/luciole-tests-json/données.json\", "
     "{\"a\": [1, vrai, \"é\"], \"b\": rien})\n"
     "afficher(lire_json(\"/tmp/luciole-tests-json/données.json\"))\n"
     "afficher(lire_fichier(\"/tmp/luciole-tests-json/données.json\"))",
     "{a: [1, vrai, é], b: rien}\n{\"a\":[1,true,\"é\"],\"b\":null}", 0},
    {"vers_json et depuis_json",
     "afficher(vers_json({\"x\": [1, vrai, rien]}))\n"
     "afficher(depuis_json(\"{\\\"a\\\": 1, \\\"b\\\": [true, null]}\"))\n"
     "afficher(depuis_json(\"25\"))",
     "{\"x\":[1,true,null]}\n{a: 1, b: [vrai, rien]}\n25", 0},
    {"attendre",
     "soit t = horodatage_ms()\n"
     "afficher(attendre(60))\n"
     "afficher(horodatage_ms() - t >= 50)",
     "rien\nvrai", 0},
    {"journaliser",
     "journaliser(\"test de journal\")", NULL, 0},

    {"clés numériques de dictionnaire",
     "soit d = {2.5: \"x\", 1: \"un\"}\n"
     "afficher(d[2.5])\nafficher(d[\"2.5\"])\n"
     "afficher(a_clé(d, 2.5))\nafficher(obtenir(d, 2.5, \"défaut\"))\n"
     "d[2.5] = \"y\"\nafficher(d)",
     "x\nx\nvrai\nx\n{2.5: y, 1: un}", 0},

    {"nombres : abs, min/max et arrondi",
     "afficher(valeur_absolue(-3))\n"
     "afficher(maximum(1, 2))\n"
     "afficher(arrondir(2.5))\n"
     "afficher(arrondir(2.675, 2))",
     "3.0\n2.0\n2\n2.67", 0},

    /* --- grammaire : sauts de ligne, blocs, cibles, lexique --- */
    {"saut de ligne après opérateur",
     "afficher(1 +\n2)", "3", 0},
    {"saut de ligne avant opérateur refusé",
     "afficher(1\n+ 2)", NULL, 1},
    {"saut de ligne avant alors",
     "si vrai\nalors\nafficher(\"ok\")\nfin", "ok", 0},
    {"saut de ligne avant faire",
     "variable i = 0\ntant que i < 1\nfaire\ni = i + 1\nfin\nafficher(i)", "1", 0},
    {"instructions sur la même ligne",
     "afficher(1) afficher(2)", "1\n2", 0},
    {"déclarations sur la même ligne",
     "soit x = 1 soit y = 2\nafficher(x + y)", "3", 0},
    {"saut de ligne après =",
     "soit x =\n1\nafficher(x)", "1", 0},
    {"retourner nu",
     "fonction f()\nretourner\n42\nfin\nafficher(f())", "rien", 0},
    {"retourner nu avant sinon",
     "fonction f(x)\nsi x alors\nretourner\nsinon\nretourner 7\nfin\nfin\n"
     "afficher(f(vrai))\nafficher(f(faux))",
     "rien\n7", 0},
    {"bloc vide",
     "si faux alors\nsinon\nfin\nafficher(1)", "1", 0},
    {"affectation sur index d’appel",
     "soit l = [1]\nfonction f() retourner l fin\nf()[0] = 7\nafficher(l)",
     "[7]", 0},
    {"affectation d’un appel refusée",
     "fonction f() retourner 1 fin\nf() = 2", NULL, 1},
    {"virgules finales",
     "afficher([1, 2,])\nafficher({\"a\": 1,})\n"
     "fonction f(a, b,) retourner a + b fin\nafficher(f(1, 2,))",
     "[1, 2]\n{a: 1}\n3", 0},
    {"pour chaque dictionnaire refusé",
     "pour chaque k dans {\"a\": 1} faire\nafficher(k)\nfin", NULL, 1},
    {"paramètre anonyme dupliqué",
     "soit f = fonction(a, a) retourner a fin", NULL, 1},
    {"comparaison chaînée refusée",
     "afficher(1 < 2 < 3)", NULL, 1},
    {"mot-clé réservé",
     "soit si = 1", NULL, 1},
    {"échappement #",
     "afficher(\"a\\#b\")", "a#b", 0},
    {"nombre suivi d’une lettre",
     "afficher(12abc)", NULL, 1},
    {"clé de dictionnaire booléenne refusée",
     "afficher({vrai: 1})", NULL, 1},
    {"sinon si imbriqué",
     "si faux alors\nafficher(1)\nsinon\nsi vrai alors\nafficher(2)\nfin\nfin",
     "2", 0},
    {"appel et index enchaînés",
     "fonction f() retourner fonction(x) retourner x + 1 fin fin\n"
     "afficher(f()(41))",
     "42", 0},
    {"fin inattendue",
     "fin", NULL, 1},
    {"sinon sans si",
     "sinon\nafficher(1)\nfin", NULL, 1},
};


static char *lire_tout(int fd)
{
    size_t capacite = 1024;
    size_t longueur = 0;
    char *tampon = malloc(capacite);

    if (tampon == NULL) {
        return NULL;
    }
    for (;;) {
        ssize_t n;

        if (longueur + 512 + 1 > capacite) {
            char *agrandi;
            capacite *= 2;
            agrandi = realloc(tampon, capacite);
            if (agrandi == NULL) {
                free(tampon);
                return NULL;
            }
            tampon = agrandi;
        }
        n = read(fd, tampon + longueur, capacite - longueur - 1);
        if (n < 0) {
            free(tampon);
            return NULL;
        }
        if (n == 0) {
            break;
        }
        longueur += (size_t)n;
    }
    while (longueur > 0 &&
           (tampon[longueur - 1] == '\n' || tampon[longueur - 1] == '\r')) {
        longueur--;
    }
    tampon[longueur] = '\0';
    return tampon;
}

static int executer_programme(const char *exe, const char *chemin,
                              char **sortie)
{
    int tube[2];
    pid_t pid;
    int statut = 0;

    *sortie = NULL;
    if (pipe(tube) != 0) {
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        close(tube[0]);
        close(tube[1]);
        return -1;
    }
    if (pid == 0) {
        close(tube[0]);
        dup2(tube[1], STDOUT_FILENO);
        dup2(tube[1], STDERR_FILENO);
        close(tube[1]);
        execl(exe, exe, "exécuter", chemin, (char *)NULL);
        _exit(127);
    }

    close(tube[1]);
    *sortie = lire_tout(tube[0]);
    close(tube[0]);
    if (waitpid(pid, &statut, 0) < 0) {
        return -1;
    }
    if (!WIFEXITED(statut)) {
        return -1;
    }
    return WEXITSTATUS(statut);
}

int main(int argc, char **argv)
{
    const char *exe = argc > 1 ? argv[1] : "./luciole";
    char chemin[] = "/tmp/luciole-tests-XXXXXX";
    int descripteur = mkstemp(chemin);
    int echecs = 0;
    size_t total = sizeof CAS / sizeof CAS[0];

    if (descripteur < 0) {
        fprintf(stderr, "Impossible de créer le fichier temporaire.\n");
        return 1;
    }
    close(descripteur);

    printf("Tests de l’interpréteur C\n\n");

    for (size_t i = 0; i < total; i++) {
        const Cas *cas = &CAS[i];
        FILE *f = fopen(chemin, "wb");
        char *sortie = NULL;
        int code;

        if (f == NULL) {
            fprintf(stderr, "Impossible d’écrire %s\n", chemin);
            echecs++;
            continue;
        }
        fwrite(cas->programme, 1, strlen(cas->programme), f);
        fclose(f);

        code = executer_programme(exe, chemin, &sortie);
        if (cas->attendu == NULL) {
            if (code == cas->code) {
                printf("  ok   %s\n", cas->nom);
            } else {
                printf("  ÉCHEC %s (code %d, attendu %d)\n",
                       cas->nom, code, cas->code);
                echecs++;
            }
        } else if (sortie != NULL && strcmp(sortie, cas->attendu) == 0) {
            printf("  ok   %s\n", cas->nom);
        } else {
            printf("  ÉCHEC %s\n", cas->nom);
            printf("       attendu : %s\n", cas->attendu);
            printf("       obtenu  : %s\n", sortie ? sortie : "(null)");
            echecs++;
        }
        free(sortie);
    }

    printf("\n%zu tests, %d échec(s)\n", total, echecs);
    unlink(chemin);
    return echecs == 0 ? 0 : 1;
}
