LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := pw20mod
LOCAL_C_INCLUDES := $(LOCAL_PATH)/Substrate
LOCAL_SRC_FILES := main.cpp \
                   Substrate/SubstrateARM.cpp \
                   Substrate/SubstrateDebug.cpp \
                   Substrate/SubstrateHook.cpp \
                   Substrate/SubstratePosixMemory.cpp
LOCAL_LDLIBS := -llog -landroid -ldl
include $(BUILD_SHARED_LIBRARY)
