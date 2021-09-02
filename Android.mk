# LOCAL_PATH := $(call my-dir)
LP := "external/perfetto"

include $(CLEAR_VARS)

LOCAL_MODULE    := perfetto_traced
LOCAL_SRC_FILES := src/traced/services/main.cc

include $(BUILD_SHARED_LIBRARY)

# .PHONY: perfetto_traced
# perfetto_traced:
# 	@echo "building perfetto_traced"
# 	$(LP)/build_perfetto.sh

CHROMECAST_GN_GEN_TOOL := export TARGET_PRODUCT=$(TARGET_PRODUCT) && \
                          export USER=$(USER) &&
ifneq ($(TARGET_ARCH), x86-64)
CHROMECAST_PKG_CONFIG_PATH := \
    $(ANDROID_BUILD_TOP)/$(chromium_src)/chromecast/internal/build/pkgconfig
CHROMECAST_GN_GEN_TOOL += export PKG_CONFIG_PATH=$(CHROMECAST_PKG_CONFIG_PATH) &&
endif
CHROMECAST_GN_GEN_TOOL += cd $(chromium_src) && gn gen $(GN_CHECK_FLAG) $(BUILD_OUTDIR) --fail-on-unused-args

# Clean and prep status output files.
# If gn gen is successful, $(CHROMECAST_GN_GEN_STATUS_FILE) will not be written.
CHROMECAST_GN_GEN_OUTPUT_FILE := $(abspath $(PRODUCT_OUT)/gn_gen_output.txt)
CHROMECAST_GN_GEN_STATUS_FILE := $(abspath $(PRODUCT_OUT)/gn_gen_return_code.txt)
$(shell rm -f $(CHROMECAST_GN_GEN_OUTPUT_FILE) $(CHROMECAST_GN_GEN_STATUS_FILE))
$(shell mkdir -p $(PRODUCT_OUT))
$(shell touch $(CHROMECAST_GN_GEN_STATUS_FILE))

$(info Running GN gen with ($(CHROMECAST_GN_GEN_TOOL) > $(CHROMECAST_GN_GEN_OUTPUT_FILE) 2>&1 || echo "$$?" > $(CHROMECAST_GN_GEN_STATUS_FILE)))
CHROMECAST_GN_GEN_PID := $(shell ($(CHROMECAST_GN_GEN_TOOL) > $(CHROMECAST_GN_GEN_OUTPUT_FILE) 2>&1 || echo "$$?" > $(CHROMECAST_GN_GEN_STATUS_FILE)) <&- >&- 2>&- & echo "$$!")
$(info Starting GN gen operation with PID: $(CHROMECAST_GN_GEN_PID))

ifeq ($(CHROMECAST_GN_GEN_PID),)
$(error Failed to start GN gen.)
endif



$(LOCAL_BUILT_MODULE): perfetto_traced