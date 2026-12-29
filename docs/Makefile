MODULES := $(shell jq -r '.modules[].slug | select(endswith("Manual") | not)' ../plugin.json)
VERSION := $(shell jq -r .version ../plugin.json)
manual_dir = manual-$(shell echo $(1) | tr A-Z a-z)

.PHONY: manuals panels check clean $(MODULES)
manuals: check $(MODULES)

panels:
	mkdir -p panels/light panels/dark
	@set -e; for name in $(MODULES); do \
		dir=manual-$$(echo "$$name" | tr A-Z a-z); \
		magick "$$dir/img/$$name.png" -crop 2x1@ +repage -strip \
			\( -clone 0 -write "panels/light/$$name.png" +delete \) \
			\( -clone 1 -write "panels/dark/$$name.png" +delete \) null:; \
	done

check:
	jq -e 'all(.modules[]; .manualUrl == ("https://github.com/Arhythmetic-Units/Basis/releases/latest/download/" + (.slug | rtrimstr("Manual")) + ".pdf"))' ../plugin.json
	@test -n "$(MODULES)" && test -n "$(VERSION)"
	@set -e; for name in $(MODULES); do \
		dir=manual-$$(echo "$$name" | tr A-Z a-z); \
		grep -Fqx "\\newcommand{\\manualname}{$$name}" "$$dir/manual.tex"; \
		grep -Fqx "\\newcommand{\\manualversion}{$(VERSION)}" "$$dir/manual.tex"; \
		test -s "$$dir/img/$$name.png"; \
		test -s "$$dir/img/$${name}Manual.png"; \
		grep -Fq "docs/$$dir/img/$${name}Manual.png" ../README.md; \
		for theme in light dark; do \
			test -s "panels/$$theme/$$name.png"; \
			test "$$(grep -Fc "docs/panels/$$theme/$$name.png" ../README.md)" -eq 1; \
		done; \
		grep -Fq "https://github.com/Arhythmetic-Units/Basis/releases/latest/download/$$name.pdf" ../README.md; \
	done

$(MODULES):
	$(MAKE) -C $(call manual_dir,$@)
	mkdir -p .build
	cp $(call manual_dir,$@)/.build/manual.pdf .build/$@.pdf

clean:
	@for dir in manual-*; do $(MAKE) -C "$$dir" clean || exit 1; done
	$(RM) .build/*.pdf
