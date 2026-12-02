# ============================================================
# Makefile —— 编译 Luciole 的 C 解释器
#
#   make            编译出 luciole
#   make test       运行测试
#   make clean      清理产物
# ============================================================

CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter
LDFLAGS ?= -lm

SOURCES := source/principal.c \
           source/lexeur.c \
           source/analyseur.c \
           source/arbre.c \
           source/interpreteur.c \
           source/primitives.c \
           source/valeur.c \
           source/utf8.c \
           source/grand.c \
           source/erreur.c \
           source/json.c \
           source/empreinte.c

OBJETS := $(SOURCES:.c=.o)
CIBLE  := luciole

TESTS       := tests/executer

APPLICATION := Luciole.app
LANCEUR     := $(APPLICATION)/Contents/MacOS/Luciole
RESSOURCE   := $(APPLICATION)/Contents/Resources/luciole

all: $(CIBLE)

$(CIBLE): $(OBJETS)
	$(CC) $(OBJETS) -o $@ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Application autonome : lanceur natif + interpréteur dans le bundle.
# Aucun script shell n’est copié dans Luciole.app.
app: $(CIBLE) $(LANCEUR) $(RESSOURCE)
	@echo "Luciole.app prête : double-cliquez pour le terminal interactif."

$(LANCEUR): source/lanceur.c
	@mkdir -p $(APPLICATION)/Contents/MacOS
	$(CC) $(CFLAGS) $< -o $@

$(RESSOURCE): $(CIBLE)
	@mkdir -p $(APPLICATION)/Contents/Resources
	cp $(CIBLE) $@

$(TESTS): tests/executer.c
	$(CC) $(CFLAGS) $< -o $@

test: $(CIBLE) $(TESTS)
	@./$(TESTS) ./$(CIBLE)

clean:
	rm -f $(OBJETS) $(CIBLE) $(TESTS)
	rm -f $(LANCEUR) $(RESSOURCE)

.PHONY: all app test clean
