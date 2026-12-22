# SPDX-License-Identifier: MIT
# Convenience front end; the real build system is CMake (see CMakePresets.json).
#
# Every target depends on "deps", which detects the distribution and its release and
# offers to install what is missing. It is a quick local check when nothing is missing.

PREFIX       ?= $(HOME)/.local
DESTDIR      ?=
LCS_SYSROOT  ?=
# Use DEPS_FLAGS=--yes for unattended builds.
DEPS_FLAGS   ?= --quiet
JOBS         ?= $(shell nproc)
FORMATS      ?= auto
PACKAGE_IMAGES ?= debian:13 ubuntu:24.04=ubuntu:24.04,linuxmintd/mint22-amd64 fedora:44 almalinux:9 opensuse/tumbleweed
export LCS_SYSROOT
# The ThreadSanitizer of older compilers cannot run with the address randomization of
# recent kernels. This turns it off for the started process only.
NO_ASLR      ?= setarch $(shell uname -m) -R

SOURCES = $(shell find src tests -name '*.cpp' -o -name '*.h')
SCRIPTS = $(shell find scripts tests packaging -name '*.sh' 2>/dev/null)
CLANG_FORMAT ?= $(firstword $(shell command -v clang-format clang-format-14 2>/dev/null) $(wildcard $(LCS_SYSROOT)/usr/bin/clang-format-14))

.DEFAULT_GOAL := all
.PHONY: help deps make all debug release asan debug-asan test-asan run-asan tsan test-tsan \
        test test-unit test-integration test-gui test-installation test-performance \
        coverage clean install uninstall package test-packages docs format format-check lint translations

help: ## Show this list
	@grep -hE '^[a-z -]+:.*##' $(MAKEFILE_LIST) | sed -E 's/:.*##/\t/' | expand -t 22

deps: ## Install missing dependencies for this distribution and release
	@scripts/install-deps.sh $(DEPS_FLAGS)

# --- Builds -----------------------------------------------------------------
all make: release ## Build the optimized program (default)

release: deps ## Build build/release
	cmake --preset release
	cmake --build --preset release -j $(JOBS)

debug: deps ## Build build/debug with symbols
	cmake --preset debug
	cmake --build --preset debug -j $(JOBS)

asan debug-asan: deps ## Build build/asan: symbols, libasan leak detection, UBSan
	cmake --preset asan
	cmake --build --preset asan -j $(JOBS)

tsan: deps ## Build build/tsan: ThreadSanitizer
	cmake --preset tsan
	$(NO_ASLR) cmake --build --preset tsan -j $(JOBS)

# --- Tests ------------------------------------------------------------------
test: release ## Run every test
	ctest --preset release

test-unit test-integration test-gui test-installation test-performance: test-%: release ## Run one test category
	ctest --preset release -L '^$*$$'

test-asan: asan ## Run every test with leak and memory error detection
	ctest --preset asan

run-asan: asan ## Start the program with leak detection; the report appears on exit
	ASAN_OPTIONS=detect_leaks=1 LSAN_OPTIONS=suppressions=tests/support/lsan.supp build/asan/src/linux-capture-studio $(ARGS)

test-tsan: tsan ## Run the unit tests with data race detection
	$(NO_ASLR) ctest --preset tsan -L '^unit$$'

coverage: deps ## Write build/coverage/report/index.html
	cmake --preset coverage
	cmake --build --preset coverage -j $(JOBS)
	ctest --preset coverage
	scripts/coverage-report.sh build/coverage

# --- Quality ----------------------------------------------------------------
format: deps ## Reformat the C++ sources
	$(CLANG_FORMAT) -i $(SOURCES)

format-check: deps ## Fail if a source file is not formatted
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES)

lint: release ## Run clang-tidy, cppcheck, and shellcheck
	scripts/lint.sh build/release
	shellcheck $(SCRIPTS)

translations: deps ## Update the .ts files from the sources
	scripts/update-translations.sh

# --- Documentation, packages, installation ----------------------------------------
docs: deps ## Generate docs/pdf/*.pdf
	python3 scripts/generate-docs-pdf.py

package: deps ## Build packages (FORMATS="deb rpm arch gentoo flatpak snap"; default: native)
	scripts/package.sh $(FORMATS)

test-packages: ## Build and install DEB and RPM packages in containers (PACKAGE_IMAGES="fedora:44")
	scripts/test-packages.sh $(PACKAGE_IMAGES)

install: release ## Install for the current user (PREFIX=~/.local); asks about the integration
	DESTDIR=$(DESTDIR) scripts/install.sh --prefix $(PREFIX) --build-dir build/release $(INSTALL_FLAGS)

uninstall: deps ## Remove the program and its desktop integration
	DESTDIR=$(DESTDIR) scripts/uninstall.sh --prefix $(PREFIX) $(UNINSTALL_FLAGS)

clean: deps ## Remove build/
	cmake -E rm -rf build
