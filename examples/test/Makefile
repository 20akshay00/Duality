# A duality game. Its settings are in project.json; duality.mk is the whole build.
# DUALITY, the engine's folder, is not written here, so the game can live anywhere: the editor
# passes its own, and build.cmd the one the editor recorded at its last start.
ifndef DUALITY
    $(error DUALITY is not set: build with build.cmd (Windows) or make DUALITY=/path/to/duality)
endif
include $(DUALITY)/duality.mk
