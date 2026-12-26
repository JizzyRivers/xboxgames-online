# In nxdk: make NXDK_DIR=/path/to/nxdk. Without it: ./build.sh
XBE_TITLE = NetplayTest
GEN_XISO = $(XBE_TITLE).iso
SRCS = $(CURDIR)/main.c $(CURDIR)/../../client/netplay.c $(CURDIR)/../../client/monocypher/monocypher.c
NXDK_SDL = y
NXDK_NET = y
CFLAGS += -O2 -Wall

include $(NXDK_DIR)/Makefile
