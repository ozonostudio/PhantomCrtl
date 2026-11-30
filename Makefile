# PhantomCtrl top-level build.
# Builds the sysmodule (.nsp) and the Tesla overlay (.ovl), then assembles a
# ready-to-copy SD card layout under dist/.

PROGRAM_ID := 0100000000504843

.PHONY: all sysmodule overlay dist clean

all: sysmodule overlay

sysmodule:
	@$(MAKE) --no-print-directory -C sysmodule

overlay:
	@$(MAKE) --no-print-directory -C overlay

# Keep the existing SD configuration and boot policy when installing.
dist: all
	@rm -rf dist
	@mkdir -p dist/atmosphere/contents/$(PROGRAM_ID) dist/switch/.overlays
	@cp sysmodule/PhantomCtrl.nsp dist/atmosphere/contents/$(PROGRAM_ID)/exefs.nsp
	@cp sysmodule/toolbox.json dist/atmosphere/contents/$(PROGRAM_ID)/toolbox.json
	@cp overlay/PhantomCtrl.ovl dist/switch/.overlays/PhantomCtrl.ovl
	@echo "Diagnostic build staged in dist/. See DIAGNOSTICO.md."

clean:
	@$(MAKE) --no-print-directory -C sysmodule clean
	@$(MAKE) --no-print-directory -C overlay clean
	@rm -rf dist
