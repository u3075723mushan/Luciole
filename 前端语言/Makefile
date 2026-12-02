# ============================================================
# Luciole Frontend — moteur d’interface, outils et navigateur
#
#   make              编译解释器/évaluateur (luciole-frontend)
#   make navigateur   编译 navigateur natif
#   make app          assemble 浏览器/Navigateur.app
#   make test         compile et exécute la suite de tests
#   make propre       supprime les objets et les binaires produits
# ============================================================

CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter -MMD -MP
LANGAGE  = ../后端语言/解释器/source
INCLUDES = -I$(LANGAGE) -I解释器/源代码 -I平台/macos
FRAMEWORKS = -framework CoreFoundation -framework CoreGraphics -framework CoreText \
             -framework ImageIO -framework AppKit -framework Foundation \
             -framework ApplicationServices
LIBS = -lm

OBJDIR = build
APP    = 浏览器/Navigateur.app

MOTEUR = \
	解释器/源代码/page_util.c \
	解释器/源代码/page_arbre.c \
	解释器/源代码/page_grammaire.c \
	解释器/源代码/page_analyseur.c \
	解释器/源代码/page_formats.c \
	解释器/源代码/page_style.c \
	解释器/源代码/page_runtime.c \
	解释器/源代码/page_evenements.c \
	解释器/源代码/page_disposition.c \
	解释器/源代码/page_dessin.c \
	解释器/源代码/page_json.c \
	解释器/源代码/page_verifier.c

NOYAU = \
	$(LANGAGE)/lexeur.c \
	$(LANGAGE)/analyseur.c \
	$(LANGAGE)/arbre.c \
	$(LANGAGE)/interpreteur.c \
	$(LANGAGE)/primitives.c \
	$(LANGAGE)/valeur.c \
	$(LANGAGE)/utf8.c \
	$(LANGAGE)/grand.c \
	$(LANGAGE)/erreur.c \
	$(LANGAGE)/empreinte.c \
	$(LANGAGE)/json.c

MOTEUR_OBJ   = $(patsubst 解释器/源代码/%.c,$(OBJDIR)/moteur_%.o,$(MOTEUR))
NOYAU_OBJ    = $(patsubst $(LANGAGE)/%.c,$(OBJDIR)/noyau_%.o,$(NOYAU))
PLATEFORME_OBJ = $(OBJDIR)/rendu_cg.o $(OBJDIR)/reseau.o \
                 $(OBJDIR)/systeme.o $(OBJDIR)/websocket.o
FENETRE_OBJ  = $(OBJDIR)/fenetre.o
OUTIL        = 解释器/luciole-frontend
NAVIGATEUR   = 浏览器/navigateur

all: $(OUTIL)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OBJDIR)/moteur_%.o: 解释器/源代码/%.c | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OBJDIR)/noyau_%.o: $(LANGAGE)/%.c | $(OBJDIR)
	$(CC) $(CFLAGS) -I$(LANGAGE) -c $< -o $@

$(OBJDIR)/rendu_cg.o: 平台/macos/rendu_cg.c | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OBJDIR)/fenetre.o: 平台/macos/fenetre.c | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OBJDIR)/reseau.o: 平台/macos/reseau.m | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -x objective-c -c $< -o $@

$(OBJDIR)/systeme.o: 平台/macos/systeme.m | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -x objective-c -c $< -o $@

$(OBJDIR)/websocket.o: 平台/macos/websocket.c | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OBJDIR)/test_securite: 测试/test_securite.c $(MOTEUR_OBJ) $(NOYAU_OBJ)
	$(CC) $(CFLAGS) $(INCLUDES) 测试/test_securite.c $(MOTEUR_OBJ) $(NOYAU_OBJ) $(LIBS) -o $@

$(OBJDIR)/test_formats: 测试/test_formats.c $(MOTEUR_OBJ) $(NOYAU_OBJ)
	$(CC) $(CFLAGS) $(INCLUDES) 测试/test_formats.c $(MOTEUR_OBJ) $(NOYAU_OBJ) $(LIBS) -o $@

$(OUTIL): $(MOTEUR_OBJ) $(NOYAU_OBJ) $(PLATEFORME_OBJ) 工具/luciole_frontend.c
	$(CC) $(CFLAGS) $(INCLUDES) 工具/luciole_frontend.c $(MOTEUR_OBJ) $(NOYAU_OBJ) $(PLATEFORME_OBJ) $(FRAMEWORKS) $(LIBS) -o $@

$(OBJDIR)/luciole_fenetre: $(MOTEUR_OBJ) $(NOYAU_OBJ) $(PLATEFORME_OBJ) $(FENETRE_OBJ) 工具/luciole_fenetre.c
	$(CC) $(CFLAGS) $(INCLUDES) 工具/luciole_fenetre.c $(MOTEUR_OBJ) $(NOYAU_OBJ) $(PLATEFORME_OBJ) $(FENETRE_OBJ) $(FRAMEWORKS) $(LIBS) -o $@

navigateur: $(NAVIGATEUR)
$(NAVIGATEUR): $(MOTEUR_OBJ) $(NOYAU_OBJ) $(PLATEFORME_OBJ) $(FENETRE_OBJ) 浏览器/源代码/navigateur.c
	$(CC) $(CFLAGS) $(INCLUDES) 浏览器/源代码/navigateur.c $(MOTEUR_OBJ) $(NOYAU_OBJ) $(PLATEFORME_OBJ) $(FENETRE_OBJ) $(FRAMEWORKS) $(LIBS) -o $@

# Paquet macOS du navigateur, sans page embarquée : il ouvre l’accueil.
app: $(NAVIGATEUR)
	rm -rf '$(APP)'
	mkdir -p '$(APP)/Contents/MacOS' '$(APP)/Contents/Resources'
	cp $(NAVIGATEUR) '$(APP)/Contents/MacOS/navigateur'
	printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' \
	  '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
	  '<plist version="1.0"><dict>' \
	  '<key>CFBundleName</key><string>Navigateur Luciole</string>' \
	  '<key>CFBundleIdentifier</key><string>org.luciole.navigateur</string>' \
	  '<key>CFBundleExecutable</key><string>navigateur</string>' \
	  '<key>CFBundlePackageType</key><string>APPL</string>' \
	  '<key>CFBundleShortVersionString</key><string>1.1</string>' \
	  '<key>NSHighResolutionCapable</key><true/>' \
	  '</dict></plist>' > '$(APP)/Contents/Info.plist'
	codesign --force --deep -s - '$(APP)' >/dev/null 2>&1 || true
	@echo "Navigateur empaqueté : $(APP)"

fenetre: $(OBJDIR)/luciole_fenetre

test: $(OUTIL) navigateur $(OBJDIR)/test_securite $(OBJDIR)/test_formats
	$(OBJDIR)/test_securite
	$(OBJDIR)/test_formats
	./测试/executer_tests.sh

propre:
	rm -rf $(OBJDIR) $(OUTIL) $(NAVIGATEUR) '$(APP)'

-include $(wildcard $(OBJDIR)/*.d)

.PHONY: all test propre navigateur app fenetre
