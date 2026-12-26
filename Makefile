CXX = g++

# Build- und Versionsmetadaten zur Kompilierzeit ermitteln
GIT_COMMIT ?= $(shell git rev-parse --short HEAD 2>/dev/null || echo "unknown")
GIT_BRANCH ?= $(shell git rev-parse --abbrev-ref HEAD 2>/dev/null || echo "unknown")
BUILD_TIMESTAMP ?= $(shell date -u +"%Y-%m-%d %H:%M:%S UTC")

PKG_NAME = ai_workstation
PKG_VERSION = 2.3.3
PKG_RELEASE = 2

BASE_DEFINES = -DAPP_NAME=\"$(PKG_NAME)\" \
               -DAPP_VERSION=\"$(PKG_VERSION)\" \
               -DAPP_GIT_COMMIT=\"$(GIT_COMMIT)\" \
               -DAPP_GIT_BRANCH=\"$(GIT_BRANCH)\" \
               '-DAPP_BUILD_TIMESTAMP="$(BUILD_TIMESTAMP)"'

DEBUG ?= 0
ifeq ($(DEBUG), 1)
    BUILD_OPT = -O0 -g3 -ggdb
    BUILD_TYPE_FLAG = -DBUILD_TYPE=\"Debug\"
else
    BUILD_OPT = -O3 -g
    BUILD_TYPE_FLAG = -DBUILD_TYPE=\"Release\"
endif

# Verzeichnisse
SRC_DIR = src
GUI_SRC_DIR = src/gui
CORE_SRC_DIR = src/core
VOICE_SRC_DIR = src/voice
INC_DIR = include
BIN_DIR = bin
BUILD_DIR = build
LIB_DIR = lib
DOC_OUT_DIR = docs
PO_DIR = po
LOCALE_DIR = locale

WHISPER_DIR = third_party/whisper
PIPER_DIR = third_party/piper

WHISPER_LIB = $(LIB_DIR)/libwhisper.a
PIPER_STAMP = $(LIB_DIR)/.piper_ready

# Zentrale Include-Pfade (inkl. Whisper Root-Verzeichnis für whisper.h)
INCLUDES = -I$(INC_DIR) \
           -I$(INC_DIR)/gui \
           -I$(INC_DIR)/gui/dialogs \
           -I$(INC_DIR)/core \
           -I$(INC_DIR)/voice \
           -I$(WHISPER_DIR) \
           -I$(WHISPER_DIR)/include \
           -I$(WHISPER_DIR)/ggml/include

COMMON_CXXFLAGS = -std=c++17 -Wall -Wextra -fopenmp $(shell pkg-config --cflags gtkmm-4.0 gtksourceview-5 libcurl) $(INCLUDES) $(BASE_DEFINES)
CXXFLAGS ?= $(COMMON_CXXFLAGS) $(BUILD_OPT) $(BUILD_TYPE_FLAG)

# Quelldateien trennscharf erfassen (inklusive Dialog-Unterverzeichnis)
SRC_SRCS = $(wildcard $(SRC_DIR)/*.cpp)
GUI_SRCS = $(wildcard $(GUI_SRC_DIR)/*.cpp) $(wildcard $(GUI_SRC_DIR)/dialogs/*.cpp)
CORE_SRCS = $(wildcard $(CORE_SRC_DIR)/*.cpp)
VOICE_SRC_DIR_SRCS = $(wildcard $(VOICE_SRC_DIR)/*.cpp)

# Header-Dateien erfassen
HEADER_SRCS = $(wildcard $(INC_DIR)/*.hpp) \
              $(wildcard $(INC_DIR)/*.h) \
              $(wildcard $(INC_DIR)/gui/*.hpp) \
              $(wildcard $(INC_DIR)/gui/dialogs/*.hpp) \
              $(wildcard $(INC_DIR)/core/*.hpp) \
              $(wildcard $(INC_DIR)/core/*.h) \
              $(wildcard $(INC_DIR)/voice/*.hpp)

# Alle Quellen für die Internationalisierung
POT_SRCS = $(SRC_SRCS) $(GUI_SRCS) $(CORE_SRCS) $(VOICE_SRC_DIR_SRCS) $(HEADER_SRCS)

# i18n Konfiguration
POT_FILE = $(PO_DIR)/$(PKG_NAME).pot
LINGUAS_FILE = $(PO_DIR)/LINGUAS
LINGUAS = $(shell cat $(LINGUAS_FILE) 2>/dev/null || echo "de en")

# Linker-Flags:
STATIC_LIBS = -Wl,--start-group $(wildcard $(LIB_DIR)/*.a) -Wl,--end-group
PIPER_LIBS = -L$(LIB_DIR) -lpiper_phonemize -lonnxruntime -lespeak-ng \
             -Wl,--disable-new-dtags \
             -Wl,-rpath,'$$ORIGIN/../lib' \
             -Wl,-rpath,'$$ORIGIN/../lib64/$(PKG_NAME)' \
             -Wl,-rpath,'/usr/lib64/$(PKG_NAME)'
LDFLAGS = $(shell pkg-config --libs gtkmm-4.0 gtksourceview-5 libcurl) -lclang -fopenmp $(STATIC_LIBS) $(PIPER_LIBS) -lpthread -ldl -lm

# Paket-Metadaten für Fedora
RPMBUILD_DIR = $(BUILD_DIR)/rpmbuild

# Objektdateien sauber aufteilen
OBJS = $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SRC_SRCS)) \
       $(patsubst $(GUI_SRC_DIR)/%.cpp,$(BUILD_DIR)/gui/%.o,$(GUI_SRCS)) \
       $(patsubst $(CORE_SRC_DIR)/%.cpp,$(BUILD_DIR)/core/%.o,$(CORE_SRCS)) \
       $(patsubst $(VOICE_SRC_DIR)/%.cpp,$(BUILD_DIR)/voice/%.o,$(VOICE_SRC_DIR_SRCS))

# Executable Name und Pfad
TARGET = $(BIN_DIR)/ai_workstation

all: touch-buildinfo mo $(TARGET)

touch-buildinfo:
	@touch $(SRC_DIR)/BuildInfo.cpp

# GNU gettext Targets
# POTFILES.in wird dynamisch aus allen .cpp und .hpp Dateien erstellt
pot:
	@mkdir -p $(PO_DIR)
	@echo "[I18N] Generiere $(PO_DIR)/POTFILES.in aus Quelldateien..."
	@printf "%s\n" $(sort $(POT_SRCS)) > $(PO_DIR)/POTFILES.in
	@echo "[I18N] Extrahiere Strings nach $(POT_FILE)..."
	@xgettext --from-code=UTF-8 -k_ -kN_ --package-name=$(PKG_NAME) --package-version=$(PKG_VERSION) \
		-f $(PO_DIR)/POTFILES.in -o $(POT_FILE)

update-po: pot
	@for lang in $(LINGUAS); do \
		if [ -f $(PO_DIR)/$$lang.po ]; then \
			echo "[I18N] Aktualisiere $(PO_DIR)/$$lang.po..."; \
			msgmerge --update --backup=none $(PO_DIR)/$$lang.po $(POT_FILE); \
		else \
			echo "[I18N] Erstelle $(PO_DIR)/$$lang.po..."; \
			msginit --no-translator -l $$lang -i $(POT_FILE) -o $(PO_DIR)/$$lang.po; \
		fi; \
	done

mo:
	@for lang in $(LINGUAS); do \
		if [ -f $(PO_DIR)/$$lang.po ]; then \
			mkdir -p $(LOCALE_DIR)/$$lang/LC_MESSAGES; \
			echo "[I18N] Kompiliere $(PO_DIR)/$$lang.po -> $(LOCALE_DIR)/$$lang/LC_MESSAGES/$(PKG_NAME).mo"; \
			msgfmt -o $(LOCALE_DIR)/$$lang/LC_MESSAGES/$(PKG_NAME).mo $(PO_DIR)/$$lang.po; \
		fi; \
	done

# Automatisch setup_third_party.sh aufrufen, falls der Ordner fehlt
third_party:
	@if [ -f ./scripts/setup_third_party.sh ]; then \
		echo "[3RD-PARTY] Starte automatisches Setup über setup_third_party.sh..."; \
		chmod +x ./scripts/setup_third_party.sh; \
		./scripts/setup_third_party.sh; \
	else \
		echo "Fehler: setup_third_party.sh nicht gefunden!"; exit 1; \
	fi

# 1. Whisper aus Quellen bauen und alle .a-Archive nach lib/ kopieren (abhängig von third_party)
$(WHISPER_LIB): third_party
	@mkdir -p $(LIB_DIR)
	@echo "[3RD-PARTY] Baue Whisper als statische Bibliothek..."
	@if [ -f $(WHISPER_DIR)/CMakeLists.txt ]; then \
		cmake -B $(WHISPER_DIR)/build -S $(WHISPER_DIR) -DBUILD_SHARED_LIBS=OFF -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_EXAMPLES=OFF; \
		cmake --build $(WHISPER_DIR)/build --config Release -j$$(nproc); \
	elif [ -f $(WHISPER_DIR)/Makefile ]; then \
		$(MAKE) -C $(WHISPER_DIR) libwhisper.a -j$$(nproc); \
	fi
	@find $(WHISPER_DIR) -name "*.a" -exec cp -u {} $(LIB_DIR)/ \;
	@test -f $(WHISPER_LIB) || (echo "Fehler: $(WHISPER_LIB) nicht gefunden!" && exit 1)

# 2. Vorkompilierte Piper-Bibliotheken (inkl. Symlinks) nach lib/ übernehmen (abhängig von third_party)
$(PIPER_STAMP): third_party
	@mkdir -p $(LIB_DIR)
	@echo "[3RD-PARTY] Kopiere vorkompilierte Piper-Bibliotheken nach $(LIB_DIR)/..."
	@if [ -d $(PIPER_DIR) ]; then \
		cp -a $(PIPER_DIR)/*.so* $(LIB_DIR)/ 2>/dev/null || true; \
		touch $@; \
	else \
		echo "Fehler: Verzeichnis $(PIPER_DIR) nicht gefunden!"; exit 1; \
	fi

$(TARGET): $(OBJS) | $(BIN_DIR)
	@echo "[LD] Linke Zielanwendung: $@"
	@$(CXX) $(OBJS) -o $@ $(LDFLAGS)

run: all
	@./$(TARGET)

dbg:
	@echo "[DBG] Bereite Debug-Build vor..."
	@rm -rf $(BUILD_DIR)
	@$(MAKE) DEBUG=1 all

run-dbg: dbg
	@echo "[DBG] Starte KDbg für $(TARGET)..."
	@kdbg $(TARGET)

install: $(TARGET) mo
	@echo "[INSTALL] Installiere nach /usr/local/bin, /usr/local/lib und /usr/local/share/locale..."
	install -D -m 0755 $(TARGET) $(DESTDIR)/usr/local/bin/$(notdir $(TARGET))
	@mkdir -p $(DESTDIR)/usr/local/lib/$(PKG_NAME)
	@cp -a $(LIB_DIR)/*.so* $(DESTDIR)/usr/local/lib/$(PKG_NAME)/ 2>/dev/null || true
	@for lang in $(LINGUAS); do \
		if [ -f $(LOCALE_DIR)/$$lang/LC_MESSAGES/$(PKG_NAME).mo ]; then \
			install -D -m 0644 $(LOCALE_DIR)/$$lang/LC_MESSAGES/$(PKG_NAME).mo \
				$(DESTDIR)/usr/local/share/locale/$$lang/LC_MESSAGES/$(PKG_NAME).mo; \
		fi; \
	done
	@ldconfig 2>/dev/null || true

$(BIN_DIR):
	@mkdir -p $(BIN_DIR)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

# Kompilierregeln für die jeweiligen Module (nutzen automatisch CXXFLAGS mit INCLUDES)
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@echo "[CXX] Kompiliere $<"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: $(GUI_SRC_DIR)/%.cpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@echo "[CXX] Kompiliere GUI-Modul $<"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/core/%.o: $(CORE_SRC_DIR)/%.cpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@echo "[CXX] Kompiliere Core-Modul $<"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/voice/%.o: $(VOICE_SRC_DIR)/%.cpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@echo "[CXX] Kompiliere Voice-Modul $<"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

# RPM Packaging für Fedora
rpm: touch-buildinfo mo $(WHISPER_LIB) $(PIPER_STAMP) $(TARGET)
	@echo "[RPM] Erstelle RPM-Buildumgebung..."
	@mkdir -p $(RPMBUILD_DIR)/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
	@echo "[RPM] Generiere Fedora-Spec-Datei..."
	@printf "%s\n" \
		"Name:           $(PKG_NAME)" \
		"Version:        $(PKG_VERSION)" \
		"Release:        $(PKG_RELEASE)%{?dist}" \
		"Summary:        AI Workstation GUI Application" \
		"License:        GPL-3.0-or-later" \
		"AutoReqProv:    no" \
		"BuildRequires:  gcc-c++" \
		"BuildRequires:  make" \
		"BuildRequires:  pkgconfig(gtkmm-4.0)" \
		"BuildRequires:  pkgconfig(gtksourceview-5)" \
		"BuildRequires:  pkgconfig(libcurl)" \
		"BuildRequires:  clang-devel" \
		"BuildRequires:  gettext" \
		"BuildRequires:  nlohmann-json-devel"\
		"Requires:       glibc >= 2.34" \
		"Requires:       libstdc++" \
		"Requires:       gcc" \
		"Requires:       gcc-c++" \
		"Requires:       make" \
		"Requires:       gtkmm4.0" \
		"Requires:       gtksourceview5" \
		"Requires:       libcurl" \
		"Requires:       clang-libs" \
		"Requires:       clang-resource-filesystem" \
		"Requires:       espeak-ng" \
		"Requires:       ptyxis" \
		"%description" \
		"AI Workstation Desktop-Anwendung gebaut für Fedora Linux inklusive Entwicklungswerkzeugen." \
		"%install" \
		"mkdir -p %{buildroot}%{_bindir}" \
		"mkdir -p %{buildroot}%{_libdir}/%{name}" \
		"mkdir -p %{buildroot}%{_sysconfdir}/ld.so.conf.d" \
		"mkdir -p %{buildroot}%{_datadir}/%{name}/models" \
		"mkdir -p %{buildroot}%{_datadir}/applications" \
		"install -m 755 $(CURDIR)/$(TARGET) %{buildroot}%{_bindir}/$(PKG_NAME)" \
		"cp -a $(CURDIR)/$(LIB_DIR)/*.so* %{buildroot}%{_libdir}/%{name}/ 2>/dev/null || true" \
		"if [ -d $(CURDIR)/$(PIPER_DIR)/espeak-ng-data ]; then cp -a $(CURDIR)/$(PIPER_DIR)/espeak-ng-data %{buildroot}%{_datadir}/%{name}/; fi" \
		"echo '%{_libdir}/%{name}' > %{buildroot}%{_sysconfdir}/ld.so.conf.d/%{name}.conf" \
		"for lang in $(LINGUAS); do \\" \
		"  if [ -f $(CURDIR)/$(LOCALE_DIR)/\$$lang/LC_MESSAGES/$(PKG_NAME).mo ]; then \\" \
		"    mkdir -p %{buildroot}%{_datadir}/locale/\$$lang/LC_MESSAGES; \\" \
		"    install -m 644 $(CURDIR)/$(LOCALE_DIR)/\$$lang/LC_MESSAGES/$(PKG_NAME).mo %{buildroot}%{_datadir}/locale/\$$lang/LC_MESSAGES/$(PKG_NAME).mo; \\" \
		"  fi; \\" \
		"done" \
		"printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=AI Workstation' 'Exec=%{_bindir}/$(PKG_NAME)' 'Icon=system-run' 'Terminal=false' 'Categories=Development;IDE;' > %{buildroot}%{_datadir}/applications/%{name}.desktop" \
		"%post -p /sbin/ldconfig" \
		"%postun -p /sbin/ldconfig" \
		"%files" \
		"%{_bindir}/$(PKG_NAME)" \
		"%{_libdir}/%{name}" \
		"%{_datadir}/%{name}" \
		"%{_datadir}/applications/%{name}.desktop" \
		"%{_datadir}/locale/*/LC_MESSAGES/%{name}.mo" \
		"%{_sysconfdir}/ld.so.conf.d/%{name}.conf" \
		> $(RPMBUILD_DIR)/SPECS/$(PKG_NAME).spec
	@echo "[RPM] Baue RPM-Paket..."
	@rpmbuild --define "_topdir $(CURDIR)/$(RPMBUILD_DIR)" -bb $(RPMBUILD_DIR)/SPECS/$(PKG_NAME).spec
	@cp $(RPMBUILD_DIR)/RPMS/*/*.rpm $(BIN_DIR)/
	@echo "[*] RPM-Paket erfolgreich erstellt in $(BIN_DIR)/"
	
# SRPM Packaging für Fedora
srpm: | $(BIN_DIR)
	@echo "[SRPM] Erstelle RPM-Buildumgebung..."
	@mkdir -p $(RPMBUILD_DIR)/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
	@echo "[SRPM] Erstelle Quell-Archiv..."
	@tar -czf $(RPMBUILD_DIR)/SOURCES/$(PKG_NAME)-$(PKG_VERSION).tar.gz --transform 's,^,$(PKG_NAME)-$(PKG_VERSION)/,' Makefile $(SRC_DIR) $(INC_DIR) $(PO_DIR) third_party/whisper third_party/piper
	@echo "[SRPM] Generiere Fedora-Spec-Datei..."
	@printf "%s\n" \
		"Name:           $(PKG_NAME)" \
		"Version:        $(PKG_VERSION)" \
		"Release:        $(PKG_RELEASE)%{?dist}" \
		"Summary:        AI Workstation GUI Application" \
		"License:        GPL-3.0-or-later" \
		"AutoReqProv:    no" \
		"Source0:        %{name}-%{version}.tar.gz" \
		"BuildRequires:  gcc-c++" \
		"BuildRequires:  make" \
		"BuildRequires:  pkgconfig(gtkmm-4.0)" \
		"BuildRequires:  pkgconfig(gtksourceview-5)" \
		"BuildRequires:  pkgconfig(libcurl)" \
		"BuildRequires:  clang-devel" \
		"BuildRequires:  gettext" \
		"Requires:       glibc >= 2.34" \
		"Requires:       libstdc++" \
		"Requires:       gtkmm4.0" \
		"Requires:       gtksourceview5" \
		"Requires:       libcurl" \
		"Requires:       clang-libs" \
		"Requires:       clang-resource-filesystem" \
		"Requires:       espeak-ng" \
		"" \
		"%description" \
		"AI Workstation Desktop-Anwendung gebaut für Fedora Linux." \
		"" \
		"%prep" \
		"%setup -q" \
		"" \
		"%build" \
		"make %{?_smp_mflags}" \
		"" \
		"%install" \
		"mkdir -p %{buildroot}%{_bindir}" \
		"mkdir -p %{buildroot}%{_libdir}/%{name}" \
		"mkdir -p %{buildroot}%{_sysconfdir}/ld.so.conf.d" \
		"mkdir -p %{buildroot}%{_datadir}/%{name}/models" \
		"mkdir -p %{buildroot}%{_datadir}/applications" \
		"install -m 755 bin/$(PKG_NAME) %{buildroot}%{_bindir}/$(PKG_NAME)" \
		"cp -a lib/*.so* %{buildroot}%{_libdir}/%{name}/ 2>/dev/null || true" \
		"if [ -d third_party/piper/espeak-ng-data ]; then cp -a third_party/piper/espeak-ng-data %{buildroot}%{_datadir}/%{name}/; fi" \
		"echo '%{_libdir}/%{name}' > %{buildroot}%{_sysconfdir}/ld.so.conf.d/%{name}.conf" \
		"for lang in $(LINGUAS); do \\" \
		"  if [ -f $(LOCALE_DIR)/\$$lang/LC_MESSAGES/$(PKG_NAME).mo ]; then \\" \
		"    mkdir -p %{buildroot}%{_datadir}/locale/\$$lang/LC_MESSAGES; \\" \
		"    install -m 644 $(CURDIR)/$(LOCALE_DIR)/\$$lang/LC_MESSAGES/$(PKG_NAME).mo %{buildroot}%{_datadir}/locale/\$$lang/LC_MESSAGES/$(PKG_NAME).mo; \\" \
		"  fi; \\" \
		"done" \
		"printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=AI Workstation' 'Exec=%{_bindir}/$(PKG_NAME)' 'Icon=system-run' 'Terminal=false' 'Categories=Development;IDE;' > %{buildroot}%{_datadir}/applications/%{name}.desktop" \
		"%post -p /sbin/ldconfig" \
		"%postun -p /sbin/ldconfig" \
		"" \
		"%files" \
		"%{_bindir}/$(PKG_NAME)" \
		"%{_libdir}/%{name}" \
		"%{_datadir}/%{name}" \
		"%{_datadir}/applications/%{name}.desktop" \
		"%{_datadir}/locale/*/LC_MESSAGES/%{name}.mo" \
		"%{_sysconfdir}/ld.so.conf.d/%{name}.conf" \
		> $(RPMBUILD_DIR)/SPECS/$(PKG_NAME).spec
	@echo "[SRPM] Baue Quell-RPM (SRPM)..."
	@rpmbuild --define "_topdir $(CURDIR)/$(RPMBUILD_DIR)" -bs $(RPMBUILD_DIR)/SPECS/$(PKG_NAME).spec
	@cp $(RPMBUILD_DIR)/SRPMS/*.src.rpm $(BIN_DIR)/
	@echo "[*] SRPM-Paket erfolgreich erstellt in $(BIN_DIR)/"

# Dokumentation und Code-Dumps
DOC_FILES = Makefile $(HEADER_SRCS) $(SRC_SRCS) $(GUI_SRCS) $(CORE_SRCS) $(VOICE_SRC_DIR_SRCS)

pdf: project_code_dump.pdf

project_code_dump.pdf: $(DOC_FILES)
	@echo "[*] Generiere Gesamtdokumentation als PDF..."
	@enscript --font=Courier@8 -Ecpp -p documentation.ps $(DOC_FILES)
	@ps2pdf documentation.ps project_code_dump.pdf
	@rm -f documentation.ps
	@echo "[*] Fertig! PDF erstellt: project_code_dump.pdf"

doc:
	@echo "[DOC] Generiere Doxygen Dokumentation..."
	@doxygen Doxyfile

clean:
	@echo "[CLEAN] Räume auf (Third-Party und Libs bleiben erhalten)..."
	@rm -rf $(BIN_DIR) $(BUILD_DIR) $(LOCALE_DIR) $(DOC_OUT_DIR)/html project_code_dump.pdf documentation.ps

distclean: clean
	@echo "[DISTCLEAN] Bereinige auch Third-Party-Builds und Bibliotheken..."
	@rm -rf $(LIB_DIR)
	@rm -rf $(WHISPER_DIR)/build
	@$(MAKE) -C $(WHISPER_DIR) clean 2>/dev/null || true

.PHONY: all clean distclean run dbg run-dbg pdf doc rpm srpm install touch-buildinfo pot update-po mo third_party
