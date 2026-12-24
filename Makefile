#
#	Makefile for Desktop filetype Integration (C++).
#
#	This Makefile is the human-facing driver.
#	Each rule calls the appropriate tool instead of reimplementing work:
#		all:    the project's primary artifact (build)
#		rules:  sh scripts/rules-import.sh (unpack pinned shared rules into common.in/)
#		guidance: sh scripts/guidance-import.sh (unpack pinned writing guidance into guidance.in/)
#		build:  sh scripts/program-build.sh (CMake build and staging)
#		site:   build + sh scripts/site-build.sh + sh scripts/site-condense.sh
#		state:  sh scripts/site-state-fetch.sh
#		status: sh scripts/status.sh
#		maturity/context: prompt-rubric and context-budget checks
#		check:  the leak gate over site.out/
#		release: build, release gate, package, leak gate
#		release-publish: tag and publish the release
#		clean:  remove generated output, keeping .gitkeep placeholders
#		test:   build + npm test (the sandboxed test suite)
#		install: build + sh scripts/program-install.sh
#		deploy: retired; publishing goes through the homelab project.
#

all: build

rules:
	sh scripts/rules-import.sh

guidance:
	sh scripts/guidance-import.sh

build:
	sh scripts/program-build.sh

program-build:
	sh scripts/program-build.sh

catalog-export:
	sh scripts/program-build.sh

site: build
	sh scripts/site-state-fetch.sh
	sh scripts/site-build.sh
	sh scripts/site-condense.sh
	sh scripts/leak-gate.sh site.out

state:
	sh scripts/site-state-fetch.sh

status:
	sh scripts/status.sh

maturity:
	sh scripts/prompt-maturity.sh

context:
	sh scripts/context-budget.sh

check:
	@if [ -d site.out ]; then sh scripts/leak-gate.sh site.out; else echo '==== nothing to check: site.out/ is not built (run make site)'; fi

release:
	sh scripts/program-build.sh
	sh scripts/release-gate.sh "$$(cat dataflow.out/build/VERSION 2>/dev/null || dataflow.out/build/program/bin/filetype --version | awk '{print $$2}')"
	sh scripts/release-package.sh
	sh scripts/leak-gate.sh dataflow.out/release

release-publish:
	sh scripts/release-publish.sh

clean:
	rm -rf dataflow.out/* site.out/* logs/*
	@mkdir -p dataflow.out site.out logs
	@touch dataflow.out/.gitkeep site.out/.gitkeep logs/.gitkeep
	rm -f guidance.in/* guidance.in/.[!.]*
	touch guidance.in/.gitkeep

test: build
	npm test

deploy:
	@echo '==== RETIRED: publishing goes through the homelab project (homelab-publish).'
	@echo '==== Build the pages here (make site / make state), then run the homelab''s "make deploy"'
	@echo '==== to publish (see homelab documents/09-project-pages-conventions.md).'

install: build
	sh scripts/program-install.sh

.PHONY: all rules guidance build program-build catalog-export site state status maturity context check release release-publish clean test deploy install
