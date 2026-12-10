# VPK packaging (included by the Makefile for TARGET=vita)
TITLE_ID := LDIG00001
APP_TITLE := Little Dig Game
VPK := $(BUILD)/LittleDig_Vita_$(VERSION).vpk
SCE := $(BUILD)/sce_sys
DATA := assets/fonts/Murecho-Medium.ttf assets/fonts/Murecho-ExtraBold.ttf assets/atlas.raw $(wildcard assets/sfx/*.ogg)
LA := platform/vita/sce_sys/livearea/contents

vpk: $(VPK)

$(VPK): $(OUT) $(DATA) platform/vita/sce_sys/icon0.png $(LA)/bg.png $(LA)/startup.png
	vita-elf-create $(OUT) $(BUILD)/littledig.velf
	vita-make-fself -s -c $(BUILD)/littledig.velf $(BUILD)/eboot.bin
	vita-mksfoex -s TITLE_ID=$(TITLE_ID) -d ATTRIBUTE2=12 -s APP_VER=01.00 "$(APP_TITLE)" $(BUILD)/param.sfo
	mkdir -p $(SCE)/livearea/contents
	cp platform/vita/sce_sys/icon0.png $(SCE)/icon0.png
	cp $(LA)/template.xml $(SCE)/livearea/contents/template.xml
	python3 tools/stamp_version.py $(LA)/bg.png $(SCE)/livearea/contents/bg.png $(VERSION) br
	python3 tools/stamp_version.py $(LA)/startup.png $(SCE)/livearea/contents/startup.png $(VERSION) br
	cp $(BUILD)/param.sfo $(SCE)/param.sfo
	cd $(BUILD) && vita-pack-vpk -s sce_sys/param.sfo -b eboot.bin \
	  -a sce_sys/icon0.png=sce_sys/icon0.png \
	  -a sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml \
	  -a sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png \
	  -a sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png \
	  $(foreach f,$(DATA),-a $(CURDIR)/$(f)=$(patsubst assets/%,%,$(f))) \
	  $(notdir $@).tmp
	mv $@.tmp $@
	cp $(OUT) $(BUILD)/littledig_vita-$(VERSION).elf
	mkdir -p out
	cp $@ out/
	cp $(BUILD)/littledig_vita-$(VERSION).elf out/
	@echo "VPK: $@"
