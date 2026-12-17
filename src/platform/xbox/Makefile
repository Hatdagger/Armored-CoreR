# Original Xbox build of the engine core (nxdk). Run with NXDK_DIR set:
#   make NXDK_DIR=/path/to/nxdk
ACR = $(CURDIR)/../../..
XBE_TITLE = Armored-CoreR
GEN_XISO = $(XBE_TITLE).iso
SRCS = $(CURDIR)/main.c \
       $(ACR)/src/core/acr_clock.c $(ACR)/src/core/acr_pools.c $(ACR)/src/core/acr_stick.c \
       $(ACR)/src/gen1/acr_gen1_compile.c $(ACR)/src/gen1/acr_gen1_fit.c \
       $(ACR)/src/gen1/acr_gen1_anim.c $(ACR)/src/gen1/acr_gen1_sim.c \
       $(ACR)/src/gen1/acr_gen1_pose.c \
       $(ACR)/src/gen1/acr_gen1_battle.c $(ACR)/src/gen1/acr_gen1_garage.c \
       $(ACR)/src/gen1/acr_gen1_perf.c \
       $(ACR)/src/gen1/acr_gen1_ai.c $(ACR)/src/gen1/acr_gen1_pilot.c $(ACR)/src/gen1/acr_gen1_gimmick.c $(ACR)/src/gen1/acr_gen1_ai_orig.c $(ACR)/src/gen1/acr_gen1_stage.c \
       $(ACR)/src/gen1/acr_gen1_mission.c $(ACR)/src/gen1/acr_gen1_missions.c $(ACR)/src/gen1/acr_gen1_story.c $(ACR)/src/gen1/acr_gen1_faction.c \
       $(ACR)/src/gen1/acr_gen1_mspec.c $(ACR)/src/gen1/acr_gen1_mspec_nodata.c $(ACR)/src/gen1/acr_gen1_custom.c $(ACR)/src/gen1/acr_gen1_challenge.c $(ACR)/src/gen1/acr_gen1_roster.c $(ACR)/src/gen1/acr_gen1_roster_data.c \
       $(ACR)/src/gen1/acr_gen1_rogue.c $(ACR)/src/gen1/acr_gen1_coop.c $(ACR)/src/gen1/acr_gen1_boon.c \
       $(ACR)/src/gen1/acr_gen1_eac.c \
       $(ACR)/src/render/acr_light.c
CFLAGS += -I$(ACR)/src/core -I$(ACR)/src/gen1 -I$(ACR)/src/render
NXDK_DIR ?= $(CURDIR)/../../../../nxdk
include $(NXDK_DIR)/Makefile
